// A response the client cannot use must be reported, not waited on or accepted without limit:
//   1. 1xx, 204 and 304 responses carry no body, whatever Content-Length they state (RFC 9110
//      6.4.1), so the client returns them without waiting for a body that never comes.
//   2. The response header section is bounded by max_response_header_size, on every path, so a
//      hostile server cannot grow the client's buffer without limit. The chunk-size lines and the
//      trailer section of a chunked response are held to the same limit.
//   3. A URL may name its host as a bracketed IPv6 literal (RFC 3986 3.2.2).
//   4. A streaming request that fails reports on_error at most once and on_disconnect exactly once.
//   5. A connection that carried more than its response framed is not reused, on any path.

#include <atomic>
#include <chrono>
#include <expected>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "glaze/net/http_client.hpp"
#include "ut/ut.hpp"

#if defined(GLZ_USING_BOOST_ASIO)
namespace asio
{
   using namespace boost::asio;
   using error_code = boost::system::error_code;
}
#endif

using namespace ut;

namespace
{
   // A raw TCP server: each accepted connection is handed to `serve`, on the server's thread,
   // so a test controls every byte of the response. Accepts are asynchronous so that shutdown can
   // cancel a pending one: closing a listening socket does not wake a blocking accept() on Linux.
   struct raw_server
   {
      asio::io_context io{};
      asio::ip::tcp::acceptor acceptor{io};
      std::function<void(asio::ip::tcp::socket&)> serve{};
      std::thread thread{};
      uint16_t port{};

      void accept_next()
      {
         acceptor.async_accept([this](asio::error_code ec, asio::ip::tcp::socket socket) {
            if (ec) return; // closed by the destructor
            serve(socket);
            asio::error_code ignored;
            socket.shutdown(asio::ip::tcp::socket::shutdown_both, ignored);
            socket.close(ignored);
            accept_next();
         });
      }

      // Returns false when the address cannot be bound (no IPv6 on this host, say).
      bool start(std::string_view address, std::function<void(asio::ip::tcp::socket&)> handler)
      {
         serve = std::move(handler);
         asio::error_code ec;
         const asio::ip::tcp::endpoint ep(asio::ip::make_address(address, ec), 0);
         if (ec) return false;
         acceptor.open(ep.protocol(), ec);
         if (ec) return false;
         acceptor.set_option(asio::socket_base::reuse_address(true), ec);
         acceptor.bind(ep, ec);
         if (ec) return false;
         acceptor.listen(asio::socket_base::max_listen_connections, ec);
         if (ec) return false;
         port = acceptor.local_endpoint().port();
         accept_next();
         thread = std::thread([this] { io.run(); });
         return true;
      }

      ~raw_server()
      {
         // Closed on the server's thread, after any connection being served, which cancels the
         // pending accept and lets run() return.
         asio::post(io, [this] {
            asio::error_code ignored;
            acceptor.close(ignored);
         });
         if (thread.joinable()) thread.join();
      }
   };

   // Reads the request head and returns it.
   std::string read_request(asio::ip::tcp::socket& socket)
   {
      asio::streambuf buf;
      asio::error_code ec;
      const auto n = asio::read_until(socket, buf, "\r\n\r\n", ec);
      if (ec) return {};
      return std::string(asio::buffers_begin(buf.data()), asio::buffers_begin(buf.data()) + n);
   }

   // Writes `response` and keeps the connection open for `hold`, so only the response's own
   // framing can end the client's read in time.
   auto reply(std::string response, std::chrono::milliseconds hold = std::chrono::milliseconds(1500))
   {
      return [response = std::move(response), hold](asio::ip::tcp::socket& socket) {
         read_request(socket);
         asio::error_code ec;
         asio::write(socket, asio::buffer(response), ec);
         std::this_thread::sleep_for(hold);
      };
   }

   std::string url_for(const raw_server& server, std::string_view path = "/")
   {
      return "http://127.0.0.1:" + std::to_string(server.port) + std::string(path);
   }

   // A response head of about `size` bytes, followed by a 2 byte body.
   std::string response_with_header_of(size_t size)
   {
      std::string response = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nX-Filler: ";
      response.append(size, 'a');
      response += "\r\n\r\nok";
      return response;
   }

