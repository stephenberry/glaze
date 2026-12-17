// A request the server cannot process, or a handler that throws, must be answered and leave the
// server running; it must never terminate the process. Request targets in absolute-form
// (RFC 9112 3.2.2) and asterisk-form (RFC 9112 3.2.4) must reach the server like origin-form ones.

#include <array>
#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <limits>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <ut/ut.hpp>
#include <vector>

#include "glaze/net/http_server.hpp"

#if defined(GLZ_USING_BOOST_ASIO)
namespace asio
{
   using namespace boost::asio;
   using error_code = boost::system::error_code;
}
#endif

namespace
{
   using namespace ut;

   constexpr char test_host[] = "127.0.0.1";

   std::string read_response(asio::ip::tcp::socket& socket)
   {
      std::string resp;
      std::array<char, 4096> buf{};
      asio::error_code ec;
      for (;;) {
         std::size_t n = socket.read_some(asio::buffer(buf), ec);
         if (n == 0 || ec) break;
         resp.append(buf.data(), n);
      }
      return resp;
   }

   // Sends one raw request on its own connection and reads until the server closes it.
   std::string send_raw(uint16_t port, const std::string& request)
   {
      return std::async(std::launch::async,
                        [&] {
                           asio::io_context io_ctx;
                           asio::ip::tcp::socket socket(io_ctx);
                           asio::ip::tcp::endpoint endpoint(asio::ip::make_address(test_host), port);
                           asio::error_code ec;
                           socket.connect(endpoint, ec);
                           if (ec) {
                              return std::string{};
                           }
                           asio::write(socket, asio::buffer(request.data(), request.size()), ec);
                           if (ec) {
                              return std::string{};
                           }
                           return read_response(socket);
                        })
         .get();
   }

   std::string get(uint16_t port, std::string_view target, std::string_view extra_headers = {})
   {
      std::string request = "GET ";
      request.append(target);
      request.append(" HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n");
      request.append(extra_headers);
      request.append("\r\n");
      return send_raw(port, request);
   }

   bool has_status(const std::string& response, int status)
   {
      return response.starts_with("HTTP/1.1 " + std::to_string(status) + " ");
   }

   std::string_view body_of(const std::string& response)
   {
      const auto pos = response.find("\r\n\r\n");
      return pos == std::string::npos ? std::string_view{} : std::string_view{response}.substr(pos + 4);
   }

   // The value of the first header named `name` (matched exactly), or empty.
   std::string header_of(const std::string& response, std::string_view name)
   {
      std::string key = "\r\n";
      key.append(name);
      key.append(": ");
      const auto start = response.find(key);
      if (start == std::string::npos) {
         return {};
      }
      const auto value_start = start + key.size();
      return response.substr(value_start, response.find("\r\n", value_start) - value_start);
   }

   struct thrown_value
   {
      int code{};
   };

   // A raw WebSocket client: the upgrade request and masked frames written by hand, so the test
   // sees exactly the bytes the server sends back.
   struct ws_client
   {
      asio::io_context io{};
      asio::ip::tcp::socket socket{io};
      std::string handshake_response{};
      std::string after_handshake{}; // frames that arrived in the same read as the handshake

      bool connect(uint16_t port, std::string_view path)
      {
         asio::error_code ec;
         socket.connect({asio::ip::make_address(test_host), port}, ec);
         if (ec) return false;
         std::string request = "GET ";
         request.append(path);
         request.append(
            " HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
         asio::write(socket, asio::buffer(request), ec);
         if (ec) return false;
         asio::streambuf buf;
         const auto handshake_size = asio::read_until(socket, buf, "\r\n\r\n", ec);
         const std::string received(asio::buffers_begin(buf.data()), asio::buffers_end(buf.data()));
         handshake_response = received.substr(0, handshake_size);
         // read_until can read past the delimiter: a frame the server sends right after the
         // handshake (a close frame from a failed on_open) may already be here.
         after_handshake = received.substr((std::min)(handshake_size, received.size()));
         return handshake_response.starts_with("HTTP/1.1 101 ");
      }

      void send_text(std::string_view payload)
      {
         std::string frame;
         frame.push_back(char(0x81)); // FIN + text
         frame.push_back(char(0x80 | payload.size())); // masked, payload < 126 bytes
         constexpr char mask[4] = {1, 2, 3, 4};
         frame.append(mask, 4);
         for (size_t i = 0; i < payload.size(); ++i) {
            frame.push_back(char(payload[i] ^ mask[i % 4]));
         }
         asio::error_code ec;
         asio::write(socket, asio::buffer(frame), ec);
      }

      // Reads until the server closes the connection, or until `limit` passes, and returns
      // everything the server sent. The limit turns a connection the server leaves open into a
      // failed expectation rather than a hung test.
      std::string read_until_closed(std::chrono::seconds limit = std::chrono::seconds(5))
      {
         std::string received = std::move(after_handshake);
         std::array<char, 1024> buf{};
         std::function<void()> read_more = [&] {
            socket.async_read_some(asio::buffer(buf), [&](asio::error_code ec, std::size_t n) {
               received.append(buf.data(), n);
               if (!ec) read_more();
            });
         };
         read_more();
         io.restart();
         io.run_for(limit);
         asio::error_code ignored;
         socket.close(ignored); // cancels a read still pending after the limit
         io.restart();
         io.run(); // runs the cancelled read's handler while `received` and `buf` are alive
         return received;
      }
   };

