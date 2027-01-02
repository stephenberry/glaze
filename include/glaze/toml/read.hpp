// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <cctype>
#include <charconv>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "glaze/core/chrono.hpp"
#include "glaze/core/common.hpp"
#include "glaze/core/read.hpp"
#include "glaze/core/reflect.hpp"
#include "glaze/file/file_ops.hpp"
#include "glaze/toml/common.hpp"
#include "glaze/toml/opts.hpp"
#include "glaze/toml/skip.hpp"
#include "glaze/util/glaze_fast_float.hpp"
#include "glaze/util/non_finite.hpp"
#include "glaze/util/nullable_traits.hpp"
#include "glaze/util/parse.hpp"
#include "glaze/util/type_traits.hpp"
#include "glaze/util/variant.hpp"

namespace glz
{
   namespace detail
   {
      // Defined after the variant reader. Returns false when the input is not read as a document.
      template <auto Opts, class T, class Ctx, class It, class End>
      bool read_toml_document_root(T& value, Ctx& ctx, It& it, End end);
   }

   template <>
   struct parse<TOML>
   {
      template <auto Opts, class T, is_context Ctx, class It0, class It1>
      static void op(T&& value, Ctx&& ctx, It0&& it, It1 end)
      {
         using V = std::remove_cvref_t<T>;
         // Only the document root can hold key/value lines, so that decision is made here rather
         // than in the value readers, which also run for every nested value.
         if (detail::read_toml_document_root<Opts>(value, ctx, it, end)) {
            return;
         }
         from<TOML, V>::template op<Opts>(std::forward<T>(value), std::forward<Ctx>(ctx), std::forward<It0>(it), end);
      }
   };

   inline constexpr int toml_hex_to_int(const char c) noexcept
   {
      if (c >= '0' && c <= '9') return c - '0';
      if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
      if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
      return -1;
   }

   // Decodes the Digits hex digits of a \uXXXX (Digits = 4) or \UXXXXXXXX (Digits = 8) escape, with `it` on the
   // 'u' or 'U'. TOML requires each escape to be a Unicode scalar value, so surrogates are rejected rather than
   // combined into UTF-16 pairs as JSON does.
   template <size_t Digits, class It, class End>
   inline bool append_toml_unicode_escape(std::string& out, It& it, End end) noexcept
   {
      auto hex_it = it;
      ++hex_it; // first hex digit

      if ((end - hex_it) < static_cast<std::ptrdiff_t>(Digits)) {
         return false;
      }

      uint32_t code_point{};
      for (size_t i = 0; i < Digits; ++i) {
         const int digit = toml_hex_to_int(*(hex_it + i));
         if (digit < 0) {
            return false;
         }
         code_point = (code_point << 4) | static_cast<uint32_t>(digit);
      }

      if (code_point > 0x10FFFF || (code_point >= 0xD800 && code_point <= 0xDFFF)) {
         return false;
      }

      char utf8[4]{};
      const auto offset = code_point_to_utf8(code_point, utf8);
      out.append(utf8, static_cast<size_t>(offset));
      it = hex_it + (Digits - 1); // leave iterator on the last consumed character
      return true;
   }

   template <class It, class End>
   inline bool append_toml_basic_escape(std::string& out, It& it, End end) noexcept
   {
      switch (*it) {
      case '"':
         out.push_back('"');
         return true;
      case '\\':
         out.push_back('\\');
         return true;
      case 'e':
         out.push_back('\x1B');
         return true;
      case 'b':
         out.push_back('\b');
         return true;
      case 't':
         out.push_back('\t');
         return true;
      case 'n':
         out.push_back('\n');
         return true;
      case 'f':
         out.push_back('\f');
         return true;
      case 'r':
         out.push_back('\r');
         return true;
      case 'x': {
         if (it + 2 >= end) {
            return false;
         }
         const int hi = toml_hex_to_int(*(it + 1));
         const int lo = toml_hex_to_int(*(it + 2));
         if (hi < 0 || lo < 0) {
            return false;
         }
         out.push_back(static_cast<char>((hi << 4) | lo));
         it += 2;
         return true;
      }
      case 'u':
         return append_toml_unicode_escape<4>(out, it, end);
      case 'U':
         return append_toml_unicode_escape<8>(out, it, end);
      default:
         return false;
      }
   }

   // Parse TOML key (bare key or quoted key)
   template <class Ctx, class It, class End>
   inline bool parse_toml_key(std::string& key, Ctx& ctx, It&& it, End end) noexcept
   {
      key.clear();
      skip_ws_and_comments(it, end);

      if (it == end) {
         ctx.error = error_code::unexpected_end;
         return false;
      }

      if (*it == '"') {
         // Quoted key
         ++it;
         while (true) {
            const auto run_start = it;
            while (it != end && !toml::basic_string_dispatch_table[uint8_t(*it)]) {
               ++it;
            }
            if (it != run_start) {
               key.append(run_start, it);
            }
            if (it == end || *it == '"') {
               break;
            }
            if (toml::forbidden_control_table[uint8_t(*it)]) [[unlikely]] {
               ctx.error = error_code::invalid_control_character;
               return false;
            }
            ++it; // the scan only stops on a backslash once controls are ruled out
            if (it == end) {
               ctx.error = error_code::unexpected_end;
               return false;
            }
            if (!append_toml_basic_escape(key, it, end)) {
               ctx.error = error_code::syntax_error;
               return false;
            }
            ++it;
         }

         if (it == end || *it != '"') {
            ctx.error = error_code::syntax_error;
            return false;
         }
         ++it; // Skip closing quote
      }
      else if (*it == '\'') {
         // Single-quoted (literal) key
         ++it;
         while (true) {
            const auto run_start = it;
            while (it != end && !toml::literal_string_dispatch_table[uint8_t(*it)]) {
               ++it;
            }
            if (it != run_start) {
               key.append(run_start, it);
            }
            if (it == end || *it == '\'') {
               break;
            }
            if (*it == '\n' || *it == '\r') {
               ctx.error = error_code::syntax_error;
               return false;
            }
            ctx.error = error_code::invalid_control_character;
            return false;
         }

         if (it == end || *it != '\'') {
            ctx.error = error_code::syntax_error;
            return false;
         }
         ++it; // Skip closing quote
      }
      else {
         // Bare key
         while (it != end && (std::isalnum(static_cast<unsigned char>(*it)) || *it == '_' || *it == '-')) {
            key.push_back(*it);
            ++it;
         }

         if (key.empty()) {
            ctx.error = error_code::syntax_error;
            return false;
         }
      }

      return true;
   }

   template <class Ctx, class It, class End>
   inline bool parse_toml_key(std::vector<std::string>& keys, Ctx& ctx, It& it, End end) noexcept
   {
      keys.clear();
      skip_ws_and_comments(it, end);

      if (it == end) {
         ctx.error = error_code::unexpected_end;
         return false;
      }

      while (true) {
         std::string key;

         if (it == end) {
            ctx.error = error_code::unexpected_end;
            return false;
         }

         if (*it == '"') {
            ++it;
            while (true) {
               const auto run_start = it;
               while (it != end && !toml::basic_string_dispatch_table[uint8_t(*it)]) {
                  ++it;
               }
               if (it != run_start) {
                  key.append(run_start, it);
               }
               if (it == end || *it == '"') {
                  break;
               }
               if (toml::forbidden_control_table[uint8_t(*it)]) [[unlikely]] {
                  ctx.error = error_code::invalid_control_character;
                  return false;
               }
               ++it; // the scan only stops on a backslash once controls are ruled out
               if (it == end) {
                  ctx.error = error_code::unexpected_end;
                  return false;
               }
               if (!append_toml_basic_escape(key, it, end)) {
                  ctx.error = error_code::syntax_error;
                  return false;
               }
               ++it;
            }

            if (it == end || *it != '"') {
               ctx.error = error_code::syntax_error;
               return false;
            }
            ++it; // skip closing quote
         }
         else if (*it == '\'') {
            ++it;
            while (true) {
               const auto run_start = it;
               while (it != end && !toml::literal_string_dispatch_table[uint8_t(*it)]) {
                  ++it;
               }
               if (it != run_start) {
                  key.append(run_start, it);
               }
               if (it == end || *it == '\'') {
                  break;
               }
               if (*it == '\n' || *it == '\r') {
                  ctx.error = error_code::syntax_error;
                  return false;
               }
               ctx.error = error_code::invalid_control_character;
               return false;
            }

            if (it == end || *it != '\'') {
               ctx.error = error_code::syntax_error;
               return false;
            }
            ++it; // skip closing quote
         }
         else {
            while (it != end && (std::isalnum(static_cast<unsigned char>(*it)) || *it == '_' || *it == '-')) {
               key.push_back(*it);
               ++it;
            }

            if (key.empty()) {
               ctx.error = error_code::syntax_error;
               return false;
            }
         }

         keys.push_back(std::move(key));

         skip_ws_and_comments(it, end);

         if (it == end || *it != '.') {
            break;
         }

         ++it; // skip '.', We know it's '.' because we've checked before
         skip_ws_and_comments(it, end);

         if (it == end) {
            ctx.error = error_code::unexpected_end;
            return false;
         }
      }

      return true;
   }