   template <class Future>
   bool ready_within(Future& future, std::chrono::milliseconds limit)
   {
      return future.wait_for(limit) == std::future_status::ready;
   }

   struct outcome
   {
      std::string body{};
      std::error_code error{};
   };

   // Each way of reading a response, reduced to the body received and the error reported.
   using reader = std::function<outcome(glz::http_client&, const std::string&)>;
   outcome from_result(const std::expected<glz::response, std::error_code>& result)
   {
      return result ? outcome{result->response_body, {}} : outcome{{}, result.error()};
   }
   const std::vector<std::pair<std::string, reader>> readers{
      {"sync",
       [](glz::http_client& client, const std::string& url) {
          return from_result(client.get(url)); //
       }},
      {"async",
       [](glz::http_client& client, const std::string& url) {
          return from_result(client.get_async(url).get()); //
       }},
      {"stream",
       [](glz::http_client& client, const std::string& url) {
          outcome result{};
          std::promise<void> ended;
          auto ended_future = ended.get_future();
          auto conn = client.stream_request_v2({.url = url,
                                                .on_data = [&](std::string_view data) { result.body.append(data); },
                                                .on_error = [&](std::error_code ec) { result.error = ec; },
                                                .on_disconnect = [&] { ended.set_value(); }});
          ended_future.wait();
          return result;
       }},
   };
}

suite bodyless_statuses = [] {
   for (const auto& [status, name] : {std::pair{304, "304 Not Modified"}, std::pair{204, "204 No Content"}}) {
      test(std::string("a ") + name + " with Content-Length has no body (sync)") = [&] {
         raw_server server;
         expect(server.start("127.0.0.1", reply("HTTP/1.1 " + std::string(name) + "\r\nContent-Length: 5\r\n\r\n")));
         glz::http_client client;
         auto future = std::async(std::launch::async, [&] { return client.get(url_for(server)); });
         expect(ready_within(future, std::chrono::milliseconds(1000))) << "waited for a body";
         const auto result = future.get();
         expect(result.has_value()) << (result ? "" : result.error().message());
         if (result) {
            expect(result->status_code == status);
            expect(result->response_body.empty());
         }
      };

      test(std::string("a ") + name + " with Content-Length has no body (async)") = [&] {
         raw_server server;
         expect(server.start("127.0.0.1", reply("HTTP/1.1 " + std::string(name) + "\r\nContent-Length: 5\r\n\r\n")));
         glz::http_client client;
         auto future = client.get_async(url_for(server));
         expect(ready_within(future, std::chrono::milliseconds(1000))) << "waited for a body";
         const auto result = future.get();
         expect(result.has_value()) << (result ? "" : result.error().message());
         if (result) {
            expect(result->status_code == status);
            expect(result->response_body.empty());
         }
      };
   }
};

