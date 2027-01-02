// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

// A TCP socket whose blocking operations can be given a deadline, and the name lookup to go with it.
//
// asio bounds asynchronous operations with a timer, but has nothing for blocking ones. Running those
// asynchronously instead would need a thread running the socket's executor, which a client built on an
// external executor cannot count on. Here the calling thread does the waiting itself: the socket is put
// in non-blocking mode and each operation waits for it to be ready, until the deadline at the latest.

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <future>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if !defined(_WIN32)
#include <poll.h>
#include <sys/socket.h>
#endif

#include "glaze/ext/glaze_asio.hpp"

namespace glz::detail
{
   // When a request has to be over. Empty for one without a limit.
   using request_deadline = std::optional<std::chrono::steady_clock::time_point>;

   struct deadline_socket : asio::ip::tcp::socket
   {
      using base = asio::ip::tcp::socket;
      using base::base;

      // Bounds the blocking operations of an open socket, until it is called again without a deadline.
      // One that passes ends them with asio::error::timed_out. Asynchronous operations are unaffected.
      void set_deadline(const request_deadline& deadline, asio::error_code& ec)
      {
         ec = {};
         if (deadline || deadline_) {
            this->non_blocking(deadline.has_value(), ec);
         }
         if (!ec) {
            deadline_ = deadline;
         }
      }

      // Opens the socket and connects it, trying each endpoint in turn as asio::connect does, and
      // leaves it with `deadline` set.
      void connect_before(const std::vector<endpoint_type>& endpoints,
                          const std::chrono::steady_clock::time_point deadline, asio::error_code& ec)
      {
         ec = asio::error::not_found; // what asio::connect reports when there is nothing to try
         for (const auto& endpoint : endpoints) {
            asio::error_code ignored;
            this->close(ignored);
            this->open(endpoint.protocol(), ec);
            if (!ec) {
               set_deadline(deadline, ec);
            }
            if (!ec) {
               connect_one(endpoint, deadline, ec);
            }
            if (!ec || std::chrono::steady_clock::now() >= deadline) {
               return;
            }
         }
      }

      template <class MutableBufferSequence>
      std::size_t read_some(const MutableBufferSequence& buffers, asio::error_code& ec)
      {
         return transfer(false, ec, [&] { return base::read_some(buffers, ec); });
      }

      template <class MutableBufferSequence>
      std::size_t read_some(const MutableBufferSequence& buffers)
      {
         asio::error_code ec;
         const auto n = read_some(buffers, ec);
         if (ec) throw asio::system_error(ec);
         return n;
      }

      template <class ConstBufferSequence>
      std::size_t write_some(const ConstBufferSequence& buffers, asio::error_code& ec)
      {
         return transfer(true, ec, [&] { return base::write_some(buffers, ec); });
      }

      template <class ConstBufferSequence>
      std::size_t write_some(const ConstBufferSequence& buffers)
      {
         asio::error_code ec;
         const auto n = write_some(buffers, ec);
         if (ec) throw asio::system_error(ec);
         return n;
      }

     private:
      request_deadline deadline_{};

      template <class Operation>
      std::size_t transfer(const bool writing, asio::error_code& ec, Operation&& operation)
      {
         if (!deadline_) {
            return operation();
         }
         // Checked before each attempt as well as while waiting, or a peer that always has more to
         // send would never let the deadline be noticed.
         while (std::chrono::steady_clock::now() < *deadline_) {
            const std::size_t n = operation();
            if (ec != asio::error::would_block && ec != asio::error::try_again) {
               return n;
            }
            if (!wait_until_ready(writing, *deadline_, ec)) {
               return 0;
            }
         }
         ec = asio::error::timed_out;
         return 0;
      }

      void connect_one(const endpoint_type& endpoint, const std::chrono::steady_clock::time_point deadline,
                       asio::error_code& ec)
      {
         // asio's own connect waits for a non-blocking socket too, and without limit
#if defined(_WIN32)
         using length_type = int;
#else
         using length_type = socklen_t;
#endif
         if (::connect(this->native_handle(), endpoint.data(), static_cast<length_type>(endpoint.size())) == 0) {
            return;
         }
         ec = last_socket_error();
         if (ec != asio::error::in_progress && ec != asio::error::would_block && ec != asio::error::interrupted) {
            return;
         }
         if (!wait_until_ready(true, deadline, ec)) {
            return;
         }
         int outcome = 0;
         length_type size = sizeof(outcome);
         if (::getsockopt(this->native_handle(), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&outcome), &size) != 0) {
            ec = last_socket_error();
         }
         else {
            ec = asio::error_code(outcome, asio::error::get_system_category());
         }
      }

      // Waits for the socket to be readable or writable, which includes having failed. Returns false
      // with `ec` set when the deadline passes first.
      bool wait_until_ready(const bool writing, const std::chrono::steady_clock::time_point deadline,
                            asio::error_code& ec)
      {
         while (true) {
            const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
            if (left.count() <= 0) {
               ec = asio::error::timed_out;
               return false;
            }
            // A long wait is taken in steps, which keeps the count within an int
            const int step = static_cast<int>((std::min)(left, std::chrono::milliseconds{60'000}).count());
#if defined(_WIN32)
            fd_set ready;
            FD_ZERO(&ready);
            FD_SET(this->native_handle(), &ready);
            // Winsock reports a failed connect here, and not as writable
            fd_set failed = ready;
            timeval timeout{step / 1000, (step % 1000) * 1000};
            const int count = ::select(0, writing ? nullptr : &ready, writing ? &ready : nullptr,
                                       writing ? &failed : nullptr, &timeout);
#else
            pollfd entry{this->native_handle(), static_cast<short>(writing ? POLLOUT : POLLIN), 0};
            const int count = ::poll(&entry, 1, step);
#endif
            if (count > 0) {
               ec = {};
               return true;
            }
            if (count < 0) {
               ec = last_socket_error();
               if (ec != asio::error::interrupted) {
                  return false;
               }
            }
         }
      }

      static asio::error_code last_socket_error()
      {
#if defined(_WIN32)
         return asio::error_code(::WSAGetLastError(), asio::error::get_system_category());
#else
         return asio::error_code(errno, asio::error::get_system_category());
#endif
      }
   };

   // Resolves `host`, which may be an address, giving up with asio::error::timed_out at the deadline.
   //
   // The system's lookup cannot be interrupted. It gets a thread of its own, holding nothing of the
   // caller's, which is left to finish by itself when the deadline passes first.
   inline std::vector<asio::ip::tcp::endpoint> resolve_before(const std::string& host, const std::uint16_t port,
                                                              const std::chrono::steady_clock::time_point deadline,
                                                              asio::error_code& ec)
   {
      ec = {};
      asio::error_code not_an_address;
      if (const auto address = asio::ip::make_address(host, not_an_address); !not_an_address) {
         return {asio::ip::tcp::endpoint{address, port}};
      }

      using lookup_result = std::pair<std::vector<asio::ip::tcp::endpoint>, asio::error_code>;
      std::packaged_task<lookup_result()> lookup([host, port] {
         lookup_result result;
         asio::io_context context;
         asio::ip::tcp::resolver resolver(context);
         for (const auto& entry : resolver.resolve(host, std::to_string(port), result.second)) {
            result.first.push_back(entry.endpoint());
         }
         return result;
      });
      auto pending = lookup.get_future();
      std::thread(std::move(lookup)).detach();

      if (pending.wait_until(deadline) != std::future_status::ready) {
         ec = asio::error::timed_out;
         return {};
      }
      auto result = pending.get();
      ec = result.second;
      return std::move(result.first);
   }
}
