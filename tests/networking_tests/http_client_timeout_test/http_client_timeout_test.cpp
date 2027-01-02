// http_client::request_timeout() bounds a request from the call to the complete response, wherever the
// server leaves it waiting, on the blocking methods and the asynchronous ones alike. The TLS cases that
// need a certificate are in http_client_ssl_test.

#include <atomic>
#include <chrono>
#include <expected>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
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
using namespace std::chrono_literals;

namespace
{
   using clock_type = std::chrono::steady_clock;
   using result_type = std::expected<glz::response, std::error_code>;

   // A raw TCP server whose `answer` decides what to do with each request, on the server's thread. Every
   // connection stays open until the client closes it, `answer` does, or the server stops.
   class scripted_server
   {
     public:
      struct connection : std::enable_shared_from_this<connection>
      {
         explicit connection(asio::ip::tcp::socket s) : socket(std::move(s)) {}

         void send(std::string_view bytes)
         {
            asio::error_code ignored;
            asio::write(socket, asio::buffer(bytes.data(), bytes.size()), ignored);
         }

         void send_after(std::chrono::milliseconds delay, std::string bytes)
         {
            auto timer = std::make_shared<asio::steady_timer>(socket.get_executor(), delay);
            timer->async_wait([self = shared_from_this(), timer, bytes = std::move(bytes)](asio::error_code ec) {
               if (!ec) self->send(bytes);
            });
         }

         // Sends `bytes` again and again, until the client closes the connection
         void repeat(std::chrono::milliseconds interval, std::string bytes)
         {
            auto timer = std::make_shared<asio::steady_timer>(socket.get_executor(), interval);
            timer->async_wait(
               [self = shared_from_this(), timer, interval, bytes = std::move(bytes)](asio::error_code ec) mutable {
                  if (ec) return;
                  asio::write(self->socket, asio::buffer(bytes), ec);
                  if (!ec) self->repeat(interval, std::move(bytes));
               });
         }

         void close()
         {
            asio::error_code ignored;
            socket.close(ignored);
         }

         asio::ip::tcp::socket socket;
         asio::streambuf received{};
      };

      // `request` counts from 0 over the server's life. Without an `answer` nothing is even read.
      using answer_type = std::function<void(connection&, int request)>;

      explicit scripted_server(answer_type answer = {}) : answer_(std::move(answer))
      {
         acceptor_.open(asio::ip::tcp::v4());
         acceptor_.bind({asio::ip::make_address("127.0.0.1"), 0});
         acceptor_.listen(asio::socket_base::max_listen_connections);
         port_ = acceptor_.local_endpoint().port();
         accept();
         thread_ = std::thread([this] { io_.run(); });
      }

      ~scripted_server() { stop(); }

      // Closes every connection, which also ends a request that should have given up by itself
      void stop()
      {
         asio::post(io_, [this] {
            asio::error_code ignored;
            acceptor_.close(ignored);
            for (auto& open : open_) open->close();
         });
         if (thread_.joinable()) {
            std::this_thread::sleep_for(20ms);
            io_.stop();
            thread_.join();
         }
      }

      int connections() const { return connections_; }
      int requests() const { return requests_; }
      uint16_t port() const { return port_; }
      std::string url(std::string_view host = "127.0.0.1") const
      {
         return "http://" + std::string(host) + ":" + std::to_string(port_) + "/";
      }

     private:
      void accept()
      {
         acceptor_.async_accept([this](asio::error_code ec, asio::ip::tcp::socket socket) {
            if (ec) return;
            ++connections_;
            open_.push_back(std::make_shared<connection>(std::move(socket)));
            if (answer_) read_request(open_.back());
            accept();
         });
      }

      void read_request(std::shared_ptr<connection> from)
      {
         asio::async_read_until(from->socket, from->received, "\r\n\r\n",
                                [this, from](asio::error_code ec, std::size_t size) {
                                   if (ec) return;
                                   from->received.consume(size);
                                   answer_(*from, requests_++);
                                   if (from->socket.is_open()) read_request(from);
                                });
      }

      answer_type answer_;
      asio::io_context io_{};
      asio::ip::tcp::acceptor acceptor_{io_};
      std::vector<std::shared_ptr<connection>> open_{};
      std::atomic<int> connections_{0};
      std::atomic<int> requests_{0};
      uint16_t port_{};
      std::thread thread_{};
   };

   constexpr std::string_view ok_reply = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";

   struct outcome
   {
      result_type result;
      std::chrono::milliseconds elapsed{};
      int deliveries{}; // How many times the handler ran, for an asynchronous request
   };

   // Long enough that a busy machine does not reach it, and far short of waiting for ever
   constexpr auto never = 10s;