suite response_header_limit = [] {
   const auto too_large = make_error_code(glz::http_client_error::response_headers_too_large);

   "the default limit refuses a 1 MiB header section (sync)"_test = [&] {
      raw_server server;
      expect(server.start("127.0.0.1", reply(response_with_header_of(1024 * 1024))));
      glz::http_client client;
      const auto result = client.get(url_for(server));
      expect(not result.has_value());
      if (!result) expect(result.error() == too_large) << result.error().message();
   };

   "the default limit refuses a 1 MiB header section (async)"_test = [&] {
      raw_server server;
      expect(server.start("127.0.0.1", reply(response_with_header_of(1024 * 1024))));
      glz::http_client client;
      const auto result = client.get_async(url_for(server)).get();
      expect(not result.has_value());
      if (!result) expect(result.error() == too_large) << result.error().message();
   };

   "the default limit refuses a 1 MiB header section (stream)"_test = [&] {
      raw_server server;
      expect(server.start("127.0.0.1", reply(response_with_header_of(1024 * 1024))));
      std::promise<std::error_code> reported;
      auto reported_future = reported.get_future();
      std::once_flag once;
      glz::http_client client; // destroyed before what the callbacks use, which on_disconnect may still be using
      auto conn = client.stream_request_v2(
         {.url = url_for(server),
          .max_buffer_size = 4 * 1024 * 1024,
          .on_data = [](std::string_view) {},
          .on_error = [&](std::error_code ec) { std::call_once(once, [&] { reported.set_value(ec); }); },
          .on_disconnect = [&] { std::call_once(once, [&] { reported.set_value({}); }); }});
      expect(ready_within(reported_future, std::chrono::seconds(5)));
      if (reported_future.valid()) expect(reported_future.get() == too_large);
   };

   "a header section within the limit is accepted, and the limit is configurable"_test = [&] {
      raw_server server;
      expect(server.start("127.0.0.1", reply(response_with_header_of(32 * 1024))));
      glz::http_client client;
      expect(client.max_response_header_size() == 64u * 1024u);
      const auto within = client.get(url_for(server));
      expect(within.has_value() && within->response_body == "ok");

      client.max_response_header_size(16 * 1024);
      const auto beyond = client.get(url_for(server));
      expect(not beyond.has_value());
      if (!beyond) expect(beyond.error() == too_large) << beyond.error().message();

      client.max_response_header_size(0); // no limit
      const auto unlimited = client.get_async(url_for(server)).get();
      expect(unlimited.has_value() && unlimited->response_body == "ok");
   };
};

