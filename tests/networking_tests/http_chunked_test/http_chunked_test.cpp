// Tests for chunked transfer-encoding support in glz::http_client
// Covers synchronous, asynchronous, and streaming paths

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <expected>
#include <future>
#include <limits>
#include <map>
#include <mutex>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "glaze/net/http_client.hpp"
#include "glaze/net/http_server.hpp"
#include "ut/ut.hpp"

#if defined(GLZ_USING_BOOST_ASIO)
namespace asio
{
   using namespace boost::asio;
   using error_code = boost::system::error_code;
}
#endif

using namespace ut;

// --------------------------------------------------------------------------
// Reusable test server that exposes various chunked-response endpoints
// --------------------------------------------------------------------------
struct chunked_test_server
{
   chunked_test_server() : port_(0), running_(false) {}
   ~chunked_test_server() { stop(); }

   bool start(size_t threads = 1)
   {
      if (running_) return true;

      setup_routes();

      try {
         server_.bind("127.0.0.1", 0);
         port_ = server_.port();

         running_ = true;
         server_thread_ = std::thread([this, threads] {
            try {
               server_.start(threads);
            }
            catch (...) {
               running_ = false;
            }
         });

         for (int i = 0; i < 50; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (is_ready()) return true;
         }
         stop();
         return false;
      }
      catch (...) {
         return false;
      }
   }

   void stop()
   {
      if (!running_) return;
      running_ = false;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      server_.stop();
      if (server_thread_.joinable()) server_thread_.join();
   }

   uint16_t port() const { return port_; }
   std::string base_url() const { return "http://127.0.0.1:" + std::to_string(port_); }

   glz::http_server<> server_;
   std::thread server_thread_;
   uint16_t port_;
   std::atomic<bool> running_;

   void setup_routes()
   {
      server_.on_error([this](std::error_code ec, std::source_location) {
         if (running_ && ec != make_error_code(asio::error::eof) &&
             ec != make_error_code(asio::error::operation_aborted)) {
            std::fprintf(stderr, "Server error: %s\n", ec.message().c_str());
         }
      });

      // --- Basic single-chunk endpoint ---
      server_.stream_get("/single-chunk", [](glz::request&, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         res.send("hello chunked world");
         res.close();
      });

      // --- Multi-chunk endpoint (3 chunks) ---
      server_.stream_get("/multi-chunk", [](glz::request&, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         res.send("chunk1");
         res.send("chunk2");
         res.send("chunk3");
         res.close();
      });

      // --- Empty body (only terminal chunk) ---
      server_.stream_get("/empty-chunked", [](glz::request&, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         res.close(); // immediate close => 0-length body
      });

      // --- Large body (many chunks) ---
      server_.stream_get("/large-chunked", [](glz::request&, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "application/octet-stream"}});
         // Send 100 chunks of 1000 bytes each = 100 KB total
         std::string chunk(1000, 'X');
         for (int i = 0; i < 100; ++i) {
            res.send(chunk);
         }
         res.close();
      });

      // --- JSON chunked response ---
      server_.stream_get("/json-chunked", [](glz::request&, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "application/json"}});
         res.send(R"({"status":"ok","value":42})");
         res.close();
      });

      // --- Binary data with null bytes ---
      server_.stream_get("/binary-chunked", [](glz::request&, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "application/octet-stream"}});
         std::string binary_data;
         binary_data.push_back('\x00');
         binary_data.push_back('\x01');
         binary_data.push_back('\xFF');
         binary_data.push_back('\x00');
         binary_data.append("text after nulls");
         binary_data.push_back('\x00');
         res.send(binary_data);
         res.close();
      });

      // --- Chunked POST echo ---
      server_.stream_post("/echo-chunked", [](glz::request& req, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         res.send("echo:");
         res.send(req.body);
         res.close();
      });

      // --- Non-chunked (Content-Length) endpoint for comparison ---
      server_.get("/not-chunked", [](const glz::request&, glz::response& res) {
         res.status(200).content_type("text/plain").body("not chunked body");
      });

      // --- Chunked response with custom headers ---
      server_.stream_get("/chunked-with-headers", [](glz::request&, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}, {"X-Custom-Header", "custom-value"}});
         res.send("header test body");
         res.close();
      });

      // --- Many small chunks (single byte each) ---
      server_.stream_get("/many-tiny-chunks", [](glz::request&, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         const std::string message = "Hello!";
         for (char c : message) {
            res.send(std::string_view(&c, 1));
         }
         res.close();
      });

      // --- Streaming endpoint that echoes parsed query parameters ---
      // Regression for issue #2549: stream_* lookup must strip the query string
      // and the streaming handler must receive parsed path/query like a regular handler.
      auto echo_query_handler = [](glz::request& req, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         res.send("path=");
         res.send(req.path);
         res.send(";count=");
         res.send(std::to_string(req.query.size()));
         // Stable ordering for assertion regardless of unordered_map bucket order
         std::map<std::string, std::string> ordered(req.query.begin(), req.query.end());
         for (const auto& [k, v] : ordered) {
            res.send(";");
            res.send(k);
            res.send("=");
            res.send(v);
         }
         res.close();
      };
      server_.stream_get("/echo-query", echo_query_handler);
      server_.stream_post("/echo-query-post", echo_query_handler);

      // --- Varying chunk sizes ---
      server_.stream_get("/varying-sizes", [](glz::request&, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         res.send("A"); // 1 byte
         res.send(std::string(10, 'B')); // 10 bytes
         res.send(std::string(100, 'C')); // 100 bytes
         res.send(std::string(1000, 'D')); // 1000 bytes
         res.send("E"); // 1 byte
         res.close();
      });
   }

   bool is_ready()
   {
      try {
         asio::io_context io;
         asio::ip::tcp::socket socket(io);
         asio::ip::tcp::endpoint ep(asio::ip::make_address("127.0.0.1"), port_);
         asio::error_code ec;
         socket.connect(ep, ec);
         if (!ec) {
            socket.close();
            return true;
         }
      }
      catch (...) {
      }
      return false;
   }
};

// Probe a 127.0.0.1:port listener with a short retry loop. Used by tests that
// stand up a glz::http_server inline (without the chunked_test_server helper)
// so they don't have to fall back to a blind sleep_for.
inline bool wait_until_listening(uint16_t port, int max_iters = 200,
                                 std::chrono::milliseconds step = std::chrono::milliseconds(10))
{
   asio::io_context io;
   asio::ip::tcp::endpoint ep(asio::ip::make_address("127.0.0.1"), port);
   for (int i = 0; i < max_iters; ++i) {
      asio::ip::tcp::socket socket(io);
      asio::error_code ec;
      socket.connect(ep, ec);
      if (!ec) {
         socket.close();
         return true;
      }
      std::this_thread::sleep_for(step);
   }
   return false;
}

// ==========================================================================
// Test suites
// ==========================================================================