   using sender = std::function<result_type(glz::http_client&, const std::string& url, std::atomic<int>& deliveries)>;

   const sender blocking_get = [](glz::http_client& client, const std::string& url, std::atomic<int>& deliveries) {
      ++deliveries;
      return client.get(url);
   };

   const sender async_get = [](glz::http_client& client, const std::string& url, std::atomic<int>& deliveries) {
      auto promise = std::make_shared<std::promise<result_type>>();
      auto future = promise->get_future();
      client.get_async(url, {}, [promise, &deliveries](result_type result) {
         if (++deliveries == 1) promise->set_value(std::move(result));
      });
      return future.get();
   };

   // Sends one request, on a thread of its own so that one that never returns fails the test instead of
   // hanging it: stopping the server ends it.
   outcome send(const sender& how, glz::http_client& client, scripted_server& server, const std::string& url)
   {
      std::atomic<int> deliveries{0};
      const auto start = clock_type::now();
      auto pending = std::async(std::launch::async, [&] { return how(client, url, deliveries); });
      if (pending.wait_for(never) != std::future_status::ready) {
         expect(false) << "the request never returned";
         server.stop();
      }
      auto result = pending.get();
      const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(clock_type::now() - start);
      std::this_thread::sleep_for(20ms); // room for a second delivery
      return {std::move(result), elapsed, deliveries};
   }

   void expect_timed_out(const outcome& got, std::chrono::milliseconds limit)
   {
      expect(!got.result.has_value()) << "the request should have timed out";
      if (!got.result) {
         expect(got.result.error() == std::make_error_code(std::errc::timed_out)) << got.result.error().message();
      }
      expect(got.elapsed >= limit - 20ms) << "gave up early, after " << got.elapsed.count() << " ms";
      expect(got.elapsed < limit + 3s) << "gave up late, after " << got.elapsed.count() << " ms";
      expect(got.deliveries == 1) << "delivered " << got.deliveries << " times";
   }

   void expect_ok(const outcome& got)
   {
      expect(got.result.has_value()) << (got.result ? "" : got.result.error().message());
      if (got.result) {
         expect(got.result->status_code == 200);
         expect(got.result->response_body == "ok") << got.result->response_body;
      }
      expect(got.deliveries == 1) << "delivered " << got.deliveries << " times";
   }

   constexpr auto limit = 300ms;

   // Both kinds of request give up on a server that answers like this
   void expect_both_time_out(const scripted_server::answer_type& answer)
   {
      for (const auto& how : {blocking_get, async_get}) {
         scripted_server server{answer};
         glz::http_client client;
         client.request_timeout(limit);
         expect_timed_out(send(how, client, server, server.url()), limit);
      }
   }
}

