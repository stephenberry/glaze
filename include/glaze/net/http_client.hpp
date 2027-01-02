// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <concepts>
#include <cstdlib>
#include <expected>
#include <functional>
#include <future>
#include <glaze/glaze.hpp>
#include <iostream>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <shared_mutex>
#include <source_location>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <vector>

#include "glaze/ext/glaze_asio.hpp"
#include "glaze/net/deadline_socket.hpp"
#include "glaze/net/http_headers.hpp"
#include "glaze/net/http_router.hpp"
#include "glaze/net/ssl.hpp"
#include "glaze/util/env.hpp"
#include "glaze/util/itoa.hpp"
#include "glaze/util/key_transformers.hpp"

namespace glz
{
   inline int strncasecmp(const char* s1, const char* s2, size_t n)
   {
      for (size_t i = 0; i < n; ++i) {
         unsigned char c1 = static_cast<unsigned char>(s1[i]);
         unsigned char c2 = static_cast<unsigned char>(s2[i]);
         if (c1 == '\0' || c2 == '\0') {
            return c1 - c2;
         }
         int diff = std::tolower(c1) - std::tolower(c2);
         if (diff != 0) {
            return diff;
         }
      }
      return 0;
   }

   // Streaming strategy options
   enum class stream_read_strategy {
      bulk_transfer, // Deliver larger chunks, better throughput (default)
      immediate_delivery // Deliver smaller chunks immediately, lower latency
   };

   struct url_parts
   {
      std::string protocol;
      std::string host; // an IPv6 literal is held bare, without its brackets
      uint16_t port;
      std::string path;
   };

   namespace detail
   {
      // Writes a url_parts host as it appears in a URI or a Host field: an IPv6 literal, the
      // only host form containing a colon, goes back inside the brackets parse_url removed
      // (RFC 3986 3.2.2, RFC 9110 7.2).
      inline void append_uri_host(std::string& out, std::string_view host)
      {
         if (host.find(':') != std::string_view::npos) {
            out.push_back('[');
            out.append(host);
            out.push_back(']');
         }
         else {
            out.append(host);
         }
      }
   }

   // Socket type aliases for HTTP client
   using tcp_socket = detail::deadline_socket;
#ifdef GLZ_ENABLE_SSL
   using socket_variant = std::variant<std::shared_ptr<tcp_socket>, std::shared_ptr<ssl_socket>>;
#else
   using socket_variant = std::variant<std::shared_ptr<tcp_socket>>;
#endif

   // HTTP client error codes
   enum class http_client_error {
      success = 0,
      response_too_large, // Response body exceeds max_response_body_size
      unframed_response, // Response Content-Length is malformed or repeats with conflicting values
      too_many_redirects, // Redirect chain exceeded max_redirects()
      invalid_redirect, // A 3xx response's Location is missing, empty, or not resolvable to an HTTP(S) target
      response_headers_too_large, // Response header section or chunk-size line exceeds max_response_header_size
   };

   // HTTP client error category for std::error_code integration
   class http_client_error_category : public std::error_category
   {
     public:
      const char* name() const noexcept override { return "glaze.http_client"; }

      std::string message(int ev) const override
      {
         switch (static_cast<http_client_error>(ev)) {
         case http_client_error::success:
            return "Success";
         case http_client_error::response_too_large:
            return "Response body size exceeds configured maximum";
         case http_client_error::unframed_response:
            return "Response Content-Length is malformed or repeats with conflicting values";
         case http_client_error::too_many_redirects:
            return "Redirect chain exceeded the configured maximum";
         case http_client_error::invalid_redirect:
            return "Redirect response has a missing or unusable Location";
         case http_client_error::response_headers_too_large:
            return "Response header section or chunk-size line exceeds configured maximum";
         default:
            return "Unknown HTTP client error";
         }
      }
   };

   inline const http_client_error_category& get_http_client_error_category() noexcept
   {
      static http_client_error_category instance;
      return instance;
   }

   inline std::error_code make_error_code(http_client_error e) noexcept
   {
      return {static_cast<int>(e), get_http_client_error_category()};
   }
} // namespace glz

template <>
struct std::is_error_code_enum<glz::http_client_error> : std::true_type
{};

namespace glz
{
   namespace detail
   {
      // Helper to check if a socket variant is open
      inline bool socket_is_open(const socket_variant& v)
      {
         return std::visit(
            [](const auto& sock) {
               if (!sock) return false;
               if constexpr (requires { sock->next_layer(); }) {
                  return sock->next_layer().is_open();
               }
               else {
                  return sock->is_open();
               }
            },
            v);
      }

      // Active liveness check for a pooled TCP socket: peek 1 byte. Returns false if the
      // peer has already closed (FIN seen, RST surfaces as a recv error) or anything else
      // would make the socket unusable. Returns true only when the socket is healthy and
      // idle (no data pending), which is the only state where a kept-alive connection
      // should be reused.
      //
      // Caller contracts:
      //   1. Plain TCP sockets only. SSL sockets are NOT a fit here: a TCP-layer peek
      //      only sees ciphertext, OpenSSL may have already pulled the server's
      //      close_notify into its internal read buffer (so peek returns would_block
      //      even though the connection is dead), and any byte we'd see at the TCP
      //      layer is an encrypted record we can't decode. acquire() bypasses this
      //      function for SSL sockets and relies on timestamp eviction plus the
      //      transparent-retry path instead.
      //   2. A return value of false means "do not reuse this socket"; the caller is
      //      expected to discard (close) it. We make a best-effort attempt to restore
      //      the original blocking-mode flag before any false return, but if either
      //      toggle or restore fails the socket may be left in an unspecified blocking
      //      state, so retaining it for a sync read/write would be a footgun.
      inline bool tcp_socket_is_pooled_alive(asio::ip::tcp::socket& tcp_sock)
      {
         if (!tcp_sock.is_open()) return false;

         asio::error_code ec;
         const bool was_non_blocking = tcp_sock.non_blocking();
         tcp_sock.non_blocking(true, ec);
         if (ec) {
            // Toggle failed. The state may or may not have changed; attempt to restore
            // it so the caller's invariants are preserved if they decide not to close
            // the socket. The "discard on false" contract still applies.
            asio::error_code restore_ec;
            tcp_sock.non_blocking(was_non_blocking, restore_ec);
            return false;
         }

         char buf;
         const std::size_t n = tcp_sock.receive(asio::buffer(&buf, 1), asio::ip::tcp::socket::message_peek, ec);

         asio::error_code restore_ec;
         tcp_sock.non_blocking(was_non_blocking, restore_ec);
         if (restore_ec) {
            // Failed to restore blocking mode; the socket is now unusable for the sync
            // code paths. Caller must discard.
            return false;
         }

         if (ec == asio::error::would_block || ec == asio::error::try_again) {
            return true; // healthy idle: nothing pending
         }
         if (ec) {
            return false; // any other error means the socket is unusable
         }
         if (n == 0) {
            return false; // peer sent FIN
         }
         // Unexpected bytes on an idle pooled connection (most often a TLS close_notify
         // alert at the TCP layer, occasionally an unsolicited 408 Request Timeout from
         // servers that emit one before closing per RFC 7230 §6.5). Don't reuse.
         return false;
      }

      // Assemble the HTTP/1.1 request line + headers + body into a single contiguous
      // buffer once, so the async chain (and retry) can share it without re-copying the
      // body or re-iterating the headers map. For large idempotent PUT bodies this is
      // the difference between O(1) and O(N) body copies per request through the chain.
      inline std::string build_http_request_bytes(const std::string& method, const url_parts& url, bool use_https,
                                                  const std::string& body, const glz::http_headers& headers)
      {
         const bool is_default_port = (!use_https && url.port == 80) || (use_https && url.port == 443);

         // This builder owns the single Host and Connection field on the wire, the
         // same way it owns the body framing below. A caller's value replaces the
         // writer's default instead of riding alongside it, and only the first
         // usable one is kept: RFC 9112 3.2 admits exactly one Host, and a second
         // one lets an intermediary and the origin resolve the same request to
         // different authorities (request smuggling) - glaze's own server answers a
         // repeat with 400. Connection is likewise reduced to one field, since a
         // "close" and a "keep-alive" on the same message leave each hop to pick a
         // different connection lifetime. glz::http_headers keeps repeats, so a
         // single lookup would not have caught the second one.
         //
         // A field carrying CR or LF is not usable, because the loop below drops it
         // rather than write a split message. Taking one here would suppress the
         // writer's default and send an HTTP/1.1 request with no Host at all.
         const std::string* caller_host = nullptr;
         const std::string* caller_connection = nullptr;
         for (const auto& [name, value] : headers) {
            if (header_field_has_crlf(name, value)) [[unlikely]] {
               continue;
            }
            if (glz::striequal(name, "host")) {
               if (!caller_host) {
                  caller_host = &value;
               }
            }
            else if (glz::striequal(name, "connection")) {
               if (!caller_connection) {
                  caller_connection = &value;
               }
            }
         }

         std::string request_str;
         request_str.reserve(512 + body.size());
         request_str.append(method);
         request_str.append(" ");
         request_str.append(url.path);
         request_str.append(" HTTP/1.1\r\n");
         // RFC 9112 5: a user agent SHOULD generate Host as the first field after
         // the request-line, so a caller's value is written in this slot rather
         // than wherever it happened to sit among their headers.
         request_str.append("Host: ");
         if (caller_host) {
            request_str.append(*caller_host);
         }
         else {
            detail::append_uri_host(request_str, url.host);
            if (!is_default_port) {
               // A uint16_t port is at most 5 digits; pad so the sizing does not depend on itoa internals
               char port_buf[8];
               auto* end = glz::to_chars(port_buf, url.port);
               request_str.push_back(':');
               request_str.append(port_buf, static_cast<size_t>(end - port_buf));
            }
         }
         request_str.append("\r\n");
         request_str.append("Connection: ");
         request_str.append(caller_connection ? std::string_view{*caller_connection} : "keep-alive");
         request_str.append("\r\n");
         // RFC 9110 8.6: a user agent SHOULD send Content-Length when the method
         // anticipates content, even for an empty body - origin servers and proxies
         // commonly answer a bodyless POST with 411 Length Required. Since a caller's
         // own Content-Length is dropped below, omitting it here would leave them no
         // way to frame an empty POST at all. For a method that anticipates no
         // content, no field is the unambiguous encoding of an empty body
         // (RFC 9112 6), so adding one would only invite a body where none belongs.
         const bool anticipates_content = method == "POST" || method == "PUT" || method == "PATCH";
         if (!body.empty() || anticipates_content) {
            request_str.append("Content-Length: ");
            request_str.append(std::to_string(body.size()));
            request_str.append("\r\n");
         }
         for (const auto& [name, value] : headers) {
            if (header_field_has_crlf(name, value)) [[unlikely]] {
               continue;
            }
            // This builder owns the body framing: it has already written the
            // Content-Length that matches the body it is about to append. A
            // caller-supplied Content-Length or Transfer-Encoding would ride
            // alongside it as a second, contradicting frame - and unlike the
            // response side there is no correct value to keep, because the body
            // length is whatever this function writes. Drop them rather than
            // emit a request no two recipients would parse the same way
            // (RFC 9112 6.3, request smuggling). glz::http_headers keeps
            // repeats, so a single lookup would not have caught the second one.
            if (header_field_frames_body(name)) [[unlikely]] {
               continue;
            }
            // Host and Connection were resolved above and written once; whatever
            // the caller supplied is already on the wire (or was rejected there),
            // so every field of either name is skipped here.
            if (glz::striequal(name, "host") || glz::striequal(name, "connection")) {
               continue;
            }
            request_str.append(name);
            request_str.append(": ");
            request_str.append(value);
            request_str.append("\r\n");
         }
         request_str.append("\r\n");
         request_str.append(body);
         return request_str;
      }

      // RFC 9110 6.4.1: a reply to HEAD, and any 1xx, 204 or 304, never carries a body,
      // whatever it frames. A Content-Length on a HEAD reply or a 304 states the length the
      // equivalent GET would have had, so framing the body by it would wait for bytes that
      // are never coming.
      [[nodiscard]] constexpr bool response_carries_no_body(bool head_request, int status_code) noexcept
      {
         return head_request || status_code / 100 == 1 || status_code == 204 || status_code == 304;
      }

      // RFC 9110 15.2: a client must accept any number of interim (1xx) responses ahead of
      // the final one, even ones it did not ask for such as 103 Early Hints, and discard
      // them. 101 Switching Protocols is the exception: it is final, and what follows it on
      // the connection is no longer HTTP, so the connection is never reused.
      [[nodiscard]] constexpr bool is_interim_status(int status_code) noexcept
      {
         return status_code / 100 == 1 && status_code != 101;
      }

      // A server that never stops sending interim responses would hold the request open
      // forever, so every read path refuses the reply as a protocol error after this many.
      // Real servers send one or two (100 Continue, 103 Early Hints).
      inline constexpr size_t max_interim_responses = 16;

      // Reading what frames a response: its head, chunk-size lines and trailer section, whose length
      // only the server decides. asio::read_until bounds what it buffers only by the streambuf's own
      // max_size, and the streambuf also holds the body, so the header limit is applied here
      // instead: the search stops once `limit` bytes (0 = unlimited) hold no terminator.

      // Searches the bytes buffered so far for `terminator`. Returns the size through its end, or 0
      // while it is missing. `scanned` carries how far earlier calls searched, so each byte is
      // examined about once. Sets `ec` when that size exceeds `limit` (response_headers_too_large),
      // or when the streambuf is full without a terminator (asio::error::not_found, as read_until
      // reports it).
      [[nodiscard]] inline size_t find_terminator(const asio::streambuf& buffer, std::string_view terminator,
                                                  size_t limit, size_t& scanned, asio::error_code& ec)
      {
         const std::string_view data{static_cast<const char*>(buffer.data().data()), buffer.size()};
         if (const auto pos = data.find(terminator, scanned); pos != std::string_view::npos) {
            const size_t size = pos + terminator.size();
            if (limit > 0 && size > limit) {
               ec = make_error_code(http_client_error::response_headers_too_large);
               return 0;
            }
            return size;
         }
         // The terminator may straddle what has arrived and what is still to come.
         scanned = data.size() >= terminator.size() ? data.size() - (terminator.size() - 1) : 0;
         if (limit > 0 && data.size() >= limit) {
            ec = make_error_code(http_client_error::response_headers_too_large);
         }
         else if (buffer.size() >= buffer.max_size()) {
            ec = asio::error::not_found;
         }
         return 0;
      }

      // How much to read next: a read_until-sized step, never past the streambuf's max_size.
      [[nodiscard]] inline size_t bounded_read_size(const asio::streambuf& buffer) noexcept
      {
         return (std::min)(size_t{64 * 1024}, buffer.max_size() - buffer.size());
      }

      // read_until bounded by `limit`. Returns the size through the end of `terminator`, or 0 with
      // `ec` set. Bytes past it stay in `buffer`.
      template <class Stream>
      size_t bounded_read_until(Stream& stream, asio::streambuf& buffer, std::string_view terminator, size_t limit,
                                asio::error_code& ec)
      {
         ec = {};
         size_t scanned = 0;
         while (true) {
            const size_t size = find_terminator(buffer, terminator, limit, scanned, ec);
            if (size > 0 || ec) {
               return size;
            }
            const size_t n = stream.read_some(buffer.prepare(bounded_read_size(buffer)), ec);
            buffer.commit(n);
            if (ec) {
               return 0;
            }
         }
      }

      template <class Stream, class Handler>
      void async_bounded_read_until_step(Stream& stream, asio::streambuf& buffer, std::string_view terminator,
                                         size_t limit, size_t scanned, Handler&& handler, bool initiating)
      {
         // Every step completes where the handler does, as the steps of asio's composed operations do
         const auto executor = asio::get_associated_executor(handler, stream.get_executor());
         asio::error_code ec;
         const size_t size = find_terminator(buffer, terminator, limit, scanned, ec);
         if (size > 0 || ec) {
            if (initiating) {
               // A completion handler never runs inside the call that started the operation,
               // as with asio's own operations, even when the terminator was already buffered.
               asio::post(stream.get_executor(),
                          asio::bind_executor(executor, [handler = std::forward<Handler>(handler), ec, size]() mutable {
                             handler(ec, size);
                          }));
            }
            else {
               handler(ec, size);
            }
            return;
         }
         stream.async_read_some(
            buffer.prepare(bounded_read_size(buffer)),
            asio::bind_executor(
               executor, [&stream, &buffer, terminator, limit, scanned, handler = std::forward<Handler>(handler)](
                            asio::error_code read_ec, std::size_t n) mutable {
                  buffer.commit(n);
                  if (read_ec) {
                     handler(read_ec, std::size_t{0});
                     return;
                  }
                  async_bounded_read_until_step(stream, buffer, terminator, limit, scanned, std::move(handler), false);
               }));
      }

      // async_read_until bounded by `limit`. The handler receives (error_code, size through the end
      // of `terminator`). `stream`, `buffer` and what `terminator` views must outlive the operation;
      // callers keep the first two alive through the handler's captures.
      template <class Stream, class Handler>
      void async_bounded_read_until(Stream& stream, asio::streambuf& buffer, std::string_view terminator, size_t limit,
                                    Handler&& handler)
      {
         async_bounded_read_until_step(stream, buffer, terminator, limit, 0, std::forward<Handler>(handler), true);
      }

      // Whether the server ends the connection after this response, so the socket must not
      // go back to the pool. RFC 9112 9.3: before HTTP/1.1 the connection closed after each
      // response unless the reply opted back in, so the absence of a signal means opposite
      // things either side of that line. After 101 the connection no longer speaks HTTP.
      [[nodiscard]] inline bool response_ends_connection(const HttpStatusLine& status, const glz::http_headers& headers)
      {
         if (status.status_code == 101) {
            return true;
         }
         return status.version == "1.0" ? !headers.contains_token("connection", "keep-alive")
                                        : headers.contains_token("connection", "close");
      }

      // Whether `incoming` more bytes would take a body of `received` bytes past `limit`, where 0 is no
      // limit. The peer chooses `incoming`, so it is never added to: the sum could wrap past the limit.
      [[nodiscard]] constexpr bool exceeds_body_limit(size_t received, size_t incoming, size_t limit) noexcept
      {
         return limit > 0 && (received > limit || incoming > limit - received);
      }

      // Moves one chunk's data from the front of `buffer`, which holds all of it and the CRLF after it,
      // onto `body`. False if that CRLF is missing (RFC 9112 7.1): the chunk-size and the data then
      // disagree, and where the next chunk starts is not known.
      [[nodiscard]] inline bool take_chunk(asio::streambuf& buffer, size_t chunk_size, std::string& body)
      {
         const std::string_view chunk{static_cast<const char*>(buffer.data().data()), chunk_size + 2};
         if (!chunk.ends_with("\r\n")) {
            return false;
         }
         body.append(chunk.data(), chunk_size);
         buffer.consume(chunk.size());
         return true;
      }

      // Outcome of reading the Content-Length of a response. `absent` and
      // `unframed` are distinct because they lead to different reads: no
      // Content-Length at all is a legitimate response whose body runs to the end
      // of the connection, whereas one we cannot resolve to a single length has to
      // fail the request.
      enum struct content_length_state { absent, present, unframed };

      struct parsed_content_length
      {
         content_length_state state{content_length_state::absent};
         size_t value{};
      };

      // RFC 9112 6.3: a response whose Content-Length fields disagree has no
      // recoverable body length. Picking one - first or last - lets a proxy that
      // picked the other resume framing at a different offset, so the bytes this
      // client reads as the start of the next response are chosen by whoever
      // supplied the second field (response smuggling). Repeats that resolve to the
      // same length are unambiguous and tolerated, in the same spirit as the
      // server's rule for a request - though the server compares the raw field
      // text, so it rejects the "3" and "03" pair this accepts. Both readings frame
      // the body identically; only the strictness differs.
      //
      // A value that is not a bare decimal is rejected for the same reason: it
      // resolves to no length at all, and defaulting it to zero would leave a real
      // body sitting in the socket to be read as the next response.
      [[nodiscard]] inline parsed_content_length read_content_length(const glz::http_headers& headers)
      {
         // RFC 9112 6.3: Transfer-Encoding overrides Content-Length, so a chunked
         // response is framed by the chunk sizes and its Content-Length is never
         // consulted. A field this client will not use must not be able to fail the
         // request either - the framing is already unambiguous without it. Reporting
         // `absent` says exactly that: there is no Content-Length framing to apply,
         // whether or not such a field was sent.
         //
         // This also keeps the two framings from ever being weighed against each
         // other. Whether a Content-Length parses cannot change how a chunked body
         // is read, so the order these are evaluated in stops mattering.
         if (headers.contains_token("Transfer-Encoding", "chunked")) {
            return {content_length_state::absent, 0};
         }

         parsed_content_length result{};

         for (const auto field_value : headers.values("Content-Length")) {
            size_t length{};
            const char* const first = field_value.data();
            const char* const last = first + field_value.size();
            const auto [stopped_at, ec] = std::from_chars(first, last, length);
            if (ec != std::errc{} || stopped_at != last) {
               return {content_length_state::unframed, 0};
            }

            if (result.state == content_length_state::absent) {
               result = {content_length_state::present, length};
            }
            else if (result.value != length) {
               return {content_length_state::unframed, 0};
            }
         }

         return result;
      }

