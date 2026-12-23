// Glaze Library
// For the license information refer to glaze.hpp

// A WebSocket connection is used from several threads at once: the application sends from its own
// threads while the server's threads write replies, and any of them may close the connection.
// Concurrent send, close and force_close must be free of data races (run this test under
// ThreadSanitizer) and must never touch a socket after it was closed. Control frames must stay
// within RFC 6455's 125 byte payload limit whatever the application passes.

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "glaze/net/http_server.hpp"
#include "ut/ut.hpp"

using namespace ut;

#if defined(GLZ_USING_BOOST_ASIO)
namespace asio
{
   using namespace boost::asio;
   using error_code = boost::system::error_code;
}
#endif

namespace
{
   constexpr std::string_view test_host = "127.0.0.1";

   struct frame
   {
      uint8_t opcode{};
      std::string payload{};
   };

   // Splits the unmasked frames a server sent. A trailing partial frame is ignored.
   std::vector<frame> parse_server_frames(const std::string& bytes)
   {
      std::vector<frame> frames;
      size_t i = 0;
      while (i + 2 <= bytes.size()) {
         const uint8_t opcode = uint8_t(bytes[i]) & 0x0F;
         uint64_t length = uint8_t(bytes[i + 1]) & 0x7F;
         size_t header = 2;
         if (length == 126) {
            if (i + 4 > bytes.size()) break;
            length = (uint64_t(uint8_t(bytes[i + 2])) << 8) | uint8_t(bytes[i + 3]);
            header = 4;
         }
         else if (length == 127) {
            if (i + 10 > bytes.size()) break;
            length = 0;
            for (size_t b = 0; b < 8; ++b) {
               length = (length << 8) | uint8_t(bytes[i + 2 + b]);
            }
            header = 10;
         }
         if (i + header + length > bytes.size()) break;
         frames.push_back({opcode, bytes.substr(i + header, size_t(length))});
         i += header + size_t(length);
      }
      return frames;
   }

   // A raw WebSocket client, so the test sees exactly the bytes the server writes.
   struct raw_client
   {
      asio::io_context io{};
      asio::ip::tcp::socket socket{io};
      std::string received{}; // bytes after the handshake response

      bool connect(uint16_t port)
      {
         asio::error_code ec;
         socket.connect({asio::ip::make_address(test_host), port}, ec);
         if (ec) return false;
         const std::string request =
            "GET /ws HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
         asio::write(socket, asio::buffer(request), ec);
         if (ec) return false;
         asio::streambuf buf;
         const auto handshake_size = asio::read_until(socket, buf, "\r\n\r\n", ec);
         if (ec) return false;
         const std::string all(asio::buffers_begin(buf.data()), asio::buffers_end(buf.data()));
         received = all.substr(handshake_size); // frames that arrived with the handshake
         return all.starts_with("HTTP/1.1 101 ");
      }

      void send_text(std::string_view payload)
      {
         std::string bytes;
         bytes.push_back(char(0x81)); // FIN + text
         bytes.push_back(char(0x80 | payload.size())); // masked, payload < 126 bytes
         constexpr char mask[4] = {1, 2, 3, 4};
         bytes.append(mask, 4);
         for (size_t i = 0; i < payload.size(); ++i) {
            bytes.push_back(char(payload[i] ^ mask[i % 4]));
         }
         asio::error_code ec;
         asio::write(socket, asio::buffer(bytes), ec);
      }

      // Reads until the server closes the connection or `limit` passes.
      void read_until_closed(std::chrono::seconds limit = std::chrono::seconds(10))
      {
         std::array<char, 4096> buf{};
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
         socket.close(ignored);
         io.restart();
         io.run();
      }

      // Reads until `count` complete frames have arrived (or `limit` passes).
      std::vector<frame> read_frames(size_t count, std::chrono::seconds limit = std::chrono::seconds(5))
      {
         std::array<char, 4096> buf{};
         std::function<void()> read_more = [&] {
            if (parse_server_frames(received).size() >= count) return;
            socket.async_read_some(asio::buffer(buf), [&](asio::error_code ec, std::size_t n) {
               received.append(buf.data(), n);
               if (!ec) read_more();
            });
         };
         read_more();
         io.restart();
         io.run_for(limit);
         if (!io.stopped()) {
            asio::error_code ignored;
            socket.cancel(ignored);
            io.restart();
            io.run();
         }
         return parse_server_frames(received);
      }
   };

   // Hands the server side of each new connection to the test thread.
   struct connection_slot
   {
      std::mutex mutex{};
      std::condition_variable cv{};
      std::shared_ptr<glz::websocket_connection_interface> conn{};

      void put(std::shared_ptr<glz::websocket_connection_interface> c)
      {
         {
            std::lock_guard lock(mutex);
            conn = std::move(c);
         }
         cv.notify_all();
      }

      std::shared_ptr<glz::websocket_connection_interface> take()
      {
         std::unique_lock lock(mutex);
         cv.wait_for(lock, std::chrono::seconds(5), [&] { return conn != nullptr; });
         return std::exchange(conn, nullptr);
      }
   };
}