suite chunked_sync_tests = [] {
   "sync_single_chunk"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/single-chunk");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "hello chunked world") << "Body should match single chunk content";
      }

      server.stop();
   };

   "sync_multi_chunk"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/multi-chunk");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "chunk1chunk2chunk3") << "Body should concatenate all chunks";
      }

      server.stop();
   };

   "sync_empty_chunked_body"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/empty-chunked");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body.empty()) << "Body should be empty for zero-chunk response";
      }

      server.stop();
   };

   "sync_large_chunked_body"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/large-chunked");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body.size() == 100'000u) << "Body should be 100KB (100 * 1000)";
         // Verify content is all 'X'
         bool all_x =
            std::all_of(result->response_body.begin(), result->response_body.end(), [](char c) { return c == 'X'; });
         expect(all_x) << "All bytes should be 'X'";
      }

      server.stop();
   };

   "sync_binary_chunked"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/binary-chunked");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";

         // Build expected binary data
         std::string expected;
         expected.push_back('\x00');
         expected.push_back('\x01');
         expected.push_back('\xFF');
         expected.push_back('\x00');
         expected.append("text after nulls");
         expected.push_back('\x00');

         expect(result->response_body.size() == expected.size()) << "Binary body size should match";
         expect(result->response_body == expected) << "Binary body content should match exactly";
      }

      server.stop();
   };

   "sync_not_chunked_still_works"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/not-chunked");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "not chunked body") << "Non-chunked body should still work";
      }

      server.stop();
   };

   "sync_chunked_preserves_headers"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/chunked-with-headers");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "header test body") << "Body should match";

         auto custom = result->response_headers.find("x-custom-header");
         expect(custom != result->response_headers.end()) << "Custom header should be present";
         if (custom != result->response_headers.end()) {
            expect(custom->value == "custom-value") << "Custom header value should match";
         }

         auto te = result->response_headers.find("transfer-encoding");
         expect(te != result->response_headers.end()) << "Transfer-Encoding header should be present";
         if (te != result->response_headers.end()) {
            expect(te->value.find("chunked") != std::string::npos) << "Transfer-Encoding should be chunked";
         }
      }

      server.stop();
   };

   "sync_many_tiny_chunks"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/many-tiny-chunks");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "Hello!") << "Single-byte chunks should reassemble correctly";
      }

      server.stop();
   };

   // With several io threads the completions of a stream's writes run concurrently, so
   // the stream must not close its socket until the terminating chunk is written. One
   // client serves every request: each stream announces Connection: close, so the client
   // must not keep the closed connection for the next request.
   "sync_chunked_on_multithreaded_server"_test = [] {
      chunked_test_server server;
      expect(server.start(4)) << "Server should start";

      glz::http_client client;
      for (int i = 0; i < 200; ++i) {
         auto result = client.get(server.base_url() + "/many-tiny-chunks");
         expect(result.has_value()) << "Request " << i << " should succeed";
         if (!result) break;
         expect(result->response_body == "Hello!") << "Request " << i << " got: " << result->response_body;
      }

      server.stop();
   };

   "sync_varying_chunk_sizes"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/varying-sizes");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";

         std::string expected;
         expected += "A";
         expected += std::string(10, 'B');
         expected += std::string(100, 'C');
         expected += std::string(1000, 'D');
         expected += "E";
         expect(result->response_body.size() == expected.size()) << "Varying-size body length should match";
         expect(result->response_body == expected) << "Varying-size body content should match";
      }

      server.stop();
   };

   "sync_chunked_post_echo"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      std::string body = "request body data";
      auto result = client.post(server.base_url() + "/echo-chunked", body);

      expect(result.has_value()) << "POST request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "echo:" + body) << "Echoed chunked POST response should match";
      }

      server.stop();
   };

   "sync_multiple_sequential_chunked_requests"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      // Use a fresh client per request because the streaming server closes
      // connections after each response, making pooled connections stale.
      for (int i = 0; i < 5; ++i) {
         glz::http_client client;
         auto result = client.get(server.base_url() + "/multi-chunk");
         expect(result.has_value()) << "Request " << i << " should succeed";
         if (result) {
            expect(result->status_code == 200);
            expect(result->response_body == "chunk1chunk2chunk3");
         }
      }

      server.stop();
   };

   "sync_interleaved_chunked_and_content_length"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      // Alternate between chunked and non-chunked responses.
      // Fresh client per request because streaming endpoints close connections.
      for (int i = 0; i < 4; ++i) {
         glz::http_client client;
         if (i % 2 == 0) {
            auto result = client.get(server.base_url() + "/multi-chunk");
            expect(result.has_value());
            if (result) {
               expect(result->response_body == "chunk1chunk2chunk3");
            }
         }
         else {
            auto result = client.get(server.base_url() + "/not-chunked");
            expect(result.has_value());
            if (result) {
               expect(result->response_body == "not chunked body");
            }
         }
      }

      server.stop();
   };

   "sync_concurrent_chunked_requests"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      const int num_threads = 4;
      std::vector<std::thread> threads;
      std::atomic<int> success_count{0};

      for (int i = 0; i < num_threads; ++i) {
         threads.emplace_back([&server, &success_count] {
            glz::http_client client;
            auto result = client.get(server.base_url() + "/multi-chunk");
            if (result.has_value() && result->status_code == 200 && result->response_body == "chunk1chunk2chunk3") {
               ++success_count;
            }
         });
      }

      for (auto& t : threads) t.join();

      expect(success_count == num_threads) << "All concurrent chunked requests should succeed";

      server.stop();
   };

   // Regression for issue #2549: stream_* handlers must match when the request
   // includes a query string, and the handler must see the parsed query map.
   "sync_stream_get_with_query_parameters"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/echo-query?a=b&c=d");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200 (404 means streaming route lookup failed)";
         expect(result->response_body == "path=/echo-query;count=2;a=b;c=d")
            << "Body should reflect the parsed path and query parameters, got: " << result->response_body;
      }

      server.stop();
   };

   // No query string should still match the streaming route (no regression).
   "sync_stream_get_without_query_string"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/echo-query");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "path=/echo-query;count=0")
            << "Body should reflect empty query, got: " << result->response_body;
      }

      server.stop();
   };

   // Trailing '?' with no params: path lookup must still succeed and query must be empty.
   "sync_stream_get_with_empty_query_string"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/echo-query?");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "path=/echo-query;count=0")
            << "Body should reflect empty query, got: " << result->response_body;
      }

      server.stop();
   };

   // Single query parameter (the form named in issue #2549).
   "sync_stream_get_with_single_query_parameter"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/echo-query?a=b");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "path=/echo-query;count=1;a=b")
            << "Body should reflect the parsed query, got: " << result->response_body;
      }

      server.stop();
   };

   // URL-encoded values must be decoded into the parsed query map.
   "sync_stream_get_with_urlencoded_query_value"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.get(server.base_url() + "/echo-query?msg=hello%20world&n=1");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "path=/echo-query;count=2;msg=hello world;n=1")
            << "Body should reflect URL-decoded query, got: " << result->response_body;
      }

      server.stop();
   };

   // POST variant: same fix path, exercised through stream_post.
   "sync_stream_post_with_query_parameters"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto result = client.post(server.base_url() + "/echo-query-post?a=b&c=d", std::string{});

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "path=/echo-query-post;count=2;a=b;c=d")
            << "Body should reflect the parsed query, got: " << result->response_body;
      }

      server.stop();
   };

   // Streaming routes registered with ":param" path segments should match like
   // normal routes do, populating request.params with the captured value.
   "sync_stream_get_with_path_parameter"_test = [] {
      glz::http_server<> server;
      server.stream_get("/items/:id/stream", [](glz::request& req, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         res.send("id=");
         auto it = req.params.find("id");
         res.send(it != req.params.end() ? it->second : std::string{"<missing>"});
         res.close();
      });

      server.bind("127.0.0.1", 0);
      const uint16_t port = server.port();

      std::thread server_thread([&] { server.start(1); });
      expect(wait_until_listening(port)) << "Server should accept connections";

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/items/42/stream");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "id=42")
            << "Path parameter should be captured into request.params, got: " << result->response_body;
      }

      server.stop();
      if (server_thread.joinable()) server_thread.join();
   };

   // The same registration path through http_router + mount() must also propagate
   // streaming routes with ":param" segments.
   "sync_router_mount_stream_get_with_path_parameter"_test = [] {
      glz::http_router router;
      router.stream_get("/items/:id/stream", [](glz::request& req, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         auto it = req.params.find("id");
         res.send("mounted-id=");
         res.send(it != req.params.end() ? it->second : std::string{"<missing>"});
         res.close();
      });

      glz::http_server<> server;
      server.mount("/api", router);

      server.bind("127.0.0.1", 0);
      const uint16_t port = server.port();

      std::thread server_thread([&] { server.start(1); });
      expect(wait_until_listening(port)) << "Server should accept connections";

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/api/items/abc/stream");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "mounted-id=abc")
            << "Mounted streaming route should capture path parameter, got: " << result->response_body;
      }

      server.stop();
      if (server_thread.joinable()) server_thread.join();
   };

   // Mixing normal and streaming routes that share a path prefix on the same router.
   // Both must be reachable; each must dispatch to the right handler with its params.
   "sync_router_mixes_normal_and_streaming_with_params"_test = [] {
      glz::http_router router;
      router.get("/users/:id/profile", [](const glz::request& req, glz::response& res) {
         auto it = req.params.find("id");
         res.body("normal-id=" + (it != req.params.end() ? it->second : std::string{"?"}));
      });
      router.stream_get("/users/:id/events", [](glz::request& req, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         auto it = req.params.find("id");
         res.send("stream-id=");
         res.send(it != req.params.end() ? it->second : std::string{"?"});
         res.close();
      });

      glz::http_server<> server;
      server.mount("/", router);

      server.bind("127.0.0.1", 0);
      const uint16_t port = server.port();

      std::thread server_thread([&] { server.start(1); });
      expect(wait_until_listening(port)) << "Server should accept connections";

      glz::http_client client;
      auto base = std::string{"http://127.0.0.1:"} + std::to_string(port);

      auto normal = client.get(base + "/users/7/profile");
      expect(normal.has_value() && normal->status_code == 200);
      if (normal) expect(normal->response_body == "normal-id=7") << normal->response_body;

      auto stream = client.get(base + "/users/9/events");
      expect(stream.has_value() && stream->status_code == 200);
      if (stream) expect(stream->response_body == "stream-id=9") << stream->response_body;

      server.stop();
      if (server_thread.joinable()) server_thread.join();
   };

   // Wildcard segments ("*name") on streaming routes capture the entire remaining
   // path (including embedded slashes) the same way they do for normal routes.
   "sync_router_mount_stream_get_with_wildcard"_test = [] {
      glz::http_router router;
      router.stream_get("/files/*path", [](glz::request& req, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         auto it = req.params.find("path");
         res.send("path=");
         res.send(it != req.params.end() ? it->second : std::string{"<missing>"});
         res.close();
      });

      glz::http_server<> server;
      server.mount("/", router);

      server.bind("127.0.0.1", 0);
      const uint16_t port = server.port();

      std::thread server_thread([&] { server.start(1); });
      expect(wait_until_listening(port)) << "Server should accept connections";

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/files/a/b/c.txt");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "path=a/b/c.txt")
            << "Wildcard should capture the full remainder, got: " << result->response_body;
      }

      server.stop();
      if (server_thread.joinable()) server_thread.join();
   };

   // Combined: a streaming route with both a path parameter and a query string.
   // Path params come from the radix tree match; query string parsing is independent.
   // Both must populate request.params and request.query correctly.
   "sync_stream_get_with_path_param_and_query_string"_test = [] {
      glz::http_server<> server;
      server.stream_get("/items/:id/stream", [](glz::request& req, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         auto id = req.params.find("id");
         auto token = req.query.find("token");
         res.send("id=");
         res.send(id != req.params.end() ? id->second : std::string{"?"});
         res.send(";token=");
         res.send(token != req.query.end() ? token->second : std::string{"?"});
         res.close();
      });

      server.bind("127.0.0.1", 0);
      const uint16_t port = server.port();

      std::thread server_thread([&] { server.start(1); });
      expect(wait_until_listening(port)) << "Server should accept connections";

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/items/42/stream?token=abc");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "id=42;token=abc")
            << "Path param and query string should both populate the request, got: " << result->response_body;
      }

      server.stop();
      if (server_thread.joinable()) server_thread.join();
   };

   // The radix tree URL-decodes path parameters (calls url_decode on each segment).
   // A streaming route receiving "/items/hello%20world/stream" must see params["id"] == "hello world".
   "sync_stream_get_path_param_is_url_decoded"_test = [] {
      glz::http_server<> server;
      server.stream_get("/items/:id/stream", [](glz::request& req, glz::streaming_response& res) {
         res.start_stream(200, {{"Content-Type", "text/plain"}});
         auto it = req.params.find("id");
         res.send("id=[");
         res.send(it != req.params.end() ? it->second : std::string{"?"});
         res.send("]");
         res.close();
      });

      server.bind("127.0.0.1", 0);
      const uint16_t port = server.port();

      std::thread server_thread([&] { server.start(1); });
      expect(wait_until_listening(port)) << "Server should accept connections";

      glz::http_client client;
      // %20 in the path segment must be decoded into a literal space inside params["id"].
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/items/hello%20world/stream");

      expect(result.has_value()) << "Request should succeed";
      if (result) {
         expect(result->status_code == 200) << "Status should be 200";
         expect(result->response_body == "id=[hello world]")
            << "Path parameter should be URL-decoded, got: " << result->response_body;
      }

      server.stop();
      if (server_thread.joinable()) server_thread.join();
   };

   // route_spec::constraints work for streaming routes the same way they do for normal
   // routes: when a captured parameter fails the validation function, the radix-tree
   // match returns no handler, the streaming dispatch falls through, and the request
   // ends up with a 404.
   "sync_stream_get_with_constraint_rejects_invalid"_test = [] {
      glz::route_spec spec;
      spec.constraints["id"] = glz::param_constraint{"numeric id", [](std::string_view s) {
                                                        if (s.empty()) return false;
                                                        for (char c : s) {
                                                           if (c < '0' || c > '9') return false;
                                                        }
                                                        return true;
                                                     }};

      glz::http_server<> server;
      server.stream_get(
         "/items/:id/stream",
         [](glz::request& req, glz::streaming_response& res) {
            res.start_stream(200, {{"Content-Type", "text/plain"}});
            res.send("id=");
            auto it = req.params.find("id");
            res.send(it != req.params.end() ? it->second : std::string{"?"});
            res.close();
         },
         spec);

      server.bind("127.0.0.1", 0);
      const uint16_t port = server.port();

      std::thread server_thread([&] { server.start(1); });
      expect(wait_until_listening(port)) << "Server should accept connections";

      glz::http_client client;
      auto base = std::string{"http://127.0.0.1:"} + std::to_string(port);

      // Numeric id passes the constraint and reaches the handler.
      auto ok = client.get(base + "/items/42/stream");
      expect(ok.has_value()) << "Numeric request should complete";
      if (ok) {
         expect(ok->status_code == 200) << "Numeric id should pass constraint, got: " << ok->status_code;
         expect(ok->response_body == "id=42") << ok->response_body;
      }

      // Non-numeric id fails the constraint, the streaming match returns nothing,
      // and the request falls through to a 404.
      auto bad = client.get(base + "/items/abc/stream");
      expect(bad.has_value()) << "Bad request should still complete (404)";
      if (bad) {
         expect(bad->status_code == 404) << "Constraint failure should produce 404 from the streaming route, got: "
                                         << bad->status_code;
      }

      server.stop();
      if (server_thread.joinable()) server_thread.join();
   };

   // Wrong method on a streaming-only path with a query string should not match a different
   // streaming method by accident; it answers 405 with the streaming route's methods in Allow.
   "sync_stream_wrong_method_with_query_returns_405"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      // /echo-query is registered for GET only; POST with a query string should 405.
      auto result = client.post(server.base_url() + "/echo-query?a=b", std::string{});

      expect(result.has_value()) << "Request should complete";
      if (result) {
         expect(result->status_code == 405)
            << "POST to a GET-only streaming route should be 405, got: " << result->status_code;
         const auto allow = result->response_headers.first_value("allow");
         expect(allow.has_value() && *allow == "GET, HEAD, OPTIONS") << "Allow should list GET, HEAD and OPTIONS";
      }

      // OPTIONS on the streaming-only path is answered with the same Allow list, not 404.
      auto options = client.options(server.base_url() + "/echo-query");
      expect(options.has_value()) << "OPTIONS should complete";
      if (options) {
         expect(options->status_code != 404) << "OPTIONS on a streaming route should not 404";
         const auto options_allow = options->response_headers.first_value("allow");
         expect(options_allow.has_value() && *options_allow == "GET, HEAD, OPTIONS")
            << "Allow should list GET, HEAD and OPTIONS";
      }

      server.stop();
   };
};