      // RFC 9112 7.1:
      // chunk      = chunk-size [ chunk-ext ] CRLF
      // chunk-size = 1*HEXDIG
      // chunk-ext  = *( BWS ";" BWS chunk-ext-name [ BWS "=" BWS chunk-ext-val ] )
      //
      // Chunk-size is followed by optional extensions from the first ";". A
      // control character in an extension is refused: a recipient that ends
      // lines at a bare LF reads another size.
      [[nodiscard]] inline std::optional<size_t> parse_chunk_size(std::string_view line) noexcept
      {
         if (const auto extensions_start = line.find(';'); extensions_start != std::string_view::npos) {
            const auto is_ctl = [](const unsigned char c) { return (c < 0x20 && c != '\t') || c == 0x7f; };
            if (std::ranges::any_of(line.substr(extensions_start), is_ctl)) {
               return std::nullopt;
            }
            line = line.substr(0, extensions_start);
         }
         if (const auto size_end = line.find_last_not_of(" \t"); size_end != std::string_view::npos) {
            line = line.substr(0, size_end + 1);
         }

         size_t size{};
         const char* first = line.data();
         const char* last = first + line.size();
         const auto [stopped_at, ec] = std::from_chars(first, last, size, 16);
         if (ec != std::errc{} || stopped_at != last) {
            return std::nullopt;
         }
         return size;
      }

      // Sets the Content-Type header to application/json if the Content-Type
      // header is not already set.
      inline glz::http_headers with_json_content_type(glz::http_headers headers)
      {
         if (!headers.contains("Content-Type")) {
            headers.add("Content-Type", "application/json");
         }
         return headers;
      }

      // Whether the connection a response arrived on can serve another request, once the response has
      // been read to its framed end and consumed from `buffer`. That leaves the socket at the start of
      // whatever the server sends next, unless something is still buffered: the peer then sent more
      // than it framed, and the rest of it may still be on its way, to be read as the head of the next
      // response. A response that asked for a close is single-use however cleanly it ended.
      [[nodiscard]] inline bool connection_is_reusable(bool peer_will_close, const asio::streambuf& buffer) noexcept
      {
         return !peer_will_close && buffer.size() == 0;
      }

      // Bounds the blocking operations on a connection, a TLS shutdown included, or with no deadline
      // makes them wait as long as it takes again.
      inline void set_socket_deadline(socket_variant& v, const request_deadline& deadline, asio::error_code& ec)
      {
         std::visit(
            [&](auto& sock) {
               if constexpr (requires { sock->next_layer(); }) {
                  sock->next_layer().set_deadline(deadline, ec);
               }
               else {
                  sock->set_deadline(deadline, ec);
               }
            },
            v);
      }

      // Helper to close a socket variant with optional SSL shutdown
      // graceful_shutdown: if true, performs SSL shutdown before closing (recommended for proper TLS termination)
      inline void close_socket(socket_variant& v, bool graceful_shutdown = true)
      {
         std::visit(
            [graceful_shutdown](auto& sock) {
               if (!sock) return;
               asio::error_code ec;
               if constexpr (requires { sock->next_layer(); }) {
                  // SSL socket - perform graceful shutdown if requested
                  if (graceful_shutdown && sock->next_layer().is_open()) {
                     // Perform SSL shutdown to send close_notify alert
                     // This is best-effort - we ignore errors since we're closing anyway
                     // It also waits for the peer's close_notify, for no longer than the
                     // socket's deadline when it has one
                     sock->shutdown(ec);
                  }
                  sock->next_layer().close(ec);
               }
               else {
                  sock->close(ec);
               }
               (void)ec; // Errors during close are intentionally ignored
            },
            v);
      }
   }

   inline std::expected<url_parts, std::error_code> parse_url(std::string_view url)
   {
      // Check minimum length
      if (url.size() < 8) { // Minimum for "http://" + 1 char host
         return std::unexpected(std::make_error_code(std::errc::invalid_argument));
      }

      // Check for control characters to prevent CRLF injection
      for (unsigned char c : url) {
         if (c < 32 || c == 127) {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
         }
      }

      // Find protocol
      size_t protocol_end = url.find("://");
      if (protocol_end == std::string_view::npos) {
         return std::unexpected(std::make_error_code(std::errc::invalid_argument));
      }

      std::string protocol(url.substr(0, protocol_end));
      if (protocol != "http" && protocol != "https" && protocol != "ws" && protocol != "wss") {
         return std::unexpected(std::make_error_code(std::errc::invalid_argument));
      }

      // Process host, port and path
      size_t host_start = protocol_end + 3;
      if (host_start >= url.size()) {
         return std::unexpected(std::make_error_code(std::errc::invalid_argument));
      }

      std::string host;
      std::string port_str;
      std::string path = "/";

      // The host ends where the port or path begins. An IPv6 literal is bracketed, since its
      // colons would otherwise read as the port separator (RFC 3986 3.2.2); it is stored bare,
      // the form a resolver takes, and bracketed again wherever it is written into a message.
      size_t host_end{};
      if (url[host_start] == '[') {
         const size_t close = url.find(']', host_start + 1);
         if (close == std::string_view::npos) {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
         }
         host = std::string(url.substr(host_start + 1, close - host_start - 1));
         asio::error_code address_ec;
         (void)asio::ip::make_address_v6(host, address_ec);
         if (host.empty() || address_ec) {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
         }
         host_end = close + 1;
         if (host_end == url.size()) {
            host_end = std::string_view::npos;
         }
         else if (url[host_end] != ':' && url[host_end] != '/') {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
         }
      }
      else {
         host_end = url.find_first_of("/:", host_start);
         host = std::string(url.substr(
            host_start, host_end == std::string_view::npos ? std::string_view::npos : host_end - host_start));
         if (host.find_first_of("[]") != std::string::npos) {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
         }
      }

      if (host_end == std::string_view::npos) {
         // host only: the path stays "/"
      }
      else if (url[host_end] == ':') {
         size_t port_start = host_end + 1;
         size_t port_end = url.find('/', port_start);

         if (port_end == std::string_view::npos) {
            port_str = std::string(url.substr(port_start));
         }
         else {
            port_str = std::string(url.substr(port_start, port_end - port_start));
            path = std::string(url.substr(port_end));
         }

         if (!port_str.empty() &&
             !std::all_of(port_str.begin(), port_str.end(), [](unsigned char c) { return std::isdigit(c); })) {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
         }
      }
      else if (url[host_end] == '/') {
         path = std::string(url.substr(host_end));
      }

      if (host.empty() || host.find('/') != std::string::npos) {
         return std::unexpected(std::make_error_code(std::errc::invalid_argument));
      }

      uint16_t port = 0;
      if (port_str.empty()) {
         port = (protocol == "https" || protocol == "wss") ? 443 : 80;
      }
      else {
         try {
            long port_long = std::stol(port_str);
            if (port_long <= 0 || port_long > 65535) {
               return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            port = static_cast<uint16_t>(port_long);
         }
         catch (const std::exception&) {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
         }
      }

      return url_parts{std::move(protocol), std::move(host), port, std::move(path)};
   }

   namespace detail
   {
      // RFC 3986 5.2.4: collapse the "." and ".." segments of an absolute path, so a
      // Location of "../v2/thing" becomes a request-target the next server can route rather
      // than one it answers with 400. Any query string must already be split off by the
      // caller.
      inline std::string remove_dot_segments(std::string_view path)
      {
         std::string output;
         output.reserve(path.size());

         while (!path.empty()) {
            if (path.starts_with("../")) {
               path.remove_prefix(3);
            }
            else if (path.starts_with("./")) {
               path.remove_prefix(2);
            }
            else if (path.starts_with("/./")) {
               path.remove_prefix(2); // leaves the "/" as the start of the next segment
            }
            else if (path == "/.") {
               // Steps 2B and 2C replace the prefix with "/", so the trailing slash
               // survives into the output: "/a/b/." resolves to "/a/b/", not "/a/b".
               path.remove_suffix(1);
            }
            else if (path.starts_with("/../") || path == "/..") {
               if (path.size() == 3) {
                  path.remove_suffix(2);
               }
               else {
                  path.remove_prefix(3);
               }
               // Walking above the root is not an error: RFC 3986 5.4.2 resolves it by
               // discarding the extra step rather than rejecting the reference.
               if (auto slash = output.rfind('/'); slash != std::string::npos) {
                  output.resize(slash);
               }
               else {
                  output.clear();
               }
            }
            else if (path == "." || path == "..") {
               path = {};
            }
            else {
               // Move one segment - the leading "/" plus everything up to the next "/" - across.
               const size_t next = path.find('/', path.starts_with("/") ? 1 : 0);
               const size_t count = (next == std::string_view::npos) ? path.size() : next;
               output.append(path.substr(0, count));
               path.remove_prefix(count);
            }
         }

         return output.empty() ? std::string{"/"} : output;
      }
   }

   // RFC 3986 5.2/5.3: resolve a Location field against the URL the response came from.
   // Location is allowed to be an absolute URL, scheme-relative ("//host/path"),
   // root-relative ("/path"), a query-only reference ("?page=2"), or a relative reference
   // ("thing"), and servers send all of these in practice.
   inline std::expected<url_parts, std::error_code> resolve_redirect_url(const url_parts& base,
                                                                         std::string_view location)
   {
      // A fragment identifies a part of the retrieved representation and never travels on
      // the wire, so it is dropped before the reference is resolved (RFC 9110 10.2.2).
      if (const auto hash = location.find('#'); hash != std::string_view::npos) {
         location = location.substr(0, hash);
      }
      if (location.empty()) {
         return std::unexpected(make_error_code(http_client_error::invalid_redirect));
      }

      // An absolute reference starts with "scheme://", but "/r?to=http://elsewhere" does
      // not: the "://" only means a scheme when nothing else comes first.
      const size_t scheme_end = location.find("://");
      const bool is_absolute = scheme_end != std::string_view::npos && scheme_end == location.find_first_of(":/?");

      // Seeded with the failure every branch below would otherwise have to spell out, so
      // no branch can leave a half-formed url_parts behind.
      std::expected<url_parts, std::error_code> resolved =
         std::unexpected(make_error_code(http_client_error::invalid_redirect));
      if (is_absolute) {
         // A scheme is case-insensitive (RFC 3986 3.1) but parse_url matches it literally,
         // so a "HTTPS://..." Location is normalized rather than rejected.
         std::string absolute{location};
         for (size_t i = 0; i < scheme_end; ++i) {
            absolute[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(absolute[i])));
         }
         resolved = parse_url(absolute);
      }
      else if (location.starts_with("//")) {
         resolved = parse_url(base.protocol + ":" + std::string(location));
      }
      else {
         // Same origin; only the target within it changes.
         std::string_view reference_path = location;
         std::string_view reference_query;
         if (const auto question = reference_path.find('?'); question != std::string_view::npos) {
            reference_query = reference_path.substr(question);
            reference_path = reference_path.substr(0, question);
         }

         const std::string_view base_path = split_target(base.path).path;

         std::string merged;
         if (reference_path.empty()) {
            // A query-only reference keeps the base path whole rather than merging
            // against its parent directory (RFC 3986 5.2.2).
            merged = std::string(base_path);
         }
         else if (reference_path.starts_with('/')) {
            merged = std::string(reference_path);
         }
         else {
            const auto last_slash = base_path.rfind('/');
            merged = (last_slash == std::string_view::npos) ? std::string{"/"}
                                                            : std::string(base_path.substr(0, last_slash + 1));
            merged.append(reference_path);
         }

         std::string path = detail::remove_dot_segments(merged);
         path.append(reference_query);
         resolved = url_parts{base.protocol, base.host, base.port, std::move(path)};
      }

      if (!resolved) {
         return std::unexpected(make_error_code(http_client_error::invalid_redirect));
      }
      // ws/wss parse as URLs but name a different protocol; an HTTP response cannot
      // redirect a request onto one.
      if (resolved->protocol != "http" && resolved->protocol != "https") {
         return std::unexpected(make_error_code(http_client_error::invalid_redirect));
      }
      // The path goes straight into the next request line and the host into its Host
      // field, and both of them came from the server rather than the caller. A CTL in
      // either would split the message itself (CWE-113), and a space in a host resolves
      // to nothing a name lookup could use, so neither is a target worth sending.
      const auto has_control = [](std::string_view field) {
         return std::ranges::any_of(field, [](unsigned char c) { return c < 0x20 || c == 0x7f; });
      };
      if (has_control(resolved->path) || has_control(resolved->host) || resolved->host.find(' ') != std::string::npos) {
         return std::unexpected(make_error_code(http_client_error::invalid_redirect));
      }

      // A space is not legal in a URI (RFC 3986 2) and would split the request line into a
      // different request than the one intended, but servers do emit unencoded spaces and
      // every other user agent percent-encodes rather than abandon the hop over it.
      if (resolved->path.find(' ') != std::string::npos) {
         std::string encoded;
         encoded.reserve(resolved->path.size() + 16);
         for (const char c : resolved->path) {
            if (c == ' ') {
               encoded.append("%20");
            }
            else {
               encoded.push_back(c);
            }
         }
         resolved->path = std::move(encoded);
      }

      return resolved;
   }

   // 300 (Multiple Choices) names no single target to follow and 305 (Use Proxy) was
   // deprecated for being unsafe to act on; 304 is not a redirect at all.
   inline bool is_redirect_status(int status_code) noexcept
   {
      return status_code == 301 || status_code == 302 || status_code == 303 || status_code == 307 || status_code == 308;
   }

   namespace detail
   {
      // The request as it stands at one point in a redirect chain. Both the sync and async
      // paths carry one of these so the hop rules below are written once.
      struct redirect_request
      {
         std::string method;
         url_parts url;
         std::string body;
         glz::http_headers headers;
         size_t hops = 0;
      };

      // Rewrite `request` into the follow-up the 3xx response asks for, or say why the hop
      // cannot be taken. The hop limit lives here rather than in each caller so the sync
      // and async paths cannot drift apart on what counts as a hop.
      inline std::expected<void, std::error_code> apply_redirect(const response& resp, redirect_request& request,
                                                                 size_t max_hops)
      {
         if (request.hops >= max_hops) {
            return std::unexpected(make_error_code(http_client_error::too_many_redirects));
         }

         const auto location = resp.response_headers.first_value("Location");
         if (!location) {
            return std::unexpected(make_error_code(http_client_error::invalid_redirect));
         }

         auto target = resolve_redirect_url(request.url, *location);
         if (!target) {
            return std::unexpected(target.error());
         }

         // Credentials are scoped to the origin they were issued for. A redirect that changes
         // scheme, host or port hands the next request to a different party, so the fields
         // that authenticate the caller do not travel with it - curl's CVE-2018-1000007 was
         // exactly this leak. A caller-pinned Host belonged to the old origin too, and
         // keeping it would send the new origin a request addressed to the old one.
         const bool same_origin = glz::striequal(target->host, request.url.host) && target->port == request.url.port &&
                                  target->protocol == request.url.protocol;
         if (!same_origin) {
            request.headers.erase("Authorization");
            request.headers.erase("Proxy-Authorization");
            request.headers.erase("Cookie");
            request.headers.erase("Host");
         }

         // RFC 9110 15.4.4/15.4.8: 303 always continues as GET, and for 301/302 every
         // deployed user agent rewrites POST to GET - a server that sends one to a browser is
         // relying on that. 307 and 308 exist precisely to preserve the method, so they do.
         const bool continue_as_get =
            (resp.status_code == 303 && request.method != "GET" && request.method != "HEAD") ||
            ((resp.status_code == 301 || resp.status_code == 302) && request.method == "POST");
         if (continue_as_get) {
            request.method = "GET";
            request.body.clear();
            // Body framing belongs to the request writer, which recomputes it from the now
            // empty body; the media type is the caller's and would describe a body that is
            // no longer being sent.
            request.headers.erase("Content-Type");
         }

         request.url = std::move(*target);
         ++request.hops;
         return {};
      }
   }

   // Idempotent HTTP methods are safe to retry transparently when a pooled connection
   // turns out to be stale. POST/PATCH are intentionally excluded by default because
   // a write that succeeded locally may have already been processed by the server.
   inline bool is_idempotent_method(std::string_view method) noexcept
   {
      return method == "GET" || method == "HEAD" || method == "OPTIONS" || method == "PUT" || method == "DELETE" ||
             method == "TRACE";
   }

   // Errors that almost always indicate "the connection failed before the server could
   // process the request" rather than a genuine application failure. When the request is
   // idempotent and no response bytes have been received yet, these warrant exactly one
   // transparent retry on a fresh connection. connection_aborted covers ECONNABORTED on
   // macOS writes to a half-closed peer.
   //
   // Implementation note: the make_error_code() calls force conversion to std::error_code
   // before comparison. Without this, the asio::error::* enums resolve to
   // boost::asio::error::misc_errors when glaze is built against boost.asio, and there is
   // no operator== between std::error_code and a boost-side enum. By materializing both
   // sides as std::error_code, the comparison works under standalone asio (where
   // std::error_code == asio::error_code) and boost.asio (via boost.system's implicit
   // conversion to std::error_code) without #ifdef branches.
   inline bool is_retriable_pool_error(std::error_code ec) noexcept
   {
      static const std::error_code eof_ec = make_error_code(asio::error::eof);
      static const std::error_code reset_ec = make_error_code(asio::error::connection_reset);
      static const std::error_code pipe_ec = make_error_code(asio::error::broken_pipe);
      static const std::error_code not_connected_ec = make_error_code(asio::error::not_connected);
      static const std::error_code shutdown_ec = make_error_code(asio::error::shut_down);
      static const std::error_code aborted_ec = make_error_code(asio::error::connection_aborted);
      return ec == eof_ec || ec == reset_ec || ec == pipe_ec || ec == not_connected_ec || ec == shutdown_ec ||
             ec == aborted_ec;
   }

   // Receives the outcome of an async request, or of one exchange within it, on `executor`. Every step
   // on the way there completes on it too.
   //
   // It is one type whatever it wraps, so the chain of steps is compiled once rather than again for each
   // handler a caller passes in.
   struct async_result_handler
   {
      using executor_type = asio::any_io_executor; // With get_executor, this is how asio finds `executor`

      executor_type executor;
      std::function<void(std::expected<response, std::error_code>)> deliver;

      executor_type get_executor() const noexcept { return executor; }

      void operator()(std::expected<response, std::error_code> result) { deliver(std::move(result)); }
   };

   struct async_request_deadline;

   // Per-attempt state for the async request chain. response_started is set to true the
   // moment we read the first bytes of the response (the header read completes); after
   // that point, a subsequent failure means the server already processed the request and
   // we MUST NOT retry, even on an idempotent method, even if the error code looks
   // retriable. This is the precise gate for safe transparent retry.
   //
   // shared_ptr because the chain can fan out across async callbacks across worker
   // threads; atomic because the read-side (set in read_response's success callback) and
   // the retry handler's check (in the user-handler dispatch) are in distinct callbacks.
   struct async_attempt_state
   {
      std::shared_ptr<async_request_deadline> deadline{}; // Null for a request without a limit
      std::atomic<bool> response_started{false};
      bool head_request = false; // A HEAD reply is framed as if it had a body, but carries none
      size_t interim_responses = 0; // Interim (1xx) responses discarded ahead of the final one
   };

   // Ends an async request that is not over by its deadline, whichever attempt or redirect it has come to.
   //
   // The request's steps and the timer all run on `strand`, so the timer never closes a socket while a
   // step is starting an operation on it, and nothing here needs a lock.
   struct async_request_deadline : std::enable_shared_from_this<async_request_deadline>
   {
      using result_type = std::expected<response, std::error_code>;