void stalled_servers()
{
   "there is no limit unless one is set"_test = [] {
      glz::http_client client;
      expect(client.request_timeout() == clock_type::duration::zero());
      client.request_timeout(5s).max_redirects(1);
      expect(client.request_timeout() == 5s);

      client.request_timeout(0s);
      for (const auto& how : {blocking_get, async_get}) {
         scripted_server server{[](auto& connection, int) { connection.send_after(2 * limit, std::string(ok_reply)); }};
         expect_ok(send(how, client, server, server.url()));
      }
   };

   "a limit beyond the clock's range is no limit"_test = [] {
      glz::http_client client;
      client.request_timeout(clock_type::duration::max());
      for (const auto& how : {blocking_get, async_get}) {
         scripted_server server{[](auto& connection, int) { connection.send(ok_reply); }};
         expect_ok(send(how, client, server, server.url()));
      }
   };

   "a server that accepts and never replies"_test = [] { expect_both_time_out([](auto&, int) {}); };

   "a server that stalls part way through the head"_test = [] {
      expect_both_time_out([](auto& connection, int) { connection.send("HTTP/1.1 200 OK\r\nContent-Le"); });
   };

   "a server that stalls part way through a body"_test = [] {
      expect_both_time_out(
         [](auto& connection, int) { connection.send("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nhalf"); });
   };

   "a server that stalls between chunks"_test = [] {
      expect_both_time_out([](auto& connection, int) {
         connection.send("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n");
      });
   };

   // Progress does not extend the limit, which is on the whole request
   "a body that trickles in"_test = [] {
      expect_both_time_out([](auto& connection, int) {
         connection.send("HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n");
         connection.repeat(10ms, "x");
      });
   };

   // Or a peer that always has more to send would keep a blocking request going for ever
   "a passed deadline ends a read that would not have waited"_test = [] {
      scripted_server server{[](auto& connection, int) { connection.send("waiting to be read"); }};
      asio::io_context io;
      glz::detail::deadline_socket socket{io};
      asio::error_code ec;
      const auto endpoints = glz::detail::resolve_before("127.0.0.1", server.port(), clock_type::now() + never, ec);
      expect(!ec && endpoints.size() == 1u);
      socket.connect_before(endpoints, clock_type::now() + never, ec);
      expect(!ec) << ec.message();
      asio::write(socket, asio::buffer(std::string_view{"GET / HTTP/1.1\r\n\r\n"}), ec);
      expect(!ec) << ec.message();

      char c{};
      expect(socket.read_some(asio::buffer(&c, 1), ec) == 1u) << ec.message();
      socket.set_deadline(clock_type::now(), ec);
      expect(socket.read_some(asio::buffer(&c, 1), ec) == 0u);
      expect(ec == asio::error::timed_out) << ec.message();

      socket.set_deadline({}, ec);
      expect(!socket.non_blocking());
      expect(socket.read_some(asio::buffer(&c, 1), ec) == 1u) << ec.message();
   };

   "a server that never reads the request"_test = [] {
      const std::string body(32 * 1024 * 1024, 'x');
      const sender post = [&](glz::http_client& client, const std::string& url, std::atomic<int>& deliveries) {
         ++deliveries;
         return client.post(url, body);
      };
      const sender async_post = [&](glz::http_client& client, const std::string& url, std::atomic<int>& deliveries) {
         ++deliveries;
         return client.post_async(url, body).get();
      };
      for (const auto& how : {post, async_post}) {
         scripted_server server; // accepts, and reads nothing
         glz::http_client client;
         client.request_timeout(limit);
         expect_timed_out(send(how, client, server, server.url()), limit);
      }
   };

#ifdef GLZ_ENABLE_SSL
   "a server that never answers the TLS handshake"_test = [] {
      for (const auto& how : {blocking_get, async_get}) {
         scripted_server server;
         glz::http_client client;
         client.request_timeout(limit);
         auto url = server.url();
         url.replace(0, 4, "https");
         expect_timed_out(send(how, client, server, url), limit);
      }
   };
#endif
}

void one_limit_for_the_whole_request()
{
   // The first connection fails in a way that is retried, and the retry finds a server that stalls
   "the transparent retry shares the limit"_test = [] {
      for (const auto& how : {blocking_get, async_get}) {
         scripted_server server{[](auto& connection, int request) {
            if (request == 0) connection.close();
         }};
         glz::http_client client;
         client.request_timeout(limit);
         expect_timed_out(send(how, client, server, server.url()), limit);
         expect(server.connections() == 2) << "expected one retry, got " << server.connections() << " connections";
      }
   };

   "a request that timed out is not retried"_test = [] {
      for (const auto& how : {blocking_get, async_get}) {
         scripted_server server{[](auto&, int) {}};
         glz::http_client client;
         client.request_timeout(limit);
         expect_timed_out(send(how, client, server, server.url()), limit);
         expect(server.connections() == 1) << server.connections() << " connections";
      }
   };

   // Each hop is well within the limit, and all of them together are not
   "redirects share the limit"_test = [] {
      for (const auto& how : {blocking_get, async_get}) {
         scripted_server server{[](auto& connection, int) {
            connection.send_after(limit / 3, "HTTP/1.1 302 Found\r\nLocation: /next\r\nContent-Length: 0\r\n\r\n");
         }};
         glz::http_client client;
         client.request_timeout(limit).max_redirects(50);
         expect_timed_out(send(how, client, server, server.url()), limit);
         expect(server.requests() > 1) << "the redirect was not followed";
      }
   };
}