   // Whether `bytes` holds an unmasked server Close frame carrying status code `code`.
   bool has_close_frame(const std::string& bytes, uint16_t code)
   {
      for (size_t i = 0; i + 4 <= bytes.size(); ++i) {
         if (uint8_t(bytes[i]) == 0x88 && (uint8_t(bytes[i + 1]) & 0x7F) >= 2 &&
             ((uint16_t(uint8_t(bytes[i + 2])) << 8) | uint8_t(bytes[i + 3])) == code) {
            return true;
         }
      }
      return false;
   }
}

suite http_server_robustness = [] {
   auto io_ctx = std::make_shared<asio::io_context>();
   std::atomic<int> reported_errors{0};
   glz::http_server<false> server(io_ctx, [&](std::error_code, std::source_location) { ++reported_errors; });

   // The root echoes the target it was reached by, in the origin-form the server routes by.
   server.get("/", [](const glz::request& req, glz::response& res) { res.status(200).body(req.target); });
   server.get("/hello", [](const glz::request& req, glz::response& res) {
      std::string body = "hello";
      if (auto it = req.query.find("name"); it != req.query.end()) {
         body += " " + it->second;
      }
      res.status(200).body(body);
   });
   server.post("/hello", [](const glz::request&, glz::response& res) { res.status(200).body("posted"); });
   server.get("/host", [](const glz::request& req, glz::response& res) {
      auto it = req.headers.find("host");
      res.status(200).body(it == req.headers.end() ? std::string{} : std::string{it->value});
   });
   server.get("/target", [](const glz::request& req, glz::response& res) { res.status(200).body(req.target); });
   server.get("/throw-std", [](const glz::request&, glz::response&) { throw std::runtime_error("handler failed"); });
   server.get("/throw-other", [](const glz::request&, glz::response&) { throw thrown_value{42}; });
   server.stream_get("/stream-throw-other", [](glz::request&, glz::streaming_response&) { throw thrown_value{7}; });
   server.route(glz::http_method::PUT, "/upload", [](const glz::request&, glz::response& res) { res.status(200); });

   // A route constraint's validator is user code that runs while the request is matched, before
   // any handler: std::stoi throws for a non-numeric id.
   std::unordered_map<std::string, glz::param_constraint> id_constraint;
   id_constraint["id"] =
      glz::param_constraint{.description = "positive integer",
                            .validation = [](std::string_view value) { return std::stoi(std::string(value)) > 0; }};
   server.route(glz::http_method::GET, "/users/:id",
                [](const glz::request& req, glz::response& res) { res.status(200).body(req.params.at("id")); },
                {.constraints = id_constraint});

   // WebSocket servers whose callbacks throw
   std::atomic<int> ws_errors{0};
   std::atomic<int> ws_messages{0};
   auto ws_message_throws = std::make_shared<glz::websocket_server>();
   std::mutex ws_held_mutex;
   std::vector<std::shared_ptr<glz::websocket_connection_interface>> ws_held; // a broadcast list
   ws_message_throws->on_open([&](auto conn, const glz::request&) {
      std::lock_guard lock(ws_held_mutex);
      ws_held.push_back(conn);
   });
   ws_message_throws->on_message([&](auto, std::string_view message, glz::ws_opcode) {
      ++ws_messages;
      if (message == "boom") throw thrown_value{11};
   });
   ws_message_throws->on_error([&](auto, std::error_code) { ++ws_errors; });
   server.websocket("/ws-message-throws", ws_message_throws);

   auto ws_open_throws = std::make_shared<glz::websocket_server>();
   ws_open_throws->on_open([](auto, const glz::request&) { throw thrown_value{12}; });
   ws_open_throws->on_error([&](auto, std::error_code) { ++ws_errors; });
   server.websocket("/ws-open-throws", ws_open_throws);

   auto ws_validate_throws = std::make_shared<glz::websocket_server>();
   ws_validate_throws->on_validate([](const glz::request&) -> bool { throw thrown_value{13}; });
   ws_validate_throws->on_error([&](auto, std::error_code) { ++ws_errors; });
   server.websocket("/ws-validate-throws", ws_validate_throws);

   // Hooks and middleware apply to every request, so they throw only when a request asks them to.
   const auto asks_to_throw = [](const glz::request& req, std::string_view where) {
      auto it = req.headers.find("x-throw");
      return it != req.headers.end() && it->value == where;
   };
   server.on_request([&](const glz::request& req, glz::response&) {
      if (asks_to_throw(req, "request-hook")) throw thrown_value{1};
   });
   server.use([&](const glz::request& req, glz::response&) {
      if (asks_to_throw(req, "middleware")) throw thrown_value{2};
   });
   server.on_response([&](const glz::request& req, const glz::response&) {
      if (asks_to_throw(req, "response-hook")) throw thrown_value{3};
   });

   // No body limit, so Content-Length alone sizes the body allocation (configured before the
   // worker threads start, since they read it).
   server.max_request_body_size(0);

   server.bind(test_host, 0);
   const uint16_t port = server.port();
   server.start(2);

   "absolute-form target routes by its path"_test = [&] {
      const auto response = get(port, "http://127.0.0.1/hello?name=glaze");
      expect(has_status(response, 200)) << response;
      expect(body_of(response) == "hello glaze") << response;
   };

   "absolute-form scheme is case-insensitive and https is accepted"_test = [&] {
      expect(body_of(get(port, "HTTP://127.0.0.1/hello")) == "hello");
      expect(body_of(get(port, "https://127.0.0.1/hello")) == "hello");
   };

   "absolute-form target with no path is the root"_test = [&] {
      expect(body_of(get(port, "http://127.0.0.1")) == "/");
      expect(body_of(get(port, "http://127.0.0.1:8080")) == "/");
   };

   "absolute-form target with an IPv6 literal authority"_test = [&] {
      const auto response = get(port, "http://[::1]:8080/host");
      expect(has_status(response, 200)) << response;
      expect(body_of(response) == "[::1]:8080") << response;
   };

   "absolute-form request is followed by another on the same connection"_test = [&] {
      const auto response = send_raw(port,
                                     "GET http://127.0.0.1/hello HTTP/1.1\r\nHost: localhost\r\n\r\n"
                                     "GET /target?x=1 HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
      expect(response.find("hello") != std::string::npos) << response;
      expect(response.find("/target?x=1") != std::string::npos) << response;
   };

   "absolute-form target with a query but no path is the root with that query"_test = [&] {
      const auto response = get(port, "http://127.0.0.1?x=1");
      expect(has_status(response, 200)) << response;
      expect(body_of(response) == "/?x=1") << response;
   };

   "request target is exposed in origin-form"_test = [&] {
      expect(body_of(get(port, "http://example.com/target?a=1")) == "/target?a=1");
      expect(body_of(get(port, "/target?a=1")) == "/target?a=1");
   };

   "absolute-form authority replaces the Host header"_test = [&] {
      // RFC 9112 3.2.2: the server MUST ignore the received Host field and use the target's.
      const auto response = get(port, "http://target.example:8443/host");
      expect(has_status(response, 200)) << response;
      expect(body_of(response) == "target.example:8443") << response;

      expect(body_of(get(port, "/host")) == "localhost");
   };

   "absolute-form request on a path with no route is 404"_test = [&] {
      expect(has_status(get(port, "http://127.0.0.1/missing"), 404));
   };

   "OPTIONS * describes the whole server"_test = [&] {
      const auto response = send_raw(port, "OPTIONS * HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
      expect(has_status(response, 200)) << response;
      expect(header_of(response, "Allow") == "GET, POST, PUT, HEAD, OPTIONS") << response;
      expect(header_of(response, "Content-Length") == "0") << response;
      expect(body_of(response).empty()) << response;
   };

   "OPTIONS with an absolute-form target and no path describes the whole server"_test = [&] {
      // RFC 9112 3.2.4: a proxy forwards this request as OPTIONS *.
      const auto response =
         send_raw(port, "OPTIONS http://127.0.0.1 HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
      expect(has_status(response, 200)) << response;
      expect(header_of(response, "Allow") == "GET, POST, PUT, HEAD, OPTIONS") << response;

      // With a path it is about that resource
      const auto path_response =
         send_raw(port, "OPTIONS http://127.0.0.1/hello HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
      expect(header_of(path_response, "Allow") == "GET, POST, HEAD, OPTIONS") << path_response;
   };

   "asterisk-form is only for OPTIONS"_test = [&] { expect(has_status(get(port, "*"), 400)); };

   "a handler throwing std::exception answers 500"_test = [&] {
      expect(has_status(get(port, "/throw-std"), 500));
      expect(has_status(get(port, "/hello"), 200));
   };

   "a handler throwing a non-standard exception answers 500 and the server keeps running"_test = [&] {
      expect(has_status(get(port, "/throw-other"), 500));
      expect(has_status(get(port, "/hello"), 200));
   };

   "a streaming handler throwing a non-standard exception answers 500"_test = [&] {
      expect(has_status(get(port, "/stream-throw-other"), 500));
      expect(has_status(get(port, "/hello"), 200));
   };

   "a request hook throwing a non-standard exception answers 500"_test = [&] {
      expect(has_status(get(port, "/hello", "X-Throw: request-hook\r\n"), 500));
      expect(has_status(get(port, "/missing", "X-Throw: request-hook\r\n"), 500));
      expect(has_status(get(port, "/hello"), 200));
   };

   "a middleware throwing a non-standard exception answers 500"_test = [&] {
      expect(has_status(get(port, "/hello", "X-Throw: middleware\r\n"), 500));
      // Unrouted requests run middleware too
      expect(has_status(get(port, "/missing", "X-Throw: middleware\r\n"), 500));
      expect(has_status(get(port, "/stream-throw-other", "X-Throw: middleware\r\n"), 500));
      expect(has_status(get(port, "/hello"), 200));
   };

   "a response hook throwing a non-standard exception does not stop the response"_test = [&] {
      const auto response = get(port, "/hello", "X-Throw: response-hook\r\n");
      expect(has_status(response, 200)) << response;
      expect(body_of(response) == "hello") << response;
   };

   "a Content-Length too large to allocate is refused"_test = [&] {
      // The body limit is disabled for this server, so Content-Length alone sizes the body. A
      // length no string can hold must be answered rather than thrown out of the completion handler.
      // The largest size_t is such a length on every platform (a larger number is a 400: it does not
      // parse as a size).
      const auto response =
         send_raw(port, "PUT /upload HTTP/1.1\r\nHost: localhost\r\nContent-Length: " +
                           std::to_string((std::numeric_limits<std::size_t>::max)()) + "\r\nConnection: close\r\n\r\n");
      expect(has_status(response, 413)) << response;
      expect(has_status(get(port, "/hello"), 200));
   };

   "a route constraint validator that throws answers 500"_test = [&] {
      const auto response = get(port, "/users/abc");
      expect(has_status(response, 500)) << response;
      expect(body_of(get(port, "/users/7")) == "7");
      // Matching runs for an absolute-form target and for unrouted methods too
      expect(has_status(get(port, "http://127.0.0.1/users/abc"), 500));
      expect(
         has_status(send_raw(port, "DELETE /users/abc HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"), 500));
   };

   "a WebSocket on_message that throws closes that connection with 1011"_test = [&] {
      const int errors_before = ws_errors.load();
      ws_client client;
      expect(client.connect(port, "/ws-message-throws")) << client.handshake_response;
      client.send_text("boom");
      client.send_text("after");
      const auto received = client.read_until_closed();
      expect(has_close_frame(received, 1011)) << "bytes received: " << received.size();
      expect(ws_messages.load() == 1) << ws_messages.load(); // nothing is dispatched after the failure
      expect(ws_errors.load() > errors_before);
      std::lock_guard lock(ws_held_mutex);
      expect(ws_held.size() == 1u);
      // The connection the application still holds was failed, not left waiting
      expect(ws_held.front()->get_close_code() == glz::ws_close_code::internal_error);
   };

   "a WebSocket on_open that throws closes that connection with 1011"_test = [&] {
      const int errors_before = ws_errors.load();
      ws_client client;
      expect(client.connect(port, "/ws-open-throws")) << client.handshake_response;
      expect(has_close_frame(client.read_until_closed(), 1011));
      expect(ws_errors.load() > errors_before);
   };

   "a WebSocket on_validate that throws rejects the upgrade"_test = [&] {
      const int errors_before = ws_errors.load();
      ws_client client;
      expect(not client.connect(port, "/ws-validate-throws"));
      expect(client.read_until_closed().empty());
      expect(ws_errors.load() > errors_before);
      expect(has_status(get(port, "/hello"), 200));
   };

   "an exception escaping a completion handler leaves the server running"_test = [&] {
      // Stands in for a throw nothing else catches, such as from a handler the application posts
      // to the server's io_context. Without the guard in the worker threads it reaches
      // std::terminate.
      const int before = reported_errors.load();
      for (int i = 0; i < 4; ++i) {
         asio::post(*io_ctx, [] { throw thrown_value{99}; });
      }
      for (int i = 0; i < 200 && reported_errors.load() < before + 4; ++i) {
         std::this_thread::sleep_for(std::chrono::milliseconds(5));
      }
      expect(reported_errors.load() >= before + 4);
      expect(has_status(get(port, "/hello"), 200));
   };

   server.stop();
};

int main() { return 0; }