      async_request_deadline(std::chrono::steady_clock::time_point when, const asio::any_io_executor& executor,
                             std::function<void(result_type)> caller)
         : at(when), strand(asio::make_strand(executor)), timer(strand, when), handler(std::move(caller))
      {}

      void start()
      {
         timer.async_wait([self = shared_from_this()](asio::error_code) { self->expire(); });
      }

      // Makes `connection` the one to close at the deadline. Returns false once that has passed.
      [[nodiscard]] bool watch(std::shared_ptr<socket_variant> connection)
      {
         if (expired) {
            return false;
         }
         socket = std::move(connection);
         return true;
      }

      // Hands the caller the outcome. Called once: by the last step, or by expire() in place of a lookup's.
      void finish(result_type result)
      {
         finished = true;
         timer.cancel();
         socket.reset();
         // Closing the socket fails whichever operation was pending, in a way that says nothing of why
         if (expired && !result) {
            result = std::unexpected(std::make_error_code(std::errc::timed_out));
         }
         std::exchange(handler, nullptr)(std::move(result));
      }

      const std::chrono::steady_clock::time_point at;
      const asio::any_io_executor strand;
      bool resolving{}; // A lookup is pending, which has no socket to close
      bool expired{};
      bool finished{};

     private:
      void expire()
      {
         if (finished) {
            return;
         }
         expired = true;
         if (resolving) {
            // A lookup cannot be cut short, so the request ends here, and the lookup's handler does nothing
            finish(std::unexpected(std::make_error_code(std::errc::timed_out)));
         }
         else if (socket) {
            detail::close_socket(*socket, false);
         }
      }

      asio::steady_timer timer;
      std::function<void(result_type)> handler;
      std::shared_ptr<socket_variant> socket;
   };

   // Synchronous variant of async_attempt_state's signal. Returned alongside the
   // request outcome so perform_sync_request can decide whether retry is safe.
   struct sync_attempt_outcome
   {
      std::expected<response, std::error_code> outcome;
      bool response_started = false;
   };

   // HTTP connection pool for reusing sockets
   struct http_connection_pool
   {
      struct connection_key
      {
         std::string host;
         uint16_t port;
         bool is_https;

         bool operator==(const connection_key& other) const
         {
            return host == other.host && port == other.port && is_https == other.is_https;
         }
      };

      struct connection_key_hash
      {
         size_t operator()(const connection_key& key) const
         {
            return std::hash<std::string>{}(key.host) ^ (std::hash<uint16_t>{}(key.port) << 1) ^
                   (std::hash<bool>{}(key.is_https) << 2);
         }
      };

      // A pooled connection plus the time it was returned to the pool. The timestamp is
      // used to evict entries older than idle_timeout_ before they're handed back out.
      // This is the primary defense against stale-on-arrival connections (e.g. uvicorn
      // closing kept-alive connections after its 5s timeout).
      struct pool_entry
      {
         socket_variant socket;
         std::chrono::steady_clock::time_point returned_at;
      };

      // Result of acquiring a connection. from_pool=true means the socket was reused
      // from the pool, false means it was just created. This is no longer the gate for
      // retry decisions (the chain now uses the precise "no response bytes received
      // yet" signal via async_attempt_state / sync_attempt_outcome), but is retained as
      // an informational signal callers may use for diagnostics or stats.
      struct [[nodiscard]] acquire_result
      {
         socket_variant socket;
         bool from_pool;
      };

      mutable std::mutex pool_mtx; // Protects available_connections
      std::unordered_map<connection_key, std::vector<pool_entry>, connection_key_hash> available_connections;
      asio::any_io_executor io_executor;
      std::atomic<bool> graceful_ssl_shutdown_{true}; // Whether to perform SSL shutdown when closing connections
      // Default to 4 seconds: just under uvicorn's 5s default keep-alive timeout. Any
      // entry idle longer than this is evicted on next acquire().
      //
      // Portability note on the atomic: steady_clock::duration is typically a 64-bit
      // integer, and std::atomic<duration> is lock-free on 64-bit platforms and on
      // most modern 32-bit ones (ARMv7+ via ldrexd/strexd, x86 32-bit via cmpxchg8b).
      // On older 32-bit ARM or restricted embedded targets it may fall back to a
      // library-provided lock; behavior stays correct, latency on this load gets
      // worse. The same acquire() path takes pool_mtx for each candidate pop, so this
      // load is dominated by the mutex on any contention level worth worrying about.
      // Users on a lock-fallback platform can verify via
      // std::atomic<std::chrono::steady_clock::duration>::is_always_lock_free.
      std::atomic<std::chrono::steady_clock::duration> idle_timeout_{std::chrono::seconds(4)};
      std::atomic<size_t> max_per_host_{10};
      // Whether to actively peek a pooled TCP socket on acquire. When true (default), a
      // dead-on-arrival socket is detected before any request bytes go on the wire.
      // Disabling this is mainly useful for tests that want to deterministically exercise
      // the transparent-retry path, but can also trade a syscall per acquire for slightly
      // higher latency to handle stale connections (which then surface as a request-time
      // error and trigger the retry path on idempotent methods).
      std::atomic<bool> active_liveness_check_{true};
#ifdef GLZ_ENABLE_SSL
      mutable std::shared_mutex ssl_mtx; // Protects ssl_context - shared for reads, exclusive for writes
      std::shared_ptr<asio::ssl::context> ssl_context;
#endif

      http_connection_pool(asio::any_io_executor executor) : io_executor(executor)
      {
#ifdef GLZ_ENABLE_SSL
         // Use tls_client so the handshake negotiates the highest mutually supported version
         // (TLS 1.2 or TLS 1.3). asio sets the floor for tls_client to TLS 1.0, so the
         // protocols deprecated by RFC 8996 are disabled explicitly here rather than assumed;
         // on a default build OpenSSL's security level also rejects them, but that backstop
         // disappears the moment a caller lowers the level through configure_ssl_context.
         ssl_context = std::make_shared<asio::ssl::context>(asio::ssl::context::tls_client);
         ssl_context->set_options(asio::ssl::context::default_workarounds | asio::ssl::context::no_sslv2 |
                                  asio::ssl::context::no_sslv3 | asio::ssl::context::no_tlsv1 |
                                  asio::ssl::context::no_tlsv1_1);
         detail::seed_platform_trust_anchors(*ssl_context);
         ssl_context->set_verify_mode(asio::ssl::verify_peer);
#endif
      }

      socket_variant create_fresh_connection(bool is_https)
      {
         if (is_https) {
#ifdef GLZ_ENABLE_SSL
            // Hold shared lock while creating SSL socket to prevent concurrent context modification
            std::shared_lock<std::shared_mutex> ssl_lock(ssl_mtx);
            return socket_variant{std::make_shared<ssl_socket>(io_executor, *ssl_context)};
#else
            // Return TCP socket if SSL not available (will fail at handshake check)
            return socket_variant{std::make_shared<tcp_socket>(io_executor)};
#endif
         }
         return socket_variant{std::make_shared<tcp_socket>(io_executor)};
      }

      // Acquire a connection. Tries to reuse a non-expired, alive pooled entry first
      // (LIFO: most recently returned is tried first); falls back to creating a fresh
      // socket. The from_pool flag tells the caller whether a failed request can be
      // safely retried on a fresh connection.
      //
      // Lock discipline: pool_mtx is held only long enough to pop one candidate, then
      // released before any potentially blocking work (peek, close_socket -> SSL
      // shutdown). This is essential under concurrency: otherwise every acquire/return
      // would serialize behind the slowest socket teardown.
      //
      // `deadline` bounds those teardowns for a request that has one.
      acquire_result acquire(const std::string& host, uint16_t port, bool is_https,
                             const detail::request_deadline& deadline = {})
      {
         connection_key key{host, port, is_https};
         const auto now = std::chrono::steady_clock::now();
         const auto idle_timeout = idle_timeout_.load();
         const bool active_check = active_liveness_check_.load();
         const bool graceful = graceful_ssl_shutdown_.load();

         while (true) {
            std::optional<pool_entry> entry;
            {
               std::lock_guard<std::mutex> lock(pool_mtx);
               auto it = available_connections.find(key);
               if (it != available_connections.end() && !it->second.empty()) {
                  entry.emplace(std::move(it->second.back()));
                  it->second.pop_back();
               }
            }
            if (!entry) break;

            if (deadline) {
               asio::error_code ec;
               detail::set_socket_deadline(entry->socket, deadline, ec);
               if (ec) continue; // Unusable, and closed as it goes out of scope
            }

            // Timestamp eviction: anything older than the idle timeout is presumed dead;
            // skip the peek (which can race with FIN arriving) and just close it.
            if (idle_timeout.count() > 0 && now - entry->returned_at > idle_timeout) {
               detail::close_socket(entry->socket, graceful);
               continue;
            }

            if (!detail::socket_is_open(entry->socket)) {
               detail::close_socket(entry->socket, graceful);
               continue;
            }

            // Active peek check applies only to plain TCP sockets. For SSL, peeking the
            // TCP layer would only see ciphertext (see tcp_socket_is_pooled_alive
            // contract); SSL pooled sockets rely on timestamp eviction and the
            // transparent-retry path to handle stale connections.
            if (active_check) {
               const bool alive = std::visit(
                  [](auto& sock) -> bool {
                     if constexpr (requires { sock->next_layer(); }) {
                        return sock->next_layer().is_open();
                     }
                     else {
                        return detail::tcp_socket_is_pooled_alive(*sock);
                     }
                  },
                  entry->socket);
               if (!alive) {
                  detail::close_socket(entry->socket, graceful);
                  continue;
               }
            }

            return acquire_result{std::move(entry->socket), true};
         }

         return acquire_result{create_fresh_connection(is_https), false};
      }

      // Backwards-compatible wrapper: returns just the socket and discards the from_pool
      // flag. New internal code should call acquire() and use the from_pool flag to drive
      // retry behavior.
      socket_variant get_connection(const std::string& host, uint16_t port, bool is_https)
      {
         return acquire(host, port, is_https).socket;
      }

      void return_connection(const std::string& host, uint16_t port, bool is_https, socket_variant socket)
      {
         if (!detail::socket_is_open(socket)) {
            return;
         }

         // The deadline was the finished request's
         asio::error_code ec;
         detail::set_socket_deadline(socket, {}, ec);
         if (ec) {
            return;
         }

         connection_key key{host, port, is_https};
         std::lock_guard<std::mutex> lock(pool_mtx);

         auto& connections = available_connections[key];
         if (connections.size() < max_per_host_.load()) {
            connections.push_back(pool_entry{std::move(socket), std::chrono::steady_clock::now()});
         }
         // else: Pool is full - socket destructor will close it when it goes out of scope
      }

      // Configure how long a pooled connection may sit idle before it is evicted on next
      // acquire. Default is 4s, just under uvicorn's 5s keep-alive timeout. Set to zero
      // to disable timestamp-based eviction (peek-based liveness check still applies).
      void set_idle_timeout(std::chrono::steady_clock::duration timeout) { idle_timeout_.store(timeout); }
      std::chrono::steady_clock::duration idle_timeout() const { return idle_timeout_.load(); }

      // Maximum number of idle connections kept per host. Excess connections are closed
      // when returned. Default is 10.
      void set_max_connections_per_host(size_t n) { max_per_host_.store(n); }
      size_t max_connections_per_host() const { return max_per_host_.load(); }

      // Whether to actively peek pooled TCP sockets on acquire to detect server-side
      // close before sending a request. Default is true. Disabling forces stale
      // connections to surface as request-time errors and (for idempotent methods)
      // exercises the transparent-retry path. SSL sockets are unaffected: the active
      // check is never applied to them.
      void set_active_liveness_check(bool enabled) { active_liveness_check_.store(enabled); }
      bool active_liveness_check() const { return active_liveness_check_.load(); }

      // Drop and close every pooled connection. Useful in tests and when a host has
      // signalled (e.g. via 503) that all current sessions should be abandoned.
      void clear()
      {
         std::unordered_map<connection_key, std::vector<pool_entry>, connection_key_hash> drained;
         {
            std::lock_guard<std::mutex> lock(pool_mtx);
            drained.swap(available_connections);
         }
         const bool graceful = graceful_ssl_shutdown_.load();
         for (auto& [_, bucket] : drained) {
            for (auto& entry : bucket) {
               detail::close_socket(entry.socket, graceful);
            }
         }
      }

      // Set whether to perform graceful SSL shutdown when closing connections
      // Disabling this can improve performance but may cause TLS session issues
      void set_graceful_ssl_shutdown(bool enabled) { graceful_ssl_shutdown_.store(enabled); }

      bool graceful_ssl_shutdown() const { return graceful_ssl_shutdown_.load(); }

#ifdef GLZ_ENABLE_SSL
      // Thread-safe SSL context configuration
      // Takes exclusive lock to prevent concurrent socket creation during modification
      // WARNING: Using asio::ssl::verify_none disables certificate verification,
      // making the connection vulnerable to man-in-the-middle attacks.
      // Only use verify_none for testing with self-signed certificates.
      void set_ssl_verify_mode(asio::ssl::verify_mode mode)
      {
         std::unique_lock<std::shared_mutex> lock(ssl_mtx);
         ssl_context->set_verify_mode(mode);
      }

      // Thread-safe access to SSL context for advanced configuration
      // The provided callable is executed while holding an exclusive lock
      // Example: pool.configure_ssl_context([](auto& ctx) { ctx.set_options(...); });
      template <typename Func>
      void configure_ssl_context(Func&& func)
      {
         std::unique_lock<std::shared_mutex> lock(ssl_mtx);
         func(*ssl_context);
      }

      // Trust-anchor configuration. See the http_client methods of the same names for the
      // documented behavior; these are the locking wrappers around it.
      std::expected<void, std::error_code> add_ca_certificate_file(std::string_view path)
      {
         std::unique_lock<std::shared_mutex> lock(ssl_mtx);
         return detail::add_ca_file(*ssl_context, path);
      }

      std::expected<void, std::error_code> add_ca_certificate_directory(std::string_view path)
      {
         std::unique_lock<std::shared_mutex> lock(ssl_mtx);
         return detail::add_ca_directory(*ssl_context, path);
      }

      std::expected<void, std::error_code> add_ca_certificates_pem(std::string_view pem)
      {
         std::unique_lock<std::shared_mutex> lock(ssl_mtx);
         return detail::add_ca_pem(*ssl_context, pem);
      }

      std::expected<size_t, std::error_code> add_os_ca_certificates()
      {
         std::unique_lock<std::shared_mutex> lock(ssl_mtx);
         return detail::load_os_ca_certificates(*ssl_context);
      }

      // Configure CA trust roots for server certificate verification.
      // Fallback order:
      // 1) explicit cert bundle path (if provided)
      // 2) SSL_CERT_FILE environment variable
      // 3) SSL_CERT_DIR environment variable
      // 4) OpenSSL default verify paths
      std::expected<void, std::error_code> configure_system_ca_certificates(
         std::optional<std::string_view> cert_bundle_file = std::nullopt)
      {
         std::unique_lock<std::shared_mutex> lock(ssl_mtx);

         const auto env_cert_file = getenv_nonempty("SSL_CERT_FILE");
         const auto env_cert_dir = getenv_nonempty("SSL_CERT_DIR");

         auto result = detail::configure_ssl_ca_fallback(
            cert_bundle_file, detail::to_sv_opt(env_cert_file), detail::to_sv_opt(env_cert_dir),
            [&](std::string_view path) -> std::error_code {
               asio::error_code ec;
               ssl_context->load_verify_file(std::string(path), ec);
               return ec;
            },
            [&](std::string_view path) -> std::error_code {
               asio::error_code ec;
               ssl_context->add_verify_path(std::string(path), ec);
               return ec;
            },
            [&]() -> std::error_code {
               asio::error_code ec;
               ssl_context->set_default_verify_paths(ec);
               return ec;
            });

         if (!result) {
            return std::unexpected(result.error());
         }

         ssl_context->set_verify_mode(asio::ssl::verify_peer);
         return {};
      }

      // Direct access to SSL context (NOT thread-safe)
      // WARNING: Use configure_ssl_context() for thread-safe modifications
      // This is provided for advanced use cases where the caller manages synchronization
      asio::ssl::context& ssl_context_unsafe() { return *ssl_context; }
#endif
   };

   // Forward declaration for streaming connection
   struct http_stream_connection;

   // Handler function types for streaming
   using http_data_handler = std::function<void(std::string_view data)>;
   using http_error_handler =
      std::function<void(std::error_code ec)>; // May carry HTTP statuses via http_status_category()
   using http_connect_handler = std::function<void(const response& headers)>;
   using http_disconnect_handler = std::function<void()>;
   // Reports how much of the response body has been delivered so far. `total` is the size
   // the response framed itself with, or 0 when that size is not knowable in advance - a
   // chunked body, or one framed by connection close. Called once with (0, total) as soon
   // as the headers are parsed, so a caller has the total before any body arrives, and
   // again after every span handed to on_data. Returning false cancels the transfer: the
   // stream stops where it is, the socket is closed rather than pooled, and on_disconnect
   // follows as it would for a caller-initiated disconnect().
   using http_progress_handler = std::function<bool(size_t transferred, size_t total)>;

   // Streaming HTTP connection handle
   struct http_stream_connection
   {
      std::shared_ptr<socket_variant> socket;
      std::shared_ptr<asio::steady_timer> timer;
      std::shared_ptr<asio::streambuf> buffer; // Use unified streambuf for all reads
      // Set once the response head has been read; the timeout watches it from another worker.
      std::atomic<bool> is_connected{false};
      std::atomic<bool> should_stop{false};
      // Set by the timeout just before it stops the stream, so the stream's end reports timed_out
      // rather than the cancel the stop caused.
      std::atomic<bool> timed_out{false};
      // Set while the host name is being resolved. Nothing is pending on the socket then, so a
      // stop has nothing to cancel, and whichever of the resolve and the timeout clears this
      // first decides how the stream goes on.
      std::atomic<bool> resolve_pending{false};
      // Set only once the response has been read to its framed end - terminal chunk,
      // trailer section and the final CRLF all consumed - leaving the socket
      // positioned at the start of whatever the server sends next. Every other way a
      // stream ends - a timeout, a caller-initiated disconnect part way through the
      // body, a read error, or a body framed by connection close - leaves either
      // unread response bytes or a dead peer behind, so the socket must be closed
      // rather than handed to the next request.
      std::atomic<bool> response_complete{false};
      // The response asked for the connection to be closed once it is delivered, so
      // the socket is single-use no matter how cleanly the body ends.
      std::atomic<bool> peer_will_close{false};
      // Orders a stop with the stream's own use of its socket. disconnect() holds it while it cancels
      // and shuts the socket down; the client holds it while it tests should_stop and starts the next
      // operation, and while it closes or pools the socket. A disconnect() from any thread so lands
      // either before an operation starts, which then does not, or after, and ends it; and never
      // while the socket is being closed.
      std::mutex mutex;
      stream_read_strategy strategy{stream_read_strategy::bulk_transfer}; // Default strategy
      std::function<bool(int)> status_is_error{}; // Evaluated before treating status as failure
      http_progress_handler on_progress{}; // Reports body bytes delivered; returning false cancels
      http_progress_handler on_upload_progress{}; // Reports request body bytes sent; returning false cancels
      bool is_https{false}; // Track if this is an HTTPS connection
      bool head_request{false}; // A HEAD reply is framed as if it had a body, but carries none
      size_t interim_responses{}; // Interim (1xx) responses discarded ahead of the final one

      // The body size the response framed itself with, fixed once the headers are parsed,
      // and how much of it has been delivered. Empty when nothing frames the body in
      // advance - a chunked body, or one framed by connection close - which is also the
      // case that reports a total of 0. Both are touched only from the connection's own
      // read chain, which asio serializes, so neither needs to be atomic; status_is_error
      // and on_progress are likewise read from that chain and must not be reassigned once
      // the stream is running.
      std::optional<size_t> content_length{};
      size_t bytes_received{};

      // Constructor with optional buffer size limit and strategy
      http_stream_connection(size_t max_buffer_size = 1024 * 1024,
                             stream_read_strategy read_strategy = stream_read_strategy::bulk_transfer)
         : buffer(std::make_shared<asio::streambuf>(max_buffer_size)), strategy(read_strategy)
      {}