void connections_after_a_limit()
{
   "a connection is reused, with its next request's limit"_test = [] {
      for (const auto& how : {blocking_get, async_get}) {
         scripted_server server{[](auto& connection, int request) {
            // The last reply outlasts the limit that the earlier requests had
            connection.send_after(request < 2 ? 0ms : 2 * limit, std::string(ok_reply));
         }};
         glz::http_client client;
         client.request_timeout(limit);
         expect_ok(send(how, client, server, server.url()));
         expect_ok(send(how, client, server, server.url()));
         client.request_timeout(0s);
         expect_ok(send(how, client, server, server.url()));
         // A blocking request needs the connection back in blocking mode
         expect_ok(send(blocking_get, client, server, server.url()));
         expect(server.connections() == 1) << server.connections() << " connections";
      }
   };

   "a connection that timed out is not reused"_test = [] {
      for (const auto& how : {blocking_get, async_get}) {
         scripted_server server{[](auto& connection, int request) {
            if (request == 0) {
               connection.send_after(limit * 3 / 2, "HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nlate");
            }
            else {
               connection.send(ok_reply);
            }
         }};
         glz::http_client client;
         client.request_timeout(limit);
         expect_timed_out(send(how, client, server, server.url()), limit);
         std::this_thread::sleep_for(limit); // the late reply is sent
         expect_ok(send(how, client, server, server.url()));
         expect(server.connections() == 2) << server.connections() << " connections";
      }
   };

   "a host name is looked up within the limit"_test = [] {
      for (const auto& how : {blocking_get, async_get}) {
         scripted_server server{[](auto& connection, int) { connection.send(ok_reply); }};
         glz::http_client client;
         client.request_timeout(never);
         expect_ok(send(how, client, server, server.url("localhost")));
      }
   };

   // Failures other than the limit's keep their own error
   "a refused connection is reported as one"_test = [] {
      uint16_t refusing{};
      {
         scripted_server closed;
         refusing = closed.port();
      }
      const auto url = "http://127.0.0.1:" + std::to_string(refusing) + "/";
      for (const auto& how : {blocking_get, async_get}) {
         scripted_server server;
         glz::http_client client;
         client.request_timeout(never);
         const auto got = send(how, client, server, url);
         expect(!got.result.has_value());
         if (!got.result) {
            const std::error_code refused = make_error_code(asio::error::connection_refused);
            expect(got.result.error() == refused) << got.result.error().message();
         }
      }
   };
}

void external_executors()
{
   // A blocking request does its own waiting, so it cannot depend on someone running the executor
   "blocking requests need nobody to run the executor"_test = [] {
      asio::io_context idle;
      scripted_server server{[](auto& connection, int request) {
         if (request == 0) connection.send(ok_reply);
      }};
      glz::http_client client{idle.get_executor()};
      client.request_timeout(limit);
      expect_ok(send(blocking_get, client, server, server.url()));
      expect_timed_out(send(blocking_get, client, server, server.url()), limit);
   };

   "the timer does not keep the executor running"_test = [] {
      scripted_server server{[](auto& connection, int request) {
         if (request == 0) connection.send(ok_reply);
      }};
      asio::io_context io;
      glz::http_client client{io.get_executor()};
      for (const bool replies : {true, false}) {
         client.request_timeout(replies ? std::chrono::milliseconds(never) : limit);
         int deliveries = 0;
         bool ok = false;
         client.get_async(server.url(), {}, [&](result_type result) {
            ++deliveries;
            ok = result.has_value();
         });
         const auto start = clock_type::now();
         io.restart();
         io.run_for(never);
         expect(clock_type::now() - start < never / 2) << "the executor was kept running";
         expect(deliveries == 1);
         expect(ok == replies);
      }
   };
}

void racing_the_limit()
{
   // Limits about as long as the requests take, so the timer goes off at every stage of one. Each
   // request still ends once, as a complete reply or as a timeout.
   "a limit that runs out at any moment ends the request once"_test = [] {
      scripted_server server{[](auto& connection, int) { connection.send(ok_reply); }};
      glz::http_client client;
      constexpr int rounds = 60;
      constexpr int at_once = 8;
      std::atomic<int> unexpected_outcomes{0};
      for (int round = 0; round < rounds; ++round) {
         client.request_timeout(std::chrono::microseconds(1 + 25 * round));
         std::atomic<int> deliveries{0};
         std::vector<std::future<void>> done;
         for (int i = 0; i < at_once; ++i) {
            auto promise = std::make_shared<std::promise<void>>();
            done.push_back(promise->get_future());
            client.get_async(server.url(), {}, [&, promise](result_type result) {
               const bool expected =
                  result ? result->response_body == "ok" : result.error() == std::make_error_code(std::errc::timed_out);
               if (!expected) ++unexpected_outcomes;
               if (++deliveries <= at_once) promise->set_value();
            });
         }
         const auto blocking = client.get(server.url());
         if (!blocking && blocking.error() != std::make_error_code(std::errc::timed_out)) ++unexpected_outcomes;

         bool all_done = true;
         for (auto& each : done) all_done &= each.wait_for(never) == std::future_status::ready;
         expect(all_done) << "a request never ended";
         if (!all_done) {
            server.stop();
            for (auto& each : done) each.wait();
         }
         expect(deliveries == at_once) << deliveries << " deliveries for " << at_once << " requests";
      }
      expect(unexpected_outcomes == 0) << unexpected_outcomes << " requests ended some other way";
   };
}

// Run from main rather than as global suites, which would run before asio's own globals are sure to be
// initialized
int main()
{
   stalled_servers();
   one_limit_for_the_whole_request();
   connections_after_a_limit();
   external_executors();
   racing_the_limit();
}