suite chunk_framing_limit = [] {
   const auto too_large = make_error_code(glz::http_client_error::response_headers_too_large);

   const std::string chunked_head = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n";

   // Sends `start`, then `filler` over and over until the client closes the connection, or until far
   // more has gone than the socket buffers hold, which means the client is reading without a limit.
   const auto send_endlessly = [](std::string start, std::string_view filler, std::atomic<bool>& client_closed) {
      std::string block;
      while (block.size() < 64 * 1024) block += filler;
      return [start = std::move(start), block = std::move(block), &client_closed](asio::ip::tcp::socket& socket) {
         read_request(socket);
         asio::error_code ec;
         asio::write(socket, asio::buffer(start), ec);
         for (size_t sent = 0; !ec && sent < 32 * 1024 * 1024; sent += block.size()) {
            asio::write(socket, asio::buffer(block), ec);
         }
         client_closed = bool(ec);
      };
   };

   // Answers every request on a connection with `response`. With `split_crlf` each CR ends one write
   // and its LF starts the next.
   const auto keep_alive = [](std::string response, std::atomic<int>& connections, bool split_crlf = false) {
      return [response = std::move(response), &connections, split_crlf](asio::ip::tcp::socket& socket) {
         ++connections;
         asio::error_code ec;
         socket.set_option(asio::ip::tcp::no_delay(true), ec);
         while (!ec && !read_request(socket).empty()) {
            for (std::string_view rest = response; !ec && !rest.empty();) {
               const auto cr = split_crlf ? rest.find('\r') : std::string_view::npos;
               const auto piece = rest.substr(0, cr == std::string_view::npos ? cr : cr + 1);
               asio::write(socket, asio::buffer(piece), ec);
               rest.remove_prefix(piece.size());
               if (!rest.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
         }
      };
   };

   for (const auto& [name, read] : readers) {
      test("a chunk-size line that never ends is refused (" + name + ")") = [&] {
         std::atomic<bool> client_closed{false};
         {
            raw_server server;
            expect(
               server.start("127.0.0.1", send_endlessly(chunked_head + "5\r\nHello\r\n5;ext=", "a", client_closed)));
            glz::http_client client;
            const auto result = read(client, url_for(server));
            expect(result.error == too_large) << result.error.message();
         }
         expect(client_closed.load()) << "the client read everything it was sent";
      };

      // The body is complete by then, so it is delivered whatever follows.
      for (const auto& [shape, filler] : {std::pair{"one field", "a"}, std::pair{"many fields", "X-Trailer: a\r\n"}}) {
         test("a trailer section that never ends is abandoned (" + name + ", " + shape + ")") = [&] {
            std::atomic<bool> client_closed{false};
            {
               raw_server server;
               expect(server.start("127.0.0.1", send_endlessly(chunked_head + "5\r\nHello\r\n0\r\nX-Trailer: a\r\n",
                                                               filler, client_closed)));
               glz::http_client client;
               const auto result = read(client, url_for(server));
               expect(result.body == "Hello");
               expect(!result.error) << result.error.message();
            }
            expect(client_closed.load()) << "the client read everything it was sent";
         };
      }

      test("chunk extensions are held to the configured limit (" + name + ")") = [&] {
         std::atomic<int> connections{0};
         raw_server server;
         const std::string extension(32 * 1024, 'a');
         expect(server.start("127.0.0.1", keep_alive(chunked_head + "5;ext=" + extension +
                                                        "\r\nHello\r\n0;ext=" + extension + "\r\n\r\n",
                                                     connections)));
         glz::http_client client;
         for (const size_t limit : {size_t{64 * 1024}, size_t{0}}) {
            client.max_response_header_size(limit);
            const auto result = read(client, url_for(server));
            expect(result.body == "Hello") << "limit " << limit;
            expect(!result.error) << result.error.message();
         }
         client.max_response_header_size(16 * 1024);
         const auto beyond = read(client, url_for(server));
         expect(beyond.body.empty());
         expect(beyond.error == too_large) << beyond.error.message();
      };

      test("a connection is reused after trailers only within the limit (" + name + ")") = [&] {
         for (const auto& [trailers_size, expected_connections] :
              {std::pair{size_t{100}, 1}, std::pair{size_t{5000}, 2}}) {
            std::atomic<int> connections{0};
            raw_server server;
            expect(server.start("127.0.0.1", keep_alive(chunked_head + "5\r\nHello\r\n0\r\nX-Trailer: " +
                                                           std::string(trailers_size, 'a') + "\r\nX-Other: b\r\n\r\n",
                                                        connections)));
            glz::http_client client;
            client.max_response_header_size(1000);
            for (int request = 0; request < 2; ++request) {
               const auto result = read(client, url_for(server));
               expect(result.body == "Hello") << "trailers of " << trailers_size;
               expect(!result.error) << result.error.message();
            }
            expect(connections == expected_connections) << connections.load() << " for trailers of " << trailers_size;
         }
      };

      // The end of a line or of the section then straddles two reads.
      test("framing whose CRLFs arrive split is read to its end (" + name + ")") = [&] {
         for (const std::string_view trailers : {"", "X-Trailer: a\r\n", "X-Trailer: a\r\nX-Other: b\r\n"}) {
            std::atomic<int> connections{0};
            raw_server server;
            expect(server.start("127.0.0.1", keep_alive(chunked_head + "5;ext=1\r\nHello\r\n1\r\n!\r\n0;ext\r\n" +
                                                           std::string(trailers) + "\r\n",
                                                        connections, true)));
            glz::http_client client;
            for (int request = 0; request < 2; ++request) {
               const auto result = read(client, url_for(server));
               expect(result.body == "Hello!") << trailers;
               expect(!result.error) << result.error.message();
            }
            expect(connections == 1) << connections.load();
         }
      };
   }
};

// A connection is only reused from the end of a response. One that carried more than its response
// framed may have the rest of it still on the way, to be read as the head of the next response.
suite bytes_past_the_response = [] {
   const std::vector<std::pair<std::string, std::string>> framings{
      {"Content-Length", "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nfirst"},
      {"chunked", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nfirst\r\n0\r\n\r\n"},
      {"trailers", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nfirst\r\n0\r\nX-Trailer: a\r\n\r\n"},
   };

   for (const auto& [name, read] : readers) {
      for (const auto& [framing, response] : framings) {
         test("a connection is reused only from the end of a response (" + name + ", " + framing + ")") = [&] {
            for (const std::string_view extra : {"", "stray"}) {
               const bool reused = extra.empty();
               const std::string first = response + std::string(extra);
               std::atomic<int> connections{0};
               // A second request on the same connection gets "later", the rest of what came too early.
               const auto serve = [&connections, first](asio::ip::tcp::socket& socket) {
                  ++connections;
                  asio::error_code ec;
                  std::string next = first;
                  while (!ec && !read_request(socket).empty()) {
                     asio::write(socket, asio::buffer(next), ec);
                     next = "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nlater";
                  }
               };
               raw_server server;
               expect(server.start("127.0.0.1", serve));
               glz::http_client client;
               const auto one = read(client, url_for(server));
               expect(one.body == "first") << one.body;
               expect(!one.error) << one.error.message();
               const auto two = read(client, url_for(server));
               expect(two.body == (reused ? "later" : "first")) << two.body;
               expect(!two.error) << two.error.message();
               expect(connections == (reused ? 1 : 2)) << connections.load();
            }
         };
      }
   }
};

suite close_delimited_body_limit = [] {
   "a close-delimited body that arrives with the head is held to the body limit"_test = [] {
      // Small enough to come in the same read as the head, so the next read sees only the close.
      raw_server server;
      expect(server.start("127.0.0.1", [](asio::ip::tcp::socket& socket) {
         read_request(socket);
         asio::error_code ec;
         asio::write(socket, asio::buffer("HTTP/1.1 200 OK\r\n\r\n" + std::string(300, 'x')), ec);
      }));
      glz::http_client client;
      client.max_response_body_size(100);
      const auto result = client.get(url_for(server));
      expect(not result.has_value());
      if (!result) {
         expect(result.error() == make_error_code(glz::http_client_error::response_too_large))
            << result.error().message();
      }
   };
};

suite ipv6_urls = [] {
   "parse_url accepts bracketed IPv6 literals"_test = [] {
      const auto full = glz::parse_url("http://[::1]:8080/path?q=1");
      expect(full.has_value());
      if (full) {
         expect(full->host == "::1"); // bare, as a resolver takes it
         expect(full->port == 8080);
         expect(full->path == "/path?q=1");
      }
      const auto no_port = glz::parse_url("https://[2001:db8::7]/");
      expect(no_port.has_value());
      if (no_port) {
         expect(no_port->host == "2001:db8::7");
         expect(no_port->port == 443);
      }
      const auto no_path = glz::parse_url("ws://[::1]:9000");
      expect(no_path.has_value());
      if (no_path) {
         expect(no_path->host == "::1");
         expect(no_path->path == "/");
      }
   };

   "parse_url rejects malformed IPv6 literals"_test = [] {
      expect(not glz::parse_url("http://[::1/").has_value()); // unterminated
      expect(not glz::parse_url("http://[]/").has_value()); // empty
      expect(not glz::parse_url("http://[::1]x/").has_value()); // junk after the bracket
      expect(not glz::parse_url("http://[not-an-address]/").has_value());
      expect(not glz::parse_url("http://::1/").has_value()); // unbracketed
   };

   "a request to an IPv6 literal URL reaches the server with a bracketed Host"_test = [] {
      raw_server server;
      std::promise<std::string> request_head;
      auto request_future = request_head.get_future();
      if (!server.start("::1", [&](asio::ip::tcp::socket& socket) {
             request_head.set_value(read_request(socket));
             asio::error_code ec;
             asio::write(socket, asio::buffer(std::string("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok")), ec);
             std::this_thread::sleep_for(std::chrono::milliseconds(200));
          })) {
         return; // this host has no IPv6 loopback
      }
      glz::http_client client;
      const auto result = client.get("http://[::1]:" + std::to_string(server.port) + "/v6");
      expect(result.has_value()) << (result ? "" : result.error().message());
      if (result) expect(result->response_body == "ok");
      expect(ready_within(request_future, std::chrono::milliseconds(1000))) << "no request arrived";
      if (!ready_within(request_future, std::chrono::milliseconds(0))) return;
      const auto head = request_future.get();
      expect(head.starts_with("GET /v6 HTTP/1.1\r\n")) << head;
      expect(head.find("\r\nHost: [::1]:" + std::to_string(server.port) + "\r\n") != std::string::npos) << head;
   };
};

suite stream_callbacks_once = [] {
   struct counts
   {
      std::atomic<int> errors{0};
      std::atomic<int> disconnects{0};
   };

   // Runs a streaming GET against `serve` and waits for it to end. Returns the callback counts
   // after a grace period in which a duplicate would arrive.
   const auto run_stream = [](std::function<void(asio::ip::tcp::socket&)> serve, counts& c,
                              std::chrono::seconds timeout = std::chrono::seconds(30),
                              std::optional<uint16_t> port_override = std::nullopt) {
      raw_server server;
      std::string url;
      if (port_override) {
         url = "http://127.0.0.1:" + std::to_string(*port_override) + "/";
      }
      else {
         expect(server.start("127.0.0.1", std::move(serve)));
         url = url_for(server);
      }
      glz::http_client client;
      std::promise<void> ended;
      auto ended_future = ended.get_future();
      auto conn = client.stream_request_v2({.url = url,
                                            .timeout = timeout,
                                            .on_data = [](std::string_view) {},
                                            .on_error = [&](std::error_code) { ++c.errors; },
                                            .on_disconnect =
                                               [&] {
                                                  if (++c.disconnects == 1) ended.set_value();
                                               }});
      expect(ready_within(ended_future, std::chrono::seconds(10))) << "the stream never ended";
      std::this_thread::sleep_for(std::chrono::milliseconds(300));
      conn.reset();
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
   };

   "connection refused"_test = [&] {
      uint16_t closed_port{};
      {
         asio::io_context io;
         asio::ip::tcp::acceptor probe(io, {asio::ip::make_address("127.0.0.1"), 0});
         closed_port = probe.local_endpoint().port();
      }
      counts c;
      run_stream({}, c, std::chrono::seconds(30), closed_port);
      expect(c.errors == 1) << c.errors.load();
      expect(c.disconnects == 1) << c.disconnects.load();
   };

   "server closes before responding"_test = [&] {
      counts c;
      run_stream([](asio::ip::tcp::socket& socket) { read_request(socket); }, c);
      expect(c.errors <= 1) << c.errors.load();
      expect(c.disconnects == 1) << c.disconnects.load();
   };

   "server closes in the middle of the head"_test = [&] {
      counts c;
      run_stream(
         [](asio::ip::tcp::socket& socket) {
            read_request(socket);
            asio::error_code ec;
            asio::write(socket, asio::buffer(std::string("HTTP/1.1 200 OK\r\nContent-Le")), ec);
         },
         c);
      expect(c.errors == 1) << c.errors.load();
      expect(c.disconnects == 1) << c.disconnects.load();
   };

   "server closes in the middle of the body"_test = [&] {
      counts c;
      run_stream(
         [](asio::ip::tcp::socket& socket) {
            read_request(socket);
            asio::error_code ec;
            asio::write(socket, asio::buffer(std::string("HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\npartial")), ec);
         },
         c);
      expect(c.errors == 1) << c.errors.load();
      expect(c.disconnects == 1) << c.disconnects.load();
   };

   "server closes in the middle of a chunked body"_test = [&] {
      counts c;
      run_stream(
         [](asio::ip::tcp::socket& socket) {
            read_request(socket);
            asio::error_code ec;
            asio::write(socket,
                        asio::buffer(std::string("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhel")), ec);
         },
         c);
      expect(c.errors == 1) << c.errors.load();
      expect(c.disconnects == 1) << c.disconnects.load();
   };

   "an error status"_test = [&] {
      counts c;
      run_stream(
         reply("HTTP/1.1 500 Internal Server Error\r\nContent-Length: 4\r\n\r\nfail", std::chrono::milliseconds(200)),
         c);
      expect(c.errors == 1) << c.errors.load();
      expect(c.disconnects == 1) << c.disconnects.load();
   };

   "a malformed status line"_test = [&] {
      counts c;
      run_stream(reply("NOT HTTP\r\n\r\n", std::chrono::milliseconds(200)), c);
      expect(c.errors == 1) << c.errors.load();
      expect(c.disconnects == 1) << c.disconnects.load();
   };

   "the timeout"_test = [&] {
      counts c;
      run_stream(
         [](asio::ip::tcp::socket& socket) {
            read_request(socket);
            std::this_thread::sleep_for(std::chrono::milliseconds(2500));
         },
         c, std::chrono::seconds(1));
      expect(c.errors == 1) << c.errors.load();
      expect(c.disconnects == 1) << c.disconnects.load();
   };
};

int main() { return 0; }
