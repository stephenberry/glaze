#include <chrono>
#include <filesystem>
#include <future>
#include <string>
#include <string_view>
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

using namespace ut;
using namespace std::chrono_literals;

std::string read_response(asio::local::stream_protocol::socket& socket)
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

std::string send_raw(const std::string& path, const std::string& request)
{
   asio::io_context io_ctx;
   asio::local::stream_protocol::socket socket(io_ctx);
   asio::local::stream_protocol::endpoint endpoint(path);
   asio::error_code ec;
   socket.connect(endpoint, ec);
   if (ec) {
      return "";
   }
   asio::write(socket, asio::buffer(request.data(), request.size()));
   return read_response(socket);
}

#ifdef GLZ_HAS_UNIX_SOCKETS
suite unix_http_server_suite = [] {
   const std::string test_path = "./test_http_unix_socket";
   std::filesystem::remove(test_path);

   auto io_ctx = std::make_shared<asio::io_context>();
   glz::unix_http_server server(io_ctx);
   server.get("/simple", [](const glz::request&, glz::response& response) { response.body("ok"); });

   server.bind(test_path);
   server.start(0);

   std::thread server_thr([&] { io_ctx->run(); });

   "simple request is accepted with 200 ok"_test = [&] {
      std::string payload =
         "GET /simple HTTP/1.1\r\n"
         "Host: example.com\r\n"
         "Connection: close\r\n"
         "\r\n";

      std::future<std::string> f = std::async(std::launch::async, [&] { return send_raw(test_path, payload); });

      std::string response;
      if (f.wait_for(5s) == std::future_status::ready) {
         response = f.get();
      }

      expect(response.contains("HTTP/1.1 200")) << "Expected 200 for simple request";
   };

   server.stop();
   io_ctx->stop();
   if (server_thr.joinable()) server_thr.join();
};
#endif

int main() { return 0; }
