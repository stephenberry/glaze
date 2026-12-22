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

   std::string send_raw(uint16_t port, const std::string& request)
   {
      asio::io_context io_ctx;
      asio::ip::tcp::socket socket(io_ctx);
      asio::ip::tcp::endpoint endpoint(asio::ip::make_address(test_host), port);
      asio::error_code ec;
      socket.connect(endpoint, ec);
      if (ec) {
         return "";
      }
      asio::write(socket, asio::buffer(request.data(), request.size()));
      return read_response(socket);
   }

   // Reads one chunk instead of reading to EOF. An accepted upgrade answers 101 and then
   // waits for frames without closing, so read_response would wait with it.
   std::string send_raw_first_chunk(uint16_t port, const std::string& request)
   {
      asio::io_context io_ctx;
      asio::ip::tcp::socket socket(io_ctx);
      asio::ip::tcp::endpoint endpoint(asio::ip::make_address(test_host), port);
      asio::error_code ec;
      socket.connect(endpoint, ec);
      if (ec) {
         return "";
      }
      asio::write(socket, asio::buffer(request.data(), request.size()));
      std::array<char, 4096> buf{};
      const std::size_t n = socket.read_some(asio::buffer(buf), ec);
      return std::string(buf.data(), n);
   }

} // namespace

static void error_handler(std::error_code, std::source_location) {}