// --------------------------------------------------------------------------
// Async tests (using get_async / post_async returning futures)
// --------------------------------------------------------------------------
suite chunked_async_tests = [] {
   "async_single_chunk"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto future = client.get_async(server.base_url() + "/single-chunk");

      auto result = future.get();
      expect(result.has_value()) << "Async request should succeed";
      if (result) {
         expect(result->status_code == 200);
         expect(result->response_body == "hello chunked world") << "Async chunked body should match";
      }

      server.stop();
   };

   "async_multi_chunk"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto future = client.get_async(server.base_url() + "/multi-chunk");

      auto result = future.get();
      expect(result.has_value()) << "Async request should succeed";
      if (result) {
         expect(result->status_code == 200);
         expect(result->response_body == "chunk1chunk2chunk3");
      }

      server.stop();
   };

   "async_empty_chunked"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto future = client.get_async(server.base_url() + "/empty-chunked");

      auto result = future.get();
      expect(result.has_value()) << "Async request should succeed";
      if (result) {
         expect(result->status_code == 200);
         expect(result->response_body.empty()) << "Async empty chunked body should be empty";
      }

      server.stop();
   };

   "async_large_chunked"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto future = client.get_async(server.base_url() + "/large-chunked");

      auto result = future.get();
      expect(result.has_value()) << "Async request should succeed";
      if (result) {
         expect(result->status_code == 200);
         expect(result->response_body.size() == 100'000u);
         bool all_x =
            std::all_of(result->response_body.begin(), result->response_body.end(), [](char c) { return c == 'X'; });
         expect(all_x) << "All bytes should be 'X'";
      }

      server.stop();
   };

   "async_binary_chunked"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto future = client.get_async(server.base_url() + "/binary-chunked");

      auto result = future.get();
      expect(result.has_value()) << "Async request should succeed";
      if (result) {
         std::string expected;
         expected.push_back('\x00');
         expected.push_back('\x01');
         expected.push_back('\xFF');
         expected.push_back('\x00');
         expected.append("text after nulls");
         expected.push_back('\x00');

         expect(result->response_body == expected) << "Async binary body should match";
      }

      server.stop();
   };

   "async_post_chunked_echo"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      std::string body = "async post data";
      auto future = client.post_async(server.base_url() + "/echo-chunked", body);

      auto result = future.get();
      expect(result.has_value()) << "Async POST should succeed";
      if (result) {
         expect(result->status_code == 200);
         expect(result->response_body == "echo:" + body);
      }

      server.stop();
   };

   "async_many_tiny_chunks"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto future = client.get_async(server.base_url() + "/many-tiny-chunks");

      auto result = future.get();
      expect(result.has_value()) << "Async request should succeed";
      if (result) {
         expect(result->response_body == "Hello!");
      }

      server.stop();
   };

   "async_varying_chunk_sizes"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;
      auto future = client.get_async(server.base_url() + "/varying-sizes");

      auto result = future.get();
      expect(result.has_value()) << "Async request should succeed";
      if (result) {
         std::string expected;
         expected += "A";
         expected += std::string(10, 'B');
         expected += std::string(100, 'C');
         expected += std::string(1000, 'D');
         expected += "E";
         expect(result->response_body == expected);
      }

      server.stop();
   };

   "async_multiple_concurrent_chunked"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;

      // Fire off multiple async requests concurrently
      auto f1 = client.get_async(server.base_url() + "/single-chunk");
      auto f2 = client.get_async(server.base_url() + "/multi-chunk");
      auto f3 = client.get_async(server.base_url() + "/json-chunked");
      auto f4 = client.get_async(server.base_url() + "/not-chunked");

      auto r1 = f1.get();
      auto r2 = f2.get();
      auto r3 = f3.get();
      auto r4 = f4.get();

      expect(r1.has_value());
      if (r1) expect(r1->response_body == "hello chunked world");

      expect(r2.has_value());
      if (r2) expect(r2->response_body == "chunk1chunk2chunk3");

      expect(r3.has_value());
      if (r3) expect(r3->response_body == R"({"status":"ok","value":42})");

      expect(r4.has_value());
      if (r4) expect(r4->response_body == "not chunked body");

      server.stop();
   };

   "async_callback_large_chunked"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;

      std::promise<std::expected<glz::response, std::error_code>> promise;
      auto future = promise.get_future();

      client.get_async(server.base_url() + "/large-chunked", {},
                       [&promise](std::expected<glz::response, std::error_code> result) mutable {
                          promise.set_value(std::move(result));
                       });

      auto status = future.wait_for(std::chrono::seconds(10));
      expect(status == std::future_status::ready) << "Callback should fire within timeout";

      if (status == std::future_status::ready) {
         auto result = future.get();
         expect(result.has_value());
         if (result) {
            expect(result->response_body.size() == 100'000u);
         }
      }

      server.stop();
   };
};