      // User-facing disconnect, callable from any thread. Signals the internal loops to stop.
      // The actual socket closing/pooling is handled by the internal disconnect handler.
      void disconnect()
      {
         bool expected = false;
         if (should_stop.compare_exchange_strong(expected, true)) {
            std::lock_guard lock(mutex);
            if (socket && detail::socket_is_open(*socket)) {
               asio::error_code ec;
               // The cancel aborts the pending operation, whose handler sees operation_aborted.
               // The shutdown ends one that asio starts after it: a composed read between two of
               // its steps starts its next read itself, outside this lock, and that read finds the
               // socket shut down rather than waiting on a peer that may have stalled.
               std::visit(
                  [&](auto& sock) {
                     if constexpr (requires { sock->next_layer(); }) {
                        sock->next_layer().cancel(ec);
                        sock->next_layer().shutdown(asio::ip::tcp::socket::shutdown_both, ec);
                     }
                     else {
                        sock->cancel(ec);
                        sock->shutdown(asio::ip::tcp::socket::shutdown_both, ec);
                     }
                  },
                  *socket);
            }
            if (timer) {
               timer->cancel();
            }
         }
      }

      ~http_stream_connection() { disconnect(); }
   };
   // deprecated, use stream_request_params_v2 instead
   struct stream_request_params
   {
      std::string url;
      http_data_handler on_data;
      http_error_handler on_error;
      std::string method{"GET"};
      std::string body{};
      glz::http_headers headers{};
      http_connect_handler on_connect{};
      http_disconnect_handler on_disconnect{};
      std::chrono::seconds timeout{std::chrono::seconds{30}};
      stream_read_strategy strategy{stream_read_strategy::bulk_transfer};
      std::function<bool(int)> status_is_error{[](int status) { return status >= 400; }};
      size_t max_buffer_size{1024 * 1024};
   };

   // Stream request parameters struct
   struct stream_request_params_v2
   {
      std::string method{"GET"};
      std::string url;
      std::chrono::seconds timeout{std::chrono::seconds{30}};
      stream_read_strategy strategy{stream_read_strategy::bulk_transfer};
      size_t max_buffer_size{1024 * 1024};
      std::string body{};
      glz::http_headers headers{};
      // Declared in the order callers reach for them. Designators must appear in
      // declaration order (gcc and MSVC enforce this; clang accepts any order as an
      // extension), so the spelling that comes naturally - the data path of on_data,
      // on_error and on_progress first, the on_connect and on_disconnect bookends
      // after - has to be the declared one.
      http_data_handler on_data{};
      http_error_handler on_error{};
      http_progress_handler on_progress{};
      // How much of `body` the socket has taken, against the body's size; returning false
      // cancels, as on_progress does for the response.
      http_progress_handler on_upload_progress{};
      http_connect_handler on_connect{};
      http_disconnect_handler on_disconnect{};
      std::function<bool(int)> status_is_error{[](int status) { return status >= 400; }};
   };

   struct http_client
   {
      /**
       * @brief Construct an HTTP client
       *
       * @param executor Optional external asio executor to use. If using a
       *                 default-constructed asio::any_io_executor() without target
       *                 executor, it creates its own io_context.  Using an external
       *                 executor allows sharing the io_context and its event loop with
       *                 other asio-based components or managing the io_context lifecycle
       *                 externally.
       *
       * @note When using an external executor, no worker threads are created by start_workers().
       *       The caller is responsible for running the executor (e.g., calling io_context::run()
       *       from their own threads) and to maintain its lifecycle.
       *
       *
       * Example with internal io_context (handler is called from a different thread created by http_client):
       * @code
       *   glz::http_client client{};
       *   client.get_async("http://example.com", {},
       * 				   [](std::expected<glz::response, std::error_code> resp){
       * 				     if (resp.has_value()) {
       * 				       std::cout << resp->response_body << std::endl;
       * 				     } else {
       *				          std::cerr << "Error: " << resp.error().message() << std::endl;
       *				        }
       *				   });
       * @endcode
       *
       * Example with external provided io_executor (handler runs in same thread which is calling io_ctx.run()).
       * io_context can be shared for other async operations:
       * @code
       *   // Create a shared io_context
       *   asio::io_context io_ctx;
       *   glz::http_client client{io_ctx.get_executor()};
       *   client.get_async("http://example.com", {},
       * 				   [](std::expected<glz::response, std::error_code> resp){
       * 				     if (resp.has_value()) {
       * 				       std::cout << resp->response_body << std::endl;
       * 				     } else {
       *				          std::cerr << "Error: " << resp.error().message() << std::endl;
       *				        }
       *				   });
       *   io_ctx.run();
       * @endcode
       */
      http_client(asio::any_io_executor executor = asio::any_io_executor())
         : async_io_context(executor ? std::shared_ptr<asio::io_context>() : std::make_shared<asio::io_context>()),
           io_executor(executor ? executor : async_io_context->get_executor()),
           connection_pool(std::make_shared<http_connection_pool>(io_executor))
      {
         if (async_io_context) {
            work_guard.emplace(asio::make_work_guard(*async_io_context));
         }
         start_workers();
      }

      ~http_client() { stop_workers(); }

#ifdef GLZ_ENABLE_SSL
      // Set SSL certificate verification mode (thread-safe)
      // WARNING: Using asio::ssl::verify_none disables certificate verification,
      // making the connection vulnerable to man-in-the-middle attacks.
      // Only use verify_none for testing with self-signed certificates.
      void set_ssl_verify_mode(asio::ssl::verify_mode mode) { connection_pool->set_ssl_verify_mode(mode); }

      // Thread-safe SSL context configuration
      // The provided callable is executed while holding an exclusive lock
      // Example: client.configure_ssl_context([](auto& ctx) { ctx.set_options(...); });
      template <typename Func>
      void configure_ssl_context(Func&& func)
      {
         connection_pool->configure_ssl_context(std::forward<Func>(func));
      }

      // Add the certificates in a PEM bundle file to the set of trusted CAs (thread-safe).
      // Additive: existing trust anchors, including those loaded at construction, are kept.
      // Example: client.add_ca_certificate_file("cacert.pem");
      std::expected<void, std::error_code> add_ca_certificate_file(std::string_view path)
      {
         return connection_pool->add_ca_certificate_file(path);
      }

      // Add an OpenSSL-style hashed certificate directory to the set of trusted CAs.
      // The directory must be indexed with c_rehash/`openssl rehash`.
      //
      // A bad path is not reported here: OpenSSL reads the directory lazily during the
      // handshake, so it surfaces as a verification failure instead. Prefer
      // add_ca_certificate_file() when you want the path validated up front.
      //
      // Unlike the other adders, call this before issuing any request. OpenSSL appends to
      // the lookup list without a lock and reads that list unlocked during verification,
      // so adding a directory while a handshake is in flight is a race inside OpenSSL that
      // no lock on this side can close.
      std::expected<void, std::error_code> add_ca_certificate_directory(std::string_view path)
      {
         return connection_pool->add_ca_certificate_directory(path);
      }

      // Add trusted CAs from an in-memory PEM bundle (thread-safe). Accepts any number of
      // concatenated PEM certificates, so a trust bundle can be embedded in the binary
      // instead of shipped as a file next to it.
      // Example: client.add_ca_certificates_pem(embedded_cacert_pem);
      std::expected<void, std::error_code> add_ca_certificates_pem(std::string_view pem)
      {
         return connection_pool->add_ca_certificates_pem(pem);
      }

      // Add the operating system's native trust anchors, returning how many were added
      // (thread-safe). Windows only; returns 0 on platforms where OpenSSL's default verify
      // paths already resolve to the system bundle. The constructor already does this, so
      // it is only needed to restore OS trust after replacing the context's anchors.
      std::expected<size_t, std::error_code> add_os_ca_certificates()
      {
         return connection_pool->add_os_ca_certificates();
      }

      // Configure CA trust roots with explicit/env/default fallback order.
      std::expected<void, std::error_code> configure_system_ca_certificates(
         std::optional<std::string_view> cert_bundle_file = std::nullopt)
      {
         return connection_pool->configure_system_ca_certificates(cert_bundle_file);
      }

      // Direct access to SSL context (NOT thread-safe)
      // WARNING: Use configure_ssl_context() for thread-safe modifications
      // This is provided for advanced use cases where the caller manages synchronization
      asio::ssl::context& ssl_context_unsafe() { return connection_pool->ssl_context_unsafe(); }
#endif

      // Set whether to perform graceful SSL shutdown when closing connections
      // When enabled (default), sends TLS close_notify alert before closing
      // Disabling can improve performance but may cause:
      // - Peer to interpret closure as truncation attack
      // - TLS session resumption issues
      void set_graceful_ssl_shutdown(bool enabled) { connection_pool->set_graceful_ssl_shutdown(enabled); }

      // Check if graceful SSL shutdown is enabled
      bool graceful_ssl_shutdown() const { return connection_pool->graceful_ssl_shutdown(); }

      // How long an idle pooled connection may sit before it is evicted on the next request.
      // Default is 4 seconds, chosen to be just under uvicorn's 5s default keep-alive timeout.
      // Tune this to slightly less than the server's keep-alive idle timeout. Set to zero
      // to disable timestamp-based eviction (the active peek check still discards dead
      // connections, but is a smaller window).
      void set_pool_idle_timeout(std::chrono::steady_clock::duration timeout)
      {
         connection_pool->set_idle_timeout(timeout);
      }
      std::chrono::steady_clock::duration pool_idle_timeout() const { return connection_pool->idle_timeout(); }

      // Maximum number of idle connections kept per host. Default is 10, in line with
      // urllib3/requests and similar to OkHttp's 5 and Java HttpClient's 6 (per the
      // HTTP/1.1 RFC recommendation of 6 per origin).
      //
      // Performance note: returns above the cap are closed rather than pooled. For a
      // workload whose peak per-host concurrency is K, every request beyond the K-th
      // active connection pays the full connect + TLS handshake cost on each request.
      // For sustained concurrency above the default, raise this to at least your
      // observed steady-state per-host concurrency.
      void set_pool_max_connections_per_host(size_t n) { connection_pool->set_max_connections_per_host(n); }
      size_t pool_max_connections_per_host() const { return connection_pool->max_connections_per_host(); }

      // Whether to actively peek pooled TCP sockets on acquire (default true). Disabling
      // skips the syscall and forces stale connections to surface as request errors;
      // idempotent methods will then exercise the transparent retry path. SSL sockets
      // are unaffected (peek is never applied to ciphertext).
      void set_pool_active_liveness_check(bool enabled) { connection_pool->set_active_liveness_check(enabled); }
      bool pool_active_liveness_check() const { return connection_pool->active_liveness_check(); }

      // Drop and close every pooled connection. Useful in tests and when a host has
      // signalled (e.g. via 503) that all current sessions should be abandoned.
      void clear_connection_pool() { connection_pool->clear(); }

      // Synchronous GET request - truly synchronous, no promises/futures
      std::expected<response, std::error_code> get(std::string_view url, const glz::http_headers& headers = {})
      {
         auto url_result = parse_url(url);
         if (!url_result) {
            return std::unexpected(url_result.error());
         }

         return perform_sync_request("GET", *url_result, "", headers);
      }

      // Synchronous POST request - truly synchronous, no promises/futures
      std::expected<response, std::error_code> post(std::string_view url, const std::string& body,
                                                    const glz::http_headers& headers = {})
      {
         auto url_result = parse_url(url);
         if (!url_result) {
            return std::unexpected(url_result.error());
         }

         return perform_sync_request("POST", *url_result, body, headers);
      }

      // Synchronous PUT request - truly synchronous, no promises/futures
      std::expected<response, std::error_code> put(std::string_view url, const std::string& body,
                                                   const glz::http_headers& headers = {})
      {
         auto url_result = parse_url(url);
         if (!url_result) {
            return std::unexpected(url_result.error());
         }

         return perform_sync_request("PUT", *url_result, body, headers);
      }

      // Synchronous PATCH request - truly synchronous, no promises/futures
      std::expected<response, std::error_code> patch(std::string_view url, const std::string& body,
                                                     const glz::http_headers& headers = {})
      {
         auto url_result = parse_url(url);
         if (!url_result) {
            return std::unexpected(url_result.error());
         }

         return perform_sync_request("PATCH", *url_result, body, headers);
      }

      // Synchronous HEAD request - truly synchronous, no promises/futures.
      // The response carries the headers the equivalent GET would, with an empty body.
      std::expected<response, std::error_code> head(std::string_view url, const glz::http_headers& headers = {})
      {
         auto url_result = parse_url(url);
         if (!url_result) {
            return std::unexpected(url_result.error());
         }

         return perform_sync_request("HEAD", *url_result, "", headers);
      }

      // Synchronous DELETE request - truly synchronous, no promises/futures
      std::expected<response, std::error_code> del(std::string_view url, const glz::http_headers& headers = {})
      {
         auto url_result = parse_url(url);
         if (!url_result) {
            return std::unexpected(url_result.error());
         }

         return perform_sync_request("DELETE", *url_result, "", headers);
      }

      // Synchronous OPTIONS request - truly synchronous, no promises/futures
      std::expected<response, std::error_code> options(std::string_view url, const glz::http_headers& headers = {})
      {
         auto url_result = parse_url(url);
         if (!url_result) {
            return std::unexpected(url_result.error());
         }

         return perform_sync_request("OPTIONS", *url_result, "", headers);
      }

      // Synchronous JSON POST request
      template <class T>
      std::expected<response, std::error_code> post_json(std::string_view url, const T& data,
                                                         const glz::http_headers& headers = {})
      {
         std::string json_str;
         auto ec = glz::write_json(data, json_str);
         if (ec) {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
         }

         return post(url, json_str, detail::with_json_content_type(headers));
      }

      // Synchronous JSON PUT request
      template <class T>
      std::expected<response, std::error_code> put_json(std::string_view url, const T& data,
                                                        const glz::http_headers& headers = {})
      {
         std::string json_str;
         auto ec = glz::write_json(data, json_str);
         if (ec) {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
         }

         return put(url, json_str, detail::with_json_content_type(headers));
      }

      // Synchronous JSON PATCH request
      template <class T>
      std::expected<response, std::error_code> patch_json(std::string_view url, const T& data,
                                                          const glz::http_headers& headers = {})
      {
         std::string json_str;
         auto ec = glz::write_json(data, json_str);
         if (ec) {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
         }

         return patch(url, json_str, detail::with_json_content_type(headers));
      }

      [[deprecated("use stream_request_v2 instead")]]
      std::shared_ptr<http_stream_connection> stream_request(const stream_request_params& params)
      {
         auto url_result = parse_url(params.url);
         if (!url_result) {
            asio::post(io_executor, [on_error = params.on_error, error = url_result.error()]() {
               if (on_error) on_error(error);
            });
            return nullptr;
         }

         return perform_stream_request(params.method, *url_result, params.body, params.max_buffer_size, params.headers,
                                       params.timeout, params.strategy, params.status_is_error, params.on_data,
                                       params.on_error, params.on_connect, params.on_disconnect, {}, {});
      }

      std::shared_ptr<http_stream_connection> stream_request_v2(const stream_request_params_v2& params)
      {
         auto url_result = parse_url(params.url);
         if (!url_result) {
            asio::post(io_executor, [on_error = params.on_error, error = url_result.error()]() {
               if (on_error) on_error(error);
            });
            return nullptr;
         }

         return perform_stream_request(params.method, *url_result, params.body, params.max_buffer_size, params.headers,
                                       params.timeout, params.strategy, params.status_is_error, params.on_data,
                                       params.on_error, params.on_connect, params.on_disconnect, params.on_progress,
                                       params.on_upload_progress);
      }

      // Asynchronous GET request
      template <typename CompletionHandler>
      void get_async(std::string_view url, const glz::http_headers& headers, CompletionHandler&& handler)
      {
         auto url_result = parse_url(url);
         if (!url_result) {
            asio::post(io_executor, [handler = std::forward<CompletionHandler>(handler),
                                     error = url_result.error()] mutable { handler(std::unexpected(error)); });
            return;
         }

         perform_request_async("GET", *url_result, "", headers, std::forward<CompletionHandler>(handler));
      }

      // Overload for get_async without completion handler (returns future)
      std::future<std::expected<response, std::error_code>> get_async(std::string_view url,
                                                                      const glz::http_headers& headers = {})
      {
         std::promise<std::expected<response, std::error_code>> promise;
         auto future = promise.get_future();

         get_async(url, headers,
                   [promise = std::move(promise)](std::expected<response, std::error_code> result) mutable {
                      promise.set_value(std::move(result));
                   });

         return future;
      }

      // Asynchronous HEAD request.
      // The response carries the headers the equivalent GET would, with an empty body.
      template <typename CompletionHandler>
      void head_async(std::string_view url, const glz::http_headers& headers, CompletionHandler&& handler)
      {
         auto url_result = parse_url(url);
         if (!url_result) {
            asio::post(io_executor, [handler = std::forward<CompletionHandler>(handler),
                                     error = url_result.error()] mutable { handler(std::unexpected(error)); });
            return;
         }

         perform_request_async("HEAD", *url_result, "", headers, std::forward<CompletionHandler>(handler));
      }

      // Overload for head_async without completion handler (returns future)
      std::future<std::expected<response, std::error_code>> head_async(std::string_view url,
                                                                       const glz::http_headers& headers = {})
      {
         std::promise<std::expected<response, std::error_code>> promise;
         auto future = promise.get_future();

         head_async(url, headers,
                    [promise = std::move(promise)](std::expected<response, std::error_code> result) mutable {
                       promise.set_value(std::move(result));
                    });

         return future;
      }

      // Asynchronous POST request
      template <typename CompletionHandler>
      void post_async(std::string_view url, const std::string& body, const glz::http_headers& headers,
                      CompletionHandler&& handler)
      {
         auto url_result = parse_url(url);
         if (!url_result) {
            asio::post(io_executor, [handler = std::forward<CompletionHandler>(handler),
                                     error = url_result.error()] mutable { handler(std::unexpected(error)); });
            return;
         }

         perform_request_async("POST", *url_result, body, headers, std::forward<CompletionHandler>(handler));
      }

      // Overload for post_async without completion handler (returns future)
      std::future<std::expected<response, std::error_code>> post_async(std::string_view url, const std::string& body,
                                                                       const glz::http_headers& headers = {})
      {
         std::promise<std::expected<response, std::error_code>> promise;
         auto future = promise.get_future();

         post_async(url, body, headers,
                    [promise = std::move(promise)](std::expected<response, std::error_code> result) mutable {
                       promise.set_value(std::move(result));
                    });

         return future;
      }

      // Async JSON POST request
      template <class T, typename CompletionHandler>
      void post_json_async(std::string_view url, const T& data, const glz::http_headers& headers,
                           CompletionHandler&& handler)
      {
         std::string json_str;
         auto ec = glz::write_json(data, json_str);
         if (ec) {
            asio::post(io_executor, [handler = std::forward<CompletionHandler>(handler)]() {
               handler(std::unexpected(std::make_error_code(std::errc::invalid_argument)));
            });
            return;
         }

         post_async(url, json_str, detail::with_json_content_type(headers), std::forward<CompletionHandler>(handler));
      }

      // Overload for post_json_async without completion handler (returns future)
      template <class T>
      std::future<std::expected<response, std::error_code>> post_json_async(std::string_view url, const T& data,
                                                                            const glz::http_headers& headers = {})
      {
         std::promise<std::expected<response, std::error_code>> promise;
         auto future = promise.get_future();

         post_json_async(url, data, headers,
                         [promise = std::move(promise)](std::expected<response, std::error_code> result) mutable {
                            promise.set_value(std::move(result));
                         });

         return future;
      }

      // Get executor for async operations (timers, etc.)
      asio::any_io_executor get_executor() const { return io_executor; }

      // Set maximum response body size in bytes (0 = unlimited).
      // Responses exceeding this return http_client_error::response_too_large.
      // Must be configured before issuing requests; not safe to change while requests are in flight.
      http_client& max_response_body_size(size_t max_size)
      {
         max_response_body_size_ = max_size;
         return *this;
      }

      size_t max_response_body_size() const { return max_response_body_size_; }

      // Set the maximum size in bytes of a response's header section: the status line and the
      // header fields, through the blank line that ends them (0 = unlimited). Each interim (1xx)
      // response is held to it as well, and so is each chunk-size line of a chunked response. A
      // larger one returns http_client_error::response_headers_too_large, so a server cannot grow
      // the client's buffer without bound. A trailer section past the limit follows a complete
      // body, so the response is still delivered, and the connection is closed instead of reused.
      // Applies to the sync, async and streaming request methods.
      // Must be configured before issuing requests; not safe to change while requests are in flight.
      http_client& max_response_header_size(size_t max_size)
      {
         max_response_header_size_ = max_size;
         return *this;
      }

