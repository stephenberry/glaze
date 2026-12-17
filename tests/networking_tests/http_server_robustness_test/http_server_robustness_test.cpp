// A request the server cannot process, or a handler that throws, must be answered and leave the
// server running; it must never terminate the process. Request targets in absolute-form
// (RFC 9112 3.2.2) and asterisk-form (RFC 9112 3.2.4) must reach the server like origin-form ones.

#include <atomic>
#include <chrono>
#include <future>
#include <string>
#include <thread>
#include <ut/ut.hpp>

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
      // With the body limit disabled the server sizes the body from Content-Length. A length no
      // allocation can satisfy must be answered rather than thrown out of the completion handler.
      server.max_request_body_size(0);
      const auto response = send_raw(port,
                                     "PUT /upload HTTP/1.1\r\nHost: localhost\r\nContent-Length: 18446744073709551615"
                                     "\r\nConnection: close\r\n\r\n");
      server.max_request_body_size(glz::http_default_max_body_size);
      expect(has_status(response, 413)) << response;
      expect(has_status(get(port, "/hello"), 200));
   };

   "an exception escaping a completion handler leaves the server running"_test = [&] {
      // Stands in for a throw the request pipeline does not catch, such as one from a WebSocket
      // handler. Without the guard in the worker threads it reaches std::terminate.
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