// --------------------------------------------------------------------------
// Streaming tests (using stream_request_v2 with on_data callbacks)
// --------------------------------------------------------------------------
suite chunked_streaming_tests = [] {
   "stream_single_chunk"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;

      std::string received_data;
      std::mutex data_mutex;
      std::atomic<int> chunk_count{0};
      std::promise<void> done_promise;
      auto done_future = done_promise.get_future();

      auto conn = client.stream_request_v2({
         .url = server.base_url() + "/single-chunk",
         .body = {},
         .headers = {},
         .on_data =
            [&](std::string_view data) {
               std::lock_guard lock(data_mutex);
               received_data.append(data);
               ++chunk_count;
            },
         .on_error = [](std::error_code) {},
         .on_connect = {},
         .on_disconnect = [&] { done_promise.set_value(); },
      });

      auto status = done_future.wait_for(std::chrono::seconds(5));
      expect(status == std::future_status::ready) << "Stream should complete";

      std::lock_guard lock(data_mutex);
      expect(received_data == "hello chunked world") << "Streamed single chunk should match";

      server.stop();
   };

   "stream_multi_chunk_receives_all_data"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;

      std::string received_data;
      std::mutex data_mutex;
      std::atomic<int> chunk_count{0};
      std::promise<void> done_promise;
      auto done_future = done_promise.get_future();

      auto conn = client.stream_request_v2({
         .url = server.base_url() + "/multi-chunk",
         .body = {},
         .headers = {},
         .on_data =
            [&](std::string_view data) {
               std::lock_guard lock(data_mutex);
               received_data.append(data);
               ++chunk_count;
            },
         .on_error = [](std::error_code) {},
         .on_connect = {},
         .on_disconnect = [&] { done_promise.set_value(); },
      });

      auto status = done_future.wait_for(std::chrono::seconds(5));
      expect(status == std::future_status::ready) << "Stream should complete";

      std::lock_guard lock(data_mutex);
      expect(received_data == "chunk1chunk2chunk3") << "Streamed multi-chunk should concatenate";

      server.stop();
   };

   "stream_large_chunked"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;

      std::string received_data;
      std::mutex data_mutex;
      std::promise<void> done_promise;
      auto done_future = done_promise.get_future();

      auto conn = client.stream_request_v2({
         .url = server.base_url() + "/large-chunked",
         .body = {},
         .headers = {},
         .on_data =
            [&](std::string_view data) {
               std::lock_guard lock(data_mutex);
               received_data.append(data);
            },
         .on_error = [](std::error_code) {},
         .on_connect = {},
         .on_disconnect = [&] { done_promise.set_value(); },
      });

      auto status = done_future.wait_for(std::chrono::seconds(10));
      expect(status == std::future_status::ready) << "Stream should complete";

      std::lock_guard lock(data_mutex);
      expect(received_data.size() == 100'000u) << "Streamed large body should be 100KB";

      server.stop();
   };

   "stream_empty_chunked"_test = [] {
      chunked_test_server server;
      expect(server.start()) << "Server should start";

      glz::http_client client;

      std::string received_data;
      std::mutex data_mutex;
      std::promise<void> done_promise;
      auto done_future = done_promise.get_future();

      auto conn = client.stream_request_v2({
         .url = server.base_url() + "/empty-chunked",
         .body = {},
         .headers = {},
         .on_data =
            [&](std::string_view data) {
               std::lock_guard lock(data_mutex);
               received_data.append(data);
            },
         .on_error = [](std::error_code) {},
         .on_connect = {},
         .on_disconnect = [&] { done_promise.set_value(); },
      });

      auto status = done_future.wait_for(std::chrono::seconds(5));
      expect(status == std::future_status::ready) << "Stream should complete";

      std::lock_guard lock(data_mutex);
      expect(received_data.empty()) << "Streamed empty chunked should produce no data";

      server.stop();
   };
};