suite websocket_concurrency = [] {
   auto io_ctx = std::make_shared<asio::io_context>();
   glz::http_server<false> server(io_ctx, [](std::error_code, std::source_location) {});

   connection_slot slot;
   std::mutex errors_mutex;
   std::vector<std::pair<const void*, std::error_code>> errors; // the connection each came from

   auto ws = std::make_shared<glz::websocket_server>();
   ws->on_open([&](auto conn, const glz::request&) { slot.put(conn); });
   // Replies are written from the server's threads, concurrently with the test's own sends.
   ws->on_message([](auto conn, std::string_view message, glz::ws_opcode) { conn->send_text(message); });
   ws->on_error([&](auto conn, std::error_code ec) {
      std::lock_guard lock(errors_mutex);
      errors.emplace_back(conn.get(), ec);
   });
   server.websocket("/ws", ws);

   server.bind(test_host, 0);
   const uint16_t port = server.port();
   server.start(4);

   "send, close and force_close from several threads at once"_test = [&] {
      constexpr int iterations = 40;
      for (int iteration = 0; iteration < iterations; ++iteration) {
         raw_client client;
         if (!client.connect(port)) {
            expect(false) << "handshake failed in iteration " << iteration;
            return;
         }
         auto conn = slot.take();
         if (!conn) {
            expect(false) << "no server connection in iteration " << iteration;
            return;
         }

         std::atomic<bool> go{false};
         const auto wait_for_go = [&] {
            while (!go.load()) std::this_thread::yield();
         };
         std::vector<std::thread> threads;
         for (int sender = 0; sender < 2; ++sender) {
            threads.emplace_back([&] {
               wait_for_go();
               for (int i = 0; i < 100; ++i) {
                  conn->send_text("payload from an application thread");
               }
            });
         }
         threads.emplace_back([&] {
            wait_for_go();
            for (int i = 0; i < 20; ++i) {
               conn->send_ping("p");
            }
            conn->close(glz::ws_close_code::normal, "closing");
         });
         threads.emplace_back([&, iteration] {
            wait_for_go();
            // Vary how far the other threads get before the socket goes away.
            std::this_thread::sleep_for(std::chrono::microseconds(50 * (iteration % 8)));
            conn->force_close();
         });
         // The peer keeps the server's threads writing replies meanwhile.
         threads.emplace_back([&] {
            wait_for_go();
            for (int i = 0; i < 20; ++i) {
               client.send_text("echo");
            }
         });

         go = true;
         for (auto& t : threads) {
            t.join();
         }
         client.read_until_closed();
         for (const auto& f : parse_server_frames(client.received)) {
            if (f.opcode >= 0x8) {
               expect(f.payload.size() <= 125u);
            }
         }
      }
      // The server is still serving
      raw_client after;
      expect(after.connect(port));
      if (auto conn = slot.take()) conn->force_close();
   };

   "a close reason longer than 123 bytes is truncated to fit the close frame"_test = [&] {
      raw_client client;
      expect(client.connect(port));
      auto conn = slot.take();
      expect(conn != nullptr);
      if (!conn) return;
      // 'é' is two bytes and straddles byte 123, so a byte cut there would leave invalid UTF-8.
      std::string reason(122, 'a');
      reason += "\xC3\xA9";
      reason += std::string(76, 'b');
      conn->close(glz::ws_close_code::going_away, reason);
      const auto frames = client.read_frames(1);
      expect(frames.size() >= 1u);
      if (frames.empty()) return;
      expect(frames[0].opcode == 0x8);
      expect(frames[0].payload.size() == 2u + 122u) << frames[0].payload.size();
      expect(frames[0].payload.substr(0, 2) == std::string("\x03\xE9", 2)); // 1001
      expect(frames[0].payload.substr(2) == std::string(122, 'a'));
   };

   "a ping or pong payload over 125 bytes is not sent and is reported"_test = [&] {
      raw_client client;
      expect(client.connect(port));
      auto conn = slot.take();
      expect(conn != nullptr);
      if (!conn) return;
      conn->send_ping(std::string(200, 'p'));
      conn->send_pong(std::string(126, 'q'));
      conn->send_ping(std::string(125, 'r')); // the largest allowed
      conn->send_text("after");
      const auto frames = client.read_frames(2);
      expect(frames.size() == 2u) << frames.size();
      if (frames.size() == 2) {
         expect(frames[0].opcode == 0x9);
         expect(frames[0].payload == std::string(125, 'r'));
         expect(frames[1].opcode == 0x1);
         expect(frames[1].payload == "after");
      }
      {
         std::lock_guard lock(errors_mutex);
         std::vector<std::error_code> reported;
         for (const auto& [source, ec] : errors) {
            if (source == conn.get()) reported.push_back(ec);
         }
         expect(reported.size() == 2u) << reported.size();
         for (const auto& ec : reported) {
            expect(ec == std::make_error_code(std::errc::message_size)) << ec.message();
         }
      }
      conn->force_close();
   };

   server.stop();
};

int main() {}