      size_t max_response_header_size() const { return max_response_header_size_; }

      // Maximum number of 3xx hops to follow automatically (0 = do not follow, the
      // default: the 3xx response is returned to the caller as-is).
      //
      // A followed hop takes the target of the response's Location field, resolved against
      // the URL that produced it. 303 continues as GET, as does a POST answered with 301 or
      // 302; 307 and 308 keep the method and body. Credentials (Authorization,
      // Proxy-Authorization, Cookie) and a caller-supplied Host are dropped when a hop
      // crosses to a different scheme, host or port. Exceeding the limit returns
      // http_client_error::too_many_redirects; a missing or unusable Location returns
      // http_client_error::invalid_redirect.
      //
      // Applies to the sync and async request methods. Streaming requests
      // (stream_request_v2) always deliver the 3xx response itself.
      //
      // Must be configured before issuing requests; not safe to change while requests are
      // in flight.
      http_client& max_redirects(size_t max_hops)
      {
         max_redirects_ = max_hops;
         return *this;
      }

      size_t max_redirects() const { return max_redirects_; }

      // Set how long a request may take, from the call to the complete response (0 = no limit, the
      // default): name lookup, connect, TLS handshake, headers and body, along with the transparent
      // retry and any redirects followed. One that takes longer returns std::errc::timed_out and its
      // connection is closed. Leave room for the slowest response expected, as a body still arriving
      // is cut off too.
      //
      // Applies to the sync and async request methods. A streaming request has a `timeout` of its
      // own, on its parameters.
      //
      // Must be configured before issuing requests; not safe to change while requests are in flight.
      http_client& request_timeout(std::chrono::steady_clock::duration timeout)
      {
         request_timeout_ = timeout;
         return *this;
      }

      std::chrono::steady_clock::duration request_timeout() const { return request_timeout_; }

     private:
      size_t max_response_body_size_ = http_default_max_body_size;
      size_t max_response_header_size_ = http_default_max_response_header_size;
      size_t max_redirects_ = 0;
      std::chrono::steady_clock::duration request_timeout_{};
      // For async operations only when no io_executor is provided
      std::shared_ptr<asio::io_context> async_io_context;
      asio::any_io_executor io_executor;
      std::shared_ptr<http_connection_pool> connection_pool;
      std::vector<std::thread> worker_threads;
      // Engaged only when we own async_io_context; disengaged for external executors.
      std::optional<asio::executor_work_guard<asio::io_context::executor_type>> work_guard;

      // When a request starting now has to be over
      detail::request_deadline deadline_from_now() const
      {
         using clock = std::chrono::steady_clock;
         const auto now = clock::now();
         // A limit past the end of the clock's range is as good as none
         if (request_timeout_ <= clock::duration::zero() || request_timeout_ > (clock::time_point::max)() - now) {
            return {};
         }
         return now + request_timeout_;
      }

      void start_workers()
      {
         // don't start worker threads when an io_executor was provided
         if (!async_io_context) return;

         size_t num_threads = (std::max)(2u, std::thread::hardware_concurrency());
         worker_threads.reserve(num_threads);

         for (size_t i = 0; i < num_threads; ++i) {
            worker_threads.emplace_back([this]() {
               while (true) {
                  try {
                     async_io_context->run();
                     break;
                  }
                  catch (const std::exception& e) {
                     std::cerr << "HTTP client worker error: " << e.what() << std::endl;
                  }
               }
            });
         }
      }

      void stop_workers()
      {
         // don't stop worker threads when an io_executor was provided
         if (!async_io_context) return;

         work_guard.reset();
         async_io_context->stop();

         for (auto& thread : worker_threads) {
            if (thread.joinable()) {
               thread.join();
            }
         }
      }

      std::shared_ptr<http_stream_connection> perform_stream_request(
         const std::string& method, const url_parts& url, const std::string& body, size_t max_buffer_size,
         const glz::http_headers& headers, std::chrono::seconds timeout, stream_read_strategy strategy,
         std::function<bool(int)> status_is_error, http_data_handler on_data, http_error_handler on_error,
         http_connect_handler on_connect, http_disconnect_handler on_disconnect, http_progress_handler on_progress,
         http_progress_handler on_upload_progress)
      {
         const bool use_https = (url.protocol == "https");

#ifndef GLZ_ENABLE_SSL
         if (use_https) {
            asio::post(io_executor, [on_error = std::move(on_error)]() {
               if (on_error) on_error(make_error_code(ssl_error::ssl_not_supported));
            });
            return nullptr;
         }
#endif

         auto connection = std::make_shared<http_stream_connection>(max_buffer_size, strategy);
         connection->socket =
            std::make_shared<socket_variant>(connection_pool->get_connection(url.host, url.port, use_https));
         connection->timer = std::make_shared<asio::steady_timer>(io_executor);
         connection->is_https = use_https;

         connection->status_is_error = std::move(status_is_error);
         connection->on_progress = std::move(on_progress);
         connection->on_upload_progress = std::move(on_upload_progress);
         connection->head_request = (method == "HEAD");

         // A stream ends once. Every path that ends it reports on_error at most once and
         // on_disconnect exactly once, but the guarantee belongs here, where it holds for any path,
         // rather than in each of them: a duplicate would also run the socket's settlement below
         // twice. Any error ends the stream, so a second one has nothing left to describe.
         auto ended = std::make_shared<std::atomic<bool>>(false);
         if (on_error) {
            on_error = [error_reported = std::make_shared<std::atomic<bool>>(false),
                        user_on_error = std::move(on_error)](std::error_code ec) {
               if (!error_reported->exchange(true)) {
                  user_on_error(ec);
               }
            };
         }

         // Wrap the disconnect handler to return the socket to the pool
         auto internal_on_disconnect = [this, user_on_disconnect = std::move(on_disconnect), on_error, connection, url,
                                        use_https, ended]() {
            if (ended->exchange(true)) {
               return;
            }
            connection->is_connected = false;
            // Settle the socket before telling the caller the stream ended, matching the
            // non-streaming paths, which return the connection and only then run the
            // completion handler. The other order publishes "finished" while the socket is
            // still in hand, so a caller that starts its next request from on_disconnect
            // finds an empty pool and dials a second connection - never reusing the very
            // socket the code below is about to make reusable.
            std::unique_lock lock(connection->mutex);
            // The stream is over, so its timeout has nothing left to stop. A stream that failed
            // before its head arrived would otherwise be reported again when the timer fired.
            connection->timer->cancel();
            if (connection->socket) {
               // Only a socket sitting at the end of a fully-read response can serve
               // the next request. Pooling one that timed out, errored, or was
               // abandoned part way through the body hands the next request a socket
               // with the tail of this response still arriving on it, which that
               // request reads as its own status line - the same desync a conflicting
               // Content-Length produces, reached through the pool instead. A body
               // framed by connection close leaves the socket at EOF, which is dead
               // rather than dangerous, but equally unusable. A stop shuts the socket
               // down, so a response completed after one is not pooled either.
               if (connection->response_complete.load(std::memory_order_relaxed) && !connection->should_stop) {
                  connection_pool->return_connection(url.host, url.port, use_https, std::move(*connection->socket));
               }
               else {
                  detail::close_socket(*connection->socket, connection_pool->graceful_ssl_shutdown());
               }
            }
            // An ended stream counts as stopped, so a timeout already running when the timer was
            // cancelled, or a later disconnect(), finds nothing left to do.
            connection->should_stop = true;
            lock.unlock();
            // A stream the timeout stopped says so here, at its one end, so the caller sees
            // timed_out once and before on_disconnect, whichever operation the stop cut short.
            if (connection->timed_out && on_error) {
               on_error(std::make_error_code(std::errc::timed_out));
            }
            // Returning the socket leaves a null shared_ptr in the variant; every accessor
            // guards on it, so the disconnect() that http_stream_connection runs from its
            // destructor is a no-op rather than a dereference of a moved-from socket.
            if (user_on_disconnect) {
               user_on_disconnect();
            }
         };

         const bool needs_connect = !detail::socket_is_open(*connection->socket);
         connection->resolve_pending = needs_connect;

         // The timeout bounds the wait for the response head. It stops the stream; the operation
         // the stop cancels then ends it, and internal_on_disconnect reports timed_out once. The
         // mutex orders the decision with the head's arrival and with the stream's end.
         connection->timer->expires_after(timeout);
         connection->timer->async_wait([connection, internal_on_disconnect](asio::error_code ec) {
            if (ec) {
               return;
            }
            {
               std::lock_guard lock(connection->mutex);
               if (connection->is_connected || connection->should_stop) {
                  return;
               }
               connection->timed_out = true;
            }
            connection->disconnect();
            // A resolve has no socket operation for the stop to cancel, and asio cannot cut it
            // short, so the stream ends here instead; the resolve's handler then does nothing.
            if (connection->resolve_pending.exchange(false)) {
               internal_on_disconnect();
            }
         });

         if (!needs_connect) {
            // If already connected, skip resolve and connect, and just send the request
            asio::post(io_executor, [this, url, method, body, headers, connection, on_data = std::move(on_data),
                                     on_error = std::move(on_error), on_connect = std::move(on_connect),
                                     internal_on_disconnect = std::move(internal_on_disconnect)]() mutable {
               send_stream_request(url, method, body, headers, connection, std::move(on_data), std::move(on_error),
                                   std::move(on_connect), std::move(internal_on_disconnect));
            });
         }
         else {
            // If not connected, resolve and connect as before
            auto resolver = std::make_shared<asio::ip::tcp::resolver>(io_executor);
            resolver->async_resolve(
               url.host, std::to_string(url.port),
               [this, url, method, body, headers, connection, resolver, use_https, on_data = std::move(on_data),
                on_error = std::move(on_error), on_connect = std::move(on_connect),
                internal_on_disconnect = std::move(internal_on_disconnect)](
                  asio::error_code ec, asio::ip::tcp::resolver::results_type results) mutable {
                  if (!connection->resolve_pending.exchange(false)) {
                     return; // The timeout ended the stream while the name was resolving.
                  }
                  // A stopped stream's operations fail because of the stop, which is not an
                  // error of the request's; a timeout reports itself at the stream's end.
                  if (ec || connection->should_stop) {
                     if (on_error && !connection->should_stop) on_error(ec);
                     internal_on_disconnect(); // Ensure cleanup on resolve error
                     return;
                  }

                  auto lock = lock_unless_stopped(connection);
                  if (!lock) {
                     internal_on_disconnect();
                     return;
                  }

                  // Connect the underlying TCP socket
                  std::visit(
                     [&, this](auto& sock) {
                        asio::ip::tcp::socket* tcp_sock;
                        if constexpr (requires { sock->next_layer(); }) {
                           tcp_sock = &sock->next_layer();
                        }
                        else {
                           tcp_sock = sock.get();
                        }

                        // A stop's cancel aborts only the attempt in progress, and asio goes on to the
                        // next endpoint unless the socket is closed, so a stop also skips the rest.
                        asio::async_connect(
                           *tcp_sock, results,
                           [connection](const asio::error_code&, const asio::ip::tcp::endpoint&) {
                              return !connection->should_stop;
                           },
                           [this, url, method, body, headers, connection, use_https, on_data = std::move(on_data),
                            on_error = std::move(on_error), on_connect = std::move(on_connect),
                            internal_on_disconnect = std::move(internal_on_disconnect)](
                              asio::error_code ec, const asio::ip::tcp::endpoint&) mutable {
                              if (ec || connection->should_stop) {
                                 if (on_error && !connection->should_stop) on_error(ec);
                                 internal_on_disconnect(); // Ensure cleanup on connect error
                                 return;
                              }

#ifndef GLZ_ENABLE_SSL
                              (void)use_https;
#endif

#ifdef GLZ_ENABLE_SSL
                              if (use_https) {
                                 perform_stream_ssl_handshake(url, method, body, headers, connection,
                                                              std::move(on_data), std::move(on_error),
                                                              std::move(on_connect), std::move(internal_on_disconnect));
                              }
                              else
#endif
                              {
                                 send_stream_request(url, method, body, headers, connection, std::move(on_data),
                                                     std::move(on_error), std::move(on_connect),
                                                     std::move(internal_on_disconnect));
                              }
                           });
                     },
                     *connection->socket);
               });
         }

         return connection;
      }

#ifdef GLZ_ENABLE_SSL
      void perform_stream_ssl_handshake(const url_parts& url, const std::string& method, const std::string& body,
                                        const glz::http_headers& headers,
                                        std::shared_ptr<http_stream_connection> connection, http_data_handler on_data,
                                        http_error_handler on_error, http_connect_handler on_connect,
                                        http_disconnect_handler on_disconnect)
      {
         auto& ssl_sock = std::get<std::shared_ptr<ssl_socket>>(*connection->socket);

         // Set SNI hostname for virtual hosting support
         if (!detail::configure_ssl_client_hostname(*ssl_sock, url.host)) {
            if (on_error) on_error(make_error_code(ssl_error::sni_hostname_failed));
            on_disconnect();
            return;
         }

         auto lock = lock_unless_stopped(connection);
         if (!lock) {
            on_disconnect();
            return;
         }

         ssl_sock->async_handshake(
            asio::ssl::stream_base::client, [this, url, method, body, headers, connection, on_data = std::move(on_data),
                                             on_error = std::move(on_error), on_connect = std::move(on_connect),
                                             on_disconnect = std::move(on_disconnect)](asio::error_code ec) mutable {
               if (ec || connection->should_stop) {
                  if (on_error && !connection->should_stop) on_error(ec);
                  on_disconnect();
                  return;
               }

               send_stream_request(url, method, body, headers, connection, std::move(on_data), std::move(on_error),
                                   std::move(on_connect), std::move(on_disconnect));
            });
      }
#endif

      // Needs to take the wrapped disconnect handler and use keep-alive
      void send_stream_request(const url_parts& url, const std::string& method, const std::string& body,
                               const glz::http_headers& headers, std::shared_ptr<http_stream_connection> connection,
                               http_data_handler on_data, http_error_handler on_error, http_connect_handler on_connect,
                               http_disconnect_handler on_disconnect)
      {
         const bool use_https = url.protocol == "https";

         auto request_buffer =
            std::make_shared<std::string>(detail::build_http_request_bytes(method, url, use_https, body, headers));
         // The body is the request's tail, so everything the socket takes past the head is body.
         const size_t head_size = request_buffer->size() - body.size();
         const size_t body_size = body.size();

         // Reported before the lock is taken: a caller that cancels here stops the stream through
         // disconnect(), which takes the lock itself, and the stop is then honoured below.
         report_upload_progress(connection, 0, body_size);

         auto lock = lock_unless_stopped(connection);
         if (!lock) {
            if (on_disconnect) on_disconnect();
            return;
         }

         // asio asks the completion condition how much to write next before every write after the
         // first, with the bytes the socket has taken so far, which is where the body's progress is
         // reported. It is asked once more as the write starts, under the lock, with nothing taken
         // yet, which reports nothing since (0, total) went out above; and not after the last
         // write, whose report the completion handler makes.
         auto report_sent = [connection, head_size, body_size, reported = size_t{0}](
                               const asio::error_code& ec, std::size_t written) mutable -> std::size_t {
            if (ec || connection->should_stop) {
               return 0;
            }
            const size_t sent = written > head_size ? written - head_size : 0;
            if (sent > reported) {
               reported = sent;
               if (!report_upload_progress(connection, sent, body_size)) {
                  return 0;
               }
            }
            return asio::transfer_all()(ec, written);
         };

         std::visit(
            [&, this](auto& sock) {
               asio::async_write(*sock, asio::buffer(*request_buffer), std::move(report_sent),
                                 [this, connection, request_buffer, body_size, on_data = std::move(on_data),
                                  on_error = std::move(on_error), on_connect = std::move(on_connect),
                                  on_disconnect = std::move(on_disconnect)](asio::error_code ec, std::size_t) mutable {
                                    if (ec || connection->should_stop) {
                                       if (on_error && !connection->should_stop) on_error(ec);
                                       if (on_disconnect) on_disconnect();
                                       return;
                                    }

                                    if (body_size > 0 && !report_upload_progress(connection, body_size, body_size)) {
                                       if (on_disconnect) on_disconnect();
                                       return;
                                    }

                                    read_stream_response(connection, std::move(on_data), std::move(on_error),
                                                         std::move(on_connect), std::move(on_disconnect));
                                 });
            },
            *connection->socket);
      }

      // Returns false once the caller has cancelled from on_upload_progress, which stops the
      // stream exactly the way disconnect() does. Never called with the connection's lock held,
      // since disconnect() takes it.
      static bool report_upload_progress(const std::shared_ptr<http_stream_connection>& connection, size_t sent,
                                         size_t total)
      {
         if (!connection->on_upload_progress) {
            return true;
         }
         const bool keep_going = connection->on_upload_progress(sent, total);
         if (!keep_going) {
            connection->disconnect();
         }
         return keep_going;
      }

      // Taken before the stream starts its next operation on its socket, and held until it has.
      // Returns a lock that owns nothing when a stop has been asked for: the caller then starts
      // nothing and ends the stream. A stop asked for while no operation was pending - from
      // on_data, on_progress or another thread - cancelled nothing, and is honoured here.
      static std::unique_lock<std::mutex> lock_unless_stopped(const std::shared_ptr<http_stream_connection>& connection)
      {
         std::unique_lock lock(connection->mutex);
         if (connection->should_stop) {
            lock.unlock();
         }
         return lock;
      }

      // Returns false once the caller has cancelled from on_progress, which stops the
      // stream exactly the way disconnect() does and leaves the read loop to unwind
      // through its usual stopped path.
      static bool report_stream_progress(const std::shared_ptr<http_stream_connection>& connection)
      {
         if (!connection->on_progress) {
            return true;
         }
         const bool keep_going =
            connection->on_progress(connection->bytes_received, connection->content_length.value_or(0));
         if (!keep_going) {
            connection->disconnect();
         }
         return keep_going;
      }

      static bool deliver_stream_body(const std::shared_ptr<http_stream_connection>& connection, std::string_view data,
                                      const http_data_handler& on_data)
      {
         on_data(data);
         connection->bytes_received += data.size();
         return report_stream_progress(connection);
      }

      // How much of `available` still belongs to this response's body. Bytes past the end
      // of a length-framed body belong to whatever the peer sends next, so they are never
      // delivered as body no matter that they are already in hand.
      static size_t stream_body_span(const std::shared_ptr<http_stream_connection>& connection, size_t available)
      {
         if (!connection->content_length) {
            return available;
         }
         return (std::min)(available, *connection->content_length - connection->bytes_received);
      }

      static bool stream_body_complete(const std::shared_ptr<http_stream_connection>& connection)
      {
         return connection->content_length && connection->bytes_received >= *connection->content_length;
      }

      // EOF is simply how a body framed by connection close ends, so it is not reported as
      // a failure there. A body the response framed with a Content-Length is a different
      // matter: a close before its last declared byte is an incomplete message
      // (RFC 9112 8), and handing the caller a short body as though it were whole is how a
      // truncated download passes for a complete one. The buffered paths already reject
      // such a response; the streaming path has to say so too.
      static bool stream_read_failure_is_error(const std::shared_ptr<http_stream_connection>& connection,
                                               asio::error_code ec)
      {
         if (connection->should_stop || ec == asio::error::operation_aborted) {
            return false;
         }
         if (ec != asio::error::eof) {
            return true;
         }
         return !stream_body_complete(connection) && connection->content_length.has_value();
      }

      // Called once the response has been read to its framed end.
      static void mark_stream_reusable(const std::shared_ptr<http_stream_connection>& connection)
      {
         if (detail::connection_is_reusable(connection->peer_will_close.load(std::memory_order_relaxed),
                                            *connection->buffer)) {
            connection->response_complete.store(true, std::memory_order_relaxed);
         }
      }