suite http_smuggling_suite = [] {
   auto io_ctx = std::make_shared<asio::io_context>();
   glz::http_server<false> server(io_ctx, error_handler);

   std::atomic<int> smuggled_hits{0};

   server.post("/front", [&](const glz::request&, glz::response& res) {
      res.status(200);
      res.body("front");
   });
   server.get("/smuggled", [&](const glz::request&, glz::response& res) {
      smuggled_hits.fetch_add(1, std::memory_order_relaxed);
      res.status(200);
      res.body("smuggled");
   });
   // A handler that announces a transfer coding the buffered response writer never
   // applies. The body below is deliberately shaped like a valid chunked stream, so
   // a recipient that believed the Transfer-Encoding would decode "smuggled!" as a
   // chunk while a recipient that believed the Content-Length would not.
   server.get("/handler-sets-te", [&](const glz::request&, glz::response& res) {
      res.header("Transfer-Encoding", "chunked");
      res.status(200);
      res.body("9\r\nsmuggled!\r\n0\r\n\r\n");
   });
   // Handlers that attach content to a response that cannot carry any: a 204, a 304,
   // and a reply to HEAD. The HEAD route builds the body a GET would return.
   server.get("/no-content", [&](const glz::request&, glz::response& res) {
      res.status(204);
      res.body("stale");
   });
   server.get("/not-modified", [&](const glz::request&, glz::response& res) {
      res.status(304);
      res.body("stale");
   });
   server.get("/continue", [&](const glz::request&, glz::response& res) {
      res.status(100);
      res.body("stale");
   });
   // A Content-Length the handler set is forbidden on a 204 just like the generated one.
   server.get("/no-content-with-length", [&](const glz::request&, glz::response& res) {
      res.status(204);
      res.header("Content-Length", "99");
      res.body("stale");
   });
   server.route(glz::http_method::HEAD, "/head-route", [&](const glz::request&, glz::response& res) {
      res.status(200);
      res.body("twelve bytes");
   });
   server.get("/marker", [&](const glz::request&, glz::response& res) {
      res.status(200);
      res.body("marker");
   });
   // Streaming handlers that write content after a status that cannot carry any, and
   // HEAD streaming routes that stream what their GET would.
   server.stream_get("/stream-no-content", [](glz::request&, glz::streaming_response& res) {
      res.start_stream(204);
      res.send("stale");
      res.close();
   });
   server.stream_get("/stream-no-content-framed", [](glz::request&, glz::streaming_response& res) {
      res.start_stream(204, {{"Content-Length", "99"}, {"Transfer-Encoding", "chunked"}});
      res.close();
   });
   server.stream_get("/stream-not-modified", [](glz::request&, glz::streaming_response& res) {
      res.start_stream(304);
      res.send("stale");
      res.close();
   });
   server.stream(glz::http_method::HEAD, "/stream-head", [](glz::request&, glz::streaming_response& res) {
      res.start_stream(200, {{"Content-Type", "text/plain"}});
      res.send("stale");
      res.close();
   });
   server.stream_get("/stream-empty-send", [](glz::request&, glz::streaming_response& res) {
      res.start_stream(200, {{"Content-Type", "text/plain"}});
      res.send("a");
      res.send("");
      res.send("b");
      res.close();
   });
   // A sender loop that only stops when a send fails or max_events is reached; 500
   // events 20 ms apart outlast the test's 5 second wait.
   server.stream(glz::http_method::HEAD, "/stream-head-events", [](glz::request&, glz::streaming_response& res) {
      res.as_event_stream();
      glz::streaming_utils::send_periodic_data<int>(res.stream, [] { return 1; }, std::chrono::milliseconds(20), 500);
   });
   // A WebSocket route, so the upgrade cases below reach the handover rather than a 404.
   // The session itself is never driven, so the server needs no callbacks on it.
   auto ws_server = std::make_shared<glz::websocket_server>();
   server.websocket("/ws", ws_server);
   server.enable_cors();
   server.bind(test_host, 0);
   const uint16_t test_port = server.port();
   server.start(0);

   std::thread server_thr([&] { io_ctx->run(); });

   "Transfer-Encoding request is refused, not desynced"_test = [&] {
      // The bytes after the blank line are a complete second request. With a
      // Transfer-Encoding header and no Content-Length the server used to treat
      // the body as empty and leave those bytes in the keep-alive buffer, where
      // they were parsed as a smuggled GET /smuggled.
      std::string payload =
         "POST /front HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Transfer-Encoding: chunked\r\n"
         "Connection: keep-alive\r\n"
         "\r\n"
         "GET /smuggled HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Connection: close\r\n"
         "\r\n";

      std::future<std::string> f = std::async(std::launch::async, [&] { return send_raw(test_port, payload); });

      auto future_timeout = std::chrono::system_clock::now() + std::chrono::seconds(5);
      std::string response;
      if (std::future_status::ready == f.wait_until(future_timeout)) {
         response = f.get();
      }

      expect(response.find("501") != std::string::npos) << "Expected 501 for unsupported Transfer-Encoding";
      // Give the io_context a moment to surface any (incorrectly) queued request.
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      expect(smuggled_hits.load(std::memory_order_relaxed) == 0) << "Smuggled request reached a route handler";
   };

   "Conflicting Content-Length headers are refused, not desynced"_test = [&] {
      // Two Content-Length values disagree (53 vs 7). The header map keeps the last value (7),
      // so the server used to frame only "BLOCKED" as the body and re-parse the trailing bytes
      // as a smuggled GET /smuggled. A proxy framing by the first value (53) would have passed
      // the whole region through as one body, so the split is a CL.CL desync.
      std::string payload =
         "POST /front HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Content-Length: 53\r\n"
         "Content-Length: 7\r\n"
         "Connection: keep-alive\r\n"
         "\r\n"
         "BLOCKED"
         "GET /smuggled HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Connection: close\r\n"
         "\r\n";

      std::future<std::string> f = std::async(std::launch::async, [&] { return send_raw(test_port, payload); });

      auto future_timeout = std::chrono::system_clock::now() + std::chrono::seconds(5);
      std::string response;
      if (std::future_status::ready == f.wait_until(future_timeout)) {
         response = f.get();
      }

      // Match the status line, not a bare "400" substring, so an unrelated rejection
      // (or a "400" appearing in a body) cannot make this pass for the wrong reason.
      expect(response.find("HTTP/1.1 400") != std::string::npos) << "Expected 400 for conflicting Content-Length";
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      expect(smuggled_hits.load(std::memory_order_relaxed) == 0) << "Smuggled request reached a route handler";
   };

   "Identical duplicate Content-Length headers are tolerated"_test = [&] {
      // RFC 7230 3.3.2 permits collapsing repeated Content-Length fields that carry the same
      // value, so a lenient-but-honest client that sends the header twice must still be served.
      // This pins the "identical repeats are tolerated" branch of the fix: a regression that
      // rejected all duplicate Content-Length headers would break such clients, and the only
      // thing catching it would be this test.
      std::string payload =
         "POST /front HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Content-Length: 5\r\n"
         "Content-Length: 5\r\n"
         "Connection: close\r\n"
         "\r\n"
         "HELLO";

      std::future<std::string> f = std::async(std::launch::async, [&] { return send_raw(test_port, payload); });

      auto future_timeout = std::chrono::system_clock::now() + std::chrono::seconds(5);
      std::string response;
      if (std::future_status::ready == f.wait_until(future_timeout)) {
         response = f.get();
      }

      expect(response.find("HTTP/1.1 200") != std::string::npos)
         << "Identical duplicate Content-Length should be accepted";
   };

   "Case-varied duplicate Content-Length headers are refused, not desynced"_test = [&] {
      // The duplicate check lowercases the field-name before the map lookup, so varying the
      // case ("Content-Length" vs "content-length") must not land two distinct keys that would
      // let a conflicting value slip past conflict detection. Same CL.CL desync as above, only
      // obfuscated by case.
      std::string payload =
         "POST /front HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Content-Length: 53\r\n"
         "content-length: 7\r\n"
         "Connection: keep-alive\r\n"
         "\r\n"
         "BLOCKED"
         "GET /smuggled HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Connection: close\r\n"
         "\r\n";

      std::future<std::string> f = std::async(std::launch::async, [&] { return send_raw(test_port, payload); });

      auto future_timeout = std::chrono::system_clock::now() + std::chrono::seconds(5);
      std::string response;
      if (std::future_status::ready == f.wait_until(future_timeout)) {
         response = f.get();
      }

      expect(response.find("HTTP/1.1 400") != std::string::npos)
         << "Expected 400 for case-varied conflicting Content-Length";
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      expect(smuggled_hits.load(std::memory_order_relaxed) == 0) << "Smuggled request reached a route handler";
   };

   // The buffered response writer always frames with Content-Length, so it must not
   // let a handler advertise a transfer coding it does not apply. Emitting both
   // fields is the response-side twin of the CL.TE request desync the cases above
   // cover: two recipients read two different body boundaries from one response.
   "Handler-set Transfer-Encoding is dropped, not emitted alongside Content-Length"_test = [&] {
      const std::string payload =
         "GET /handler-sets-te HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Connection: close\r\n"
         "\r\n";

      std::future<std::string> f = std::async(std::launch::async, [&] { return send_raw(test_port, payload); });

      auto future_timeout = std::chrono::system_clock::now() + std::chrono::seconds(5);
      std::string response;
      if (std::future_status::ready == f.wait_until(future_timeout)) {
         response = f.get();
      }

      // Field names are matched case-insensitively: response::header() lowercases
      // today but is not required to, and a case-sensitive search would silently
      // stop testing anything the day that changes.
      const auto count_fields = [](std::string_view haystack, std::string_view field) {
         size_t found = 0;
         for (size_t i = 0; i + field.size() <= haystack.size(); ++i) {
            if (glz::striequal(haystack.substr(i, field.size()), field)) {
               ++found;
            }
         }
         return found;
      };

      expect(response.find("HTTP/1.1 200") != std::string::npos) << "The response itself should still be served";
      expect(count_fields(response, "Transfer-Encoding") == 0)
         << "A transfer coding this writer never applies must not reach the wire, got: " << response;

      // Exactly one framing field, and it must describe the bytes actually sent.
      const size_t content_length_fields = count_fields(response, "Content-Length");
      expect(content_length_fields == 1) << "Expected exactly one Content-Length, found " << content_length_fields;
      expect(count_fields(response, "Content-Length: 19") == 1)
         << "Content-Length must match the unencoded body length, got: " << response;
   };

   // RFC 9112 6.3: a reply to HEAD and any 1xx, 204 or 304 response ends at the empty
   // line after its header section, so a recipient reads no content from one. Content
   // the server writes there stays on the connection and is read as the start of the
   // next response. Each case pipelines the request under test ahead of GET /marker and
   // splits what comes back at the first empty line: the head of the first response, and
   // everything after it, which must begin with the second response's status line.
   struct pipelined_reply
   {
      std::string head{};
      std::string rest{};
   };

   const auto pipeline_before_marker = [&](const std::string& first) {
      const std::string payload = first +
                                  "GET /marker HTTP/1.1\r\n"
                                  "Host: localhost\r\n"
                                  "Connection: close\r\n"
                                  "\r\n";

      std::future<std::string> f = std::async(std::launch::async, [&] { return send_raw(test_port, payload); });

      auto future_timeout = std::chrono::system_clock::now() + std::chrono::seconds(5);
      std::string response;
      if (std::future_status::ready == f.wait_until(future_timeout)) {
         response = f.get();
      }

      pipelined_reply reply{};
      if (const auto head_end = response.find("\r\n\r\n"); head_end != std::string::npos) {
         reply.head = response.substr(0, head_end + 4);
         reply.rest = response.substr(head_end + 4);
      }
      return reply;
   };

   "A 204 response carries no content and no Content-Length"_test = [&] {
      const auto reply = pipeline_before_marker(
         "GET /no-content HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(reply.head.starts_with("HTTP/1.1 204")) << "got: " << reply.head;
      expect(reply.head.find("Content-Length") == std::string::npos)
         << "RFC 9110 8.6 forbids Content-Length on a 204, got: " << reply.head;
      expect(reply.rest.starts_with("HTTP/1.1 200"))
         << "Content after a 204 is read as the next response, got: " << reply.rest;
      expect(reply.rest.ends_with("marker")) << "The pipelined request must still be answered";
   };

   "A 304 response carries no content and no Content-Length"_test = [&] {
      const auto reply = pipeline_before_marker(
         "GET /not-modified HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(reply.head.starts_with("HTTP/1.1 304 Not Modified")) << "got: " << reply.head;
      expect(reply.head.find("Content-Length") == std::string::npos)
         << "A 304 may not state a length this writer cannot know, got: " << reply.head;
      expect(reply.rest.starts_with("HTTP/1.1 200"))
         << "Content after a 304 is read as the next response, got: " << reply.rest;
   };

   "A 1xx response carries no content and no Content-Length"_test = [&] {
      const auto reply = pipeline_before_marker(
         "GET /continue HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(reply.head.starts_with("HTTP/1.1 100")) << "got: " << reply.head;
      expect(reply.head.find("Content-Length") == std::string::npos)
         << "RFC 9110 8.6 forbids Content-Length on a 1xx, got: " << reply.head;
      expect(reply.rest.starts_with("HTTP/1.1 200"))
         << "Content after a 1xx is read as the next response, got: " << reply.rest;
   };

   "A handler-set Content-Length is dropped from a 204"_test = [&] {
      const auto reply = pipeline_before_marker(
         "GET /no-content-with-length HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(reply.head.starts_with("HTTP/1.1 204")) << "got: " << reply.head;
      expect(reply.head.find("Content-Length") == std::string::npos)
         << "A recipient framing by Content-Length reads the next reply as this body, got: " << reply.head;
      expect(reply.rest.starts_with("HTTP/1.1 200"))
         << "Content after a 204 is read as the next response, got: " << reply.rest;
   };

   "A reply to HEAD keeps its Content-Length and carries no content"_test = [&] {
      const auto reply = pipeline_before_marker(
         "HEAD /head-route HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(reply.head.starts_with("HTTP/1.1 200")) << "got: " << reply.head;
      expect(reply.head.find("Content-Length: 12\r\n") != std::string::npos)
         << "A HEAD reply states the length GET would return, got: " << reply.head;
      expect(reply.rest.starts_with("HTTP/1.1 200"))
         << "Content after a HEAD reply is read as the next response, got: " << reply.rest;
      expect(reply.rest.ends_with("marker")) << "The pipelined request must still be answered";
   };

   // No handler is involved here: the 404 body is the server's own.
   "An error reply to HEAD carries no content"_test = [&] {
      const auto reply = pipeline_before_marker(
         "HEAD /no-such-route HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(reply.head.starts_with("HTTP/1.1 404")) << "got: " << reply.head;
      expect(reply.rest.starts_with("HTTP/1.1 200"))
         << "Content after a HEAD reply is read as the next response, got: " << reply.rest;
   };

   // RFC 9110 9.3.2: /marker is GET only, so HEAD runs the GET route and gets its framing.
   "HEAD on a GET route keeps the GET Content-Length and carries no content"_test = [&] {
      const auto reply = pipeline_before_marker(
         "HEAD /marker HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(reply.head.starts_with("HTTP/1.1 200")) << "got: " << reply.head;
      expect(reply.head.find("Content-Length: 6\r\n") != std::string::npos)
         << "A HEAD reply states the length GET would return, got: " << reply.head;
      expect(reply.rest.starts_with("HTTP/1.1 200"))
         << "Content after a HEAD reply is read as the next response, got: " << reply.rest;
      expect(reply.rest.ends_with("marker")) << "The pipelined request must still be answered";
   };

   // /front is POST only, so HEAD gets the server's own 405.
   "A 405 reply to HEAD carries no content"_test = [&] {
      const auto reply = pipeline_before_marker(
         "HEAD /front HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(reply.head.starts_with("HTTP/1.1 405")) << "got: " << reply.head;
      expect(reply.head.find("Allow: POST, OPTIONS\r\n") != std::string::npos) << "got: " << reply.head;
      expect(reply.rest.starts_with("HTTP/1.1 200"))
         << "Content after a HEAD reply is read as the next response, got: " << reply.rest;
   };

   // Nor here: the CORS middleware used to leave its 403 text on the 204 it answers an
   // allowed preflight with.
   "An allowed CORS preflight carries no content"_test = [&] {
      const auto reply = pipeline_before_marker(
         "OPTIONS /front HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Origin: https://app.example\r\n"
         "Access-Control-Request-Method: POST\r\n"
         "\r\n");

      expect(reply.head.starts_with("HTTP/1.1 204")) << "got: " << reply.head;
      expect(reply.head.find("Access-Control-Allow-Origin") != std::string::npos) << "got: " << reply.head;
      expect(reply.rest.starts_with("HTTP/1.1 200"))
         << "Content after the preflight is read as the next response, got: " << reply.rest;
   };

   // After a HEAD, a request line that does not parse is answered on its own terms
   // rather than as another HEAD, so its error text is still sent.
   "A malformed request after HEAD is not answered as a HEAD"_test = [&] {
      const std::string payload =
         "HEAD /head-route HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n"
         "NOT-A-REQUEST-LINE\r\n"
         "\r\n";

      std::future<std::string> f = std::async(std::launch::async, [&] { return send_raw(test_port, payload); });

      auto future_timeout = std::chrono::system_clock::now() + std::chrono::seconds(5);
      std::string response;
      if (std::future_status::ready == f.wait_until(future_timeout)) {
         response = f.get();
      }

      expect(response.find("HTTP/1.1 400") != std::string::npos) << "got: " << response;
      expect(response.ends_with("Bad Request")) << "The 400 must keep its body, got: " << response;
   };

   // The streaming writer follows the same rule. A streaming handler owns the connection
   // and closes it when done, so each case reads to EOF and checks that the bytes end at
   // the empty line after the header section.
   const auto stream_reply = [&](const std::string& request) {
      std::future<std::string> f = std::async(std::launch::async, [&] { return send_raw(test_port, request); });

      auto future_timeout = std::chrono::system_clock::now() + std::chrono::seconds(5);
      std::string response;
      if (std::future_status::ready == f.wait_until(future_timeout)) {
         response = f.get();
      }
      return response;
   };

   const auto ends_at_header_section = [](const std::string& response) {
      const auto head_end = response.find("\r\n\r\n");
      return head_end != std::string::npos && head_end + 4 == response.size();
   };

   "A streamed 204 carries no content and no framing"_test = [&] {
      const auto response = stream_reply(
         "GET /stream-no-content HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(response.starts_with("HTTP/1.1 204")) << "got: " << response;
      expect(response.find("Transfer-Encoding") == std::string::npos)
         << "RFC 9112 6.1 forbids Transfer-Encoding on a 204, got: " << response;
      expect(ends_at_header_section(response)) << "got: " << response;
   };

   "A streamed 204 drops the framing fields the handler set"_test = [&] {
      const auto response = stream_reply(
         "GET /stream-no-content-framed HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(response.starts_with("HTTP/1.1 204")) << "got: " << response;
      expect(response.find("Transfer-Encoding") == std::string::npos) << "got: " << response;
      expect(response.find("Content-Length") == std::string::npos) << "got: " << response;
      expect(ends_at_header_section(response)) << "got: " << response;
   };

   "A streamed 304 carries no content and generates no framing"_test = [&] {
      const auto response = stream_reply(
         "GET /stream-not-modified HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(response.starts_with("HTTP/1.1 304 Not Modified")) << "got: " << response;
      expect(response.find("Transfer-Encoding") == std::string::npos) << "got: " << response;
      expect(ends_at_header_section(response)) << "got: " << response;
   };

   "A streamed reply to HEAD keeps the GET framing and carries no content"_test = [&] {
      const auto response = stream_reply(
         "HEAD /stream-head HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(response.starts_with("HTTP/1.1 200")) << "got: " << response;
      expect(response.find("Transfer-Encoding: chunked\r\n") != std::string::npos)
         << "A HEAD reply states the framing GET would use, got: " << response;
      expect(ends_at_header_section(response)) << "got: " << response;
   };

   // A HEAD with no streaming route of its own runs the streaming GET route.
   "HEAD on a streaming GET route keeps the GET framing and carries no content"_test = [&] {
      const auto response = stream_reply(
         "HEAD /stream-empty-send HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(response.starts_with("HTTP/1.1 200")) << "got: " << response;
      expect(response.find("Transfer-Encoding: chunked\r\n") != std::string::npos)
         << "A HEAD reply states the framing GET would use, got: " << response;
      expect(ends_at_header_section(response)) << "got: " << response;
   };

   // A send on a response that cannot carry content reports an error, so a sender loop
   // closes the stream at once instead of running until max_events.
   "A streamed reply to HEAD ends a sender loop"_test = [&] {
      const auto response = stream_reply(
         "HEAD /stream-head-events HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(response.starts_with("HTTP/1.1 200")) << "got: " << response;
      expect(ends_at_header_section(response)) << "got: " << response;
   };

   // A zero-length chunk is the terminator, so an empty send must not write one.
   "An empty streamed send does not end the chunked body"_test = [&] {
      const auto response = stream_reply(
         "GET /stream-empty-send HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(response.starts_with("HTTP/1.1 200")) << "got: " << response;
      expect(response.ends_with("\r\n\r\n1\r\na\r\n1\r\nb\r\n0\r\n\r\n")) << "got: " << response;
   };

   // The stream closes the connection when it ends, and says so.
   "A streamed response announces Connection: close"_test = [&] {
      const auto response = stream_reply(
         "GET /stream-empty-send HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "\r\n");

      expect(response.find("Connection: close\r\n") != std::string::npos) << "got: " << response;
      expect(response.find("keep-alive") == std::string::npos) << "got: " << response;
   };

   // An upgrade hands the socket to the WebSocket reader without consuming a request body,
   // so a handshake that frames one desyncs the connection: the body is read as the
   // session's opening frames while a proxy in front counts it as the request's body.
   // RFC 6455 4.1 also fixes the handshake's method as GET.
   "A WebSocket upgrade carrying a body is refused, not desynced"_test = [&] {
      const std::string payload =
         "POST /ws HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Upgrade: websocket\r\n"
         "Connection: Upgrade\r\n"
         "Sec-WebSocket-Version: 13\r\n"
         "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
         "Content-Length: 53\r\n"
         "\r\n"
         "GET /smuggled HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Connection: close\r\n"
         "\r\n";

      std::future<std::string> f =
         std::async(std::launch::async, [&] { return send_raw_first_chunk(test_port, payload); });

      auto future_timeout = std::chrono::system_clock::now() + std::chrono::seconds(5);
      std::string response;
      if (std::future_status::ready == f.wait_until(future_timeout)) {
         response = f.get();
      }

      expect(response.find("HTTP/1.1 400") != std::string::npos)
         << "Expected 400 for an upgrade that frames a body, got: " << response;
      expect(response.find("HTTP/1.1 101") == std::string::npos)
         << "The handshake must not be accepted, got: " << response;
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      expect(smuggled_hits.load(std::memory_order_relaxed) == 0) << "Smuggled request reached a route handler";
   };

   // An upgrade is answered 501 for Transfer-Encoding as any other request is. It used to be
   // dispatched before that check, so a chunked body on a handshake skipped it.
   "A WebSocket upgrade carrying Transfer-Encoding is refused"_test = [&] {
      const std::string payload =
         "GET /ws HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Upgrade: websocket\r\n"
         "Connection: Upgrade\r\n"
         "Sec-WebSocket-Version: 13\r\n"
         "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
         "Transfer-Encoding: chunked\r\n"
         "\r\n"
         "16\r\n"
         "GET /smuggled HTTP/1.1\r\n"
         "\r\n"
         "0\r\n"
         "\r\n";

      std::future<std::string> f =
         std::async(std::launch::async, [&] { return send_raw_first_chunk(test_port, payload); });

      auto future_timeout = std::chrono::system_clock::now() + std::chrono::seconds(5);
      std::string response;
      if (std::future_status::ready == f.wait_until(future_timeout)) {
         response = f.get();
      }

      expect(response.find("HTTP/1.1 501") != std::string::npos)
         << "Expected 501 for an upgrade carrying Transfer-Encoding, got: " << response;
      expect(response.find("HTTP/1.1 101") == std::string::npos)
         << "The handshake must not be accepted, got: " << response;
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      expect(smuggled_hits.load(std::memory_order_relaxed) == 0) << "Smuggled request reached a route handler";
   };

   // The tolerated branch: "Content-Length: 0" frames no body, and clients that state it on
   // a bodyless request are common, so refusing every Content-Length would break them.
   "A WebSocket upgrade stating Content-Length: 0 is still accepted"_test = [&] {
      const std::string payload =
         "GET /ws HTTP/1.1\r\n"
         "Host: localhost\r\n"
         "Upgrade: websocket\r\n"
         "Connection: Upgrade\r\n"
         "Sec-WebSocket-Version: 13\r\n"
         "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
         "Content-Length: 0\r\n"
         "\r\n";

      std::future<std::string> f =
         std::async(std::launch::async, [&] { return send_raw_first_chunk(test_port, payload); });

      auto future_timeout = std::chrono::system_clock::now() + std::chrono::seconds(5);
      std::string response;
      if (std::future_status::ready == f.wait_until(future_timeout)) {
         response = f.get();
      }

      expect(response.find("HTTP/1.1 101") != std::string::npos)
         << "A bodyless upgrade should still complete the handshake, got: " << response;
   };

   server.stop();
   io_ctx->stop();
   if (server_thr.joinable()) server_thr.join();
};

int main() { return 0; }