   // Consume the input that a key skipped by meta<T>::skip on parse names. After `key =` that is one
   // value. After a [table] or [[array]] header it is the table's body, every `key = value` line up to
   // the next header: skipping only the rest of the header line would leave those lines to be read
   // into the enclosing table.
   template <auto Opts, class Ctx, class It, class End>
   inline void skip_toml_member(Ctx& ctx, It& it, End end)
   {
      skip_ws_and_comments(it, end);
      if (it != end && *it != '\n' && *it != '\r') {
         skip_value<TOML>::template op<Opts>(ctx, it, end);
         return;
      }

      std::vector<std::string> key{};
      while (true) {
         skip_ws_newlines_and_comments(it, end);
         if (it == end || *it == '[') {
            return;
         }
         if (!parse_toml_key(key, ctx, it, end)) {
            return;
         }
         if (it == end || *it != '=') {
            ctx.error = error_code::syntax_error;
            return;
         }
         ++it; // skip '='
         skip_value<TOML>::template op<Opts>(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
      }
   }

   template <glaze_value_t T>
   struct from<TOML, T>
   {
      template <auto Opts, is_context Ctx, class It0, class It1>
      static void op(auto&& value, Ctx&& ctx, It0&& it, It1 end)
      {
         using V = std::decay_t<decltype(get_member(std::declval<T>(), meta_wrapper_v<T>))>;
         from<TOML, V>::template op<Opts>(get_member(value, meta_wrapper_v<T>), std::forward<Ctx>(ctx),
                                          std::forward<It0>(it), std::forward<It1>(end));
      }
   };

   // Silently consume any value bound to a glz::skip sentinel. Reached when a
   // type opts out of serialization via meta::value = glz::skip{}.
   template <>
   struct from<TOML, skip>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto&&, is_context auto&& ctx, auto&&... args) noexcept
      {
         skip_value<TOML>::template op<Opts>(ctx, args...);
      }
   };

   namespace detail
   {
      constexpr bool is_toml_base_specifier(char c) noexcept { return (c == 'x' || c == 'b' || c == 'o'); }

      constexpr int toml_specified_base(char c) noexcept
      {
         switch (c) {
         case 'x':
            return 16;
         case 'b':
            return 2;
         case 'o':
            return 8;
         }

         // Should never reach here, but seems a good default.
         return 10;
      }

      constexpr bool is_any_toml_digit(char c) noexcept
      {
         if (c >= '0' && c <= '9') {
            return true;
         }

         if (c >= 'a' && c <= 'f') {
            return true;
         }

         if (c >= 'A' && c <= 'F') {
            return true;
         }

         return false;
      }

      constexpr bool is_valid_toml_digit(char c, int base) noexcept
      {
         if (base <= 10) {
            return c >= '0' && c < ('0' + base);
         }

         return is_any_toml_digit(c);
      }

      constexpr int char_to_digit(char c) noexcept
      {
         if (c >= '0' && c <= '9') return c - '0';
         if (c >= 'a' && c <= 'z') return c - 'a' + 10;
         if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
         return -1;
      }

      struct unsigned_accumulator
      {
        private:
         int base = 10;

        public:
         constexpr void inform_base(int b) noexcept { base = b; }

         constexpr bool is_valid_digit(char c) const noexcept { return is_valid_toml_digit(c, base); }

         template <std::unsigned_integral T>
         constexpr bool try_accumulate(T& v, int digit) const noexcept
         {
            if (digit < 0 || digit >= this->base) [[unlikely]] {
               return false;
            }

            // Check overflow.
            const auto max_without_overflow = ((std::numeric_limits<T>::max)() - digit) / this->base;
            if (v > max_without_overflow) [[unlikely]] {
               return false;
            }

            v = static_cast<T>(v * this->base + digit);

            return true;
         }
      };

      struct signed_accumulator
      {
        private:
         int base = 10;
         bool negated = false;

        public:
         constexpr void inform_negated() noexcept { this->negated = true; }

         constexpr void inform_base(int b) noexcept { base = b; }

         constexpr bool is_valid_digit(char c) const noexcept { return is_valid_toml_digit(c, base); }

         template <std::signed_integral T>
         constexpr bool try_accumulate(T& v, int digit) const noexcept
         {
            if (digit < 0 || digit >= this->base) [[unlikely]] {
               return false;
            }

            if (this->negated) {
               // Check underflow.
               const auto min_without_underflow = ((std::numeric_limits<T>::min)() + digit) / this->base;
               if (v < min_without_underflow) [[unlikely]] {
                  return false;
               }

               v = static_cast<T>(v * this->base - digit);

               return true;
            }

            // Check overflow.
            const auto max_without_overflow = ((std::numeric_limits<T>::max)() - digit) / this->base;
            if (v > max_without_overflow) [[unlikely]] {
               return false;
            }

            v = static_cast<T>(v * this->base + digit);

            return true;
         }
      };

      template <std::integral T>
      constexpr bool parse_toml_integer(T& v, auto&& it, auto end) noexcept
      {
         // Ensure the caller gave us at least one character.
         if (it == end) [[unlikely]] {
            return false;
         }

         auto accumulator = [] {
            if constexpr (std::unsigned_integral<T>) {
               return unsigned_accumulator{};
            }
            else {
               return signed_accumulator{};
            }
         }();

         bool saw_negative_sign = false;
         bool saw_sign = false; // Tracks whether +/- was supplied so prefixed bases can reject it.

         if (*it == '-') {
            saw_negative_sign = true;
            saw_sign = true;
            ++it;

            if (it == end) [[unlikely]] {
               return false;
            }

            if constexpr (std::signed_integral<T>) {
               accumulator.inform_negated();
            }
         }

         if (*it == '+') {
            // Only a single leading sign is permitted.
            if (saw_sign) [[unlikely]] {
               return false;
            }

            ++it;
            saw_sign = true;

            if (it == end) [[unlikely]] {
               return false;
            }
         }

         if (it == end) [[unlikely]] {
            return false;
         }

         if (*it == '_') [[unlikely]] {
            return false;
         }

         int base = 10;
         bool base_overridden = false;

         if (*it == '0') {
            auto next = it;
            ++next;

            if (next == end) {
               it = next;
               v = 0;
               return true;
            }

            if (*next == '_') [[unlikely]] {
               return false;
            }

            if (is_toml_base_specifier(*next)) {
               // Switching to hexadecimal/octal/binary after 0.
               base = toml_specified_base(*next);
               base_overridden = true;

               it = next;
               ++it;

               if (it == end) [[unlikely]] {
                  return false;
               }

               if (not is_valid_toml_digit(*it, base)) [[unlikely]] {
                  return false;
               }
            }
            else if (is_any_toml_digit(*next)) [[unlikely]] {
               // Decimal literals like 0123 are invalid.
               return false;
            }
            else {
               it = next;
               v = 0;
               return true;
            }
         }

         if (base_overridden) {
            accumulator.inform_base(base);

            // Only non-negative values are allowed for prefixed bases.
            if (saw_sign) [[unlikely]] {
               return false;
            }
         }

         v = 0;
         bool saw_digit = false;

         // Consume digits (with optional underscores) while respecting overflow limits.
         while (true) {
            if (it == end) {
               break;
            }

            if (*it == '_') {
               ++it;

               if (it == end) [[unlikely]] {
                  return false;
               }

               if (not is_any_toml_digit(*it)) [[unlikely]] {
                  return false;
               }
            }
            else if (not is_any_toml_digit(*it)) {
               break;
            }

            const auto digit = char_to_digit(*it);

            if (not accumulator.try_accumulate(v, digit)) {
               return false;
            }

            saw_digit = true;
            ++it;
         }

         if (not saw_digit) [[unlikely]] {
            return false;
         }

         if constexpr (std::unsigned_integral<T>) {
            if (saw_negative_sign && v != 0) [[unlikely]] {
               return false;
            }
         }

         return true;
      }

      constexpr bool is_toml_number_terminator(const char c) noexcept
      {
         return c == ',' || c == ']' || c == '}' || c == '\n' || c == '\r' || c == '#' || c == ' ' || c == '\t';
      }

      // TOML permits an underscore between two digits of a float (1_000.5, 6.626e-3_4), which
      // from_chars does not accept. Parses the float token starting at `first` with its underscores
      // removed. Returns one past the end of the token, or nullptr if the token is invalid.
      template <class T>
      const char* parse_toml_float_with_underscores(T& value, const char* first, const char* end) noexcept
      {
         auto last = first;
         while (last != end && (is_digit(*last) || *last == '_' || *last == '.' || *last == 'e' || *last == 'E' ||
                                *last == '+' || *last == '-')) {
            ++last;
         }

         // The token is copied to a stack buffer, falling back to the heap for unusually long tokens
         char stack_buffer[128];
         std::string heap_buffer;
         char* buffer = stack_buffer;
         if (size_t(last - first) > sizeof(stack_buffer)) [[unlikely]] {
            heap_buffer.resize(size_t(last - first));
            buffer = heap_buffer.data();
         }

         // Each underscore must sit between two digits
         char* buffer_end = buffer;
         for (auto p = first; p != last; ++p) {
            if (*p != '_') {
               *buffer_end++ = *p;
            }
            else if (p == first || not is_digit(p[-1]) || p + 1 == last || not is_digit(p[1])) [[unlikely]] {
               return nullptr;
            }
         }

         auto [ptr, ec] = glz::from_chars<false>(static_cast<const char*>(buffer), buffer_end, value);
         if (ec != std::errc() || ptr != buffer_end) [[unlikely]] {
            return nullptr;
         }
         return last;
      }
   }

   template <num_t T>
   struct from<TOML, T>
   {
      template <auto Opts, class It>
      static void op(auto&& value, is_context auto&& ctx, It&& it, auto end) noexcept
      {
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         skip_ws_and_comments(it, end);

         if (it == end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         using V = decay_keep_volatile_t<decltype(value)>;
         if constexpr (int_t<V>) {
            if (not detail::parse_toml_integer(value, it, end)) [[unlikely]] {
               ctx.error = error_code::parse_number_failure;
               return;
            }
         }
         else {
            if (detail::parse_non_finite_float(value, it, end, detail::is_toml_number_terminator)) {
               return;
            }

            // A hexadecimal/octal/binary integer is still a number a float target
            // accepts, like a decimal integer. from_chars would stop after the
            // leading 0, so parse it as an integer and convert. This is what lets
            // a float-only variant (glz::generic) read 0xDEAD_BEEF. These forms take
            // no sign, so a signed one also goes to parse_toml_integer, which rejects it.
            auto digits = it;
            if (*digits == '+' || *digits == '-') {
               ++digits;
            }
            if (digits != end && *digits == '0' && digits + 1 != end && detail::is_toml_base_specifier(*(digits + 1))) {
               uint64_t integer{};
               if (not detail::parse_toml_integer(integer, it, end)) [[unlikely]] {
                  ctx.error = error_code::parse_number_failure;
                  return;
               }
               value = static_cast<V>(integer);
               return;
            }

            // TOML allows an explicit '+' sign on floats, which from_chars does not accept
            auto start = it;
            if (*start == '+') {
               ++start;
               if (start == end || *start == '+' || *start == '-') [[unlikely]] {
                  ctx.error = error_code::parse_number_failure;
                  return;
               }
            }

            auto [ptr, ec] = glz::from_chars<false>(start, end, value); // Always treat as non-null-terminated
            if (ec != std::errc()) [[unlikely]] {
               ctx.error = error_code::parse_number_failure;
               return;
            }

            // from_chars stops at an underscore, so a valid underscore always follows a parsed prefix
            if (ptr != end && *ptr == '_') [[unlikely]] {
               ptr = detail::parse_toml_float_with_underscores(value, it, end);
               if (ptr == nullptr) [[unlikely]] {
                  ctx.error = error_code::parse_number_failure;
                  return;
               }
            }
            it = ptr;
         }
      }
   };

   template <string_t T>
   struct from<TOML, T>
   {
      template <auto Opts, class It>
      static void op(auto&& value, is_context auto&& ctx, It&& it, auto end)
      {
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         value.clear();
         skip_ws_and_comments(it, end);

         if (it == end) {
            ctx.error = error_code::unexpected_end;
            return;
         }

         if (it + 2 < end && *it == '"' && *(it + 1) == '"' && *(it + 2) == '"') {
            // Basic Multiline String
            it += 3; // Skip """
            if (it != end && *it == '\n') { // Skip initial newline
               ++it;
            }
            else if (it + 1 < end && *it == '\r' && *(it + 1) == '\n') { // Skip initial CRLF
               it += 2;
            }

            while (it + 2 < end && !(*it == '"' && *(it + 1) == '"' && *(it + 2) == '"')) {
               if (*it == '\\') {
                  ++it;
                  if (it == end) {
                     ctx.error = error_code::unexpected_end;
                     return;
                  }
                  // Line ending backslash: optional spaces or tabs, then a newline. The
                  // backslash and all whitespace, newlines included, up to the next
                  // non-whitespace character are trimmed.
                  auto ws = it;
                  while (ws < end && (*ws == ' ' || *ws == '\t')) {
                     ++ws;
                  }
                  if (ws < end && (*ws == '\n' || (*ws == '\r' && ws + 1 < end && *(ws + 1) == '\n'))) {
                     while (ws + 1 < end && (*(ws + 1) == ' ' || *(ws + 1) == '\t' || *(ws + 1) == '\n' ||
                                             (*(ws + 1) == '\r' && ws + 2 < end && *(ws + 2) == '\n'))) {
                        ++ws;
                     }
                     it = ws; // the ++it below steps past the trimmed whitespace
                  }
                  else if (!append_toml_basic_escape(value, it, end)) {
                     ctx.error = error_code::syntax_error;
                     return;
                  }
               }
               else {
                  const auto run_start = it;
                  while (it + 2 < end && !toml::multiline_basic_dispatch_table[uint8_t(*it)]) {
                     ++it;
                  }
                  if (it != run_start) {
                     value.append(run_start, it);
                  }
                  if (it + 2 >= end) {
                     break; // unterminated; reported by the check after the loop
                  }
                  if (toml::forbidden_control_multiline_table[uint8_t(*it)] || toml::is_bare_carriage_return(it, end))
                     [[unlikely]] {
                     ctx.error = error_code::invalid_control_character;
                     return;
                  }
                  if (*it == '\\') {
                     continue; // hand the escape back to the branch above
                  }
                  if (*it == '\r') {
                     value.push_back('\r'); // a CRLF line ending; the line feed joins the next run
                  }
                  else if (*(it + 1) == '"' && *(it + 2) == '"') {
                     break; // closing delimiter
                  }
                  else {
                     value.push_back('"'); // a lone quote inside the string
                  }
               }
               ++it;
            }

            if (it + 2 >= end || !(*it == '"' && *(it + 1) == '"' && *(it + 2) == '"')) {
               ctx.error = error_code::syntax_error; // Unterminated multiline string
               return;
            }
            it += 3; // Skip closing """
         }
         else if (*it == '"') {
            // Basic string
            ++it; // Skip opening quote

            while (true) {
               const auto run_start = it;
               while (it != end && !toml::basic_string_dispatch_table[uint8_t(*it)]) {
                  ++it;
               }
               if (it != run_start) {
                  value.append(run_start, it);
               }
               if (it == end || *it == '"') {
                  break;
               }
               if (*it == '\n' || *it == '\r') { // Newlines not allowed in single-line basic strings
                  ctx.error = error_code::syntax_error;
                  return;
               }
               if (toml::forbidden_control_table[uint8_t(*it)]) [[unlikely]] {
                  ctx.error = error_code::invalid_control_character;
                  return;
               }
               ++it; // the scan only stops on a backslash once controls are ruled out
               if (it == end) {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
               if (!append_toml_basic_escape(value, it, end)) {
                  ctx.error = error_code::syntax_error;
                  return;
               }
               ++it;
            }

            if (it == end || *it != '"') {
               ctx.error = error_code::syntax_error;
               return;
            }
            ++it; // Skip closing quote
         }
         else if (it + 2 < end && *it == '\'' && *(it + 1) == '\'' && *(it + 2) == '\'') {
            // Literal Multiline String
            it += 3; // Skip '''
            if (it != end && *it == '\n') { // Skip initial newline
               ++it;
            }
            else if (it + 1 < end && *it == '\r' && *(it + 1) == '\n') { // Skip initial CRLF
               it += 2;
            }

            while (it + 2 < end && !(*it == '\'' && *(it + 1) == '\'' && *(it + 2) == '\'')) {
               const auto run_start = it;
               while (it + 2 < end && !toml::multiline_literal_dispatch_table[uint8_t(*it)]) {
                  ++it;
               }
               if (it != run_start) {
                  value.append(run_start, it);
               }
               if (it + 2 >= end) {
                  break;
               }
               if (toml::forbidden_control_multiline_table[uint8_t(*it)] || toml::is_bare_carriage_return(it, end))
                  [[unlikely]] {
                  ctx.error = error_code::invalid_control_character;
                  return;
               }
               if (*it == '\'' && *(it + 1) == '\'' && *(it + 2) == '\'') {
                  break; // closing delimiter
               }
               value.push_back(*it); // a lone quote, or the carriage return of a CRLF line ending
               ++it;
            }

            if (it + 2 >= end || !(*it == '\'' && *(it + 1) == '\'' && *(it + 2) == '\'')) {
               ctx.error = error_code::syntax_error; // Unterminated multiline literal string
               return;
            }
            it += 3; // Skip closing '''
         }
         else if (*it == '\'') {
            // Literal string
            ++it; // Skip opening quote

            while (true) {
               const auto run_start = it;
               while (it != end && !toml::literal_string_dispatch_table[uint8_t(*it)]) {
                  ++it;
               }
               if (it != run_start) {
                  value.append(run_start, it);
               }
               if (it == end || *it == '\'') {
                  break;
               }
               if (*it == '\n' || *it == '\r') { // Newlines not allowed in single-line literal strings
                  ctx.error = error_code::syntax_error;
                  return;
               }
               ctx.error = error_code::invalid_control_character;
               return;
            }

            if (it == end || *it != '\'') {
               ctx.error = error_code::syntax_error;
               return;
            }
            ++it; // Skip closing quote
         }
         else {
            // Bare string (not typical in TOML values, but handle it if necessary for some edge cases)
            // TOML spec does not allow bare strings for values. This path should ideally not be hit for valid TOML.
            // If it is, it's likely an error or a deviation.
            // For now, let's assume this is an error according to strict TOML.
            ctx.error = error_code::syntax_error;
            return;
            /*
            while (it != end && *it != '\n' && *it != '\r' && *it != '#') {
               value.push_back(*it);
               ++it;
            }

            // Trim trailing whitespace
            while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) {
               value.pop_back();
            }
            */
         }
      }
   };

   template <bool_t T>
   struct from<TOML, T>
   {
      template <auto Opts, class It>
      static void op(auto&& value, is_context auto&& ctx, It&& it, auto end) noexcept
      {
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         skip_ws_and_comments(it, end);

         if (it == end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         if (it + 4 <= end &&
             std::string_view(it, 4) == "true") { // TODO: Maybe we can use the bool_true from header.hpp
            value = true;
            it += 4;
         }
         else if (it + 5 <= end &&
                  std::string_view(it, 5) == "false") { // TODO: Maybe we can use the bool_false from header.hpp
            value = false;
            it += 5;
         }
         else {
            ctx.error = error_code::expected_true_or_false;
            return;
         }
      }
   };

   // Enum with glz::meta/glz::enumerate - reads string representation
   template <class T>
      requires(is_named_enum<T>)
   struct from<TOML, T>
   {
      template <auto Opts, class It>
      static void op(auto& value, is_context auto&& ctx, It&& it, auto end) noexcept
      {
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         skip_ws_and_comments(it, end);

         if (it == end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         // TOML enum values are expected as quoted strings: "EnumValue"
         if (*it != '"') [[unlikely]] {
            ctx.error = error_code::expected_quote;
            return;
         }
         ++it;

         if (it == end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         // Find the closing quote to determine string length
         auto start = it;
         while (it != end && *it != '"') {
            ++it;
         }

         if (it == end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         const auto n = static_cast<size_t>(it - start);
         ++it; // skip closing quote

         constexpr auto N = reflect<T>::size;

         if constexpr (N == 1) {
            // Single enum value - just verify it matches
            static constexpr auto key = glz::get<0>(reflect<T>::keys);
            if (n == key.size() && std::string_view(start, n) == key) {
               value = glz::get<0>(reflect<T>::values);
            }
            else {
               reread_unknown_enum<TOML, Opts, T>(value, ctx, it, start - 1, end);
            }
         }
         else {
            static constexpr auto HashInfo = hash_info<T>;

            const auto index = decode_hash_with_size<TOML, T, HashInfo, HashInfo.type>::op(start, start + n, n);

            if (index >= N) [[unlikely]] {
               reread_unknown_enum<TOML, Opts, T>(value, ctx, it, start - 1, end);
               return;
            }

            // Use visit to convert runtime index to compile-time index
            visit<N>(
               [&]<size_t I>() {
                  // Verify the key matches (hash collision check)
                  static constexpr auto key = glz::get<I>(reflect<T>::keys);
                  if (n == key.size() && std::string_view(start, n) == key) [[likely]] {
                     value = glz::get<I>(reflect<T>::values);
                  }
                  else {
                     ctx.error = error_code::unexpected_enum;
                  }
               },
               index);

            // Out here because naming `it` and `end` inside the lambda makes GCC capture them for every
            // enum, even in a discarded branch, which grows the frame on the path that finds a match.
            if constexpr (has_enum_unknown_reader<T>) {
               if (ctx.error == error_code::unexpected_enum) [[unlikely]] {
                  ctx.error = error_code::none;
                  reread_enum_name<TOML, Opts, T>(value, ctx, it, start - 1, end);
               }
            }
         }
      }
   };

   // Raw enum (without glz::meta) - reads as underlying numeric type
   template <class T>
      requires(std::is_enum_v<T> && !glaze_enum_t<T> && !meta_keys<T> && !custom_read<T>)
   struct from<TOML, T>
   {
      template <auto Opts, class It>
      static void op(auto& value, is_context auto&& ctx, It&& it, auto end) noexcept
      {
         std::underlying_type_t<std::decay_t<T>> x{};
         from<TOML, decltype(x)>::template op<Opts>(x, ctx, it, end);
         value = static_cast<std::decay_t<T>>(x);
      }
   };

   // ============================================
   // std::chrono deserialization
   // ============================================

   // Duration: parsed generically (from the bare rep count) by the
   // from<uint32_t Format, is_duration T> specialization in core/chrono.hpp.

   // system_clock / utc_clock time_point: parse from TOML native datetime (RFC 3339)
   // TOML datetimes are NOT quoted - they're native values
   // Format: YYYY-MM-DDTHH:MM:SS[.fraction][Z|+HH:MM|-HH:MM]
   // Also accepts space instead of T, and seconds can be omitted
   // A seconds field of 60 is a leap second, which only a utc_clock target accepts
   template <is_calendar_time_point T>
      requires(not custom_read<T>)
   struct from<TOML, T>
   {
      template <auto Opts, class It0, class It1>
      static void op(auto&& value, is_context auto&& ctx, It0&& it, It1 end) noexcept
      {
         if (bool(ctx.error)) [[unlikely]]
            return;

         skip_ws_and_comments(it, end);

         if (it == end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         // Find the start of datetime and determine its length
         const auto start = it;

         // Helper to parse N digits starting at given pointer
         auto parse_digits = [](const auto* s, size_t count) -> int {
            int val = 0;
            for (size_t i = 0; i < count; ++i) {
               const char c = s[i];
               if (c < '0' || c > '9') return -1;
               val = val * 10 + (c - '0');
            }
            return val;
         };

         // Consume datetime characters (digits, -, :, T, ., Z, +, and space only at time-delim)
         while (it != end) {
            const char c = *it;
            if ((c >= '0' && c <= '9') || c == '-' || c == ':' || c == 'T' || c == 't' || c == '.' || c == 'Z' ||
                c == 'z' || c == '+' || (c == ' ' && static_cast<size_t>(it - start) == 10)) {
               ++it;
            }
            else {
               break;
            }
         }

         const auto n = static_cast<size_t>(it - start);

         // Minimum: YYYY-MM-DDTHH:MM = 16 chars (seconds optional in TOML)
         if (n < 16) [[unlikely]] {
            ctx.error = error_code::parse_error;
            return;
         }

         const char* s = &(*start);

         // YYYY-MM-DDTHH:MM (T can be space)
         const int yr = parse_digits(s, 4);
         const int mo = parse_digits(s + 5, 2);
         const int dy = parse_digits(s + 8, 2);
         const int hr = parse_digits(s + 11, 2);
         const int mi = parse_digits(s + 14, 2);

         // Validate basic structure
         if (yr < 0 || mo < 0 || dy < 0 || hr < 0 || mi < 0 || s[4] != '-' || s[7] != '-' ||
             (s[10] != 'T' && s[10] != 't' && s[10] != ' ') || s[13] != ':') [[unlikely]] {
            ctx.error = error_code::parse_error;
            return;
         }

         // Validate ranges
         if (mo < 1 || mo > 12 || dy < 1 || dy > 31 || hr > 23 || mi > 59) [[unlikely]] {
            ctx.error = error_code::parse_error;
            return;
         }

         // Parse optional seconds
         size_t pos = 16;
         bool has_seconds = false;
         int sc = 0;
         if (pos < n && s[pos] == ':') {
            ++pos;
            if (pos + 2 > n) [[unlikely]] {
               ctx.error = error_code::parse_error;
               return;
            }
            sc = parse_digits(s + pos, 2);
            if (sc < 0 || sc > 60) [[unlikely]] {
               ctx.error = error_code::parse_error;
               return;
            }
            pos += 2;
            has_seconds = true;
         }

         // Parse optional fractional seconds (only after seconds, requires at least one digit)
         int64_t subsec_nanos = 0;
         if (has_seconds && pos < n && s[pos] == '.') {
            ++pos;
            int64_t frac = 0;
            int digits = 0;
            while (pos < n && s[pos] >= '0' && s[pos] <= '9') {
               if (digits < 9) {
                  frac = frac * 10 + (s[pos] - '0');
                  ++digits;
               }
               ++pos;
            }
            if (digits == 0) [[unlikely]] {
               ctx.error = error_code::parse_error;
               return;
            }
            // Scale to nanoseconds
            static constexpr int64_t scale[] = {1000000000, 100000000, 10000000, 1000000, 100000,
                                                10000,      1000,      100,      10,      1};
            subsec_nanos = frac * scale[digits];
         }

         // Parse timezone: Z or +HH:MM or -HH:MM (defaults to UTC if missing - local datetime)
         int tz_offset_seconds = 0;
         if (pos < n) {
            if (s[pos] == 'Z' || s[pos] == 'z') {
               ++pos;
            }
            else if (s[pos] == '+' || s[pos] == '-') {
               const int utc_adjustment = (s[pos] == '+') ? -1 : 1;
               ++pos;
               // TOML / RFC 3339 time-numoffset requires exact +-HH:MM
               if (pos + 5 > n || s[pos + 2] != ':') [[unlikely]] {
                  ctx.error = error_code::parse_error;
                  return;
               }
               const int tz_hour = parse_digits(s + pos, 2);
               const int tz_min = parse_digits(s + pos + 3, 2);
               if (tz_hour < 0 || tz_hour > 23 || tz_min < 0 || tz_min > 59) [[unlikely]] {
                  ctx.error = error_code::parse_error;
                  return;
               }
               pos += 5;
               tz_offset_seconds = utc_adjustment * (tz_hour * 3600 + tz_min * 60);
            }
         }

         if (pos != n) [[unlikely]] {
            ctx.error = error_code::parse_error;
            return;
         }

         // Construct time_point using std::chrono calendar types
         using namespace std::chrono;

         const auto ymd = year_month_day{year{yr}, month{static_cast<unsigned>(mo)}, day{static_cast<unsigned>(dy)}};
         if (!ymd.ok()) [[unlikely]] {
            ctx.error = error_code::parse_error;
            return;
         }

         chrono_detail::from_civil_time(value, ymd, hr, mi, sc, tz_offset_seconds, nanoseconds{subsec_nanos},
                                        ctx.error);
      }
   };

   // year_month_day: parse from TOML Local Date (YYYY-MM-DD)
   template <is_year_month_day T>
      requires(not custom_read<T>)
   struct from<TOML, T>
   {
      template <auto Opts, class It0, class It1>
      static void op(auto&& value, is_context auto&& ctx, It0&& it, It1 end) noexcept
      {
         if (bool(ctx.error)) [[unlikely]]
            return;

         skip_ws_and_comments(it, end);

         if (it == end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         const auto start = it;

         // Consume date characters (digits and -)
         while (it != end) {
            const char c = *it;
            if ((c >= '0' && c <= '9') || c == '-') {
               ++it;
            }
            else {
               break;
            }
         }

         const auto n = static_cast<size_t>(it - start);
         chrono_detail::parse_ymd(sv{&(*start), n}, value, ctx.error);
      }
   };

   // hh_mm_ss: parse from TOML Local Time (HH:MM:SS[.fraction])
   template <is_hh_mm_ss T>
      requires(not custom_read<T>)
   struct from<TOML, T>
   {
      template <auto Opts, class It0, class It1>
      static void op(auto&& value, is_context auto&& ctx, It0&& it, It1 end) noexcept
      {
         if (bool(ctx.error)) [[unlikely]]
            return;

         skip_ws_and_comments(it, end);

         if (it == end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         // Helper to parse N digits
         auto parse_digits = [](const auto* s, size_t count) -> int {
            int val = 0;
            for (size_t i = 0; i < count; ++i) {
               const char c = s[i];
               if (c < '0' || c > '9') return -1;
               val = val * 10 + (c - '0');
            }
            return val;
         };

         const auto start = it;

         // Consume time characters (digits, :, .)
         while (it != end) {
            const char c = *it;
            if ((c >= '0' && c <= '9') || c == ':' || c == '.') {
               ++it;
            }
            else {
               break;
            }
         }

         const auto n = static_cast<size_t>(it - start);

         // Minimum: HH:MM = 5 chars (seconds optional per TOML spec)
         if (n < 5) [[unlikely]] {
            ctx.error = error_code::parse_error;
            return;
         }

         const char* s = &(*start);

         const int hr = parse_digits(s, 2);
         const int mi = parse_digits(s + 3, 2);

         if (hr < 0 || mi < 0 || s[2] != ':') [[unlikely]] {
            ctx.error = error_code::parse_error;
            return;
         }

         if (hr > 23 || mi > 59) [[unlikely]] {
            ctx.error = error_code::parse_error;
            return;
         }

         // Parse optional seconds
         size_t pos = 5;
         bool has_seconds = false;
         int sc = 0;
         if (pos < n && s[pos] == ':') {
            ++pos;
            if (pos + 2 > n) [[unlikely]] {
               ctx.error = error_code::parse_error;
               return;
            }
            sc = parse_digits(s + pos, 2);
            if (sc < 0 || sc > 59) [[unlikely]] {
               ctx.error = error_code::parse_error;
               return;
            }
            pos += 2;
            has_seconds = true;
         }

         // Parse optional fractional seconds (only after seconds, requires at least one digit)
         int64_t subsec_nanos = 0;
         if (has_seconds && pos < n && s[pos] == '.') {
            ++pos;
            int64_t frac = 0;
            int digits = 0;
            while (pos < n && s[pos] >= '0' && s[pos] <= '9') {
               if (digits < 9) {
                  frac = frac * 10 + (s[pos] - '0');
                  ++digits;
               }
               ++pos;
            }
            if (digits == 0) [[unlikely]] {
               ctx.error = error_code::parse_error;
               return;
            }
            static constexpr int64_t scale[] = {1000000000, 100000000, 10000000, 1000000, 100000,
                                                10000,      1000,      100,      10,      1};
            subsec_nanos = frac * scale[digits];
         }

         if (pos != n) [[unlikely]] {
            ctx.error = error_code::parse_error;
            return;
         }

         using namespace std::chrono;
         using Precision = typename std::remove_cvref_t<T>::precision;

         auto total_duration =
            hours{hr} + minutes{mi} + seconds{sc} + duration_cast<Precision>(nanoseconds{subsec_nanos});
         value = std::remove_cvref_t<T>{total_duration};
      }
   };

   // steady_clock / high_resolution_clock time_points: parsed generically (from the bare
   // count) by the from<uint32_t Format, is_count_time_point T> specialization in core/chrono.hpp.

   // for set types (emplaceable but not emplace_backable)
   template <class T>
      requires(readable_array_t<T> && !emplace_backable<T> && !resizable<T> && emplaceable<T>)
   struct from<TOML, T>
   {
      template <auto Opts, class It>
      static void op(auto&& value, is_context auto&& ctx, It&& it, auto end)
      {
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         skip_ws_and_comments(it, end);

         if (it == end || *it != '[') {
            ctx.error = error_code::syntax_error;
            return;
         }

         ++it; // Skip '['
         skip_ws_newlines_and_comments(it, end);

         value.clear();

         // Handle empty array
         if (it != end && *it == ']') {
            ++it;
            return;
         }

         while (it != end) {
            using V = range_value_t<T>;
            V v;
            from<TOML, V>::template op<Opts>(v, ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return;
            value.emplace(std::move(v));

            skip_ws_newlines_and_comments(it, end);

            if (it == end) {
               ctx.error = error_code::unexpected_end;
               return;
            }

            if (*it == ']') {
               ++it;
               return;
            }
            else if (*it == ',') {
               ++it;
               skip_ws_newlines_and_comments(it, end);
               if (it != end && *it == ']') {
                  ++it;
                  return;
               }
            }
            else {
               ctx.error = error_code::syntax_error;
               return;
            }
         }

         ctx.error = error_code::unexpected_end;
      }
   };

   // for types like std::vector, std::array, std::deque, etc.
   template <class T>
      requires(readable_array_t<T> && (emplace_backable<T> || !resizable<T>) && !emplaceable<T>)
   struct from<TOML, T>
   {
      template <auto Opts, class It>
      static void op(auto&& value, is_context auto&& ctx, It&& it, auto end)
      {
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         skip_ws_and_comments(it, end);

         if (it == end || *it != '[') {
            ctx.error = error_code::syntax_error;
            return;
         }

         ++it; // Skip '['
         skip_ws_newlines_and_comments(it, end);

         // Handle empty array
         if (it != end && *it == ']') {
            ++it;
            return;
         }

         size_t index = 0;
         while (it != end) {
            using value_type = typename std::remove_cvref_t<T>::value_type;

            if constexpr (emplace_backable<T>) {
               auto& element = value.emplace_back();
               from<TOML, value_type>::template op<Opts>(element, ctx, it, end);
            }
            else {
               // For fixed-size arrays like std::array
               if (index >= value.size()) {
                  ctx.error = error_code::exceeded_static_array_size;
                  return;
               }
               from<TOML, value_type>::template op<Opts>(value[index], ctx, it, end);
               ++index;
            }

            if (bool(ctx.error)) {
               return;
            }

            skip_ws_newlines_and_comments(it, end);

            if (it == end) {
               ctx.error = error_code::unexpected_end;
               return;
            }

            if (*it == ']') {
               ++it;
               return;
            }
            else if (*it == ',') {
               ++it;
               skip_ws_newlines_and_comments(it, end);
               if (it != end && *it == ']') {
                  ++it;
                  return;
               }
            }
            else {
               ctx.error = error_code::syntax_error;
               return;
            }
         }

         ctx.error = error_code::unexpected_end;
      }
   };

   namespace detail
   {
      // Report the first required key of U that the document never assigned.
      template <auto Opts, class U, class Ctx>
      void check_required_fields(const bit_array<reflect<U>::size>& fields, Ctx& ctx)
      {
         if constexpr (check_error_on_missing_keys(Opts)) {
            if (bool(ctx.error)) {
               return;
            }
            static constexpr auto required = required_fields<U, Opts>();
            for (size_t i = 0; i < reflect<U>::size; ++i) {
               if (required[i] && not fields[i]) {
                  ctx.custom_error_message = reflect<U>::keys[i];
                  ctx.error = error_code::missing_key;
                  return;
               }
            }
         }
      }

      // TOML lets one struct be assembled from disjoint regions of a document: [server] may be
      // followed by an unrelated table and then [server.tls], and a dotted key can reach into a
      // table that a later section fills in further. Which members were assigned therefore cannot
      // be settled where a table body ends, the way it can for a JSON or YAML object -- the rest of
      // the document may still be carrying them.
      //
      // key_assignment_record accumulates that across the whole read. Nodes mirror the shape of the
      // values the document actually touched: one per struct, and for an array of tables one for
      // the array holding one per element. error_on_missing_keys is then resolved by walking the
      // tree once the document has been parsed.
      //
      // The same spread is why a key or table defined twice (TOML v1.0.0, "Keys" and "Table")
      // cannot be caught within one table body: "[a]" may repeat or name a key a second time
      // sections after the first, or a dotted key may reach into a table already written whole
      // or defined by a "[table]" header. The record is therefore kept for every read, whether
      // or not error_on_missing_keys is set, and tracks how each member was defined.

      struct key_assignment_record;

      // What this document has defined in a map. The map cannot answer that itself: it may hold entries
      // from before the read, which a document is free to overwrite, and a table written whole looks
      // the same as one built up line by line. A level that started out empty is the exception, since
      // all it holds came from this document, so its values need no entry and only its tables have one.
      struct toml_map_keys
      {
         enum class defined_by : uint8_t {
            value, // "key = value", which closes the key to anything further
            implicit_table, // on the way to a deeper [header], and may still get a header of its own
            header_table,
            dotted_table,
            table_array // [[key]], whose record holds one for each element
         };

         struct entry
         {
            defined_by how;
            std::unique_ptr<key_assignment_record> table; // null for a value

            // Defined once key_assignment_record is complete
            explicit entry(defined_by how);
            entry(defined_by how, size_t member_count);
            ~entry();
         };

         bool visited = false;
         bool started_empty = false;
         std::map<std::string, entry> entries{};

         void first_visit(const bool map_is_empty)
         {
            if (!visited) {
               visited = true;
               started_empty = map_is_empty;
            }
         }

         // exists: whether the destination map holds the key. Each of these says what TOML allows, false
         // or null when the line defines the key a second time or reaches into a closed one.
         bool define_value(const std::string& key, const bool exists)
         {
            if (started_empty) {
               return !exists;
            }
            return entries.try_emplace(key, defined_by::value).second;
         }

         // member_count: the reflected members of the struct the key holds, or zero for anything else.

         // A [header] naming the key as its last segment
         key_assignment_record* define_header(const std::string& key, const bool exists, const size_t member_count)
         {
            const auto found = entries.find(key);
            if (found == entries.end()) {
               return add_table(key, exists, defined_by::header_table, member_count);
            }
            if (found->second.how != defined_by::implicit_table) {
               return nullptr;
            }
            found->second.how = defined_by::header_table;
            return found->second.table.get();
         }

         // A [header] passing through the key on its way deeper
         key_assignment_record* through_header(const std::string& key, const bool exists, const size_t member_count)
         {
            const auto found = entries.find(key);
            if (found == entries.end()) {
               return add_table(key, exists, defined_by::implicit_table, member_count);
            }
            return found->second.how == defined_by::value ? nullptr : found->second.table.get();
         }

         // A dotted key passing through the key on its way deeper, which it cannot do for a table
         // that has a [header] of its own
         key_assignment_record* through_dotted(const std::string& key, const bool exists, const size_t member_count)
         {
            const auto found = entries.find(key);
            if (found == entries.end()) {
               return add_table(key, exists, defined_by::dotted_table, member_count);
            }
            if (found->second.how != defined_by::implicit_table && found->second.how != defined_by::dotted_table) {
               return nullptr;
            }
            found->second.how = defined_by::dotted_table;
            return found->second.table.get();
         }

         // A [[header]] naming the key as its last segment
         key_assignment_record* define_table_array(const std::string& key, const bool exists)
         {
            const auto found = entries.find(key);
            if (found == entries.end()) {
               return add_table(key, exists, defined_by::table_array, 0);
            }
            return found->second.how == defined_by::table_array ? found->second.table.get() : nullptr;
         }

         key_assignment_record* add_table(const std::string& key, const bool exists, const defined_by how,
                                          const size_t member_count)
         {
            if (exists && started_empty) {
               return nullptr; // a value this document wrote
            }
            return entries.try_emplace(key, how, member_count).first->second.table.get();
         }
      };

      struct key_assignment_record
      {
         enum class defined_by : uint8_t {
            none,
            value, // "key = value", closed to everything further
            implicit_table, // intermediate segment of a deeper [header] or [[array]]; may still get [header]
            header_table, // defined by [table]; closed to another [table] and to dotted-key extension
            dotted_table, // defined via dotted key; closed to [table], open to more dotted keys and deeper headers
            table_array // defined by [[array]]; open to further [[array]] and deeper headers
         };

         static constexpr size_t inline_capacity = 64;
         size_t member_count{}; // reflected members of the struct this node mirrors
         std::array<defined_by, inline_capacity> inline_states{};
         std::vector<defined_by> overflow_states{};
         // Keyed by member index, or by element index on the node standing in for an array of
         // tables. A vector rather than a map: a document names a handful of keys per struct.
         std::vector<std::pair<size_t, std::unique_ptr<key_assignment_record>>> children{};
         // An inline table is self-contained by the TOML grammar, so it is checked where it is
         // parsed and this node's flags are never filled in. Set to keep the final walk off it.
         bool checked_in_place = false;
         // For a map member, which [m] sections and dotted m.k keys may fill in between other tables
         std::unique_ptr<toml_map_keys> map_key_record{};

         toml_map_keys& map_keys()
         {
            if (!map_key_record) {
               map_key_record = std::make_unique<toml_map_keys>();
            }
            return *map_key_record;
         }

         explicit key_assignment_record(const size_t member_count) : member_count(member_count)
         {
            if (member_count > inline_capacity) {
               overflow_states.resize(member_count - inline_capacity, defined_by::none);
            }
         }

         defined_by state_at(const size_t index) const
         {
            return index < inline_capacity ? inline_states[index] : overflow_states[index - inline_capacity];
         }

         void set_state(const size_t index, const defined_by s)
         {
            if (index < inline_capacity) {
               inline_states[index] = s;
            }
            else {
               overflow_states[index - inline_capacity] = s;
            }
         }

         bool is_assigned(const size_t index) const
         {
            return index < member_count && state_at(index) != defined_by::none;
         }

         // Records how a document line or header defines or traverses member `index`, enforcing the
         // same TOML key and table redefinition rules as toml_map_keys.
         bool define(const size_t index, const defined_by how)
         {
            if (index >= member_count) {
               return true;
            }
            const auto cur = state_at(index);
            switch (how) {
            case defined_by::value:
               if (cur != defined_by::none) {
                  return false;
               }
               set_state(index, defined_by::value);
               return true;
            case defined_by::header_table:
               if (cur != defined_by::none && cur != defined_by::implicit_table) {
                  return false;
               }
               set_state(index, defined_by::header_table);
               return true;
            case defined_by::implicit_table:
               if (cur == defined_by::value) {
                  return false;
               }
               if (cur == defined_by::none) {
                  set_state(index, defined_by::implicit_table);
               }
               return true;
            case defined_by::dotted_table:
               if (cur != defined_by::none && cur != defined_by::implicit_table && cur != defined_by::dotted_table) {
                  return false;
               }
               set_state(index, defined_by::dotted_table);
               return true;
            case defined_by::table_array:
               if (cur != defined_by::none && cur != defined_by::table_array) {
                  return false;
               }
               set_state(index, defined_by::table_array);
               return true;
            case defined_by::none:
               return true;
            }
            return false;
         }

         key_assignment_record* child(const size_t key, const size_t member_count)
         {
            // Newest first: lines mostly extend the element of an array the last [[header]] opened
            for (auto entry = children.rbegin(); entry != children.rend(); ++entry) {
               if (entry->first == key) {
                  return entry->second.get();
               }
            }
            return add_child(key, member_count);
         }

         // For a key that has no record yet, such as an element just added to an array, which spares the
         // search through those of every element before it
         key_assignment_record* add_child(const size_t key, const size_t member_count)
         {
            children.emplace_back(key, std::make_unique<key_assignment_record>(member_count));
            return children.back().second.get();
         }
      };

      inline toml_map_keys::entry::entry(const defined_by how) : how(how) {}
      inline toml_map_keys::entry::entry(const defined_by how, const size_t member_count)
         : how(how), table(std::make_unique<key_assignment_record>(member_count))
      {}
      inline toml_map_keys::entry::~entry() = default;

      // Concept to detect types with a variant 'data' member (like generic_json)
      template <class T>
      concept has_variant_data_member =
         requires { requires is_variant<std::remove_cvref_t<decltype(std::declval<T>().data)>>; };

      // Find the index of the first map alternative in a variant
      template <class Variant, size_t I = 0>
      constexpr size_t find_map_alternative_index()
      {
         if constexpr (I >= std::variant_size_v<Variant>) {
            return std::variant_npos;
         }
         else {
            using Alt = std::variant_alternative_t<I, Variant>;
            if constexpr (writable_map_t<Alt>) {
               return I;
            }
            else {
               return find_map_alternative_index<Variant, I + 1>();
            }
         }
      }

      // The variant behind a map's value type: the value itself, or the data member of a generic.
      template <class Value>
      constexpr auto& toml_value_variant(Value& value) noexcept
      {
         if constexpr (has_variant_data_member<Value>) {
            return value.data;
         }
         else {
            return value;
         }
      }

      template <class Value>
      consteval size_t toml_value_map_index()
      {
         using V = std::remove_cvref_t<decltype(toml_value_variant(std::declval<Value&>()))>;
         if constexpr (is_variant<V>) {
            return find_map_alternative_index<V>();
         }
         else {
            return std::variant_npos;
         }
      }

      // Find the index of the first alternative that can store an array of tables
      template <class Variant, size_t I = 0>
      consteval size_t find_table_array_alternative_index()
      {
         if constexpr (I >= std::variant_size_v<Variant>) {
            return std::variant_npos;
         }
         else {
            using Alt = std::variant_alternative_t<I, Variant>;
            if constexpr (requires { typename Alt::value_type; } && emplace_backable<Alt>) {
               if constexpr (toml_value_map_index<typename Alt::value_type>() != std::variant_npos) {
                  return I;
               }
               else {
                  return find_table_array_alternative_index<Variant, I + 1>();
               }
            }
            else {
               return find_table_array_alternative_index<Variant, I + 1>();
            }
         }
      }

      template <class Value>
      consteval size_t toml_value_table_array_index()
      {
         using V = std::remove_cvref_t<decltype(toml_value_variant(std::declval<Value&>()))>;
         if constexpr (is_variant<V>) {
            return find_table_array_alternative_index<V>();
         }
         else {
            return std::variant_npos;
         }
      }

      // Whether a value is a TOML table -- a reflected struct, seen through any nullable wrapper.
      // The key assignment record follows assigned keys into one, and a "[array.sub]" header descends
      // into one. A custom reader owns its own parsing, so it is left alone by both.
      template <class T>
      consteval bool toml_table_like()
      {
         using U = std::remove_cvref_t<T>;
         if constexpr (custom_read<U> || glaze_value_t<U>) {
            return false;
         }
         else if constexpr (glaze_object_t<U> || reflectable<U>) {
            return true;
         }
         else if constexpr (nullable_like<U>) {
            return toml_table_like<std::remove_cvref_t<decltype(*std::declval<U&>())>>();
         }
         else {
            return false;
         }
      }

      template <class T>
      consteval size_t tracked_member_count()
      {
         using U = std::remove_cvref_t<T>;
         if constexpr (custom_read<U> || glaze_value_t<U>) {
            return 0;
         }
         else if constexpr (glaze_object_t<U> || reflectable<U>) {
            return reflect<U>::size;
         }
         else if constexpr (nullable_like<U>) {
            return tracked_member_count<std::remove_cvref_t<decltype(*std::declval<U&>())>>();
         }
         else {
            return 0;
         }
      }

      // Whether a value is a map read by the map reader, seen through any nullable wrapper.
      template <class T>
      consteval bool toml_map_like()
      {
         using U = std::remove_cvref_t<T>;
         if constexpr (glaze_object_t<U> || reflectable<U> || custom_read<U>) {
            return false;
         }
         else if constexpr (nullable_like<U>) {
            return toml_map_like<std::remove_cvref_t<decltype(*std::declval<U&>())>>();
         }
         else {
            return readable_map_t<U>;
         }
      }

      // Whether a table can be read into a map this value holds: a map, or a variant or generic with a
      // map alternative, seen through any nullable wrapper.
      template <class T>
      consteval bool toml_holds_map()
      {
         using U = std::remove_cvref_t<T>;
         if constexpr (toml_map_like<U>()) {
            return true;
         }
         else if constexpr (glaze_object_t<U> || reflectable<U> || custom_read<U>) {
            return false;
         }
         else if constexpr (nullable_like<U>) {
            return toml_holds_map<std::remove_cvref_t<decltype(*std::declval<U&>())>>();
         }
         else {
            return toml_value_map_index<U>() != std::variant_npos;
         }
      }

      // The map a table is read into: the value itself, or the map alternative of a variant or generic,
      // which replaces whatever else that held. Anything else there predates the read, because the
      // record rejects a table where the document already wrote a value.
      template <class Value>
      auto& toml_open_map(Value& value)
      {
         if constexpr (readable_map_t<Value>) {
            return value;
         }
         else {
            constexpr auto map_idx = toml_value_map_index<Value>();
            auto& variant = toml_value_variant(value);
            if (variant.index() != map_idx) {
               variant.template emplace<map_idx>();
            }
            return std::get<map_idx>(variant);
         }
      }

      // The array a variant or generic holds if this document made it an array of tables, or null
      template <class Value>
      auto* toml_opened_table_array(Value& value, const key_assignment_record* node)
      {
         constexpr auto array_idx = toml_value_table_array_index<Value>();
         return node && !node->children.empty() ? std::get_if<array_idx>(&toml_value_variant(value)) : nullptr;
      }

      // Whether a "[array.sub]" header can descend into this value's last element: a growable array
      // whose elements are tables, seen through any nullable wrapper. resolve_array_of_tables
      // unwraps the member before it classifies it, so this has to as well or "[[a]]" and "[a.sub]"
      // disagree about whether the same optional<vector<T>> is tracked.
      template <class T>
      consteval bool is_toml_array_of_tables()
      {
         using U = std::remove_cvref_t<T>;
         if constexpr (glaze_object_t<U> || reflectable<U> || custom_read<U>) {
            return false; // a struct that happens to have emplace_back is still a struct
         }
         else if constexpr (nullable_like<U>) {
            return is_toml_array_of_tables<std::remove_cvref_t<decltype(*std::declval<U&>())>>();
         }
         else if constexpr (emplace_backable<U> && requires { typename U::value_type; }) {
            return toml_table_like<typename U::value_type>() || toml_holds_map<typename U::value_type>();
         }
         else {
            return false;
         }
      }

      // Element type of an array of tables, unwrapped the same way, so its node can be sized. The
      // nullable case has to come first: std::optional<std::vector<T>> has a value_type of its own,
      // and reading that one would size every element node at zero.
      template <class T>
      consteval size_t tracked_element_count()
      {
         using U = std::remove_cvref_t<T>;
         if constexpr (nullable_like<U>) {
            return tracked_element_count<std::remove_cvref_t<decltype(*std::declval<U&>())>>();
         }
         else if constexpr (requires { typename U::value_type; }) {
            return tracked_member_count<typename U::value_type>();
         }
         else {
            return 0;
         }
      }

      template <auto Opts, class T, class It, class End>
      void read_tracked(T& value, auto& ctx, It& it, End end, key_assignment_record* node);

      template <auto Opts, class T>
      bool read_table_body(T& value, auto& ctx, auto& it, auto& end, key_assignment_record* node);

      template <auto Opts, class T>
      bool read_table_array_element(T& value, auto& ctx, auto& it, auto& end, key_assignment_record* node);

      template <auto Opts, class T>
      bool resolve_nested_map(T& root, std::span<std::string> path, auto& ctx, auto& it, auto& end,
                              toml_map_keys& keys);

      template <auto Opts, class T>
      bool resolve_map_header(T& root, std::span<std::string> path, auto& ctx, auto& it, auto& end, toml_map_keys& keys,
                              bool is_array);

      template <auto Opts, class T, class Ctx>
      void check_missing_map_keys(T&& map, const toml_map_keys& keys, Ctx& ctx);

      template <auto Opts, class T, class Ctx>
      void check_missing_keys(T&& value, const key_assignment_record& node, Ctx& ctx);

      template <auto Opts, class T, class Ctx>
      void check_missing_keys_at(T&& value, const key_assignment_record& node, Ctx& ctx);

      template <auto Opts, class T, class It, class End, class Ctx>
      inline void parse_inline_table_members(T&& value, It&& it, End end, Ctx&& ctx)
      {
         using U = std::remove_cvref_t<T>;
         static constexpr auto N = reflect<U>::size;
         static constexpr auto HashInfo = hash_info<U>;
         // An inline table is the complete value of the struct it fills -- the grammar forbids
         // adding to it from anywhere else in the document -- so its required keys and repeated
         // keys are settled here rather than deferred to the whole-document walk.
         bit_array<N> fields{};
         // TODO: Think if it's feasible to write a function to find out the deepest nested structure
         // and use it instead of vector

         while (it != end) {
            skip_ws_and_comments(it, end);

            if (it == end) {
               break; // Truncated; settled below the loop
            }

            if (*it == '\n' || *it == '\r') {
               skip_to_next_line(ctx, it, end);
               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }
               continue;
            }

            if (*it == '}') {
               ++it; // Consume '}'
               check_required_fields<Opts, U>(fields, ctx);
               return; // End of inline table
            }

            std::string key_str;
            // std::vector<std::string> key_str; // TODO: std::string is used temporarily, we may swap it to view later
            // on or as said before completely switch to array

            if (!parse_toml_key(key_str, ctx, it, end)) {
               return;
            }

            skip_ws_and_comments(it, end);

            if (it == end || *it != '=') {
               ctx.error = error_code::syntax_error;
               return;
            }

            ++it; // Skip '='
            skip_ws_and_comments(it, end);

            if (it == end) {
               ctx.error = error_code::unexpected_end; // Value expected
               return;
            }

            const auto index = decode_hash_with_size<TOML, U, HashInfo, HashInfo.type>::op(
               key_str.data(), key_str.data() + key_str.size(), key_str.size());

            const bool key_matches = index < N && key_str == reflect<U>::keys[index];

            if (key_matches) [[likely]] {
               if (fields[index]) [[unlikely]] {
                  ctx.error = error_code::syntax_error; // a key may be defined only once
                  return;
               }
               fields[index] = true;
               visit<N>(
                  [&]<size_t I>() {
                     // A field skipped on parse consumes its value in a branch of its own, so its
                     // reader is never instantiated -- see `skipped_by_meta`.
                     if constexpr (skipped_by_meta<U, I, operation::parse>) {
                        if (I == index) {
                           skip_value<TOML>::template op<Opts>(ctx, it, end);
                        }
                     }
                     else if (I == index) {
                        decltype(auto) member_obj = [&]() -> decltype(auto) {
                           if constexpr (reflectable<U>) {
                              // For reflectable types, to_tie provides access to members
                              return get<I>(to_tie(value));
                           }
                           else {
                              // For glaze_object_t, reflect<T>::values gives member metadata
                              // and get_member accesses the actual member value
                              return get_member(value, get<I>(reflect<U>::values));
                           }
                        }();

                        // member_obj is now a reference to the actual member or its wrapper
                        using member_type = std::decay_t<decltype(member_obj)>;
                        from<TOML, member_type>::template op<Opts>(member_obj, ctx, it, end);
                     }
                     return !bool(ctx.error);
                  },
                  index);

               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }
            }
            else {
               if constexpr (Opts.error_on_unknown_keys) {
                  ctx.error = error_code::unknown_key;
                  return;
               }
               else { // else used to fix MSVC unreachable code warning
                  skip_value<TOML>::template op<Opts>(ctx, it, end);
                  if (bool(ctx.error)) [[unlikely]] {
                     return;
                  }
               }
            }

            skip_ws_and_comments(it, end);
            if (it == end) {
               break; // Truncated; settled below the loop
            }

            if (*it == '}') {
               // Handled at the start of the loop
               continue;
            }
            else if (*it == ',') {
               ++it; // Consume comma
               skip_ws_and_comments(it, end);
               if (it != end && *it == '}') { // Trailing comma case like { key = "val", }
                  // This is allowed by TOML v1.0.0 for inline tables
                  // The '}' will be consumed at the start of the next iteration.
               }
            }
            else {
               ctx.error = error_code::syntax_error; // Expected comma or '}'
               return;
            }
         }

         // A well-formed inline table returns at its '}' above, so falling out of the loop means
         // the document ended inside it.
         if (not bool(ctx.error)) {
            ctx.error = error_code::unexpected_end;
         }
      }
   }

   // Follow a path from a table to what it names, through structs, maps and arrays of tables alike, and
   // read that. by_value: the path is the key of a "key = value" line rather than a "[table]" header.
   template <auto Opts, class T>
   inline bool resolve_nested(T& root, std::span<std::string> path, auto& ctx, auto& it, auto& end,
                              detail::key_assignment_record* node, bool by_value = false);
   template <auto Opts, nullable_like T>
   inline bool resolve_nested(T& root, std::span<std::string> path, auto& ctx, auto& it, auto& end,
                              detail::key_assignment_record* node, bool by_value = false);

   // The same for a "[[array]]" header, which adds an element to the array it names
   template <auto Opts, class T>
   inline bool resolve_array_of_tables(T& root, std::span<std::string> path, auto& ctx, auto& it, auto& end,
                                       detail::key_assignment_record* node);
   template <auto Opts, nullable_like T>
   inline bool resolve_array_of_tables(T& root, std::span<std::string> path, auto& ctx, auto& it, auto& end,
                                       detail::key_assignment_record* node);

   template <auto Opts, class T>
   inline bool resolve_nested(T& root, std::span<std::string> path, auto& ctx, auto& it, auto& end,
                              detail::key_assignment_record* node, const bool by_value)
   {
      if constexpr (not nullable_like<T> && detail::is_toml_array_of_tables<T>()) {
         // "[array.sub]" names a sub-table of the last element "[[array]]" defined, per TOML
         // v1.0.0. Without descending here the header resolves to nothing and the body under it is
         // read as though it belonged to the enclosing table.
         if (by_value || root.empty() || (node && node->children.empty())) {
            // Nothing has opened an element for this to belong to. No TOML document reaches here:
            // "[a.sub]" requires a preceding "[[a]]", and a dotted "a.sub = 1" cannot address an
            // array at all. Inventing an element would accept both, and an element from before the
            // read is not the document's to extend.
            ctx.error = error_code::syntax_error;
            return false;
         }
         detail::key_assignment_record* element_node = nullptr;
         if (node) {
            element_node = node->child(root.size() - 1, detail::tracked_element_count<T>());
         }
         return resolve_nested<Opts>(root.back(), path, ctx, it, end, element_node, by_value);
      }
      else if constexpr (not nullable_like<T> && detail::toml_holds_map<T>()) {
         // What is left of the path leads into a map
         if constexpr (detail::toml_value_table_array_index<T>() != std::variant_npos) {
            if (auto* array = detail::toml_opened_table_array(root, node)) {
               if (by_value) {
                  ctx.error = error_code::syntax_error; // as for the array of tables above
                  return false;
               }
               return resolve_nested<Opts>(array->back(), path, ctx, it, end, node->child(array->size() - 1, 0));
            }
         }
         detail::toml_map_keys own_keys{};
         detail::toml_map_keys& keys = node ? node->map_keys() : own_keys;
         auto& map = detail::toml_open_map(root);
         return by_value ? detail::resolve_nested_map<Opts>(map, path, ctx, it, end, keys)
                         : detail::resolve_map_header<Opts>(map, path, ctx, it, end, keys, false);
      }
      else if constexpr (!(glz::reflectable<T> || glz::glaze_object_t<T>)) {
         // Not a table, so nothing the path leads to can be stored. Reporting success here would leave
         // the lines under a header to be read as though they belonged to the enclosing table.
         ctx.error = is_variant<T> ? error_code::no_matching_variant_type : error_code::syntax_error;
         return false;
      }
      else {
         using U = std::remove_cvref_t<T>;
         static constexpr auto N = reflect<U>::size;
         static constexpr auto HashInfo = hash_info<U>;
         const auto index = decode_hash_with_size<TOML, U, HashInfo, HashInfo.type>::op(
            path.front().data(), path.front().data() + path.front().size(), path.front().size());

         const bool key_matches = index < N && path.front() == reflect<U>::keys[index];

         if (key_matches) [[likely]] {
            // Naming a key assigns it, whether the document stops here or reaches through it
            // into a deeper table.
            if (node) {
               using defined_by = detail::key_assignment_record::defined_by;
               const auto how = [&]() {
                  if (path.size() == 1) {
                     return by_value ? defined_by::value : defined_by::header_table;
                  }
                  return by_value ? defined_by::dotted_table : defined_by::implicit_table;
               }();
               if (not node->define(index, how)) [[unlikely]] {
                  ctx.error = error_code::syntax_error; // TOML: a key or table may be defined only once
                  return false;
               }
            }
            visit<N>(
               [&]<size_t I>() {
                  // A field skipped on parse is consumed, value or table body, in a branch of its own
                  // so its reader is never instantiated -- see `skipped_by_meta`.
                  if constexpr (skipped_by_meta<U, I, operation::parse>) {
                     if (I == index) {
                        skip_toml_member<Opts>(ctx, it, end);
                     }
                  }
                  else if (I == index) {
                     decltype(auto) member_obj = [&]() -> decltype(auto) {
                        if constexpr (reflectable<U>) {
                           return get<I>(to_tie(root));
                        }
                        else {
                           return get_member(root, get<I>(reflect<U>::values));
                        }
                     }();

                     using member_type = std::decay_t<decltype(member_obj)>;
                     [[maybe_unused]] detail::key_assignment_record* member_node = nullptr;
                     if (node) {
                        if constexpr (detail::toml_table_like<member_type>()) {
                           member_node = node->child(I, detail::tracked_member_count<member_type>());
                        }
                        else if constexpr (detail::is_toml_array_of_tables<member_type>()) {
                           // The array's node holds one child per element; the descent below
                           // picks the element out of it.
                           member_node = node->child(I, 0);
                        }
                        else if constexpr (detail::toml_holds_map<member_type>()) {
                           member_node = node->child(I, 0);
                        }
                     }

                     if (path.size() == 1 && !by_value) {
                        return detail::read_table_body<Opts>(member_obj, ctx, it, end, member_node);
                     }
                     else if (path.size() == 1) {
                        if constexpr (detail::toml_table_like<member_type>() || detail::toml_map_like<member_type>()) {
                           detail::read_tracked<toml::value_position_on<Opts>()>(member_obj, ctx, it, end, member_node);
                        }
                        else {
                           from<TOML, member_type>::template op<toml::value_position_on<Opts>()>(member_obj, ctx, it,
                                                                                                 end);
                        }
                     }
                     else {
                        return resolve_nested<Opts>(member_obj, path.subspan(1), ctx, it, end, member_node, by_value);
                     }
                  }
                  return !bool(ctx.error);
               },
               index);
         }
         else {
            if constexpr (Opts.error_on_unknown_keys) {
               ctx.error = error_code::unknown_key;
               return false;
            }
            else { // else used to fix MSVC unreachable code warning
               skip_value<TOML>::template op<Opts>(ctx, it, end);
               return !bool(ctx.error);
            }
         }
         return !bool(ctx.error);
      }
   }

   template <auto Opts, nullable_like T>
   inline bool resolve_nested(T& root, std::span<std::string> path, auto& ctx, auto& it, auto& end,
                              detail::key_assignment_record* node, const bool by_value)
   {
      if (!root) {
         if (!nullable_emplace<Opts>(root, ctx)) {
            return false;
         }
      }
      return resolve_nested<Opts>(*root, path, ctx, it, end, node, by_value);
   }

   template <auto Opts, class T>
   inline bool resolve_array_of_tables(T& root, std::span<std::string> path, auto& ctx, auto& it, auto& end,
                                       detail::key_assignment_record* node)
   {
      if constexpr (not nullable_like<T> && detail::is_toml_array_of_tables<T>()) {
         // "[[array.sub]]" adds to an array in the last element "[[array]]" defined, as in resolve_nested
         if (root.empty() || (node && node->children.empty())) {
            ctx.error = error_code::syntax_error;
            return false;
         }
         return resolve_array_of_tables<Opts>(
            root.back(), path, ctx, it, end,
            node ? node->child(root.size() - 1, detail::tracked_element_count<T>()) : nullptr);
      }
      else if constexpr (not nullable_like<T> && detail::toml_holds_map<T>()) {
         if constexpr (detail::toml_value_table_array_index<T>() != std::variant_npos) {
            if (auto* array = detail::toml_opened_table_array(root, node)) {
               return resolve_array_of_tables<Opts>(array->back(), path, ctx, it, end,
                                                    node->child(array->size() - 1, 0));
            }
         }
         detail::toml_map_keys own_keys{};
         return detail::resolve_map_header<Opts>(detail::toml_open_map(root), path, ctx, it, end,
                                                 node ? node->map_keys() : own_keys, true);
      }
      else if constexpr (!(glz::reflectable<T> || glz::glaze_object_t<T>)) {
         ctx.error = error_code::syntax_error;
         return false;
      }
      else {
         using U = std::remove_cvref_t<T>;
         static constexpr auto N = reflect<U>::size;
         static constexpr auto HashInfo = hash_info<U>;
         const auto index = decode_hash_with_size<TOML, U, HashInfo, HashInfo.type>::op(
            path.front().data(), path.front().data() + path.front().size(), path.front().size());

         const bool key_matches = index < N && path.front() == reflect<U>::keys[index];

         if (key_matches) [[likely]] {
            // A header cannot reach into a member written whole, such as a static array "a = [...]"
            if (node) {
               using defined_by = detail::key_assignment_record::defined_by;
               const auto how = (path.size() == 1) ? defined_by::table_array : defined_by::implicit_table;
               if (not node->define(index, how)) [[unlikely]] {
                  ctx.error = error_code::syntax_error;
                  return false;
               }
            }
            bool success = false;
            visit<N>(
               [&]<size_t I>() {
                  // See resolve_nested: a field skipped on parse is consumed without being read.
                  if constexpr (skipped_by_meta<U, I, operation::parse>) {
                     if (I == index) {
                        skip_toml_member<Opts>(ctx, it, end);
                        success = !bool(ctx.error);
                     }
                  }
                  else if (I == index) {
                     decltype(auto) raw_member_obj = [&]() -> decltype(auto) {
                        if constexpr (reflectable<U>) {
                           return get<I>(to_tie(root));
                        }
                        else {
                           return get_member(root, get<I>(reflect<U>::values));
                        }
                     }();
                     using raw_member_type = std::decay_t<decltype(raw_member_obj)>;

                     decltype(auto) member_obj = [&]() -> decltype(auto) {
                        if constexpr (nullable_like<raw_member_type>) {
                           if (!raw_member_obj) {
                              if (!nullable_emplace<Opts>(raw_member_obj, ctx)) {
                                 success = false;
                              }
                           }
                           return *raw_member_obj;
                        }
                        else {
                           return raw_member_obj;
                        }
                     }();
                     using member_type = std::decay_t<decltype(member_obj)>;

                     // The array itself gets a node whose children are its elements, so that a
                     // later [array.of.tables.sub] header lands on the element it extends.
                     [[maybe_unused]] detail::key_assignment_record* member_node = nullptr;
                     if (node) {
                        if constexpr (emplace_backable<member_type> || detail::toml_holds_map<member_type>()) {
                           member_node = node->child(I, 0);
                        }
                        else if constexpr (detail::toml_table_like<member_type>()) {
                           member_node = node->child(I, detail::tracked_member_count<member_type>());
                        }
                     }

                     if (path.size() == 1) {
                        // This is the final element in the path - it should be an array
                        if constexpr (emplace_backable<member_type>) {
                           // Emplace a new element and parse into it
                           auto& new_element = member_obj.emplace_back();
                           using element_type = std::decay_t<decltype(new_element)>;
                           detail::key_assignment_record* element_node =
                              member_node ? member_node->add_child(member_obj.size() - 1,
                                                                   detail::tracked_member_count<element_type>())
                                          : nullptr;
                           success = detail::read_table_body<Opts>(new_element, ctx, it, end, element_node);
                        }
                        else if constexpr (detail::toml_holds_map<member_type>()) {
                           success = detail::read_table_array_element<Opts>(member_obj, ctx, it, end, member_node);
                        }
                        else {
                           // Not an array type that supports emplace_back
                           ctx.error = error_code::syntax_error;
                           success = false;
                        }
                     }
                     else {
                        // More path segments remaining - recurse
                        if constexpr (emplace_backable<member_type>) {
                           // If this is an array, navigate to the last element
                           if (member_obj.empty()) {
                              // Need to add an element first
                              member_obj.emplace_back();
                           }
                           detail::key_assignment_record* element_node = nullptr;
                           if (member_node) {
                              element_node = member_node->child(member_obj.size() - 1,
                                                                detail::tracked_element_count<member_type>());
                           }
                           success = resolve_array_of_tables<Opts>(member_obj.back(), path.subspan(1), ctx, it, end,
                                                                   element_node);
                        }
                        else if constexpr (glz::reflectable<member_type> || glz::glaze_object_t<member_type> ||
                                           nullable_like<member_type> || detail::toml_holds_map<member_type>()) {
                           success =
                              resolve_array_of_tables<Opts>(member_obj, path.subspan(1), ctx, it, end, member_node);
                        }
                        else {
                           ctx.error = error_code::syntax_error;
                           success = false;
                        }
                     }
                  }
               },
               index);
            return success;
         }
         else {
            if constexpr (Opts.error_on_unknown_keys) {
               ctx.error = error_code::unknown_key;
               return false;
            }
            else { // else used to fix MSVC unreachable code warning
               // Skip unknown key's content
               skip_value<TOML>::template op<Opts>(ctx, it, end);
               return !bool(ctx.error);
            }
         }
      }
   }

   template <auto Opts, nullable_like T>
   inline bool resolve_array_of_tables(T& root, std::span<std::string> path, auto& ctx, auto& it, auto& end,
                                       detail::key_assignment_record* node)
   {
      if (!root) {
         if (!nullable_emplace<Opts>(root, ctx)) {
            return false;
         }
      }
      return resolve_array_of_tables<Opts>(*root, path, ctx, it, end, node);
   }

   // ============================================
   // Map support for TOML
   // ============================================

   namespace detail
   {
      // Reads the lines under a "[table]" header into the value the header names
      template <auto Opts, class T>
      bool read_table_body(T& value, auto& ctx, auto& it, auto& end, key_assignment_record* node)
      {
         static constexpr auto BodyOpts = toml::is_internal_on<Opts>(); // stops at the next header

         if constexpr (nullable_like<T>) {
            if (!value && !nullable_emplace<Opts>(value, ctx)) {
               return false;
            }
            return read_table_body<Opts>(*value, ctx, it, end, node);
         }
         else if constexpr (toml_table_like<T>()) {
            read_tracked<BodyOpts>(value, ctx, it, end, node);
         }
         else if constexpr (toml_holds_map<T>()) {
            if (node && !node->children.empty()) [[unlikely]] {
               ctx.error = error_code::syntax_error; // [a] after [[a]]
               return false;
            }
            read_tracked<BodyOpts>(toml_open_map(value), ctx, it, end, node);
         }
         else {
            from<TOML, T>::template op<BodyOpts>(value, ctx, it, end);
         }
         return !bool(ctx.error);
      }

      // Adds an element to the array of tables that a map entry, a variant or a generic holds, and reads
      // the lines under its "[[header]]" into it. The first header of a document replaces whatever was
      // there before the read.
      template <auto Opts, class T>
      bool read_table_array_element(T& value, auto& ctx, auto& it, auto& end, key_assignment_record* node)
      {
         [[maybe_unused]] constexpr auto append = [](auto& array, const bool first) -> auto& {
            if (first) {
               array.clear();
            }
            return array.emplace_back();
         };
         [[maybe_unused]] const bool first = !node || node->children.empty();

         if constexpr (nullable_like<T>) {
            if (!value && !nullable_emplace<Opts>(value, ctx)) {
               return false;
            }
            return read_table_array_element<Opts>(*value, ctx, it, end, node);
         }
         else if constexpr (is_toml_array_of_tables<T>()) {
            auto& element = append(value, first);
            return read_table_body<Opts>(
               element, ctx, it, end, node ? node->add_child(value.size() - 1, tracked_element_count<T>()) : nullptr);
         }
         else if constexpr (toml_value_table_array_index<T>() != std::variant_npos) {
            constexpr auto array_idx = toml_value_table_array_index<T>();
            auto& variant = toml_value_variant(value);
            if (node && node->map_key_record) [[unlikely]] {
               ctx.error = error_code::syntax_error; // [[a]] after [a]
               return false;
            }
            if (variant.index() != array_idx) {
               variant.template emplace<array_idx>();
            }
            auto& array = std::get<array_idx>(variant);
            auto& element = append(array, first);
            return read_table_body<Opts>(element, ctx, it, end, node ? node->add_child(array.size() - 1, 0) : nullptr);
         }
         else {
            ctx.error = error_code::syntax_error;
            return false;
         }
      }

      // The entry a map holds for a key segment, created if it is missing. Every segment is decoded into a
      // string that lives only until its line has been read, so the map has to copy it.
      template <class T>
      decltype(auto) toml_map_entry(T& map, const std::string& key)
      {
         static_assert(!string_view_t<typename T::key_type>,
                       "TOML cannot be read into a map keyed by std::string_view. Keys are decoded into temporary "
                       "strings, so the stored views would dangle. Use an owning key such as std::string.");
         return map[key];
      }

      // Resolve a dotted key path into a map, creating entries as needed, and read the value it names
      // Note: Not inline because this function is recursive
      template <auto Opts, class T>
      bool resolve_nested_map(T& root, std::span<std::string> path, auto& ctx, auto& it, auto& end, toml_map_keys& keys)
      {
         // A dotted key recurses one frame per path segment, with nothing else bounding the
         // descent, so an adversarial key like "a.a.a.…=1" otherwise overflows the stack. Share
         // the same depth budget the variant reader uses so combined nesting is bounded too.
         depth_guard guard{ctx};
         if (!guard) [[unlikely]] {
            return false;
         }

         if (path.empty()) {
            ctx.error = error_code::syntax_error;
            return false;
         }

         keys.first_visit(root.empty());

         using Value = typename T::mapped_type;
         const auto map_it = root.find(path.front());
         const bool exists = (map_it != root.end());

         if (path.size() == 1) {
            if (!keys.define_value(path.front(), exists)) {
               ctx.error = error_code::syntax_error;
               return false;
            }

            // Last key in path - parse the value directly.
            from<TOML, Value>::template op<toml::value_position_on<Opts>()>(toml_map_entry(root, path.front()), ctx, it,
                                                                            end);
            return !bool(ctx.error);
         }

         auto* node = keys.through_dotted(path.front(), exists, tracked_member_count<Value>());
         if (!node) {
            ctx.error = error_code::syntax_error;
            return false;
         }
         return resolve_nested<Opts>(exists ? map_it->second : toml_map_entry(root, path.front()), path.subspan(1), ctx,
                                     it, end, node, true);
      }

      // Resolve a header path into a map, creating entries as needed, and read the lines under the header
      // into the table it names. is_array: the header is an [[array of tables]].
      // Note: Not inline because this function is recursive
      template <auto Opts, class T>
      bool resolve_map_header(T& root, std::span<std::string> path, auto& ctx, auto& it, auto& end, toml_map_keys& keys,
                              const bool is_array)
      {
         // A table header "[a.a.a.…]" recurses one frame per path segment with nothing bounding
         // the descent, so cap it on the shared depth budget to avoid a stack overflow.
         depth_guard guard{ctx};
         if (!guard) [[unlikely]] {
            return false;
         }

         if (path.empty()) {
            ctx.error = error_code::syntax_error;
            return false;
         }

         keys.first_visit(root.empty());

         using Value = typename T::mapped_type;
         const auto map_it = root.find(path.front());
         const bool exists = (map_it != root.end());
         const bool names_target = path.size() == 1;
         constexpr auto member_count = tracked_member_count<Value>();

         // Re-defining a table, or reaching into a value, is what the record rejects here
         auto* node = !names_target ? keys.through_header(path.front(), exists, member_count)
                      : is_array    ? keys.define_table_array(path.front(), exists)
                                    : keys.define_header(path.front(), exists, member_count);
         if (!node) {
            ctx.error = error_code::syntax_error;
            return false;
         }

         auto& value = exists ? map_it->second : toml_map_entry(root, path.front());
         if (names_target) {
            return is_array ? read_table_array_element<Opts>(value, ctx, it, end, node)
                            : read_table_body<Opts>(value, ctx, it, end, node);
         }
         return is_array ? resolve_array_of_tables<Opts>(value, path.subspan(1), ctx, it, end, node)
                         : resolve_nested<Opts>(value, path.subspan(1), ctx, it, end, node);
      }

      // Parse inline table {...} into a map
      template <auto Opts, class T>
      inline void parse_toml_inline_table_entries(T& value, auto& it, auto& end, auto& ctx, toml_map_keys& keys)
      {
         // Already consumed the opening '{'
         skip_ws_and_comments(it, end);

         if (it != end && *it == '}') {
            ++it; // Empty inline table
            return;
         }

         while (it != end) {
            skip_ws_and_comments(it, end);
            if (it == end) {
               ctx.error = error_code::unexpected_end;
               return;
            }

            if (*it == '\n' || *it == '\r') {
               skip_to_next_line(ctx, it, end);
               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }
               continue;
            }

            if (*it == '}') {
               ++it;
               return;
            }

            std::vector<std::string> path;
            if (!parse_toml_key(path, ctx, it, end)) {
               return;
            }

            if (it == end || *it != '=') {
               ctx.error = error_code::syntax_error;
               return;
            }
            ++it; // Skip '='
            skip_ws_and_comments(it, end);

            if (it == end) {
               ctx.error = error_code::unexpected_end;
               return;
            }

            if (!resolve_nested_map<Opts>(value, std::span{path}, ctx, it, end, keys)) {
               return;
            }

            skip_ws_and_comments(it, end);
            if (it == end) {
               ctx.error = error_code::unexpected_end;
               return;
            }

            if (*it == '}') {
               ++it;
               return;
            }
            else if (*it == ',') {
               ++it;
               skip_ws_and_comments(it, end);
            }
            else {
               ctx.error = error_code::syntax_error;
               return;
            }
         }
      }

      // Steps over the '{' that a struct or map must start with in value position. Their readers also take
      // the `key = value` lines of a document or a [table], and reading those after a `=` would accept
      // `a = x = 1` and pull the lines that follow it into the table.
      bool open_inline_table(auto& ctx, auto& it, auto& end)
      {
         skip_ws_and_comments(it, end);
         if (it == end || *it != '{') [[unlikely]] {
            ctx.error = it == end ? error_code::unexpected_end : error_code::syntax_error;
            return false;
         }
         ++it;
         return true;
      }

      template <auto Opts, class T>
      inline void parse_toml_inline_table_map(T& value, auto& it, auto& end, auto& ctx)
      {
         // Nothing outside the braces can add to an inline table, so its keys are settled in here
         toml_map_keys keys{};
         parse_toml_inline_table_entries<Opts>(value, it, end, ctx, keys);
         if constexpr (check_error_on_missing_keys(Opts)) {
            if (not bool(ctx.error)) {
               check_missing_map_keys<Opts>(value, keys, ctx);
            }
         }
      }
   } // namespace detail

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4702) // unreachable code from if constexpr
#endif
   template <class T>
      requires(readable_map_t<T> && not glaze_object_t<T> && not reflectable<T> && not custom_read<T>)
   struct from<TOML, T>
   {
      template <auto Opts, class It>
      static void op(auto&& value, is_context auto&& ctx, It&& it, auto end)
      {
         // As for a struct below: this parse owns the whole tree and resolves it once the value is complete
         detail::key_assignment_record record{0};
         op_tracked<Opts>(value, ctx, it, end, &record);
         if constexpr (check_error_on_missing_keys(Opts)) {
            if (not bool(ctx.error)) {
               detail::check_missing_keys_at<Opts>(value, record, ctx);
            }
         }
      }

      // node carries what the enclosing document has already defined in this map, for a map member
      // that more than one [m] section fills in. Null when this read is the whole of the map.
      template <auto Opts, class It>
      static void op_tracked(auto&& value, is_context auto&& ctx, It&& it, auto end,
                             [[maybe_unused]] detail::key_assignment_record* node)
      {
         if constexpr (toml::check_is_value_position(Opts)) {
            if (detail::open_inline_table(ctx, it, end)) {
               detail::parse_toml_inline_table_map<Opts>(value, it, end, ctx);
            }
         }
         else {
            op_lines<Opts>(value, ctx, it, end, node);
         }
      }

     private:
      // A document or the body of a [table], or an inline table standing in for the whole document
      template <auto Opts, class It>
      static void op_lines(auto&& value, is_context auto&& ctx, It&& it, auto end, detail::key_assignment_record* node)
      {
         skip_ws_and_comments(it, end);

         if (it == end) {
            return; // Empty input is valid (empty map)
         }

         // Check if starting with inline table
         if (*it == '{') {
            ++it;
            detail::parse_toml_inline_table_map<toml::value_position_on<Opts>()>(value, it, end, ctx);
            return;
         }

         // TOML document-level parsing
         detail::toml_map_keys own_keys{};
         detail::toml_map_keys& keys = node ? node->map_keys() : own_keys;

         while (it != end) {
            skip_ws_and_comments(it, end);
            if (it == end) {
               return;
            }
            if (*it == '\n' || *it == '\r') {
               skip_to_next_line(ctx, it, end);
               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }
               continue;
            }

            if (*it == '[') {
               if constexpr (toml::check_is_internal(Opts)) {
                  return; // if it's internal we return to root
               }

               ++it;
               const bool is_array = it != end && *it == '[';
               if (is_array) {
                  ++it;
               }

               // Table section [name] or array of tables [[name]]
               skip_ws_and_comments(it, end);
               std::vector<std::string> path;
               if (!parse_toml_key(path, ctx, it, end)) {
                  return;
               }
               skip_ws_and_comments(it, end);
               if (it == end || *it != ']') {
                  ctx.error = error_code::syntax_error;
                  return;
               }
               ++it; // skip ']'
               if (is_array) {
                  if (it == end || *it != ']') {
                     ctx.error = error_code::syntax_error;
                     return;
                  }
                  ++it; // skip second ']'
               }

               if (!detail::resolve_map_header<Opts>(value, std::span{path}, ctx, it, end, keys, is_array)) {
                  return;
               }
            }
            else {
               // Key-value pair
               std::vector<std::string> key_path;
               if (!parse_toml_key(key_path, ctx, it, end)) {
                  return;
               }

               if (it == end || *it != '=') {
                  ctx.error = error_code::syntax_error;
                  return;
               }
               ++it; // Skip '='
               skip_ws_and_comments(it, end);

               if (it == end) {
                  ctx.error = error_code::unexpected_end;
                  return;
               }

               if (!detail::resolve_nested_map<Opts>(value, std::span{key_path}, ctx, it, end, keys)) {
                  return;
               }
            }
         }
      }
#ifdef _MSC_VER
#pragma warning(pop)
#endif
   };

   template <class T>
      requires((glaze_object_t<T> || reflectable<T>) && not custom_read<T>)
   struct from<TOML, T>
   {
      template <auto Opts, class It>
      static void op(auto&& value, is_context auto&& ctx, It&& it, auto end)
      {
         // An inline table settles its own required and repeated keys where it is parsed, so a record
         // built for one is never read -- and an array of inline tables would allocate one per element.
         auto peek = it;
         skip_ws_newlines_and_comments(peek, end);
         if (peek != end && *peek == '{') {
            op_tracked<Opts>(value, ctx, it, end, nullptr);
            return;
         }
         // Entered without a record of what the enclosing document has already assigned, so this
         // parse owns the whole tree and resolves it once the value is complete.
         detail::key_assignment_record record{reflect<std::remove_cvref_t<decltype(value)>>::size};
         op_tracked<Opts>(value, ctx, it, end, &record);
         if constexpr (check_error_on_missing_keys(Opts)) {
            if (not bool(ctx.error)) {
               detail::check_missing_keys<Opts>(value, record, ctx);
            }
         }
      }

      // node carries which members the enclosing document has already assigned to this same value,
      // and collects the ones this call assigns. Null only for an inline table.
      template <auto Opts, class It>
      static void op_tracked(auto&& value, is_context auto&& ctx, It&& it, auto end,
                             [[maybe_unused]] detail::key_assignment_record* node)
      {
         if constexpr (toml::check_is_value_position(Opts)) {
            if (detail::open_inline_table(ctx, it, end)) {
               op_inline_table<Opts>(value, ctx, it, end, node);
            }
         }
         else {
            op_lines<Opts>(value, ctx, it, end, node);
         }
      }

     private:
      // The opening '{' has been consumed
      template <auto Opts, class It>
      static void op_inline_table(auto&& value, is_context auto&& ctx, It&& it, auto end,
                                  detail::key_assignment_record* node)
      {
         // parse_inline_table_members settles required keys itself, so keep the document walk
         // off this node rather than reporting every member of it as missing.
         if (node) {
            node->checked_in_place = true;
         }
         skip_ws_and_comments(it, end);
         if (it != end && *it == '}') { // Empty inline table {}
            ++it;
            detail::check_required_fields<Opts, std::remove_cvref_t<decltype(value)>>({}, ctx);
            return;
         }
         detail::parse_inline_table_members<Opts>(value, it, end, ctx); // consumes the final '}'
      }

      // A document or the body of a [table], or an inline table standing in for the whole document
      template <auto Opts, class It>
      static void op_lines(auto&& value, is_context auto&& ctx, It&& it, auto end,
                           [[maybe_unused]] detail::key_assignment_record* node)
      {
         while (it != end) {
            // TODO: Introduce OPTS here
            skip_ws_and_comments(it, end);
            if (it == end) { // Empty input for an object is valid (empty object)
               return;
            }
            if (*it == '\n' || *it == '\r') {
               skip_to_next_line(ctx, it, end);
               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }
               continue;
            }

            // TODO: We probably should reorder that so that we dont check against less used inline table more often
            if (*it == '{') { // Check if it's an inline table
               ++it; // Consume '{'
               op_inline_table<toml::value_position_on<Opts>()>(value, ctx, it, end, node);
               // The inline table is the entire value for this struct, so return rather than looping;
               // otherwise an enclosing inline table's ',' or '}' would be misparsed as the start of a key.
               return;
            }
            else if (*it == '[') { // Normal table or array of tables
               std::vector<std::string> path;

               if constexpr (toml::check_is_internal(Opts)) {
                  return; // if it's internal we return to root.
               }
               else {
                  ++it;
                  if (it != end && *it == '[') { // Array of tables [[name]]
                     ++it; // skip the second bracket
                     skip_ws_and_comments(it, end);

                     if (!parse_toml_key(path, ctx, it, end)) {
                        return;
                     }

                     // Expect closing ]]
                     skip_ws_and_comments(it, end);
                     if (it == end || *it != ']') {
                        ctx.error = error_code::syntax_error;
                        return;
                     }
                     ++it; // skip first ']'
                     if (it == end || *it != ']') {
                        ctx.error = error_code::syntax_error;
                        return;
                     }
                     ++it; // skip second ']'

                     // Navigate to the array and emplace a new element
                     if (!resolve_array_of_tables<Opts>(value, std::span{path}, ctx, it, end, node)) {
                        return;
                     }
                  }
                  else {
                     // Normal table [name]
                     skip_ws_and_comments(it, end);

                     if (!parse_toml_key(path, ctx, it, end)) {
                        return;
                     }
                     if (it == end || *it != ']') {
                        ctx.error = error_code::syntax_error;
                        return;
                     }
                     ++it; // skip ']'
                     if (!resolve_nested<Opts>(value, std::span{path}, ctx, it, end, node)) {
                        return;
                     }
                  }
               }
            }
            else {
               std::vector<std::string> path;
               skip_ws_and_comments(it, end);

               if (!parse_toml_key(path, ctx, it, end)) {
                  return;
               }

               if (it == end || *it != '=') {
                  ctx.error = error_code::syntax_error;
                  return;
               }

               ++it; // Skip '='
               skip_ws_and_comments(it, end);

               if (it == end) {
                  ctx.error = error_code::unexpected_end; // Value expected
                  return;
               }
               if (!resolve_nested<Opts>(value, std::span{path}, ctx, it, end, node, true)) {
                  return;
               }
            }
         }
      }
   };

   namespace detail
   {
      template <auto Opts, class T, class It, class End>
      void read_tracked(T& value, auto& ctx, It& it, End end, key_assignment_record* node)
      {
         using U = std::remove_cvref_t<T>;
         if constexpr (nullable_like<U>) {
            // Mirrors from<TOML, nullable_like>::op, but hands the node to the value inside rather
            // than losing it at the wrapper.
            skip_ws_and_comments(it, end);
            if (it == end) {
               value = {};
               return;
            }
            if (!value) {
               if (!nullable_emplace<Opts>(value, ctx)) {
                  return;
               }
            }
            read_tracked<Opts>(*value, ctx, it, end, node);
         }
         else {
            from<TOML, U>::template op_tracked<Opts>(value, ctx, it, end, node);
         }
      }

      template <auto Opts, class T, class Ctx>
      void check_missing_keys(T&& value, const key_assignment_record& node, Ctx& ctx)
      {
         using U = std::remove_cvref_t<T>;
         static constexpr auto N = reflect<U>::size;

         if (node.checked_in_place) {
            return;
         }

         static constexpr auto required = required_fields<U, Opts>();
         for (size_t i = 0; i < N; ++i) {
            if (required[i] && not node.is_assigned(i)) {
               ctx.custom_error_message = reflect<U>::keys[i];
               ctx.error = error_code::missing_key;
               return;
            }
         }

         if constexpr (N > 0) {
            for (const auto& [index, child] : node.children) {
               visit<N>(
                  [&]<size_t I>() {
                     if (I == index) {
                        decltype(auto) member_obj = [&]() -> decltype(auto) {
                           if constexpr (reflectable<U>) {
                              return get<I>(to_tie(value));
                           }
                           else {
                              return get_member(value, get<I>(reflect<U>::values));
                           }
                        }();
                        check_missing_keys_at<Opts>(member_obj, *child, ctx);
                     }
                     return not bool(ctx.error);
                  },
                  index);
               if (bool(ctx.error)) {
                  return;
               }
            }
         }
      }

      template <auto Opts, class T, class Ctx>
      void check_missing_keys_at(T&& value, const key_assignment_record& node, Ctx& ctx)
      {
         using U = std::remove_cvref_t<T>;
         if constexpr (nullable_like<U>) {
            if (value) {
               check_missing_keys_at<Opts>(*value, node, ctx);
            }
         }
         else if constexpr (glaze_object_t<U> || reflectable<U>) {
            check_missing_keys<Opts>(value, node, ctx);
         }
         else if constexpr (emplace_backable<U>) {
            // An array of tables: this node's children are keyed by element index.
            for (const auto& [element, child] : node.children) {
               if (element >= value.size()) {
                  continue;
               }
               auto iter = std::begin(value);
               std::advance(iter, static_cast<std::ptrdiff_t>(element));
               check_missing_keys_at<Opts>(*iter, *child, ctx);
               if (bool(ctx.error)) {
                  return;
               }
            }
         }
         else if constexpr (toml_holds_map<U>()) {
            if constexpr (toml_value_table_array_index<U>() != std::variant_npos) {
               if (auto* array = toml_opened_table_array(value, &node)) {
                  check_missing_keys_at<Opts>(*array, node, ctx);
                  return;
               }
            }
            if (node.map_key_record) {
               check_missing_map_keys<Opts>(toml_open_map(value), *node.map_key_record, ctx);
            }
         }
      }

      // The tables a map holds, which the document may have added to from more than one place
      template <auto Opts, class T, class Ctx>
      void check_missing_map_keys(T&& map, const toml_map_keys& keys, Ctx& ctx)
      {
         for (const auto& [key, entry] : keys.entries) {
            if (!entry.table) {
               continue; // written whole, and checked where it was read
            }
            if (const auto found = map.find(key); found != map.end()) {
               check_missing_keys_at<Opts>(found->second, *entry.table, ctx);
               if (bool(ctx.error)) {
                  return;
               }
            }
         }
      }
   }

   // ============================================
   // Variant support for TOML
   // ============================================

   namespace detail
   {
      // Type traits for TOML variant type classification
      template <class T>
      concept toml_variant_bool_type = glz::bool_t<T>;

      template <class T>
      concept toml_variant_string_type = glz::str_t<T>;

      template <class T>
      concept toml_variant_int_type = glz::int_t<T> && !glz::bool_t<T>;

      template <class T>
      concept toml_variant_signed_int_type = std::signed_integral<T> && !glz::bool_t<T>;

      template <class T>
      concept toml_variant_unsigned_int_type = std::unsigned_integral<T> && !glz::bool_t<T>;

      template <class T>
      concept toml_variant_float_type = std::floating_point<T>;

      template <class T>
      concept toml_variant_array_type = glz::readable_array_t<T> && !glz::str_t<T>;

      template <class T>
      concept toml_variant_object_type = (glz::glaze_object_t<T> || glz::reflectable<T> || glz::writable_map_t<T>);

      // Type trait wrappers for template use
      template <class T>
      struct is_toml_variant_bool : std::bool_constant<toml_variant_bool_type<T>>
      {};
      template <class T>
      struct is_toml_variant_string : std::bool_constant<toml_variant_string_type<T>>
      {};
      template <class T>
      struct is_toml_variant_int : std::bool_constant<toml_variant_int_type<T>>
      {};
      template <class T>
      struct is_toml_variant_signed_int : std::bool_constant<toml_variant_signed_int_type<T>>
      {};
      template <class T>
      struct is_toml_variant_unsigned_int : std::bool_constant<toml_variant_unsigned_int_type<T>>
      {};
      template <class T>
      struct is_toml_variant_float : std::bool_constant<toml_variant_float_type<T>>
      {};
      template <class T>
      struct is_toml_variant_array : std::bool_constant<toml_variant_array_type<T>>
      {};
      template <class T>
      struct is_toml_variant_object : std::bool_constant<toml_variant_object_type<T>>
      {};

      // Count types in variant matching a trait
      template <class Variant, template <class> class Trait>
      struct toml_variant_count_impl;

      template <template <class> class Trait, class... Ts>
      struct toml_variant_count_impl<std::variant<Ts...>, Trait>
      {
         static constexpr size_t value = (size_t(Trait<Ts>::value) + ... + 0);
      };

      template <class Variant, template <class> class Trait>
      constexpr size_t toml_variant_count_v = toml_variant_count_impl<Variant, Trait>::value;

      // Get first index matching trait (or variant_npos if none)
      template <class Variant, template <class> class Trait>
      struct toml_variant_first_index_impl;

      template <template <class> class Trait, class... Ts>
      struct toml_variant_first_index_impl<std::variant<Ts...>, Trait>
      {
         static constexpr size_t find()
         {
            size_t result = std::variant_npos;
            size_t idx = 0;
            ((Trait<Ts>::value && result == std::variant_npos ? (result = idx, ++idx) : ++idx), ...);
            return result;
         }
         static constexpr size_t value = find();
      };

      template <class Variant, template <class> class Trait>
      constexpr size_t toml_variant_first_index_v = toml_variant_first_index_impl<Variant, Trait>::value;

      // A '{' says the value is an inline table, but not which object alternative it is. Parse the
      // structurally deduced one, and on failure rewind and try each of the others, taking the
      // first that reads cleanly.
      //
      // Structural deduction is a guess, so a failure means "probably the wrong alternative" -- but
      // only for failures that say the shape does not fit. A missing_key failure is the caller's own
      // error_on_missing_keys strictness being enforced; retrying past it would answer a strict read
      // with a different alternative instead of the error the caller asked for. A depth overrun is a
      // property of the input rather than of the alternative, so retrying re-parses the whole
      // subtree for nothing, once per alternative at every level of the nest.
      template <auto Opts, class Variant, class It, class End>
      void read_object_alternative(Variant& value, auto& ctx, It& it, End end)
      {
         static constexpr auto n_alts = std::variant_size_v<Variant>;
         static constexpr auto deduced = toml_variant_first_index_v<Variant, is_toml_variant_object>;
         const auto start = it;

         const auto attempt = [&]<size_t I>() {
            it = start;
            ctx.error = error_code::none;
            ctx.custom_error_message = {};
            if (value.index() != I) {
               value.template emplace<I>();
            }
            using V = std::variant_alternative_t<I, Variant>;
            from<TOML, V>::template op<Opts>(std::get<I>(value), ctx, it, end);
         };

         attempt.template operator()<deduced>();
         // missing_key is the caller's own strictness rather than a sign the alternative is wrong --
         // but only while a wrong alternative would announce itself as unknown_key. With unknown
         // keys skipped the two are indistinguishable, so the others still have to be tried; when
         // none of them fits, the restore below hands back the strictness error either way.
         constexpr bool missing_key_is_final = Opts.error_on_unknown_keys;
         if (not bool(ctx.error) || ctx.error == error_code::exceeded_max_recursive_depth ||
             (missing_key_is_final && ctx.error == error_code::missing_key)) {
            return;
         }

         const auto deduced_error = ctx.error;
         const auto deduced_message = ctx.custom_error_message;
         const auto deduced_it = it;

         bool recovered = false;
         // Seeded from the latched budget rather than false: once it is spent, a level that still
         // ran one retry before finding out would parse its subtree twice, which is 2^depth over an
         // ambiguous nest. A spent budget has to stop the retry before it starts.
         bool exhausted = speculation_exhausted(ctx);
         for_each<n_alts>([&]<size_t I>() {
            if (recovered || exhausted || I == deduced) {
               return;
            }
            if constexpr (toml_variant_object_type<std::variant_alternative_t<I, Variant>>) {
               attempt.template operator()<I>();
               recovered = not bool(ctx.error);
               if (not recovered && not charge_speculation(ctx, size_t(it - start))) {
                  // Out of budget: an ambiguous nest re-parses the same subtree per alternative at
                  // every level, which is exponential. Stop retrying and keep what we have.
                  exhausted = true;
               }
            }
         });

         if (not recovered) {
            // Report what the structurally deduced alternative said rather than whichever retry
            // happened to run last.
            it = deduced_it;
            ctx.error = deduced_error;
            ctx.custom_error_message = deduced_message;
         }
      }

      // Detect if a TOML number is a float by scanning ahead
      // Returns true if the number contains float indicators (., e, E, inf, nan)
      // Returns false for hex (0x), octal (0o), and binary (0b) prefixed numbers
      template <class It, class End>
      inline bool is_toml_float(It it, End end) noexcept
      {
         // Skip leading sign
         if (it != end && (*it == '+' || *it == '-')) {
            ++it;
         }

         // Check for special float values
         if (it != end) {
            // Check for inf/nan (with optional sign already consumed)
            if (*it == 'i' || *it == 'n') {
               return true; // inf or nan
            }
            // Check for hex (0x), octal (0o), binary (0b) prefixes - these are always integers
            if (*it == '0') {
               auto next = it;
               ++next;
               if (next != end) {
                  const char prefix = *next;
                  if (prefix == 'x' || prefix == 'X' || prefix == 'o' || prefix == 'O' || prefix == 'b' ||
                      prefix == 'B') {
                     return false; // Always an integer
                  }
               }
            }
         }

         // Scan the number looking for float indicators
         while (it != end) {
            const char c = *it;
            if (c == '.' || c == 'e' || c == 'E') {
               return true;
            }
            // Stop at value terminators
            if (c == ',' || c == ']' || c == '}' || c == '\n' || c == '\r' || c == '#' || c == ' ' || c == '\t') {
               break;
            }
            ++it;
         }
         return false;
      }

      // Check if we're looking at 'true' or 'false' exactly (not an identifier starting with 't' or 'f')
      template <class It, class End>
      inline bool is_toml_bool(It it, End end) noexcept
      {
         if (it == end) return false;

         const char c = *it;
         if (c == 't') {
            // Check for "true"
            ++it;
            if (it == end || *it != 'r') return false;
            ++it;
            if (it == end || *it != 'u') return false;
            ++it;
            if (it == end || *it != 'e') return false;
            ++it;
            // Must be followed by a terminator
            if (it == end) return true;
            const char next = *it;
            return next == ',' || next == ']' || next == '}' || next == '\n' || next == '\r' || next == '#' ||
                   next == ' ' || next == '\t';
         }
         else if (c == 'f') {
            // Check for "false"
            ++it;
            if (it == end || *it != 'a') return false;
            ++it;
            if (it == end || *it != 'l') return false;
            ++it;
            if (it == end || *it != 's') return false;
            ++it;
            if (it == end || *it != 'e') return false;
            ++it;
            // Must be followed by a terminator
            if (it == end) return true;
            const char next = *it;
            return next == ',' || next == ']' || next == '}' || next == '\n' || next == '\r' || next == '#' ||
                   next == ' ' || next == '\t';
         }
         return false;
      }

      // Check if we're looking at 'inf' or 'nan' specifically (not an identifier starting with 'i' or 'n')
      template <class It, class End>
      inline bool is_inf_or_nan(It it, End end) noexcept
      {
         // Skip optional sign
         if (it != end && (*it == '+' || *it == '-')) {
            ++it;
         }
         if (it == end) return false;

         const char c = *it;
         if (c == 'i') {
            // Check for "inf"
            ++it;
            if (it != end && *it == 'n') {
               ++it;
               if (it != end && *it == 'f') {
                  ++it;
                  // Must be followed by a terminator
                  if (it == end) return true;
                  const char next = *it;
                  return next == ',' || next == ']' || next == '}' || next == '\n' || next == '\r' || next == '#' ||
                         next == ' ' || next == '\t';
               }
            }
            return false;
         }
         else if (c == 'n') {
            // Check for "nan"
            ++it;
            if (it != end && *it == 'a') {
               ++it;
               if (it != end && *it == 'n') {
                  ++it;
                  // Must be followed by a terminator
                  if (it == end) return true;
                  const char next = *it;
                  return next == ',' || next == ']' || next == '}' || next == '\n' || next == '\r' || next == '#' ||
                         next == ' ' || next == '\t';
               }
            }
            return false;
         }
         return false;
      }

      // Advances over a key, possibly dotted, and the blanks after it. False when there is no key.
      template <class It, class End>
      inline bool skip_toml_key_text(It& it, End end) noexcept
      {
         while (true) {
            if (it == end) return false;
            if (*it == '"' || *it == '\'') {
               const char quote = *it;
               ++it;
               while (it != end && *it != quote) {
                  if (*it == '\n' || *it == '\r') return false;
                  if (quote == '"' && *it == '\\') {
                     ++it;
                     if (it == end) return false;
                  }
                  ++it;
               }
               if (it == end) return false;
               ++it;
            }
            else {
               const auto key_start = it;
               while (it != end && (std::isalnum(static_cast<unsigned char>(*it)) || *it == '_' || *it == '-')) {
                  ++it;
               }
               if (it == key_start) return false;
            }
            while (it != end && (*it == ' ' || *it == '\t')) {
               ++it;
            }
            if (it == end || *it != '.') return true;
            ++it;
            while (it != end && (*it == ' ' || *it == '\t')) {
               ++it;
            }
         }
      }

      // True when [it, end) starts with a key, possibly dotted, followed by '=' on the same line.
      // A value is never followed by '=', so this tells a key/value line apart from a value whose
      // first byte looks like a key ("a b" = 1, 1234 = 5, true = 1) without consuming anything.
      template <class It, class End>
      inline bool is_toml_keyval(It it, End end) noexcept
      {
         return skip_toml_key_text(it, end) && it != end && *it == '=';
      }

      // True when [it, end) starts with a [table] or [[array of tables]] header rather than an array
      // value. The text can be both: [1], ["a"] and [[1]] are valid values and valid headers. A value
      // is the whole input, so anything further down the input makes it a header; otherwise a key that
      // could not be an array element ([server]) still does, and the rest stay the values they always
      // read as.
      template <class It, class End>
      inline bool is_toml_table_header(It it, End end) noexcept
      {
         if (it == end || *it != '[') return false;
         ++it;
         const bool is_array = it != end && *it == '[';
         if (is_array) ++it;
         skip_ws_and_comments(it, end);

         const auto key_start = it;
         if (!skip_toml_key_text(it, end)) return false;
         if (it == end || *it != ']') return false;
         ++it;
         if (is_array) {
            if (it == end || *it != ']') return false;
            ++it;
         }

         skip_ws_and_comments(it, end);
         if (it != end && *it != '\n' && *it != '\r') return false;
         skip_ws_newlines_and_comments(it, end);
         if (it != end) return true;

         const char c = *key_start;
         const bool value_like = c == '"' || c == '\'' || c == '+' || c == '-' || (c >= '0' && c <= '9') ||
                                 is_toml_bool(key_start, end) || is_inf_or_nan(key_start, end);
         return !value_like;
      }
   } // namespace detail

   template <class T>
      requires is_variant<std::remove_cvref_t<T>>
   struct from<TOML, T>
   {
      template <auto Opts, class It>
      static void op(auto&& value, is_context auto&& ctx, It&& it, auto end)
      {
         using Variant = std::remove_cvref_t<T>;

         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         // Nested arrays and inline tables recurse back through this reader, so cap the depth
         // here; a deeply nested value (e.g. "a=[[[[...") otherwise overflows the stack.
         depth_guard guard{ctx};
         if (!guard) [[unlikely]] {
            return;
         }

         skip_ws_and_comments(it, end);

         if (it == end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         const char c = *it;

         // Detect type based on first character
         if (c == '"' || c == '\'') {
            // String
            constexpr auto str_count = detail::toml_variant_count_v<Variant, detail::is_toml_variant_string>;
            if constexpr (str_count == 0) {
               ctx.error = error_code::no_matching_variant_type;
               return;
            }
            else {
               constexpr auto idx = detail::toml_variant_first_index_v<Variant, detail::is_toml_variant_string>;
               using V = std::variant_alternative_t<idx, Variant>;
               if (!std::holds_alternative<V>(value)) {
                  value.template emplace<idx>();
               }
               from<TOML, V>::template op<Opts>(std::get<V>(value), ctx, it, end);
            }
         }
         else if (c == '[') {
            // Array
            constexpr auto arr_count = detail::toml_variant_count_v<Variant, detail::is_toml_variant_array>;
            if constexpr (arr_count == 0) {
               ctx.error = error_code::no_matching_variant_type;
               return;
            }
            else {
               constexpr auto idx = detail::toml_variant_first_index_v<Variant, detail::is_toml_variant_array>;
               using V = std::variant_alternative_t<idx, Variant>;
               if (!std::holds_alternative<V>(value)) {
                  value.template emplace<idx>();
               }
               from<TOML, V>::template op<Opts>(std::get<V>(value), ctx, it, end);
            }
         }
         else if (c == '{') {
            // Inline table (object)
            constexpr auto obj_count = detail::toml_variant_count_v<Variant, detail::is_toml_variant_object>;
            if constexpr (obj_count == 0) {
               ctx.error = error_code::no_matching_variant_type;
               return;
            }
            else if constexpr (obj_count == 1) {
               constexpr auto idx = detail::toml_variant_first_index_v<Variant, detail::is_toml_variant_object>;
               using V = std::variant_alternative_t<idx, Variant>;
               if (!std::holds_alternative<V>(value)) {
                  value.template emplace<idx>();
               }
               from<TOML, V>::template op<Opts>(std::get<V>(value), ctx, it, end);
            }
            else {
               detail::read_object_alternative<Opts>(value, ctx, it, end);
            }
         }
         else if ((c == 't' || c == 'f') && detail::is_toml_bool(it, end)) {
            // Boolean (must be exactly 'true' or 'false', not identifiers starting with 't' or 'f')
            constexpr auto bool_count = detail::toml_variant_count_v<Variant, detail::is_toml_variant_bool>;
            if constexpr (bool_count == 0) {
               ctx.error = error_code::no_matching_variant_type;
               return;
            }
            else {
               constexpr auto idx = detail::toml_variant_first_index_v<Variant, detail::is_toml_variant_bool>;
               using V = std::variant_alternative_t<idx, Variant>;
               if (!std::holds_alternative<V>(value)) {
                  value.template emplace<idx>();
               }
               from<TOML, V>::template op<Opts>(std::get<V>(value), ctx, it, end);
            }
         }
         else if ((c >= '0' && c <= '9') || c == '+' || c == '-' ||
                  ((c == 'i' || c == 'n') && detail::is_inf_or_nan(it, end))) {
            // Number (including inf/nan) - need to determine if integer or float
            constexpr auto int_count = detail::toml_variant_count_v<Variant, detail::is_toml_variant_int>;
            constexpr auto float_count = detail::toml_variant_count_v<Variant, detail::is_toml_variant_float>;
            constexpr auto signed_int_count = detail::toml_variant_count_v<Variant, detail::is_toml_variant_signed_int>;
            constexpr auto unsigned_int_count =
               detail::toml_variant_count_v<Variant, detail::is_toml_variant_unsigned_int>;

            if constexpr (int_count == 0 && float_count == 0) {
               ctx.error = error_code::no_matching_variant_type;
               return;
            }
            else if constexpr (int_count == 0) {
               // Only float types available
               constexpr auto idx = detail::toml_variant_first_index_v<Variant, detail::is_toml_variant_float>;
               using V = std::variant_alternative_t<idx, Variant>;
               if (!std::holds_alternative<V>(value)) {
                  value.template emplace<idx>();
               }
               from<TOML, V>::template op<Opts>(std::get<V>(value), ctx, it, end);
            }
            else if constexpr (float_count == 0) {
               // Only integer types available - choose signed vs unsigned based on sign
               const bool is_negative = (c == '-');
               if constexpr (signed_int_count > 0 && unsigned_int_count > 0) {
                  // Both signed and unsigned available - pick based on sign
                  if (is_negative) {
                     constexpr auto idx =
                        detail::toml_variant_first_index_v<Variant, detail::is_toml_variant_signed_int>;
                     using V = std::variant_alternative_t<idx, Variant>;
                     if (!std::holds_alternative<V>(value)) {
                        value.template emplace<idx>();
                     }
                     from<TOML, V>::template op<Opts>(std::get<V>(value), ctx, it, end);
                  }
                  else {
                     constexpr auto idx =
                        detail::toml_variant_first_index_v<Variant, detail::is_toml_variant_unsigned_int>;
                     using V = std::variant_alternative_t<idx, Variant>;
                     if (!std::holds_alternative<V>(value)) {
                        value.template emplace<idx>();
                     }
                     from<TOML, V>::template op<Opts>(std::get<V>(value), ctx, it, end);
                  }
               }
               else {
                  // Only one integer signedness available
                  constexpr auto idx = detail::toml_variant_first_index_v<Variant, detail::is_toml_variant_int>;
                  using V = std::variant_alternative_t<idx, Variant>;
                  if (!std::holds_alternative<V>(value)) {
                     value.template emplace<idx>();
                  }
                  from<TOML, V>::template op<Opts>(std::get<V>(value), ctx, it, end);
               }
            }
            else {
               // Both int and float types available - need to detect which
               if (detail::is_toml_float(it, end)) {
                  constexpr auto idx = detail::toml_variant_first_index_v<Variant, detail::is_toml_variant_float>;
                  using V = std::variant_alternative_t<idx, Variant>;
                  if (!std::holds_alternative<V>(value)) {
                     value.template emplace<idx>();
                  }
                  from<TOML, V>::template op<Opts>(std::get<V>(value), ctx, it, end);
               }
               else {
                  // Integer - choose signed vs unsigned based on sign
                  const bool is_negative = (c == '-');
                  if constexpr (signed_int_count > 0 && unsigned_int_count > 0) {
                     // Both signed and unsigned available - pick based on sign
                     if (is_negative) {
                        constexpr auto idx =
                           detail::toml_variant_first_index_v<Variant, detail::is_toml_variant_signed_int>;
                        using V = std::variant_alternative_t<idx, Variant>;
                        if (!std::holds_alternative<V>(value)) {
                           value.template emplace<idx>();
                        }
                        from<TOML, V>::template op<Opts>(std::get<V>(value), ctx, it, end);
                     }
                     else {
                        constexpr auto idx =
                           detail::toml_variant_first_index_v<Variant, detail::is_toml_variant_unsigned_int>;
                        using V = std::variant_alternative_t<idx, Variant>;
                        if (!std::holds_alternative<V>(value)) {
                           value.template emplace<idx>();
                        }
                        from<TOML, V>::template op<Opts>(std::get<V>(value), ctx, it, end);
                     }
                  }
                  else {
                     // Only one integer signedness available
                     constexpr auto idx = detail::toml_variant_first_index_v<Variant, detail::is_toml_variant_int>;
                     using V = std::variant_alternative_t<idx, Variant>;
                     if (!std::holds_alternative<V>(value)) {
                        value.template emplace<idx>();
                     }
                     from<TOML, V>::template op<Opts>(std::get<V>(value), ctx, it, end);
                  }
               }
            }
         }
         else {
            // A document root is read by detail::read_toml_document_root, so an identifier here is
            // in value position (`a = b = 1`), where no TOML value starts with a key.
            //
            // TOML has no null, so a byte that starts no TOML value is a syntax error even when
            // the variant has a null alternative. Emplacing null here without consuming anything
            // accepted documents every conforming parser rejects -- a key with nothing after its
            // equals (`a =` ending the line, `a = # comment`), an inline-table member with no
            // value ({u = }), and an empty array element ([1, , 2]) -- all reported as success.
            ctx.error = error_code::syntax_error;
         }
      }
   };

   namespace detail
   {
      // Whether reading T takes a TOML document, for which no input at all is the document with no
      // keys. Anything else has nothing to read from it.
      template <class T>
      consteval bool toml_reads_document()
      {
         using U = std::remove_cvref_t<T>;
         if constexpr (custom_read<U>) {
            return false;
         }
         else if constexpr (glaze_value_t<U>) {
            // Read as its member, so it takes a document when that member does (glz::generic, or a
            // meta value naming a struct member).
            using M = std::remove_cvref_t<decltype(get_member(std::declval<U&>(), meta_wrapper_v<U>))>;
            return toml_reads_document<M>();
         }
         else if constexpr (is_variant<U>) {
            return find_map_alternative_index<U>() != std::variant_npos;
         }
         else if constexpr (nullable_like<U>) {
            return toml_reads_document<decltype(*std::declval<U&>())>();
         }
         else {
            return glaze_object_t<U> || reflectable<U> || readable_map_t<U>;
         }
      }

      // A schema-less target (glz::generic, or a variant with a map alternative) read at the root
      // takes either a document or a single bare value. The variant reader picks by the first byte
      // of a value, so a document whose first key is quoted or starts like a value ("a b" = 1,
      // 1234 = 5, true = 1) read as that one scalar and the rest of the document was dropped, and a
      // leading blank line or comment failed. Lines of key/value pairs, or a table header, make it a
      // document, and so does having no lines at all.
      template <auto Opts, class T, class Ctx, class It, class End>
      bool read_toml_document_root(T& value, Ctx& ctx, It& it, End end)
      {
         using V = std::remove_cvref_t<T>;
         if constexpr (!std::is_const_v<T> && has_variant_data_member<V> && glaze_value_t<V>) {
            return read_toml_document_root<Opts>(value.data, ctx, it, end);
         }
         else if constexpr (!toml::check_is_internal(Opts) && !std::is_const_v<T> && is_variant<V>) {
            // Wrappers such as glz::cast also enter through parse<TOML> for a nested value, which the
            // internal flag marks; a key there is in value position and must stay a syntax error.
            constexpr auto map_idx = find_map_alternative_index<V>();
            if constexpr (map_idx != std::variant_npos) {
               auto start = it;
               skip_ws_newlines_and_comments(start, end);
               if (start == end || is_toml_keyval(start, end) || is_toml_table_header(start, end)) {
                  depth_guard guard{ctx};
                  if (!guard) [[unlikely]] {
                     return true;
                  }

                  using M = std::variant_alternative_t<map_idx, V>;
                  if (!std::holds_alternative<M>(value)) {
                     value.template emplace<map_idx>();
                  }
                  from<TOML, M>::template op<Opts>(std::get<M>(value), ctx, it, end);
                  return true;
               }
            }
         }
         if constexpr (!toml::check_is_internal(Opts) && !toml_reads_document<V>()) {
            if (it == end) [[unlikely]] {
               ctx.error = error_code::no_read_input;
               return true;
            }
         }
         (void)value, (void)ctx, (void)it, (void)end;
         return false;
      }
   }

   // Nullable types: std::optional, std::unique_ptr, std::shared_ptr, raw pointers
   template <nullable_like T>
   struct from<TOML, T>
   {
      template <auto Opts, class It>
      static void op(auto&& value, is_context auto&& ctx, It&& it, auto end) noexcept
      {
         if (bool(ctx.error)) [[unlikely]]
            return;

         skip_ws_and_comments(it, end);

         if (it == end) {
            value = {};
            return;
         }

         if (!value) {
            if (!nullable_emplace<Opts>(value, ctx)) {
               return;
            }
         }

         using V = std::remove_cvref_t<decltype(*value)>;
         from<TOML, V>::template op<Opts>(*value, ctx, it, end);
      }
   };

   template <read_supported<TOML> T, is_buffer Buffer>
   [[nodiscard]] inline error_ctx read_toml(T& value, Buffer&& buffer)
   {
      context ctx{};
      return read<opts{.format = TOML}>(value, std::forward<Buffer>(buffer), ctx);
   }

   template <read_supported<TOML> T, is_buffer Buffer>
   [[nodiscard]] inline expected<T, error_ctx> read_toml(Buffer&& buffer)
   {
      T value{};
      context ctx{};
      const error_ctx ec = read<opts{.format = TOML}>(value, std::forward<Buffer>(buffer), ctx);
      if (ec) {
         return unexpected<error_ctx>(ec);
      }
      return value;
   }

   template <read_supported<TOML> T, is_buffer Buffer>
   [[nodiscard]] inline error_ctx read_file_toml(T& value, const sv file_name, Buffer&& buffer)
   {
      context ctx{};
      ctx.current_file = file_name;

      const auto ec = file_to_buffer(buffer, ctx.current_file);

      if (bool(ec)) {
         return {0, ec};
      }

      return read<opts{.format = TOML}>(value, buffer, ctx);
   }
}