      void read_stream_response(std::shared_ptr<http_stream_connection> connection, http_data_handler on_data,
                                http_error_handler on_error, http_connect_handler on_connect,
                                http_disconnect_handler on_disconnect)
      {
         auto lock = lock_unless_stopped(connection);
         if (!lock) {
            if (on_disconnect) on_disconnect();
            return;
         }

         // Use the connection's unified buffer
         std::visit(
            [&, this](auto& sock) {
               detail::async_bounded_read_until(
                  *sock, *connection->buffer, "\r\n\r\n", max_response_header_size_,
                  [this, connection, on_data = std::move(on_data), on_error = std::move(on_error),
                   on_connect = std::move(on_connect), on_disconnect = std::move(on_disconnect)](
                     asio::error_code ec, std::size_t bytes_transferred) mutable {
                     if (ec || connection->should_stop) {
                        if (on_error && !connection->should_stop) on_error(ec);
                        if (on_disconnect) on_disconnect();
                        return;
                     }

                     // Create a zero-copy string_view of the received headers
                     std::string_view header_data{static_cast<const char*>(connection->buffer->data().data()),
                                                  bytes_transferred};

                     // Parse status line
                     auto line_end = header_data.find("\r\n");
                     if (line_end == std::string_view::npos) {
                        if (on_error) on_error(std::make_error_code(std::errc::protocol_error));
                        if (on_disconnect) on_disconnect();
                        return;
                     }
                     std::string_view status_line = header_data.substr(0, line_end);
                     header_data.remove_prefix(line_end + 2);

                     auto parsed_status = parse_http_status_line(status_line);
                     if (!parsed_status) {
                        if (on_error) on_error(parsed_status.error());
                        if (on_disconnect) on_disconnect();
                        return;
                     }

                     if (detail::is_interim_status(parsed_status->status_code)) {
                        if (++connection->interim_responses > detail::max_interim_responses) {
                           if (on_error) on_error(std::make_error_code(std::errc::protocol_error));
                           if (on_disconnect) on_disconnect();
                           return;
                        }
                        // Discard the interim response and read the next head.
                        connection->buffer->consume(bytes_transferred);
                        read_stream_response(connection, std::move(on_data), std::move(on_error), std::move(on_connect),
                                             std::move(on_disconnect));
                        return;
                     }

                     response response_headers;
                     response_headers.status_code = parsed_status->status_code;

                     // Parse header fields
                     while (!header_data.starts_with("\r\n")) {
                        line_end = header_data.find("\r\n");
                        if (line_end == std::string_view::npos) {
                           if (on_error) on_error(std::make_error_code(std::errc::protocol_error));
                           if (on_disconnect) on_disconnect();
                           return;
                        }

                        std::string_view header_line = header_data.substr(0, line_end);
                        header_data.remove_prefix(line_end + 2);

                        auto colon_pos = header_line.find(':');
                        if (colon_pos != std::string::npos) {
                           std::string_view name = header_line.substr(0, colon_pos);
                           // RFC 9110 5.5 / RFC 9112 5: strip both leading and trailing OWS,
                           // so a value reaches the caller as the field value proper.
                           std::string_view value = detail::trim_optional_whitespace(header_line.substr(colon_pos + 1));

                           response_headers.response_headers.add(std::string(name), std::string(value));
                        }
                     }

                     // Consume all processed header data from the streambuf
                     connection->buffer->consume(bytes_transferred);

                     // The timeout and the head race for the mutex; the loser stands down.
                     std::unique_lock timer_lock(connection->mutex);
                     if (connection->timed_out) {
                        timer_lock.unlock();
                        if (on_disconnect) on_disconnect();
                        return;
                     }
                     connection->is_connected = true;
                     connection->timer->cancel();
                     timer_lock.unlock();

                     connection->peer_will_close.store(
                        detail::response_ends_connection(*parsed_status, response_headers.response_headers),
                        std::memory_order_relaxed);

                     if (on_connect) {
                        on_connect(response_headers);
                     }

                     const bool status_is_error = connection->status_is_error
                                                     ? connection->status_is_error(parsed_status->status_code)
                                                     : parsed_status->status_code >= 400;

                     if (status_is_error) {
                        // Propagate the precise HTTP status via a dedicated error category.
                        if (on_error) on_error(make_http_status_error(parsed_status->status_code));
                        if (on_disconnect) on_disconnect();
                        return;
                     }

                     // Resolve the body framing before a byte of it is read. read_content_length
                     // reports `absent` for a chunked response, so the two framings are never
                     // weighed against each other here either.
                     const auto content_length_field = detail::read_content_length(response_headers.response_headers);
                     if (content_length_field.state == detail::content_length_state::unframed) [[unlikely]] {
                        // RFC 9112 6.3: Content-Length fields that disagree frame no body at all.
                        // Reading one of the two lengths would leave the remainder on the socket
                        // for the next reader to take for a status line, so the response is
                        // refused rather than framed by a guess.
                        if (on_error) on_error(make_error_code(http_client_error::unframed_response));
                        if (on_disconnect) on_disconnect();
                        return;
                     }

                     const bool carries_no_body =
                        detail::response_carries_no_body(connection->head_request, parsed_status->status_code);

                     connection->content_length = carries_no_body ? std::optional<size_t>{0}
                                                  : content_length_field.state == detail::content_length_state::present
                                                     ? std::optional<size_t>{content_length_field.value}
                                                     : std::nullopt;

                     // Report the total before any body arrives, so a caller can refuse the
                     // transfer before it costs anything.
                     if (!report_stream_progress(connection)) {
                        if (on_disconnect) on_disconnect();
                        return;
                     }

                     if (!carries_no_body &&
                         response_headers.response_headers.contains_token("transfer-encoding", "chunked")) {
                        start_chunked_reading(connection, std::move(on_data), std::move(on_error),
                                              std::move(on_disconnect));
                     }
                     else {
                        // A body framed as empty finishes on the first pass through the loop.
                        start_stream_reading(connection, std::move(on_data), std::move(on_error),
                                             std::move(on_disconnect));
                     }
                  });
            },
            *connection->socket);
      }

      void start_chunked_reading(std::shared_ptr<http_stream_connection> connection, http_data_handler on_data,
                                 http_error_handler on_error, http_disconnect_handler on_disconnect)
      {
         // Begin the chunk parsing loop.
         // The buffer may already contain the first chunk size line or more data.
         read_chunk_size(connection, std::move(on_data), std::move(on_error), std::move(on_disconnect));
      }

      void read_chunk_size(std::shared_ptr<http_stream_connection> connection, http_data_handler on_data,
                           http_error_handler on_error, http_disconnect_handler on_disconnect)
      {
         // Every way into the next chunk passes here: the first after the head, the posted one after
         // a chunk delivered from the buffer, and the one after a chunk read from the socket.
         auto lock = lock_unless_stopped(connection);
         if (!lock) {
            if (on_disconnect) on_disconnect();
            return;
         }

         std::visit(
            [&, this](auto& sock) {
               detail::async_bounded_read_until(
                  *sock, *connection->buffer, "\r\n", max_response_header_size_,
                  [this, connection, on_data = std::move(on_data), on_error = std::move(on_error),
                   on_disconnect = std::move(on_disconnect)](asio::error_code ec,
                                                             std::size_t bytes_transferred) mutable {
                     if (ec || connection->should_stop) {
                        // Before the terminal chunk, EOF means the body was cut short: an incomplete
                        // message (RFC 9112 7.1), reported like a short Content-Length body.
                        if (ec != asio::error::operation_aborted && !connection->should_stop)
                           if (on_error) on_error(ec);
                        if (on_disconnect) on_disconnect();
                        return;
                     }

                     std::string_view line_view{static_cast<const char*>(connection->buffer->data().data()),
                                                bytes_transferred - 2}; // -2 to exclude CRLF

                     const auto parsed_size = detail::parse_chunk_size(line_view);
                     if (!parsed_size) {
                        if (on_error) on_error(std::make_error_code(std::errc::protocol_error));
                        if (on_disconnect) on_disconnect();
                        return;
                     }
                     const size_t chunk_size = *parsed_size;

                     if (chunk_size == 0) {
                        // Terminal chunk. The trailer section and the final CRLF still sit in
                        // front of the next response, so the socket is only reusable once they
                        // have been consumed too (RFC 9112 7.1).
                        connection->buffer->consume(bytes_transferred - 2); // consume_trailers needs the CRLF
                        consume_trailers(connection, std::move(on_disconnect));
                        return;
                     }

                     // Consume the size line and CRLF from the buffer
                     connection->buffer->consume(bytes_transferred);

                     read_chunk_body(connection, chunk_size, std::move(on_data), std::move(on_error),
                                     std::move(on_disconnect));
                  });
            },
            *connection->socket);
      }

      // After the terminal chunk, skip the optional trailer section and the final CRLF
      // (RFC 9112 7.1.2). Only then does the socket sit at the start of whatever the
      // server sends next, which is the one state that makes it reusable.
      //
      // The buffer starts with the CRLF that ended the terminal chunk's size line, so the first
      // CRLF CRLF ends the section whether or not it holds any trailers.
      void consume_trailers(std::shared_ptr<http_stream_connection> connection, http_disconnect_handler on_disconnect)
      {
         auto lock = lock_unless_stopped(connection);
         if (!lock) {
            if (on_disconnect) on_disconnect();
            return;
         }

         std::visit(
            [&, this](auto& sock) {
               detail::async_bounded_read_until(*sock, *connection->buffer, "\r\n\r\n", max_response_header_size_,
                                                [connection, on_disconnect = std::move(on_disconnect)](
                                                   asio::error_code ec, std::size_t bytes_transferred) mutable {
                                                   // The body is already delivered in full, so a failure here is not
                                                   // reported to the caller - it only means the socket cannot be
                                                   // reused.
                                                   if (!ec && !connection->should_stop) {
                                                      connection->buffer->consume(bytes_transferred);
                                                      mark_stream_reusable(connection);
                                                   }
                                                   if (on_disconnect) on_disconnect();
                                                });
            },
            *connection->socket);
      }

      // Reads the rest of a chunk: `remaining` bytes of data, then CRLF. A chunk that fits the buffer
      // reaches on_data whole. The server chooses the size, so one that does not fit is delivered a
      // buffer at a time; the read below completes without error once the buffer is full.
      void read_chunk_body(std::shared_ptr<http_stream_connection> connection, size_t remaining,
                           http_data_handler on_data, http_error_handler on_error,
                           http_disconnect_handler on_disconnect)
      {
         // Leaves no room for the trailing CRLF: remaining + 2 would wrap.
         if (remaining > (std::numeric_limits<size_t>::max)() - 2) [[unlikely]] {
            if (on_error) on_error(std::make_error_code(std::errc::protocol_error));
            if (on_disconnect) on_disconnect();
            return;
         }

         const size_t wanted = (std::min)(remaining + 2, connection->buffer->max_size());
         if (connection->buffer->size() >= wanted) {
            deliver_chunk_body(connection, remaining, std::move(on_data), std::move(on_error),
                               std::move(on_disconnect));
            return;
         }

         // We need to read more from the socket.
         auto lock = lock_unless_stopped(connection);
         if (!lock) {
            if (on_disconnect) on_disconnect();
            return;
         }

         std::visit(
            [&, this](auto& sock) {
               asio::async_read(
                  *sock, *connection->buffer, asio::transfer_exactly(wanted - connection->buffer->size()),
                  [this, connection, remaining, on_data = std::move(on_data), on_error = std::move(on_error),
                   on_disconnect = std::move(on_disconnect)](asio::error_code ec, std::size_t) mutable {
                     if (ec || connection->should_stop) {
                        // Before the terminal chunk, EOF means the body was cut short: an incomplete
                        // message (RFC 9112 7.1), reported like a short Content-Length body.
                        if (ec != asio::error::operation_aborted && !connection->should_stop)
                           if (on_error) on_error(ec);
                        if (on_disconnect) on_disconnect();
                        return;
                     }

                     deliver_chunk_body(connection, remaining, std::move(on_data), std::move(on_error),
                                        std::move(on_disconnect));
                  });
            },
            *connection->socket);
      }

      // Hands on_data what is buffered of a chunk with `remaining` bytes of data left. The buffer holds
      // all of them and the CRLF, or is full.
      void deliver_chunk_body(std::shared_ptr<http_stream_connection> connection, size_t remaining,
                              http_data_handler on_data, http_error_handler on_error,
                              http_disconnect_handler on_disconnect)
      {
         const std::string_view buffered{static_cast<const char*>(connection->buffer->data().data()),
                                         connection->buffer->size()};
         const std::string_view data = buffered.substr(0, remaining);
         const bool ends_chunk = buffered.size() >= remaining + 2;

         // Without the CRLF the chunk-size and the data disagree, and where the next chunk starts is
         // not known (RFC 9112 7.1).
         if (ends_chunk && buffered.substr(remaining, 2) != "\r\n") {
            if (on_error) on_error(std::make_error_code(std::errc::protocol_error));
            if (on_disconnect) on_disconnect();
            return;
         }

         const size_t delivered = data.size();
         const bool keep_going = data.empty() || deliver_stream_body(connection, data, on_data);
         connection->buffer->consume(delivered + (ends_chunk ? 2 : 0));
         if (!keep_going) {
            if (on_disconnect) on_disconnect();
            return;
         }

         // Either way the next step is a read, which never completes inline, so this does not recurse
         // however many chunks are buffered.
         if (ends_chunk) {
            read_chunk_size(connection, std::move(on_data), std::move(on_error), std::move(on_disconnect));
         }
         else {
            read_chunk_body(connection, remaining - delivered, std::move(on_data), std::move(on_error),
                            std::move(on_disconnect));
         }
      }

      // The one body read loop: whatever is already buffered goes out, then the framing
      // decides whether the stream is over or another read is due. The strategy decides
      // only how much a single read may take, never where the body ends.
      void start_stream_reading(std::shared_ptr<http_stream_connection> connection, http_data_handler on_data,
                                http_error_handler on_error, http_disconnect_handler on_disconnect)
      {
         if (const size_t span = stream_body_span(connection, connection->buffer->size()); span > 0) {
            std::string_view data{static_cast<const char*>(connection->buffer->data().data()), span};
            const bool keep_going = deliver_stream_body(connection, data, on_data);
            connection->buffer->consume(span);
            if (!keep_going) {
               if (on_disconnect) on_disconnect();
               return;
            }
         }

         if (connection->should_stop) {
            if (on_disconnect) on_disconnect();
            return;
         }

         // A length-framed body ends at its last byte, not at the peer's close: waiting on
         // a read that the framing says will never carry body would stall the stream until
         // the connection dropped, and would forfeit a socket that is ready to be reused.
         if (stream_body_complete(connection)) {
            mark_stream_reusable(connection);
            if (on_disconnect) on_disconnect();
            return;
         }

         auto resume = [this, connection, on_data, on_error, on_disconnect](asio::error_code ec,
                                                                            std::size_t bytes_transferred) {
            if (ec || connection->should_stop) {
               if (stream_read_failure_is_error(connection, ec)) {
                  if (on_error) on_error(ec);
               }
               if (on_disconnect) on_disconnect();
               return;
            }

            if (connection->strategy == stream_read_strategy::immediate_delivery) {
               connection->buffer->commit(bytes_transferred); // async_read commits for itself
            }
            start_stream_reading(connection, on_data, on_error, on_disconnect);
         };

         auto lock = lock_unless_stopped(connection);
         if (!lock) {
            if (on_disconnect) on_disconnect();
            return;
         }

         std::visit(
            [&](auto& sock) {
               if (connection->strategy == stream_read_strategy::bulk_transfer) {
                  // transfer_at_least(1) is free to take more in one go, for throughput.
                  asio::async_read(*sock, *connection->buffer, asio::transfer_at_least(1), std::move(resume));
               }
               else {
                  // Immediate delivery hands over whatever has arrived, so it reads into a
                  // bounded window: no more than the body has left, so a read cannot run past
                  // the body and strand the next response's bytes in this buffer, and no more
                  // than the buffer can hold, which a small max_buffer_size would otherwise
                  // overrun.
                  constexpr size_t max_read_size = 8192;
                  const size_t window = (std::min)(stream_body_span(connection, max_read_size),
                                                   connection->buffer->max_size() - connection->buffer->size());
                  sock->async_read_some(connection->buffer->prepare(window), std::move(resume));
               }
            },
            *connection->socket);
      }

      // Drives one request to its final response, following 3xx hops while the client is
      // configured to. The common case - no redirect, or following switched off - costs
      // one status-code test on top of the single exchange below.
      std::expected<response, std::error_code> perform_sync_request(const std::string& method, const url_parts& url,
                                                                    const std::string& body,
                                                                    const glz::http_headers& headers)
      {
         const auto deadline = deadline_from_now();
         auto result = perform_sync_exchange(method, url, body, headers, deadline);
         if (max_redirects_ == 0 || !result || !is_redirect_status(result->status_code)) {
            return result;
         }

         // A hop is being taken, so the request now has to be carried and rewritten;
         // copying it here keeps that cost off the straight-through path.
         detail::redirect_request request{method, url, body, headers, 0};
         do {
            if (auto applied = detail::apply_redirect(*result, request, max_redirects_); !applied) {
               return std::unexpected(applied.error());
            }
            result = perform_sync_exchange(request.method, request.url, request.body, request.headers, deadline);
         } while (result && is_redirect_status(result->status_code));

         return result;
      }

      // A single request/response exchange, including the one transparent retry a stale
      // pooled connection warrants.
      std::expected<response, std::error_code> perform_sync_exchange(const std::string& method, const url_parts& url,
                                                                     const std::string& body,
                                                                     const glz::http_headers& headers,
                                                                     const detail::request_deadline& deadline)
      {
         const bool use_https = (url.protocol == "https");

#ifndef GLZ_ENABLE_SSL
         if (use_https) {
            return std::unexpected(make_error_code(ssl_error::ssl_not_supported));
         }
#endif

         auto acquired = connection_pool->acquire(url.host, url.port, use_https, deadline);
         const bool idempotent = is_idempotent_method(method);

         // Build the wire bytes once. If retry fires, the same bytes are written on
         // the fresh socket: no rebuild, no extra body copy.
         const std::string request_str = detail::build_http_request_bytes(method, url, use_https, body, headers);

         const bool head_request = method == "HEAD";
         auto attempt = perform_sync_request_attempt(url, request_str, use_https, head_request,
                                                     std::move(acquired.socket), deadline);

         // Retry once if and only if: idempotent method, server has not yet started
         // sending a response (so the request bytes were not processed), and the error
         // is the kind that indicates a connection problem rather than an application
         // failure. This catches both stale pooled connections and fresh connections
         // that fail before the server can read (listener overload, server-side close
         // immediately after accept, mid-write RST, etc.).
         if (idempotent && !attempt.outcome && !attempt.response_started &&
             is_retriable_pool_error(attempt.outcome.error())) {
            auto fresh = connection_pool->create_fresh_connection(use_https);
            attempt =
               perform_sync_request_attempt(url, request_str, use_https, head_request, std::move(fresh), deadline);
         }

         // The system reports a connection that it gave up on with the same code, so the clock decides
         // whether it was the request's own limit that ran out.
         static const std::error_code socket_timed_out = make_error_code(asio::error::timed_out);
         if (deadline && !attempt.outcome && attempt.outcome.error() == socket_timed_out &&
             std::chrono::steady_clock::now() >= *deadline) {
            return std::unexpected(std::make_error_code(std::errc::timed_out));
         }

         return std::move(attempt.outcome);
      }