// --------------------------------------------------------------------------
// Raw socket tests: send hand-crafted chunked HTTP responses to ensure
// the client parser handles edge cases correctly
// --------------------------------------------------------------------------
suite chunked_raw_socket_tests = [] {
   // Helper: start a raw TCP server that sends a pre-built HTTP response
   auto start_raw_server = [](uint16_t& out_port, const std::string& raw_response) -> std::thread {
      auto listener = std::make_shared<asio::io_context>();
      auto acceptor = std::make_shared<asio::ip::tcp::acceptor>(*listener);

      asio::ip::tcp::endpoint ep(asio::ip::make_address("127.0.0.1"), 0);
      acceptor->open(ep.protocol());
      acceptor->set_option(asio::socket_base::reuse_address(true));
      acceptor->bind(ep);
      acceptor->listen(1);

      out_port = acceptor->local_endpoint().port();

      return std::thread([listener, acceptor, raw_response] {
         asio::ip::tcp::socket socket(*listener);
         acceptor->accept(socket);

         // Read request (consume it fully so the socket doesn't hang)
         asio::streambuf req_buf;
         asio::error_code ec;
         asio::read_until(socket, req_buf, "\r\n\r\n", ec);

         // Send the raw response
         asio::write(socket, asio::buffer(raw_response), ec);

         // Shutdown gracefully
         socket.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
         socket.close(ec);
      });
   };

   "raw_basic_chunked"_test = [&] {
      uint16_t port = 0;
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "Content-Type: text/plain\r\n"
         "\r\n"
         "5\r\n"
         "Hello\r\n"
         "7\r\n"
         " World!\r\n"
         "0\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(result.has_value()) << "Raw chunked request should succeed";
      if (result) {
         expect(result->status_code == 200);
         expect(result->response_body == "Hello World!") << "Raw chunked body should be decoded";
      }
   };

   "raw_single_byte_chunks"_test = [&] {
      uint16_t port = 0;
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "\r\n"
         "1\r\n"
         "A\r\n"
         "1\r\n"
         "B\r\n"
         "1\r\n"
         "C\r\n"
         "0\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(result.has_value());
      if (result) {
         expect(result->response_body == "ABC");
      }
   };

   "raw_chunk_extension_ignored"_test = [&] {
      uint16_t port = 0;
      // Chunk extensions (;key=value) should be ignored per RFC 7230
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "\r\n"
         "5;ext=val\r\n"
         "Hello\r\n"
         "6;another-ext\r\n"
         " World\r\n"
         "0\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(result.has_value());
      if (result) {
         expect(result->response_body == "Hello World") << "Chunk extensions should be ignored";
      }
   };

   "raw_uppercase_hex_chunk_size"_test = [&] {
      uint16_t port = 0;
      // Use uppercase hex digits for chunk sizes
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "\r\n"
         "A\r\n"
         "0123456789\r\n"
         "a\r\n"
         "abcdefghij\r\n"
         "0\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(result.has_value());
      if (result) {
         expect(result->response_body == "0123456789abcdefghij")
            << "Hex chunk sizes (uppercase/lowercase) should parse";
      }
   };

   "raw_empty_chunked_body"_test = [&] {
      uint16_t port = 0;
      // Only the terminal chunk, no data chunks
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "\r\n"
         "0\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(result.has_value());
      if (result) {
         expect(result->response_body.empty()) << "Empty chunked response should have empty body";
      }
   };

   "raw_large_chunk_size_hex"_test = [&] {
      uint16_t port = 0;
      // A chunk with size > 255 to test multi-digit hex parsing
      std::string data(300, 'Z');
      // 300 decimal = 12c hex
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "\r\n"
         "12c\r\n" +
         data +
         "\r\n"
         "0\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(result.has_value());
      if (result) {
         expect(result->response_body.size() == 300u) << "300-byte chunk should decode correctly";
         expect(result->response_body == data);
      }
   };

   "raw_chunked_case_insensitive_header"_test = [&] {
      uint16_t port = 0;
      // Header name in mixed case
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "transfer-ENCODING: chunked\r\n"
         "\r\n"
         "4\r\n"
         "test\r\n"
         "0\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(result.has_value());
      if (result) {
         expect(result->response_body == "test") << "Case-insensitive Transfer-Encoding should work";
      }
   };

   "raw_chunked_with_connection_close"_test = [&] {
      uint16_t port = 0;
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "Connection: close\r\n"
         "\r\n"
         "d\r\n"
         "close chunked\r\n"
         "0\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(result.has_value());
      if (result) {
         expect(result->response_body == "close chunked") << "Chunked + Connection: close should work";
      }
   };

   "raw_connection_reuse_after_chunked"_test = [&] {
      // Regression test: after a chunked response the connection must be clean
      // for reuse. A stale trailing CRLF left in the socket would corrupt the
      // next response parse.
      uint16_t port = 0;
      auto listener = std::make_shared<asio::io_context>();
      auto acceptor = std::make_shared<asio::ip::tcp::acceptor>(*listener);

      asio::ip::tcp::endpoint ep(asio::ip::make_address("127.0.0.1"), 0);
      acceptor->open(ep.protocol());
      acceptor->set_option(asio::socket_base::reuse_address(true));
      acceptor->bind(ep);
      acceptor->listen(1);
      port = acceptor->local_endpoint().port();

      // Server thread handles two requests on the same connection
      auto server_thread = std::thread([listener, acceptor] {
         asio::ip::tcp::socket socket(*listener);
         acceptor->accept(socket);
         asio::error_code ec;

         // --- First request: chunked response ---
         asio::streambuf req_buf;
         asio::read_until(socket, req_buf, "\r\n\r\n", ec);
         req_buf.consume(req_buf.size());

         std::string resp1 =
            "HTTP/1.1 200 OK\r\n"
            "Transfer-Encoding: chunked\r\n"
            "Connection: keep-alive\r\n"
            "\r\n"
            "5\r\n"
            "first\r\n"
            "0\r\n"
            "\r\n";
         asio::write(socket, asio::buffer(resp1), ec);

         // --- Second request: content-length response ---
         asio::read_until(socket, req_buf, "\r\n\r\n", ec);
         req_buf.consume(req_buf.size());

         std::string resp2 =
            "HTTP/1.1 200 OK\r\n"
            "Content-Length: 6\r\n"
            "Connection: close\r\n"
            "\r\n"
            "second";
         asio::write(socket, asio::buffer(resp2), ec);

         socket.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
         socket.close(ec);
      });

      std::string url = "http://127.0.0.1:" + std::to_string(port) + "/test";

      glz::http_client client;
      auto r1 = client.get(url);
      expect(r1.has_value()) << "First (chunked) request should succeed";
      if (r1) {
         expect(r1->response_body == "first");
      }

      auto r2 = client.get(url);
      expect(r2.has_value()) << "Second (reused connection) request should succeed";
      if (r2) {
         expect(r2->response_body == "second") << "Reused connection should parse cleanly";
      }

      server_thread.join();
   };

   "raw_malformed_chunk_size"_test = [&] {
      uint16_t port = 0;
      // Invalid hex in chunk size
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "\r\n"
         "ZZZ\r\n"
         "bad\r\n"
         "0\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(!result.has_value()) << "Malformed chunk size should return an error";
   };

   // RFC 9112 7.1: chunk-size = 1*HEXDIG. Each line starts with hex digits and then breaks the grammar.
   static constexpr std::array<std::string_view, 5> malformed_size_lines{"0x5", "5junk", "5 5", "5;a\nb", "5;a\rb"};

   auto chunked_response_with_size_line = [](std::string_view size_line) {
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "\r\n";
      raw += size_line;
      raw +=
         "\r\n"
         "Hello\r\n"
         "0\r\n"
         "\r\n";
      return raw;
   };

   "raw_malformed_chunk_size_line_rejected"_test = [&] {
      for (const auto size_line : malformed_size_lines) {
         uint16_t port = 0;
         auto server_thread = start_raw_server(port, chunked_response_with_size_line(size_line));

         glz::http_client client;
         auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

         server_thread.join();

         expect(!result.has_value()) << "accepted chunk size line [" << size_line << "]";
      }
   };

   "raw_malformed_chunk_size_line_async_rejected"_test = [&] {
      for (const auto size_line : malformed_size_lines) {
         uint16_t port = 0;
         auto server_thread = start_raw_server(port, chunked_response_with_size_line(size_line));

         glz::http_client client;
         auto result = client.get_async("http://127.0.0.1:" + std::to_string(port) + "/test").get();

         server_thread.join();

         expect(!result.has_value()) << "accepted chunk size line [" << size_line << "]";
      }
   };

   "raw_malformed_chunk_size_line_streaming_rejected"_test = [&] {
      for (const auto size_line : malformed_size_lines) {
         uint16_t port = 0;
         auto server_thread = start_raw_server(port, chunked_response_with_size_line(size_line));

         glz::http_client client;
         std::atomic<bool> error_fired{false};
         std::promise<void> done;
         auto done_future = done.get_future();
         std::atomic<bool> done_set{false};
         auto finish = [&] {
            if (!done_set.exchange(true)) done.set_value();
         };

         auto conn = client.stream_request_v2({
            .url = "http://127.0.0.1:" + std::to_string(port) + "/test",
            .body = {},
            .headers = {},
            .on_data = [](std::string_view) {},
            .on_error = [&](std::error_code) { error_fired = true; },
            .on_connect = {},
            .on_disconnect = [&] { finish(); },
         });

         const bool disconnected = done_future.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
         server_thread.join();

         expect(disconnected) << "stream did not end for chunk size line [" << size_line << "]";
         expect(error_fired.load()) << "accepted chunk size line [" << size_line << "]";
      }
   };

   "raw_chunk_size_bws_before_extension"_test = [&] {
      uint16_t port = 0;
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "\r\n"
         "5 ;ext=val\r\n"
         "Hello\r\n"
         "6\t;another\r\n"
         " World\r\n"
         "0 ;done\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(result.has_value()) << "RFC 9112 7.1.1 allows BWS between the chunk size and an extension";
      if (result) {
         expect(result->response_body == "Hello World");
      }
   };

   // A malicious server can send a chunk-size line near SIZE_MAX. chunk_size + 2 then wraps
   // in the chunk-body reader, the buffered-size check passes with a tiny length, and the
   // streaming reader would hand on_data a string_view of chunk_size bytes over a few-byte
   // buffer. The client must reject the chunk instead of delivering an out-of-bounds view.
   "raw_oversized_chunk_size_rejected"_test = [&] {
      uint16_t port = 0;
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "Content-Type: text/plain\r\n"
         "\r\n"
         "ffffffffffffffff\r\n" // 2^64 - 1
         "AAAA\r\n"
         "0\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      std::atomic<size_t> max_view{0};
      std::atomic<bool> error_fired{false};
      std::promise<void> done;
      auto done_future = done.get_future();
      std::atomic<bool> done_set{false};
      auto finish = [&] {
         if (!done_set.exchange(true)) done.set_value();
      };

      auto conn = client.stream_request_v2({
         .url = "http://127.0.0.1:" + std::to_string(port) + "/test",
         .body = {},
         .headers = {},
         .on_data =
            [&](std::string_view data) {
               // Record only the claimed size; reading the bytes of an oversized view is
               // the out-of-bounds access being guarded against.
               size_t prev = max_view.load();
               while (data.size() > prev && !max_view.compare_exchange_weak(prev, data.size())) {
               }
            },
         .on_error = [&](std::error_code) { error_fired = true; },
         .on_connect = {},
         .on_disconnect = [&] { finish(); },
      });

      done_future.wait_for(std::chrono::seconds(5));
      server_thread.join();

      // The whole crafted response is well under 1 KiB, so no legitimate chunk view can
      // exceed that. Before the fix the reader reports a view of 2^64 - 1 bytes.
      expect(max_view.load() <= 1024u) << "client delivered an oversized chunk view: " << max_view.load();
      expect(error_fired.load()) << "malformed chunk size should surface an error";
   };

   // Same overflow on the synchronous path: perform_sync_request_attempt computes chunk_size + 2,
   // which wraps for a size near SIZE_MAX, so response_body.append would read chunk_size bytes off
   // a few-byte buffer. The sync request must fail instead of performing the out-of-bounds read.
   "raw_oversized_chunk_size_sync_rejected"_test = [&] {
      uint16_t port = 0;
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "Content-Type: text/plain\r\n"
         "\r\n"
         "ffffffffffffffff\r\n" // 2^64 - 1
         "AAAA\r\n"
         "0\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(!result.has_value()) << "oversized chunk size should be rejected, not out-of-bounds read";
   };

   "raw_empty_chunk_size_line"_test = [&] {
      uint16_t port = 0;
      // Empty chunk size line (just CRLF where hex is expected)
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(!result.has_value()) << "Empty chunk size line should return an error";
   };

   "raw_server_disconnect_mid_chunk"_test = [&] {
      // Server sends headers + partial chunk data then closes
      uint16_t port = 0;
      auto listener = std::make_shared<asio::io_context>();
      auto acceptor = std::make_shared<asio::ip::tcp::acceptor>(*listener);

      asio::ip::tcp::endpoint ep(asio::ip::make_address("127.0.0.1"), 0);
      acceptor->open(ep.protocol());
      acceptor->set_option(asio::socket_base::reuse_address(true));
      acceptor->bind(ep);
      acceptor->listen(1);
      port = acceptor->local_endpoint().port();

      auto server_thread = std::thread([listener, acceptor] {
         asio::ip::tcp::socket socket(*listener);
         acceptor->accept(socket);
         asio::error_code ec;

         asio::streambuf req_buf;
         asio::read_until(socket, req_buf, "\r\n\r\n", ec);

         // Promise 10 bytes but only send 3, then close
         std::string partial =
            "HTTP/1.1 200 OK\r\n"
            "Transfer-Encoding: chunked\r\n"
            "\r\n"
            "a\r\n"
            "onl";
         asio::write(socket, asio::buffer(partial), ec);

         // Close abruptly
         socket.close(ec);
      });

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(!result.has_value()) << "Server disconnect mid-chunk should return an error";
   };

   "raw_trailers_after_terminal_chunk"_test = [&] {
      uint16_t port = 0;
      // RFC 7230 allows trailer headers after the terminal chunk:
      // 0\r\n
      // Trailer-Header: value\r\n
      // \r\n
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "\r\n"
         "5\r\n"
         "Hello\r\n"
         "0\r\n"
         "Trailer-Header: trailer-value\r\n"
         "Another-Trailer: 123\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(result.has_value()) << "Chunked response with trailers should succeed";
      if (result) {
         expect(result->status_code == 200);
         expect(result->response_body == "Hello") << "Body should be decoded correctly despite trailers";
      }
   };

   "raw_trailers_connection_reuse"_test = [&] {
      // Verify trailers are fully consumed so connection reuse works
      uint16_t port = 0;
      auto listener = std::make_shared<asio::io_context>();
      auto acceptor = std::make_shared<asio::ip::tcp::acceptor>(*listener);

      asio::ip::tcp::endpoint ep(asio::ip::make_address("127.0.0.1"), 0);
      acceptor->open(ep.protocol());
      acceptor->set_option(asio::socket_base::reuse_address(true));
      acceptor->bind(ep);
      acceptor->listen(1);
      port = acceptor->local_endpoint().port();

      auto server_thread = std::thread([listener, acceptor] {
         asio::ip::tcp::socket socket(*listener);
         acceptor->accept(socket);
         asio::error_code ec;

         // First request: chunked with trailers
         asio::streambuf req_buf;
         asio::read_until(socket, req_buf, "\r\n\r\n", ec);
         req_buf.consume(req_buf.size());

         std::string resp1 =
            "HTTP/1.1 200 OK\r\n"
            "Transfer-Encoding: chunked\r\n"
            "Connection: keep-alive\r\n"
            "\r\n"
            "5\r\n"
            "first\r\n"
            "0\r\n"
            "X-Checksum: abc123\r\n"
            "\r\n";
         asio::write(socket, asio::buffer(resp1), ec);

         // Second request on same connection
         asio::read_until(socket, req_buf, "\r\n\r\n", ec);
         req_buf.consume(req_buf.size());

         std::string resp2 =
            "HTTP/1.1 200 OK\r\n"
            "Content-Length: 6\r\n"
            "Connection: close\r\n"
            "\r\n"
            "second";
         asio::write(socket, asio::buffer(resp2), ec);

         socket.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
         socket.close(ec);
      });

      std::string url = "http://127.0.0.1:" + std::to_string(port) + "/test";

      glz::http_client client;
      auto r1 = client.get(url);
      expect(r1.has_value()) << "First request (chunked + trailers) should succeed";
      if (r1) {
         expect(r1->response_body == "first");
      }

      auto r2 = client.get(url);
      expect(r2.has_value()) << "Second request (reused after trailers) should succeed";
      if (r2) {
         expect(r2->response_body == "second") << "Connection reuse after trailers should work";
      }

      server_thread.join();
   };

   "raw_leading_zeros_chunk_size"_test = [&] {
      uint16_t port = 0;
      // Leading zeros in chunk size should be valid
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: chunked\r\n"
         "\r\n"
         "005\r\n"
         "Hello\r\n"
         "0007\r\n"
         " World!\r\n"
         "00000\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(result.has_value());
      if (result) {
         expect(result->response_body == "Hello World!") << "Leading zeros in chunk size should parse correctly";
      }
   };

   "raw_multiple_transfer_encodings"_test = [&] {
      uint16_t port = 0;
      // RFC 7230 allows multiple encodings: "gzip, chunked"
      // The implementation uses value.find("chunked"), which should match
      std::string raw =
         "HTTP/1.1 200 OK\r\n"
         "Transfer-Encoding: gzip, chunked\r\n"
         "\r\n"
         "4\r\n"
         "data\r\n"
         "0\r\n"
         "\r\n";

      auto server_thread = start_raw_server(port, raw);

      glz::http_client client;
      auto result = client.get("http://127.0.0.1:" + std::to_string(port) + "/test");

      server_thread.join();

      expect(result.has_value()) << "Multiple transfer encodings with chunked should be detected";
      if (result) {
         // Note: we don't decompress gzip, but chunked framing should still be decoded
         expect(result->response_body == "data");
      }
   };

   // What each of the three readers makes of one raw response: the body, or the error.
   using body_result = std::expected<std::string, std::error_code>;

   auto read_sync = [&](const std::string& raw, size_t max_body) -> body_result {
      uint16_t port = 0;
      auto server_thread = start_raw_server(port, raw);

      std::optional<glz::http_client> client{std::in_place};
      client->max_response_body_size(max_body);
      auto result = client->get("http://127.0.0.1:" + std::to_string(port) + "/test");
      client.reset(); // closes the socket, so a server still writing is released

      server_thread.join();
      if (!result) return std::unexpected(result.error());
      return result->response_body;
   };

   auto read_async = [&](const std::string& raw, size_t max_body) -> body_result {
      uint16_t port = 0;
      auto server_thread = start_raw_server(port, raw);

      std::optional<glz::http_client> client{std::in_place};
      client->max_response_body_size(max_body);
      auto result = client->get_async("http://127.0.0.1:" + std::to_string(port) + "/test").get();
      client.reset();

      server_thread.join();
      if (!result) return std::unexpected(result.error());
      return result->response_body;
   };

   struct stream_result
   {
      std::string body{};
      size_t largest_piece{};
      size_t empty_pieces{};
      std::vector<std::error_code> errors{};
      size_t disconnects{};
   };

   auto read_stream = [&](const std::string& raw, size_t max_buffer_size) {
      uint16_t port = 0;
      auto server_thread = start_raw_server(port, raw);

      stream_result result{};
      std::promise<void> done;
      auto done_future = done.get_future();
      {
         glz::http_client client;
         auto conn = client.stream_request_v2({
            .url = "http://127.0.0.1:" + std::to_string(port) + "/test",
            .max_buffer_size = max_buffer_size,
            .body = {},
            .headers = {},
            .on_data =
               [&](std::string_view data) {
                  result.body.append(data);
                  result.largest_piece = (std::max)(result.largest_piece, data.size());
                  result.empty_pieces += data.empty();
               },
            .on_error = [&](std::error_code ec) { result.errors.push_back(ec); },
            .on_connect = {},
            .on_disconnect =
               [&] {
                  if (++result.disconnects == 1) done.set_value();
               },
         });
         expect(done_future.wait_for(std::chrono::seconds(10)) == std::future_status::ready);
      }
      server_thread.join();
      return result;
   };

   const std::string chunked_head =
      "HTTP/1.1 200 OK\r\n"
      "Transfer-Encoding: chunked\r\n"
      "\r\n";

   auto hex = [](size_t value) {
      std::array<char, 2 * sizeof(size_t)> digits{};
      const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), value, 16).ptr;
      return std::string(digits.data(), end);
   };

   // The body limit is compared with a size the server chooses, so adding that size to the bytes
   // already received can wrap past the limit and leave the client buffering without bound.
   "raw_chunk_size_cannot_wrap_past_body_limit"_test = [&] {
      const std::string received = "Hello!";
      const size_t wraps_to_zero = (std::numeric_limits<size_t>::max)() - received.size() + 1;
      const std::string raw = chunked_head + hex(received.size()) + "\r\n" + received + "\r\n" + hex(wraps_to_zero) +
                              "\r\n" + std::string(100'000, 'x');

      for (const auto& result : {read_sync(raw, 1000), read_async(raw, 1000)}) {
         expect(!result.has_value());
         if (!result) {
            expect(result.error() == glz::http_client_error::response_too_large) << result.error().message();
         }
      }
   };

   "raw_chunked_body_limit_is_inclusive"_test = [&] {
      const std::string raw = chunked_head + "5\r\nHello\r\n6\r\n World\r\n0\r\n\r\n";

      for (const auto& result : {read_sync(raw, 11), read_async(raw, 11), read_sync(raw, 0), read_async(raw, 0)}) {
         expect(result == body_result{"Hello World"});
      }
      for (const auto& result : {read_sync(raw, 10), read_async(raw, 10)}) {
         expect(!result.has_value());
         if (!result) {
            expect(result.error() == glz::http_client_error::response_too_large) << result.error().message();
         }
      }
   };

   // RFC 9112 7.1: chunk = chunk-size [ chunk-ext ] CRLF chunk-data CRLF. Anything else after the
   // data means the size and the data disagree, so where the next chunk starts is not known.
   "raw_chunk_data_without_crlf_rejected"_test = [&] {
      const auto protocol_error = std::make_error_code(std::errc::protocol_error);

      // The small chunk arrives with the head, the large one has to be read from the socket
      for (const size_t size : {size_t{5}, size_t{200'000}}) {
         for (const std::string_view terminator : {"XX", "\rX", "X\n"}) {
            const std::string raw = chunked_head + "2\r\nok\r\n" + hex(size) + "\r\n" + std::string(size, 'x') +
                                    std::string(terminator) + "0\r\n\r\n";

            for (const auto& result : {read_sync(raw, 0), read_async(raw, 0)}) {
               expect(!result.has_value()) << "size " << size;
               if (!result) {
                  expect(result.error() == protocol_error) << result.error().message();
               }
            }

            const auto streamed = read_stream(raw, 1024 * 1024);
            expect(streamed.body == "ok") << "the malformed chunk must not be delivered";
            expect(streamed.errors == std::vector{protocol_error});
            expect(streamed.disconnects == 1u);
         }
      }
   };

   // The stream buffer has a fixed capacity and a read into it succeeds once it is full, so a chunk
   // that does not fit has to be delivered in pieces rather than as one view past its end.
   "raw_streaming_chunk_larger_than_buffer"_test = [&] {
      constexpr size_t capacity = 1024;
      for (const size_t size :
           {capacity - 3, capacity - 2, capacity - 1, capacity, capacity + 1, 2 * capacity, 100 * capacity + 7}) {
         std::string data(size, '\0');
         for (size_t i = 0; i < size; ++i) {
            data[i] = static_cast<char>('a' + i % 23);
         }
         const std::string chunk = hex(size) + "\r\n" + data;

         const auto complete = read_stream(chunked_head + chunk + "\r\n5\r\nHello\r\n0\r\n\r\n", capacity);
         expect(complete.body == data + "Hello") << "size " << size;
         expect(complete.largest_piece <= capacity) << "size " << size;
         expect(complete.empty_pieces == 0u) << "size " << size;
         expect(complete.errors.empty()) << "size " << size;
         expect(complete.disconnects == 1u);

         const auto malformed = read_stream(chunked_head + chunk + "XX0\r\n\r\n", capacity);
         expect(malformed.errors == std::vector{std::make_error_code(std::errc::protocol_error)}) << "size " << size;
         expect(malformed.disconnects == 1u);
      }
   };
};

int main() { return 0; }