      sync_attempt_outcome perform_sync_request_attempt(const url_parts& url, const std::string& request_str,
                                                        bool use_https, bool head_request, socket_variant socket_var,
                                                        const detail::request_deadline& deadline)
      {
         sync_attempt_outcome r{};

         try {
            // If socket is not connected, connect it synchronously
            if (!detail::socket_is_open(socket_var)) {
               std::visit(
                  [&](auto& sock) {
                     // The underlying TCP socket
                     tcp_socket* tcp_sock;
                     if constexpr (requires { sock->next_layer(); }) {
                        tcp_sock = &sock->next_layer();
                     }
                     else {
                        tcp_sock = sock.get();
                     }

                     if (deadline) {
                        asio::error_code ec;
                        const auto endpoints = detail::resolve_before(url.host, url.port, *deadline, ec);
                        if (!ec) {
                           tcp_sock->connect_before(endpoints, *deadline, ec);
                        }
                        if (ec) {
                           throw asio::system_error(ec);
                        }
                     }
                     else {
                        asio::ip::tcp::resolver resolver(io_executor);
                        asio::connect(*tcp_sock, resolver.resolve(url.host, std::to_string(url.port)));
                     }
                  },
                  socket_var);

#ifdef GLZ_ENABLE_SSL
               // Perform SSL handshake for HTTPS connections
               if (use_https) {
                  auto& ssl_sock = std::get<std::shared_ptr<ssl_socket>>(socket_var);

                  // Set SNI hostname for virtual hosting support
                  if (!detail::configure_ssl_client_hostname(*ssl_sock, url.host)) {
                     detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
                     r.outcome = std::unexpected(make_error_code(ssl_error::sni_hostname_failed));
                     return r;
                  }

                  // Perform the SSL handshake
                  asio::error_code handshake_ec;
                  ssl_sock->handshake(asio::ssl::stream_base::client, handshake_ec);
                  if (handshake_ec) {
                     detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
                     r.outcome = std::unexpected(handshake_ec);
                     return r;
                  }
               }
#endif
            }

            // Send pre-built request bytes synchronously
            std::visit([&](auto& sock) { asio::write(*sock, asio::buffer(request_str)); }, socket_var);

            // Read response headers synchronously, discarding interim (1xx) responses
            asio::streambuf response_buffer;
            asio::error_code ec;
            size_t header_bytes{};
            std::string_view header_data;
            size_t line_end{};
            std::expected<HttpStatusLine, std::error_code> parsed_status;
            size_t interim_responses = 0;
            while (true) {
               header_bytes = std::visit(
                  [&](auto& sock) {
                     return detail::bounded_read_until(*sock, response_buffer, "\r\n\r\n", max_response_header_size_,
                                                       ec);
                  },
                  socket_var);
               if (ec) {
                  detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
                  r.outcome = std::unexpected(ec);
                  return r;
               }

               // Headers received: from this point on, the server has begun responding and
               // a retry of this exact request would re-execute server-side work that has
               // already happened. Mark response_started so perform_sync_request will not
               // retry on subsequent failures.
               r.response_started = true;

               // Create a zero-copy view of the header data
               header_data = {static_cast<const char*>(response_buffer.data().data()), header_bytes};

               // Parse status line from the view
               line_end = header_data.find("\r\n");
               if (line_end == std::string_view::npos) {
                  r.outcome = std::unexpected(std::make_error_code(std::errc::protocol_error));
                  return r;
               }
               std::string_view status_line = header_data.substr(0, line_end);
               header_data.remove_prefix(line_end + 2); // Advance past status line

               parsed_status = parse_http_status_line(status_line);
               if (!parsed_status) {
                  r.outcome = std::unexpected(parsed_status.error());
                  return r;
               }

               if (!detail::is_interim_status(parsed_status->status_code)) {
                  break;
               }
               if (++interim_responses > detail::max_interim_responses) {
                  detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
                  r.outcome = std::unexpected(std::make_error_code(std::errc::protocol_error));
                  return r;
               }
               response_buffer.consume(header_bytes);
            }

            // Parse headers from the view
            glz::http_headers response_headers;

            while (!header_data.starts_with("\r\n")) {
               line_end = header_data.find("\r\n");
               if (line_end == std::string_view::npos) {
                  r.outcome = std::unexpected(std::make_error_code(std::errc::protocol_error));
                  return r;
               }
               std::string_view header_line = header_data.substr(0, line_end);
               header_data.remove_prefix(line_end + 2);

               auto colon_pos = header_line.find(':');
               if (colon_pos != std::string::npos) {
                  std::string_view name = header_line.substr(0, colon_pos);
                  // RFC 9110 5.5 / RFC 9112 5: a field value excludes both leading and
                  // trailing OWS, and a recipient MUST strip them before evaluating it.
                  // "Content-Length: 3 " is legal, so keeping the trailing space would
                  // leave a value no strict parse of the field can accept.
                  std::string_view value = detail::trim_optional_whitespace(header_line.substr(colon_pos + 1));

                  response_headers.add(std::string(name), std::string(value));
               }
            }

            const auto content_length_field = detail::read_content_length(response_headers);
            if (content_length_field.state == detail::content_length_state::unframed) [[unlikely]] {
               // The body boundary is unknowable, so the socket cannot be handed
               // back to the pool: whatever is left on it would be read as the
               // head of an unrelated response.
               detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
               r.outcome = std::unexpected(make_error_code(http_client_error::unframed_response));
               return r;
            }
            // A bodyless reply is read as an empty Content-Length body, whatever it frames.
            const bool carries_no_body = detail::response_carries_no_body(head_request, parsed_status->status_code);
            const size_t content_length = carries_no_body ? 0 : content_length_field.value;
            const bool has_content_length =
               carries_no_body || content_length_field.state == detail::content_length_state::present;
            const bool is_chunked = !carries_no_body && response_headers.contains_token("Transfer-Encoding", "chunked");
            bool connection_close = detail::response_ends_connection(*parsed_status, response_headers);

            // Consume header data, leaving only the over-read body part.
            response_buffer.consume(header_bytes);

            // Reject responses that exceed the configured body size limit
            if (max_response_body_size_ > 0 && !is_chunked && content_length > max_response_body_size_) {
               detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
               r.outcome = std::unexpected(make_error_code(http_client_error::response_too_large));
               return r;
            }

            std::string response_body;

            if (is_chunked) {
               // Read chunked transfer-encoded body
               while (true) {
                  // Read chunk size line (hex digits followed by CRLF)
                  asio::error_code read_ec;
                  const size_t line_size = std::visit(
                     [&](auto& sock) {
                        return detail::bounded_read_until(*sock, response_buffer, "\r\n", max_response_header_size_,
                                                          read_ec);
                     },
                     socket_var);
                  if (read_ec) {
                     detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
                     r.outcome = std::unexpected(read_ec);
                     return r;
                  }

                  // Parse chunk size from the buffer
                  const std::string_view size_line{static_cast<const char*>(response_buffer.data().data()),
                                                   line_size - 2}; // exclude CRLF
                  const auto parsed_size = detail::parse_chunk_size(size_line);
                  if (!parsed_size) {
                     r.outcome = std::unexpected(std::make_error_code(std::errc::protocol_error));
                     return r;
                  }
                  const size_t chunk_size = *parsed_size;

                  if (chunk_size == 0) {
                     // Terminal chunk; skip optional trailers and the final CRLF (RFC 9112 7.1.2). The
                     // CRLF that ended the size line is left in place, so the first CRLF CRLF ends the
                     // section whether or not it holds any trailers. The body is already complete, so
                     // a failure here only means the socket cannot be reused.
                     response_buffer.consume(line_size - 2);
                     const size_t trailers_size = std::visit(
                        [&](auto& sock) {
                           return detail::bounded_read_until(*sock, response_buffer, "\r\n\r\n",
                                                             max_response_header_size_, read_ec);
                        },
                        socket_var);
                     if (read_ec) {
                        connection_close = true;
                     }
                     response_buffer.consume(trailers_size);
                     break;
                  }

                  // Consume the chunk size line + CRLF
                  response_buffer.consume(line_size);

                  // Check accumulated body size against limit before reading chunk data
                  if (detail::exceeds_body_limit(response_body.size(), chunk_size, max_response_body_size_)) {
                     detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
                     r.outcome = std::unexpected(make_error_code(http_client_error::response_too_large));
                     return r;
                  }

                  // A chunk size that leaves no room for the trailing CRLF wraps chunk_size + 2
                  // below and appends with a bogus length, so reject it as malformed.
                  if (chunk_size > (std::numeric_limits<size_t>::max)() - 2) {
                     detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
                     r.outcome = std::unexpected(std::make_error_code(std::errc::protocol_error));
                     return r;
                  }

                  // Read chunk data + trailing CRLF
                  size_t total_needed = chunk_size + 2; // data + CRLF
                  if (response_buffer.size() < total_needed) {
                     size_t to_read = total_needed - response_buffer.size();
                     std::visit(
                        [&](auto& sock) {
                           asio::read(*sock, response_buffer, asio::transfer_exactly(to_read), read_ec);
                        },
                        socket_var);
                     if (read_ec) {
                        detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
                        r.outcome = std::unexpected(read_ec);
                        return r;
                     }
                  }

                  if (!detail::take_chunk(response_buffer, chunk_size, response_body)) {
                     detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
                     r.outcome = std::unexpected(std::make_error_code(std::errc::protocol_error));
                     return r;
                  }
               }
            }
            else if (!has_content_length) {
               // No Content-Length and not chunked: the body runs to the connection close (RFC 9112
               // 6.3), whether or not the response asked for one. Framing it as empty instead leaves
               // the body on the socket, and the pool hands that socket to the next request, which
               // reads those octets as its own status line.
               // Read incrementally to enforce max_response_body_size_ without unbounded allocation
               asio::error_code read_ec;
               while (true) {
                  std::visit(
                     [&](auto& sock) { asio::read(*sock, response_buffer, asio::transfer_at_least(1), read_ec); },
                     socket_var);
                  // Checked before the end is: the whole body may have arrived with the head,
                  // leaving this read nothing but the close.
                  if (max_response_body_size_ > 0 && response_buffer.size() > max_response_body_size_) {
                     detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
                     r.outcome = std::unexpected(make_error_code(http_client_error::response_too_large));
                     return r;
                  }
                  if (read_ec) break;
               }

               if (read_ec != asio::error::eof) {
                  detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
                  r.outcome = std::unexpected(read_ec);
                  return r;
               }

               response_body.assign(static_cast<const char*>(response_buffer.data().data()), response_buffer.size());
               connection_close = true;
            }
            else {
               // Read body based on content-length
               size_t body_in_buffer = response_buffer.size();
               if (content_length > body_in_buffer) {
                  size_t remaining_to_read = content_length - body_in_buffer;
                  asio::error_code read_ec;
                  std::visit(
                     [&](auto& sock) {
                        asio::read(*sock, response_buffer, asio::transfer_exactly(remaining_to_read), read_ec);
                     },
                     socket_var);
                  if (read_ec) {
                     detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
                     r.outcome = std::unexpected(read_ec);
                     return r;
                  }
               }

               response_body.assign(static_cast<const char*>(response_buffer.data().data()),
                                    (std::min)(content_length, response_buffer.size()));
               response_buffer.consume(response_body.size());
            }

            response resp;
            resp.status_code = parsed_status->status_code;
            resp.response_headers = std::move(response_headers);
            resp.response_body = std::move(response_body);

            if (detail::connection_is_reusable(connection_close, response_buffer)) {
               connection_pool->return_connection(url.host, url.port, use_https, socket_var);
            }
            // Otherwise the connection closes when socket_var goes out of scope.

            r.outcome = std::move(resp);
            return r;
         }
         catch (const asio::system_error& e) {
            detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
            r.outcome = std::unexpected(e.code());
            return r;
         }
         catch (...) {
            detail::close_socket(socket_var, connection_pool->graceful_ssl_shutdown());
            r.outcome = std::unexpected(std::make_error_code(std::errc::connection_refused));
            return r;
         }
      }

      // Async counterpart of perform_sync_request: the user handler is called once, with
      // the response at the end of the redirect chain.
      template <typename CompletionHandler>
      void perform_request_async(const std::string& method, const url_parts& url, const std::string& body,
                                 const glz::http_headers& headers, CompletionHandler&& handler)
      {
         using handler_t = std::decay_t<CompletionHandler>;
         using result_type = std::expected<response, std::error_code>;
         // Shared because a std::function has to be copyable, and the caller's handler need not be
         std::function<void(result_type)> caller =
            [user_handler = std::make_shared<handler_t>(std::forward<CompletionHandler>(handler))](result_type result) {
               (*user_handler)(std::move(result));
            };

         const auto at = deadline_from_now();
         if (!at) {
            start_async_request(method, url, body, headers, nullptr,
                                async_result_handler{io_executor, std::move(caller)});
            return;
         }

         // The steps run on the strand that the deadline's timer does
         auto deadline = std::make_shared<async_request_deadline>(*at, io_executor, std::move(caller));
         deadline->start();
         start_async_request(method, url, body, headers, deadline,
                             async_result_handler{deadline->strand, [deadline](result_type result) {
                                                     deadline->finish(std::move(result));
                                                  }});
      }

      template <typename CompletionHandler>
      void start_async_request(const std::string& method, const url_parts& url, const std::string& body,
                               const glz::http_headers& headers, std::shared_ptr<async_request_deadline> deadline,
                               CompletionHandler&& handler)
      {
         if (max_redirects_ == 0) {
            perform_async_exchange(method, url, body, headers, std::move(deadline),
                                   std::forward<CompletionHandler>(handler));
            return;
         }

         using handler_t = std::decay_t<CompletionHandler>;
         // The request outlives each exchange, since a hop rewrites it and sends it again
         // from a completion handler running on an io thread.
         // Braced-then-moved rather than make_shared's parenthesized form: the parenthesized
         // aggregate initialization of P0960 is newer than some of the compilers glaze
         // supports.
         auto request =
            std::make_shared<detail::redirect_request>(detail::redirect_request{method, url, body, headers, 0});
         auto user_handler = std::make_shared<handler_t>(std::forward<CompletionHandler>(handler));
         perform_async_exchange_following_redirects<handler_t>(std::move(request), std::move(deadline),
                                                               std::move(user_handler));
      }

      // Recurses through the same instantiation on every hop, so the chain is one lambda
      // type deep however many redirects the server sends.
      template <typename Handler>
      void perform_async_exchange_following_redirects(std::shared_ptr<detail::redirect_request> request,
                                                      std::shared_ptr<async_request_deadline> deadline,
                                                      std::shared_ptr<Handler> user_handler)
      {
         const auto executor = user_handler->executor;
         perform_async_exchange(
            request->method, request->url, request->body, request->headers, deadline,
            async_result_handler{executor, [this, request, deadline,
                                            user_handler](std::expected<response, std::error_code> result) mutable {
                                    if (!result || !is_redirect_status(result->status_code)) {
                                       (*user_handler)(std::move(result));
                                       return;
                                    }
                                    if (auto applied = detail::apply_redirect(*result, *request, max_redirects_);
                                        !applied) {
                                       (*user_handler)(std::unexpected(applied.error()));
                                       return;
                                    }
                                    perform_async_exchange_following_redirects<Handler>(
                                       std::move(request), std::move(deadline), std::move(user_handler));
                                 }});
      }

      template <typename CompletionHandler>
      void perform_async_exchange(const std::string& method, const url_parts& url, const std::string& body,
                                  const glz::http_headers& headers, std::shared_ptr<async_request_deadline> deadline,
                                  CompletionHandler&& handler)
      {
         const auto executor = handler.executor;
         const bool use_https = (url.protocol == "https");

#ifndef GLZ_ENABLE_SSL
         if (use_https) {
            asio::post(executor, [handler = std::forward<CompletionHandler>(handler)]() mutable {
               handler(std::unexpected(make_error_code(ssl_error::ssl_not_supported)));
            });
            return;
         }
#endif

         auto acquired = connection_pool->acquire(url.host, url.port, use_https,
                                                  deadline ? detail::request_deadline{deadline->at} : std::nullopt);
         auto socket_var = std::make_shared<socket_variant>(std::move(acquired.socket));

         // Build the wire bytes once. This is shared by the original attempt and any
         // retry, and by every async lambda capture in the chain - those just bump the
         // shared_ptr refcount instead of copying the request body and header map.
         auto request_bytes =
            std::make_shared<std::string>(detail::build_http_request_bytes(method, url, use_https, body, headers));

         // Non-idempotent methods (POST, PATCH) are never retried because the client
         // cannot tell whether a write+read failure means the server already processed
         // the request. Forward directly without wrapping; no per-attempt state needed.
         const bool head_request = method == "HEAD";
         auto make_state = [head_request, deadline] {
            auto state = std::make_shared<async_attempt_state>();
            state->deadline = deadline;
            state->head_request = head_request;
            return state;
         };

         if (!is_idempotent_method(method)) {
            auto state = make_state();
            do_perform_request_async_attempt(socket_var, request_bytes, url, use_https, state,
                                             std::forward<CompletionHandler>(handler));
            return;
         }

         // Idempotent: wrap the user handler so a retriable failure with no response
         // bytes received yet triggers exactly one retry on a fresh connection. This
         // catches both stale pooled connections AND fresh connections that fail before
         // the server can read (listener overload, immediate close after accept,
         // mid-write RST, etc.).
         auto state = make_state();

         using handler_t = std::decay_t<CompletionHandler>;
         auto user_handler_ptr = std::make_shared<handler_t>(std::forward<CompletionHandler>(handler));

         auto retry_handler = [this, executor, request_bytes, url, use_https, user_handler_ptr, state,
                               make_state](std::expected<response, std::error_code> result) mutable {
            // The deadline closes the socket, which is no reason to try another
            const bool expired = state->deadline && state->deadline->expired;
            if (!result && !expired && !state->response_started.load() && is_retriable_pool_error(result.error())) {
               auto fresh = std::make_shared<socket_variant>(connection_pool->create_fresh_connection(use_https));
               // Fresh attempt gets its own state so the retry's response_started signal
               // is tracked independently of the failed first attempt.
               auto new_state = make_state();
               do_perform_request_async_attempt(
                  fresh, request_bytes, url, use_https, new_state,
                  async_result_handler{executor, [user_handler_ptr](std::expected<response, std::error_code> r) {
                                          (*user_handler_ptr)(std::move(r));
                                       }});
               return;
            }
            (*user_handler_ptr)(std::move(result));
         };

         do_perform_request_async_attempt(socket_var, request_bytes, url, use_https, state,
                                          async_result_handler{executor, std::move(retry_handler)});
      }

      template <typename CompletionHandler>
      void do_perform_request_async_attempt(std::shared_ptr<socket_variant> socket_var,
                                            std::shared_ptr<std::string> request_bytes, const url_parts& url,
                                            bool use_https, std::shared_ptr<async_attempt_state> state,
                                            CompletionHandler&& handler)
      {
         if (!state->deadline) {
            run_async_attempt(socket_var, request_bytes, url, use_https, state,
                              std::forward<CompletionHandler>(handler));
            return;
         }

         // The first attempt comes from the caller's thread, and has to join the timer on the strand
         asio::dispatch(state->deadline->strand, [this, socket_var, request_bytes, url, use_https, state,
                                                  handler = std::forward<CompletionHandler>(handler)]() mutable {
            if (!state->deadline->watch(socket_var)) {
               handler(std::unexpected(std::make_error_code(std::errc::timed_out)));
               return;
            }
            run_async_attempt(socket_var, request_bytes, url, use_https, state, std::move(handler));
         });
      }

      template <typename CompletionHandler>
      void run_async_attempt(std::shared_ptr<socket_variant> socket_var, std::shared_ptr<std::string> request_bytes,
                             const url_parts& url, bool use_https, std::shared_ptr<async_attempt_state> state,
                             CompletionHandler&& handler)
      {
         if (detail::socket_is_open(*socket_var)) {
            send_request(socket_var, request_bytes, url, use_https, state, std::forward<CompletionHandler>(handler));
         }
         else {
            const auto executor = handler.executor;
            if (state->deadline) {
               state->deadline->resolving = true;
            }
            auto resolver = std::make_shared<asio::ip::tcp::resolver>(io_executor);
            resolver->async_resolve(
               url.host, std::to_string(url.port),
               asio::bind_executor(
                  executor, [this, socket_var, resolver, request_bytes, url, use_https, state,
                             handler = std::forward<CompletionHandler>(handler)](
                               asio::error_code ec, asio::ip::tcp::resolver::results_type results) mutable {
                     if (state->deadline) {
                        state->deadline->resolving = false;
                        if (state->deadline->finished) {
                           return; // The caller has its answer, and may have destroyed the client since
                        }
                     }
                     if (ec) {
                        handler(std::unexpected(ec));
                        return;
                     }

                     connect_and_send(socket_var, results, request_bytes, url, use_https, state, std::move(handler));
                  }));
         }
      }

      template <typename CompletionHandler>
      void connect_and_send(std::shared_ptr<socket_variant> socket_var, asio::ip::tcp::resolver::results_type results,
                            std::shared_ptr<std::string> request_bytes, const url_parts& url, bool use_https,
                            std::shared_ptr<async_attempt_state> state, CompletionHandler&& handler)
      {
         const auto executor = handler.executor;
         // Get the underlying TCP socket for connection
         std::visit(
            [&, this](auto& sock) {
               asio::ip::tcp::socket* tcp_sock;
               if constexpr (requires { sock->next_layer(); }) {
                  tcp_sock = &sock->next_layer();
               }
               else {
                  tcp_sock = sock.get();
               }

               asio::async_connect(
                  *tcp_sock, results,
                  asio::bind_executor(executor, [this, socket_var, request_bytes, url, use_https, state,
                                                 handler = std::forward<CompletionHandler>(handler)](
                                                   asio::error_code ec, const asio::ip::tcp::endpoint&) mutable {
                     if (ec) {
                        handler(std::unexpected(ec));
                        return;
                     }

#ifdef GLZ_ENABLE_SSL
                     if (use_https) {
                        perform_ssl_handshake(socket_var, request_bytes, url, state, std::move(handler));
                     }
                     else
#endif
                     {
                        send_request(socket_var, request_bytes, url, use_https, state, std::move(handler));
                     }
                  }));
            },
            *socket_var);
      }

#ifdef GLZ_ENABLE_SSL
      template <typename CompletionHandler>
      void perform_ssl_handshake(std::shared_ptr<socket_variant> socket_var, std::shared_ptr<std::string> request_bytes,
                                 const url_parts& url, std::shared_ptr<async_attempt_state> state,
                                 CompletionHandler&& handler)
      {
         const auto executor = handler.executor;
         auto& ssl_sock = std::get<std::shared_ptr<ssl_socket>>(*socket_var);

         // Set SNI hostname for virtual hosting support
         if (!detail::configure_ssl_client_hostname(*ssl_sock, url.host)) {
            asio::post(executor, [handler = std::forward<CompletionHandler>(handler)]() mutable {
               handler(std::unexpected(make_error_code(ssl_error::sni_hostname_failed)));
            });
            return;
         }

         ssl_sock->async_handshake(asio::ssl::stream_base::client,
                                   asio::bind_executor(executor, [this, socket_var, request_bytes, url, state,
                                                                  handler = std::forward<CompletionHandler>(handler)](
                                                                    asio::error_code ec) mutable {
                                      if (ec) {
                                         handler(std::unexpected(ec));
                                         return;
                                      }

                                      send_request(socket_var, request_bytes, url, true, state, std::move(handler));
                                   }));
      }
#endif

      template <typename CompletionHandler>
      void send_request(std::shared_ptr<socket_variant> socket_var, std::shared_ptr<std::string> request_bytes,
                        const url_parts& url, bool use_https, std::shared_ptr<async_attempt_state> state,
                        CompletionHandler&& handler)
      {
         const auto executor = handler.executor;
         if (use_https && state->deadline) {
            // A TLS shutdown on an error path blocks, which holds up the timer along with the strand
            asio::error_code ec;
            detail::set_socket_deadline(*socket_var, state->deadline->at, ec);
            if (ec) {
               asio::post(executor, [ec, handler = std::forward<CompletionHandler>(handler)]() mutable {
                  handler(std::unexpected(ec));
               });
               return;
            }
         }

         std::visit(
            [&, this](auto& sock) {
               asio::async_write(*sock, asio::buffer(*request_bytes),
                                 asio::bind_executor(executor, [this, socket_var, request_bytes, url, use_https, state,
                                                                handler = std::forward<CompletionHandler>(handler)](
                                                                  asio::error_code ec, std::size_t) mutable {
                                    if (ec) {
                                       handler(std::unexpected(ec));
                                       return;
                                    }

                                    read_response(socket_var, url, use_https, state, std::move(handler));
                                 }));
            },
            *socket_var);
      }

      template <typename CompletionHandler>
      void read_response(std::shared_ptr<socket_variant> socket_var, const url_parts& url, bool use_https,
                         std::shared_ptr<async_attempt_state> state, CompletionHandler&& handler)
      {
         const auto executor = handler.executor;
         auto buffer = std::make_shared<asio::streambuf>();

         std::visit(
            [&, this](auto& sock) {
               detail::async_bounded_read_until(
                  *sock, *buffer, "\r\n\r\n", max_response_header_size_,
                  asio::bind_executor(executor, [this, socket_var, buffer, url, use_https, state,
                                                 handler = std::forward<CompletionHandler>(handler)](
                                                   asio::error_code ec, std::size_t bytes_transferred) mutable {
                     if (ec) {
                        handler(std::unexpected(ec));
                        return;
                     }
                     // Headers received: signal that the server has started responding.
                     // Subsequent failures (mid-body, trailers) must NOT trigger a retry,
                     // as the server has already processed the request. The retry handler
                     // checks state->response_started before deciding to retry.
                     state->response_started.store(true);
                     // Pass the known header size to the parsing function
                     parse_and_read_body(socket_var, buffer, bytes_transferred, url, use_https, std::move(state),
                                         std::move(handler));
                  }));
            },
            *socket_var);
      }

      // After the terminal chunk, skip optional trailers and the final CRLF (RFC 9112 7.1.2), then
      // build and deliver the response.
      //
      // The buffer starts with the CRLF that ended the terminal chunk's size line, so the first
      // CRLF CRLF ends the section whether or not it holds any trailers.
      template <typename CompletionHandler>
      void async_consume_trailers(std::shared_ptr<socket_variant> socket_var, std::shared_ptr<asio::streambuf> buffer,
                                  std::shared_ptr<std::string> body, const url_parts& url, bool use_https,
                                  int status_code, glz::http_headers response_headers, bool connection_close,
                                  CompletionHandler&& handler)
      {
         const auto executor = handler.executor;
         std::visit(
            [&, this](auto& sock) {
               detail::async_bounded_read_until(
                  *sock, *buffer, "\r\n\r\n", max_response_header_size_,
                  asio::bind_executor(
                     executor, [this, socket_var, buffer, body = std::move(body), url, use_https, status_code,
                                connection_close, response_headers = std::move(response_headers),
                                handler = std::forward<CompletionHandler>(handler)](
                                  asio::error_code ec, std::size_t bytes_transferred) mutable {
                        buffer->consume(bytes_transferred);

                        response resp;
                        resp.status_code = status_code;
                        resp.response_headers = std::move(response_headers);
                        resp.response_body = std::move(*body);

                        // The body is already complete, so a failure here only means the socket
                        // cannot be reused.
                        if (!ec && detail::connection_is_reusable(connection_close, *buffer)) {
                           connection_pool->return_connection(url.host, url.port, use_https, std::move(*socket_var));
                        }

                        handler(std::move(resp));
                     }));
            },
            *socket_var);
      }

      // Async chunked body reading: reads chunk size line, then chunk data, repeating until terminal chunk.
      template <typename CompletionHandler>
      void async_read_chunked_body(std::shared_ptr<socket_variant> socket_var, std::shared_ptr<asio::streambuf> buffer,
                                   std::shared_ptr<std::string> body, const url_parts& url, bool use_https,
                                   int status_code, glz::http_headers response_headers, bool connection_close,
                                   CompletionHandler&& handler)
      {
         // Read until we have the chunk size line
         const auto executor = handler.executor;
         std::visit(
            [&, this](auto& sock) {
               detail::async_bounded_read_until(
                  *sock, *buffer, "\r\n", max_response_header_size_,
                  asio::bind_executor(executor, [this, socket_var, buffer, body, url, use_https, status_code,
                                                 connection_close, response_headers = std::move(response_headers),
                                                 handler = std::forward<CompletionHandler>(handler)](
                                                   asio::error_code ec, std::size_t bytes_transferred) mutable {
                     if (ec) {
                        handler(std::unexpected(ec));
                        return;
                     }

                     // Parse chunk size (hex)
                     std::string_view size_line{static_cast<const char*>(buffer->data().data()),
                                                bytes_transferred - 2}; // exclude CRLF

                     const auto parsed_size = detail::parse_chunk_size(size_line);
                     if (!parsed_size) {
                        handler(std::unexpected(std::make_error_code(std::errc::protocol_error)));
                        return;
                     }
                     const size_t chunk_size = *parsed_size;

                     if (chunk_size == 0) {
                        // Terminal chunk: skip optional trailers and the final CRLF (RFC 9112 7.1.2),
                        // then build the response.
                        buffer->consume(bytes_transferred - 2); // async_consume_trailers needs the CRLF
                        async_consume_trailers(socket_var, buffer, std::move(body), url, use_https, status_code,
                                               std::move(response_headers), connection_close, std::move(handler));
                        return;
                     }

                     // Consume the chunk size line + CRLF
                     buffer->consume(bytes_transferred);

                     // Read chunk data + trailing CRLF
                     async_read_chunk_data(socket_var, buffer, body, chunk_size, url, use_https, status_code,
                                           std::move(response_headers), connection_close, std::move(handler));
                  }));
            },
            *socket_var);
      }

      template <typename CompletionHandler>
      void async_read_chunk_data(std::shared_ptr<socket_variant> socket_var, std::shared_ptr<asio::streambuf> buffer,
                                 std::shared_ptr<std::string> body, size_t chunk_size, const url_parts& url,
                                 bool use_https, int status_code, glz::http_headers response_headers,
                                 bool connection_close, CompletionHandler&& handler)
      {
         // Check accumulated body size against limit before reading chunk data
         if (detail::exceeds_body_limit(body->size(), chunk_size, max_response_body_size_)) {
            detail::close_socket(*socket_var, connection_pool->graceful_ssl_shutdown());
            handler(std::unexpected(make_error_code(http_client_error::response_too_large)));
            return;
         }

         // A chunk size that leaves no room for the trailing CRLF wraps chunk_size + 2 below
         // and appends with a bogus length, so reject it as malformed.
         if (chunk_size > (std::numeric_limits<size_t>::max)() - 2) {
            detail::close_socket(*socket_var, connection_pool->graceful_ssl_shutdown());
            handler(std::unexpected(std::make_error_code(std::errc::protocol_error)));
            return;
         }

         size_t total_needed = chunk_size + 2; // chunk data + trailing CRLF

         if (buffer->size() >= total_needed) {
            // Data already in buffer
            if (!detail::take_chunk(*buffer, chunk_size, *body)) {
               detail::close_socket(*socket_var, connection_pool->graceful_ssl_shutdown());
               handler(std::unexpected(std::make_error_code(std::errc::protocol_error)));
               return;
            }

            // Continue reading next chunk
            async_read_chunked_body(socket_var, buffer, body, url, use_https, status_code, std::move(response_headers),
                                    connection_close, std::forward<CompletionHandler>(handler));
            return;
         }

         const auto executor = handler.executor;
         size_t to_read = total_needed - buffer->size();
         std::visit(
            [&, this](auto& sock) {
               asio::async_read(
                  *sock, *buffer, asio::transfer_exactly(to_read),
                  asio::bind_executor(
                     executor,
                     [this, socket_var, buffer, body, chunk_size, url, use_https, status_code, connection_close,
                      response_headers = std::move(response_headers),
                      handler = std::forward<CompletionHandler>(handler)](asio::error_code ec, std::size_t) mutable {
                        if (ec) {
                           handler(std::unexpected(ec));
                           return;
                        }

                        if (!detail::take_chunk(*buffer, chunk_size, *body)) {
                           detail::close_socket(*socket_var, connection_pool->graceful_ssl_shutdown());
                           handler(std::unexpected(std::make_error_code(std::errc::protocol_error)));
                           return;
                        }

                        // Continue reading next chunk
                        async_read_chunked_body(socket_var, buffer, body, url, use_https, status_code,
                                                std::move(response_headers), connection_close, std::move(handler));
                     }));
            },
            *socket_var);
      }

      // Async EOF-delimited body reading: reads incrementally until connection close,
      // checking max_response_body_size_ after each read to prevent unbounded allocation.
      template <typename CompletionHandler>
      void async_read_eof_body(std::shared_ptr<socket_variant> socket_var, std::shared_ptr<asio::streambuf> buffer,
                               const url_parts& url, bool use_https, int status_code,
                               glz::http_headers response_headers, CompletionHandler&& handler)
      {
         const auto executor = handler.executor;
         std::visit(
            [&, this](auto& sock) {
               asio::async_read(*sock, *buffer, asio::transfer_at_least(1),
                                asio::bind_executor(executor, [this, socket_var, buffer, url, use_https, status_code,
                                                               response_headers = std::move(response_headers),
                                                               handler = std::forward<CompletionHandler>(handler)](
                                                                 asio::error_code ec, std::size_t) mutable {
                                   if (ec && ec != asio::error::eof) {
                                      handler(std::unexpected(ec));
                                      return;
                                   }

                                   if (max_response_body_size_ > 0 && buffer->size() > max_response_body_size_) {
                                      detail::close_socket(*socket_var, connection_pool->graceful_ssl_shutdown());
                                      handler(std::unexpected(make_error_code(http_client_error::response_too_large)));
                                      return;
                                   }

                                   if (ec == asio::error::eof) {
                                      // Connection closed — body is complete
                                      std::string body(static_cast<const char*>(buffer->data().data()), buffer->size());

                                      response resp;
                                      resp.status_code = status_code;
                                      resp.response_headers = std::move(response_headers);
                                      resp.response_body = std::move(body);

                                      handler(std::move(resp));
                                      return;
                                   }

                                   // More data available — continue reading
                                   async_read_eof_body(socket_var, buffer, url, use_https, status_code,
                                                       std::move(response_headers), std::move(handler));
                                }));
            },
            *socket_var);
      }

      template <typename CompletionHandler>
      void parse_and_read_body(std::shared_ptr<socket_variant> socket_var, std::shared_ptr<asio::streambuf> buffer,
                               size_t header_size, const url_parts& url, bool use_https,
                               std::shared_ptr<async_attempt_state> state, CompletionHandler&& handler)
      {
         const auto executor = handler.executor;
         std::string_view header_section{static_cast<const char*>(buffer->data().data()), header_size};

         // Parse the status line from the view.
         auto line_end = header_section.find("\r\n");
         if (line_end == std::string_view::npos) {
            handler(std::unexpected(std::make_error_code(std::errc::protocol_error)));
            return;
         }
         std::string_view status_line = header_section.substr(0, line_end);
         header_section.remove_prefix(line_end + 2); // Move the view past the status line and its CRLF

         auto parsed_status = parse_http_status_line(status_line);
         if (!parsed_status) {
            handler(std::unexpected(parsed_status.error()));
            return;
         }

         if (detail::is_interim_status(parsed_status->status_code)) {
            if (++state->interim_responses > detail::max_interim_responses) {
               detail::close_socket(*socket_var, connection_pool->graceful_ssl_shutdown());
               handler(std::unexpected(std::make_error_code(std::errc::protocol_error)));
               return;
            }
            // Discard the interim response and read the next head from the same buffer.
            buffer->consume(header_size);
            std::visit(
               [&, this](auto& sock) {
                  detail::async_bounded_read_until(
                     *sock, *buffer, "\r\n\r\n", max_response_header_size_,
                     asio::bind_executor(executor, [this, socket_var, buffer, url, use_https, state,
                                                    handler = std::forward<CompletionHandler>(handler)](
                                                      asio::error_code ec, std::size_t bytes_transferred) mutable {
                        if (ec) {
                           detail::close_socket(*socket_var, connection_pool->graceful_ssl_shutdown());
                           handler(std::unexpected(ec));
                           return;
                        }
                        parse_and_read_body(socket_var, buffer, bytes_transferred, url, use_https, std::move(state),
                                            std::move(handler));
                     }));
               },
               *socket_var);
            return;
         }

         // Parse all header fields from the view.
         glz::http_headers response_headers;
         // The header section ends with an empty line ("\r\n"), which means our view will start with it.
         while (!header_section.starts_with("\r\n")) {
            line_end = header_section.find("\r\n");
            if (line_end == std::string_view::npos) {
               handler(std::unexpected(std::make_error_code(std::errc::protocol_error)));
               return;
            }
            std::string_view header_line = header_section.substr(0, line_end);
            header_section.remove_prefix(line_end + 2);

            auto colon_pos = header_line.find(':');
            if (colon_pos != std::string::npos) {
               std::string_view name = header_line.substr(0, colon_pos);
               // RFC 9110 5.5 / RFC 9112 5: a field value excludes both leading and
               // trailing OWS, and a recipient MUST strip them before evaluating it.
               // "Content-Length: 3 " is legal, so keeping the trailing space would
               // leave a value no strict parse of the field can accept.
               std::string_view value = detail::trim_optional_whitespace(header_line.substr(colon_pos + 1));

               response_headers.add(std::string(name), std::string(value));
            }
         }

         const auto content_length_field = detail::read_content_length(response_headers);
         if (content_length_field.state == detail::content_length_state::unframed) [[unlikely]] {
            // The body boundary is unknowable, so the socket cannot be handed back
            // to the pool: whatever is left on it would be read as the head of an
            // unrelated response.
            detail::close_socket(*socket_var, connection_pool->graceful_ssl_shutdown());
            handler(std::unexpected(make_error_code(http_client_error::unframed_response)));
            return;
         }
         // A bodyless reply is read as an empty Content-Length body, whatever it frames.
         const bool carries_no_body = detail::response_carries_no_body(state->head_request, parsed_status->status_code);
         const size_t content_length = carries_no_body ? 0 : content_length_field.value;
         const bool has_content_length =
            carries_no_body || content_length_field.state == detail::content_length_state::present;
         const bool is_chunked = !carries_no_body && response_headers.contains_token("Transfer-Encoding", "chunked");
         const bool connection_close = detail::response_ends_connection(*parsed_status, response_headers);

         // Consume the entire header block from the streambuf.
         // This efficiently discards the header data we've just parsed, leaving only body data.
         buffer->consume(header_size);

         // Reject responses that exceed the configured body size limit
         if (max_response_body_size_ > 0 && !is_chunked && content_length > max_response_body_size_) {
            detail::close_socket(*socket_var, connection_pool->graceful_ssl_shutdown());
            handler(std::unexpected(make_error_code(http_client_error::response_too_large)));
            return;
         }

         if (is_chunked) {
            auto body = std::make_shared<std::string>();
            async_read_chunked_body(socket_var, buffer, body, url, use_https, parsed_status->status_code,
                                    std::move(response_headers), connection_close,
                                    std::forward<CompletionHandler>(handler));
         }
         else if (!has_content_length) {
            // No Content-Length and not chunked: the body runs to the connection close (RFC 9112
            // 6.3), whether or not the response asked for one. Framing it as empty instead leaves the
            // body on the socket, and the pool hands that socket to the next request, which reads
            // those octets as its own status line.
            async_read_eof_body(socket_var, buffer, url, use_https, parsed_status->status_code,
                                std::move(response_headers), std::forward<CompletionHandler>(handler));
         }
         else {
            // Read the rest of the body based on content-length.
            size_t body_already_in_buffer = buffer->size();
            size_t remaining_to_read =
               (content_length > body_already_in_buffer) ? (content_length - body_already_in_buffer) : 0;

            std::visit(
               [&, this](auto& sock) {
                  asio::async_read(
                     *sock, *buffer, asio::transfer_exactly(remaining_to_read),
                     asio::bind_executor(
                        executor,
                        [this, socket_var, buffer, url, use_https, content_length, connection_close,
                         status_code = parsed_status->status_code, response_headers = std::move(response_headers),
                         handler = std::forward<CompletionHandler>(handler)](asio::error_code ec, std::size_t) mutable {
                           // transfer_exactly only completes without error once the full
                           // Content-Length has been read, so any error here - including EOF - means
                           // the peer closed before delivering the declared body. That is an
                           // incomplete message (RFC 7230 §3.3.3), not a short success: close the
                           // connection (with graceful SSL shutdown if configured; never pool a socket
                           // the peer just closed) and surface the error. Matches the synchronous path.
                           if (ec) {
                              detail::close_socket(*socket_var, connection_pool->graceful_ssl_shutdown());
                              handler(std::unexpected(ec));
                              return;
                           }

                           // Full body received. A server can deliver more than content_length octets
                           // in the same segment (a pipelined next response or trailing junk); clamp
                           // so those bytes never leak into response_body. Matches the synchronous path.
                           std::string body(static_cast<const char*>(buffer->data().data()),
                                            (std::min)(content_length, buffer->size()));
                           buffer->consume(body.size());

                           response resp;
                           resp.status_code = status_code;
                           resp.response_headers = std::move(response_headers);
                           resp.response_body = std::move(body);

                           // A truncated or peer-closed connection already returned above, so anything
                           // reaching here is a complete response on a still-open socket.
                           if (detail::connection_is_reusable(connection_close, *buffer)) {
                              connection_pool->return_connection(url.host, url.port, use_https, std::move(*socket_var));
                           }
                           else if (connection_close) {
                              detail::close_socket(*socket_var, connection_pool->graceful_ssl_shutdown());
                           }
                           // Otherwise the peer sent more than it framed, and the connection closes when
                           // socket_var is released. A TLS shutdown here would hold back a complete
                           // response until that peer answered it.

                           handler(std::move(resp));
                        }));
               },
               *socket_var);
         }
      }
   };
}
