// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <utility>

#include "glaze/core/chrono.hpp"
#include "glaze/core/constraint.hpp"
#include "glaze/core/opts.hpp"
#include "glaze/core/read.hpp"
#include "glaze/core/reflect.hpp"
#include "glaze/file/file_ops.hpp"
#include "glaze/json/generic.hpp"
#include "glaze/jsonb/header.hpp"
#include "glaze/jsonb/skip.hpp"
#include "glaze/jsonb/text_decode.hpp"
#include "glaze/util/bit_array.hpp"
#include "glaze/util/compare.hpp"
#include "glaze/util/dump.hpp"
#include "glaze/util/fast_float.hpp"
#include "glaze/util/for_each.hpp"
#include "glaze/util/parse.hpp"

namespace glz
{
   namespace jsonb_detail
   {
      // decode_json_escape, decode_json5_escape, and decode_text moved to text_decode.hpp
      // so the JSONB→JSON converter can reuse them.

      // Container readers guard recursion depth with the shared glz::depth_guard
      // (core/context.hpp): deeply nested blobs can stack-overflow otherwise, and untrusted
      // blobs (e.g. from user-supplied SQLite JSONB columns) are a real DoS vector.

      // Parse a JSONB integer payload (INT or INT5) and store into target.
      template <class T>
      inline void parse_int_payload(is_context auto& ctx, uint8_t type_code, const char* p, size_t n, T& out) noexcept
      {
         if (n == 0) [[unlikely]] {
            ctx.error = error_code::parse_number_failure;
            return;
         }

         const char* start = p;
         const char* stop = p + n;

         if (type_code == jsonb::type::int5) {
            // JSON5: allow optional leading sign, followed by decimal digits or a 0x/0X hex
            // prefix. Peek and strip the sign first so the hex branch covers "-0x1A" too
            // (previously only '+' was stripped, so negative hex fell through to decimal
            // parsing and always failed — see converter in jsonb_to_json.hpp for the
            // matching logic).
            bool negative = false;
            if (start < stop && (*start == '+' || *start == '-')) {
               negative = (*start == '-');
               ++start;
            }
            if ((stop - start) >= 2 && start[0] == '0' && (start[1] == 'x' || start[1] == 'X')) {
               start += 2;
               uint64_t mag = 0;
               auto [ptr, ec] = std::from_chars(start, stop, mag, 16);
               if (ec != std::errc{} || ptr != stop) [[unlikely]] {
                  ctx.error = error_code::parse_number_failure;
                  return;
               }
               if (negative) {
                  if constexpr (std::is_signed_v<T>) {
                     // |min()| == max() + 1 for two's complement; allow that edge case.
                     constexpr auto max_neg_mag = static_cast<uint64_t>((std::numeric_limits<T>::max)()) + 1u;
                     if (mag > max_neg_mag) [[unlikely]] {
                        ctx.error = error_code::parse_number_failure;
                        return;
                     }
                     // Negate via unsigned arithmetic to avoid UB at INT_MIN.
                     out = static_cast<T>(uint64_t{0} - mag);
                  }
                  else {
                     // Unsigned target can't represent a negative value.
                     ctx.error = error_code::parse_number_failure;
                     return;
                  }
               }
               else {
                  if (!std::in_range<T>(mag)) [[unlikely]] {
                     ctx.error = error_code::parse_number_failure;
                     return;
                  }
                  out = static_cast<T>(mag);
               }
               return;
            }
            // Not hex — keep the stripped sign so the decimal path below sees it.
            if (negative) {
               --start; // restore the '-' for std::from_chars
            }
         }

         // Default: decimal.
         using Wide = std::conditional_t<std::is_signed_v<T>, int64_t, uint64_t>;
         Wide tmp = 0;
         auto [ptr, ec] = std::from_chars(start, stop, tmp, 10);
         if (ec != std::errc{} || ptr != stop) [[unlikely]] {
            ctx.error = error_code::parse_number_failure;
            return;
         }
         if (!std::in_range<T>(tmp)) [[unlikely]] {
            ctx.error = error_code::parse_number_failure;
            return;
         }
         out = static_cast<T>(tmp);
      }

      // Parse a JSONB float/double payload (FLOAT, FLOAT5, INT, or INT5) into a floating target.
      template <class T>
      inline void parse_float_payload(is_context auto& ctx, uint8_t type_code, const char* p, size_t n, T& out) noexcept
      {
         if (n == 0) [[unlikely]] {
            ctx.error = error_code::parse_number_failure;
            return;
         }

         // JSON5-specific sentinel values.
         if (type_code == jsonb::type::float5) {
            sv s{p, n};
            if (s == "NaN") {
               out = std::numeric_limits<T>::quiet_NaN();
               return;
            }
            if (s == "Infinity" || s == "+Infinity") {
               out = std::numeric_limits<T>::infinity();
               return;
            }
            if (s == "-Infinity") {
               out = -std::numeric_limits<T>::infinity();
               return;
            }
         }

         const char* start = p;
         const char* stop = p + n;
         if (type_code == jsonb::type::float5 && *start == '+') ++start;

         double tmp = 0.0;
         // Use fast_float rather than std::from_chars: the floating-point overload of
         // std::from_chars is unavailable on older Apple platforms (pre-macOS 26).
         auto [ptr, ec] = glz::fast_float::from_chars(start, stop, tmp);
         if (ec != std::errc{} || ptr != stop) [[unlikely]] {
            ctx.error = error_code::parse_number_failure;
            return;
         }
         out = static_cast<T>(tmp);
      }
   }

   template <>
   struct parse<JSONB>
   {
      template <auto Opts, class T, is_context Ctx, class It0, class It1>
      GLZ_ALWAYS_INLINE static void op(T&& value, Ctx&& ctx, It0&& it, It1 end)
      {
         if constexpr (const_value_v<T>) {
            if constexpr (check_error_on_const_read(Opts)) {
               ctx.error = error_code::attempt_const_read;
            }
            else {
               skip_value<JSONB>::op<Opts>(std::forward<Ctx>(ctx), std::forward<It0>(it), end);
            }
         }
         else {
            using V = std::remove_cvref_t<T>;
            from<JSONB, V>::template op<Opts>(std::forward<T>(value), std::forward<Ctx>(ctx), std::forward<It0>(it),
                                              end);
         }
      }
   };

   // Null. Per the SQLite JSONB spec: "Legacy implementations that see an element type
   // of 0 with a non-zero payload size should continue to interpret that element as 'null'
   // for compatibility." We tolerate the payload bytes (skip past them) rather than
   // rejecting, so a future spec extension that uses the payload won't break us.
   template <always_null_t T>
   struct from<JSONB, T>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto&&, is_context auto& ctx, auto& it, auto end) noexcept
      {
         uint8_t tc{};
         uint64_t sz{};
         if (!jsonb::read_header(ctx, it, end, tc, sz)) return;
         if (tc != jsonb::type::null_) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }
         if (static_cast<uint64_t>(end - it) < sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         it += sz;
      }
   };

   // Skip
   template <>
   struct from<JSONB, skip>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto&&, is_context auto&& ctx, auto&&... args) noexcept
      {
         skip_value<JSONB>::op<Opts>(ctx, args...);
      }
   };

   // Boolean. Per the SQLite JSONB spec: "Legacy implementations that see an element
   // type of 1 [or 2] with a non-zero payload size should continue to interpret that
   // element as 'true' [or 'false'] for compatibility." Tolerate the payload bytes.
   template <boolean_like T>
   struct from<JSONB, T>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto& value, is_context auto& ctx, auto& it, auto end) noexcept
      {
         uint8_t tc{};
         uint64_t sz{};
         if (!jsonb::read_header(ctx, it, end, tc, sz)) return;
         if (tc == jsonb::type::true_) {
            value = true;
         }
         else if (tc == jsonb::type::false_) {
            value = false;
         }
         else [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }
         if (static_cast<uint64_t>(end - it) < sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         it += sz;
      }
   };

   // Integers
   template <class T>
      requires(std::integral<T> && !std::same_as<T, bool>)
   struct from<JSONB, T>
   {
      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end) noexcept
      {
         uint8_t tc{};
         uint64_t sz{};
         if (!jsonb::read_header(ctx, it, end, tc, sz)) return;
         if (static_cast<uint64_t>(end - it) < sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         if (tc == jsonb::type::int_ || tc == jsonb::type::int5) {
            jsonb_detail::parse_int_payload(ctx, tc, reinterpret_cast<const char*>(it), static_cast<size_t>(sz), value);
            if (bool(ctx.error)) [[unlikely]]
               return;
            it += sz;
         }
         else if (tc == jsonb::type::float_ || tc == jsonb::type::float5) {
            // Accept floats that happen to be integral.
            double tmp{};
            jsonb_detail::parse_float_payload(ctx, tc, reinterpret_cast<const char*>(it), static_cast<size_t>(sz), tmp);
            if (bool(ctx.error)) [[unlikely]]
               return;
            // A float payload may hold NaN, +/-Inf (e.g. a JSON5 "NaN"/"Infinity" sentinel) or a
            // finite value outside T's range; casting any of those to an integer is undefined
            // behavior, so reject anything not representable as T before converting. The upper
            // bound is exclusive at max(T) + 1, which is an exact power of two in double, whereas
            // static_cast<double>(max(T)) rounds up past the true maximum for 64-bit integer types
            // and would let that boundary value slip through. NaN fails both comparisons, so it is
            // rejected here as well.
            constexpr double lowest = static_cast<double>((std::numeric_limits<T>::lowest)());
            constexpr double upper_exclusive = static_cast<double>((std::numeric_limits<T>::max)() / 2 + 1) * 2.0;
            if (!(tmp >= lowest && tmp < upper_exclusive)) [[unlikely]] {
               ctx.error = error_code::parse_number_failure;
               return;
            }
            value = static_cast<T>(tmp);
            it += sz;
         }
         else [[unlikely]] {
            ctx.error = error_code::syntax_error;
         }
      }
   };

   // Floating-point
   template <std::floating_point T>
   struct from<JSONB, T>
   {
      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end) noexcept
      {
         uint8_t tc{};
         uint64_t sz{};
         if (!jsonb::read_header(ctx, it, end, tc, sz)) return;
         if (static_cast<uint64_t>(end - it) < sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         if (tc == jsonb::type::float_ || tc == jsonb::type::float5 || tc == jsonb::type::int_ ||
             tc == jsonb::type::int5) {
            jsonb_detail::parse_float_payload(ctx, tc, reinterpret_cast<const char*>(it), static_cast<size_t>(sz),
                                              value);
            if (bool(ctx.error)) [[unlikely]]
               return;
            it += sz;
         }
         else [[unlikely]] {
            ctx.error = error_code::syntax_error;
         }
      }
   };

   // Text strings
   template <str_t T>
   struct from<JSONB, T> final
   {
      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         uint8_t tc{};
         uint64_t sz{};
         if (!jsonb::read_header(ctx, it, end, tc, sz)) return;
         if (static_cast<uint64_t>(end - it) < sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         if constexpr (check_max_string_length(Opts) > 0) {
            if (sz > check_max_string_length(Opts)) [[unlikely]] {
               ctx.error = error_code::invalid_length;
               return;
            }
         }

         if (tc == jsonb::type::text || tc == jsonb::type::textraw) {
            if constexpr (string_view_t<T>) {
               value = {reinterpret_cast<const char*>(it), static_cast<size_t>(sz)};
            }
            else {
               value.assign(reinterpret_cast<const char*>(it), static_cast<size_t>(sz));
            }
            it += sz;
            return;
         }
         if (tc == jsonb::type::textj || tc == jsonb::type::text5) {
            if constexpr (string_view_t<T>) {
               // Can't materialize escape-decoded bytes into a view.
               ctx.error = error_code::syntax_error;
               return;
            }
            else {
               std::string buf;
               jsonb_detail::decode_text(ctx, tc, it, end, static_cast<size_t>(sz), buf);
               if (bool(ctx.error)) [[unlikely]]
                  return;
               value.assign(buf.data(), buf.size());
               it += sz;
               return;
            }
         }
         ctx.error = error_code::syntax_error;
      }
   };

   // Helpers shared by array/object readers: read a key for reflected objects.
   namespace jsonb_detail
   {
      // KeyView is set when the caller stores key_out as the map's key_type without copying
      // (a std::string_view key). A literal key then views the input buffer, which outlives the
      // read, but an escaped key is decoded into scratch, which the next key reuses, so a view of
      // it would dangle. Refuse an escaped key in that case, matching the string value reader.
      template <bool KeyView = false, class It>
      inline bool read_string_key(is_context auto& ctx, It& it, It end, std::string& scratch, sv& key_out)
      {
         uint8_t tc{};
         uint64_t sz{};
         if (!jsonb::read_header(ctx, it, end, tc, sz)) return false;
         if (static_cast<uint64_t>(end - it) < sz) {
            ctx.error = error_code::unexpected_end;
            return false;
         }
         if (tc == jsonb::type::text || tc == jsonb::type::textraw) {
            key_out = sv{reinterpret_cast<const char*>(it), static_cast<size_t>(sz)};
            it += sz;
            return true;
         }
         if (tc == jsonb::type::textj || tc == jsonb::type::text5) {
            if constexpr (KeyView) {
               ctx.error = error_code::syntax_error;
               return false;
            }
            else {
               decode_text(ctx, tc, it, end, static_cast<size_t>(sz), scratch);
               if (bool(ctx.error)) return false;
               it += sz;
               key_out = sv{scratch.data(), scratch.size()};
               return true;
            }
         }
         ctx.error = error_code::syntax_error;
         return false;
      }
   }

   // Writable arrays (std::vector, std::array, std::deque, etc.)
   template <writable_array_t T>
   struct from<JSONB, T> final
   {
      // Reads the payload `[it, stop)` of the one object that a range of pairs is written as
      template <auto Opts>
      static void read_entries(auto& value, is_context auto& ctx, auto& it, auto stop)
      {
         pair_range_reader entries{value};
         while (it < stop) {
            entries.next(ctx, [&](auto& entry) {
               parse<JSONB>::op<Opts>(entry.first, ctx, it, stop);
               if (bool(ctx.error)) [[unlikely]]
                  return;
               if (it >= stop) [[unlikely]] {
                  ctx.error = error_code::syntax_error; // a key without a value
                  return;
               }
               parse<JSONB>::op<Opts>(entry.second, ctx, it, stop);
            });
            if (bool(ctx.error)) [[unlikely]]
               return;
         }
         entries.finish();
      }

      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         depth_guard g{ctx};
         if (!g) return;
         uint8_t tc{};
         uint64_t sz{};
         if (!jsonb::read_header(ctx, it, end, tc, sz)) return;
         // A range of pairs is one object. A list of one-entry objects is also accepted, and is read as the
         // array it is: `concatenate` off writes it, as did Glaze before v10.1.0.
         constexpr bool may_be_object = pair_range_t<T> && check_concatenate(Opts);
         if (tc != jsonb::type::array && !(may_be_object && tc == jsonb::type::object)) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }
         if (static_cast<uint64_t>(end - it) < sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         const auto stop = it + sz;

         if constexpr (may_be_object) {
            if (tc == jsonb::type::object) {
               read_entries<Opts>(value, ctx, it, stop);
               return;
            }
         }

         using V = range_value_t<std::remove_cvref_t<T>>;

         if constexpr (resizable<T>) {
            value.clear();
            while (it < stop) {
               if (exceeds_capacity(value, size_t(value.size()) + 1, ctx)) [[unlikely]] {
                  return;
               }
               if constexpr (emplace_backable<T>) {
                  value.emplace_back();
                  parse<JSONB>::op<Opts>(value.back(), ctx, it, end);
               }
               else {
                  V tmp{};
                  parse<JSONB>::op<Opts>(tmp, ctx, it, end);
                  value.push_back(std::move(tmp));
               }
               if (bool(ctx.error)) [[unlikely]]
                  return;
            }
         }
         else if constexpr (emplaceable<T>) {
            // Set-like container (std::set). Each element is parsed on its own and then inserted.
            value.clear();
            while (it < stop) {
               V element{};
               parse<JSONB>::op<Opts>(element, ctx, it, end);
               if (bool(ctx.error)) [[unlikely]]
                  return;
               value.emplace(std::move(element));
            }
         }
         else {
            // Fixed-size container (std::array). Parse up to capacity.
            size_t i = 0;
            const size_t cap = value.size();
            while (it < stop) {
               if (i >= cap) [[unlikely]] {
                  ctx.error = error_code::exceeded_static_array_size;
                  return;
               }
               parse<JSONB>::op<Opts>(value[i++], ctx, it, end);
               if (bool(ctx.error)) [[unlikely]]
                  return;
            }
         }

         if (it != stop) [[unlikely]] {
            ctx.error = error_code::syntax_error;
         }
      }
   };

   // Writable maps (string-keyed)
   template <writable_map_t T>
   struct from<JSONB, T> final
   {
      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         depth_guard g{ctx};
         if (!g) return;
         using Key = typename std::remove_cvref_t<T>::key_type;
         static_assert(str_t<Key> || std::same_as<Key, std::string>,
                       "JSONB objects only support string keys (types 7-10).");

         uint8_t tc{};
         uint64_t sz{};
         if (!jsonb::read_header(ctx, it, end, tc, sz)) return;
         if (tc != jsonb::type::object) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }
         if (static_cast<uint64_t>(end - it) < sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         const auto stop = it + sz;

         value.clear();
         // A view key_type (std::string_view) stores the key bytes without copying, so an escaped
         // key decoded into key_scratch cannot be kept past the next key's decode.
         constexpr bool key_view = string_view_t<Key>;
         std::string key_scratch;
         while (it < stop) {
            sv key{};
            if (!jsonb_detail::read_string_key<key_view>(ctx, it, stop, key_scratch, key)) return;

            if (it >= stop) [[unlikely]] {
               ctx.error = error_code::syntax_error;
               return;
            }

            Key k{};
            if constexpr (std::is_assignable_v<Key&, sv>) {
               k = Key{key.begin(), key.end()};
            }
            else {
               k = Key{key};
            }

            parse<JSONB>::op<Opts>(value[std::move(k)], ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return;
         }
         if (it != stop) [[unlikely]] {
            ctx.error = error_code::syntax_error;
         }
      }
   };

   // Pairs — encoded as a single-entry object. An empty object leaves the pair unchanged, as its value was a null
   // that the writer skipped.
   template <pair_t T>
   struct from<JSONB, T> final
   {
      template <auto Opts>
      static void op(T& value, is_context auto& ctx, auto& it, auto end)
      {
         depth_guard g{ctx};
         if (!g) return;
         uint8_t tc{};
         uint64_t sz{};
         if (!jsonb::read_header(ctx, it, end, tc, sz)) return;
         if (tc != jsonb::type::object) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }
         if (static_cast<uint64_t>(end - it) < sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         if (sz == 0) {
            if constexpr (Opts.error_on_missing_keys) {
               ctx.error = error_code::missing_key;
            }
            return;
         }
         const auto stop = it + sz;
         parse<JSONB>::op<Opts>(value.first, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;
         parse<JSONB>::op<Opts>(value.second, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;
         if (it != stop) [[unlikely]] {
            ctx.error = error_code::syntax_error;
         }
      }
   };

   namespace jsonb_detail
   {
      // Read the (key, value) pair body of an OBJECT into the reflected fields of `value`.
      // Assumes the OBJECT header has already been consumed; `[it, stop)` is the payload
      // range. Keys equal to `skip_key` (when non-empty) are silently skipped — used to
      // route past the tag in a tagged variant. The depth guard is not bumped here, so
      // the caller must own one if needed.
      template <auto Opts, class T, class It>
      void read_object_body(T& value, is_context auto& ctx, It& it, It stop, sv skip_key = {})
      {
         using DT = std::remove_cvref_t<T>;
         static constexpr auto N = reflect<DT>::size;

         auto fields = [&]() -> decltype(auto) {
            if constexpr (Opts.error_on_missing_keys || Opts.partial_read) {
               return bit_array<N>{};
            }
            else {
               return nullptr;
            }
         }();

         auto hash_match_and_parse = [&](const char* key_data, size_t key_len) {
            if constexpr (N > 0) {
               static constexpr auto HashInfo = hash_info<DT>;
               const auto index =
                  decode_hash_with_size<JSONB, DT, HashInfo, HashInfo.type>::op(key_data, key_data + key_len, key_len);
               if (index >= N) return false;

               bool matched = false;
               visit<N>(
                  [&]<size_t I>() {
                     static constexpr auto TargetKey = get<I>(reflect<DT>::keys);
                     static constexpr auto Length = TargetKey.size();
                     if ((Length == key_len) && compare<Length>(TargetKey.data(), key_data)) [[likely]] {
                        matched = true;
                        // An `else` branch rather than an early return, so a skipped field's reader is
                        // never instantiated -- see `skipped_by_meta`.
                        if constexpr (skipped_by_meta<DT, I, operation::parse>) {
                           skip_value<JSONB>::op<Opts>(ctx, it, stop);
                        }
                        else if constexpr (reflectable<DT>) {
                           parse<JSONB>::op<Opts>(get_member(value, get<I>(to_tie(value))), ctx, it, stop);
                        }
                        else {
                           parse<JSONB>::op<Opts>(get_member(value, get<I>(reflect<DT>::values)), ctx, it, stop);
                        }
                        if constexpr (Opts.error_on_missing_keys || Opts.partial_read) {
                           fields[I] = true;
                        }
                     }
                  },
                  index);
               return matched;
            }
            else {
               (void)key_data;
               (void)key_len;
               return false;
            }
         };

         std::string key_scratch;
         while (it < stop) {
            uint8_t key_tc{};
            uint64_t key_sz{};
            if (!jsonb::read_header(ctx, it, stop, key_tc, key_sz)) return;
            if (static_cast<uint64_t>(stop - it) < key_sz) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return;
            }

            const bool literal_key = (key_tc == jsonb::type::text || key_tc == jsonb::type::textraw);
            const bool escaped_key = (key_tc == jsonb::type::textj || key_tc == jsonb::type::text5);
            if (!literal_key && !escaped_key) [[unlikely]] {
               ctx.error = error_code::syntax_error;
               return;
            }

            // Materialize the key bytes either as a view into the buffer (literal) or into a
            // scratch buffer (escape-encoded).
            const char* key_data{};
            size_t key_len{};
            if (literal_key) {
               key_data = reinterpret_cast<const char*>(it);
               key_len = static_cast<size_t>(key_sz);
               it += key_sz;
            }
            else {
               jsonb_detail::decode_text(ctx, key_tc, it, stop, static_cast<size_t>(key_sz), key_scratch);
               if (bool(ctx.error)) [[unlikely]]
                  return;
               it += key_sz;
               key_data = key_scratch.data();
               key_len = key_scratch.size();
            }

            // Skip key (e.g., tag in a tagged variant) — drop the value silently regardless
            // of error_on_unknown_keys.
            if (!skip_key.empty() && key_len == skip_key.size() &&
                std::memcmp(key_data, skip_key.data(), key_len) == 0) {
               skip_value<JSONB>::op<Opts>(ctx, it, stop);
               if (bool(ctx.error)) [[unlikely]]
                  return;
               continue;
            }

            if constexpr (N > 0) {
               const bool matched = hash_match_and_parse(key_data, key_len);
               if (bool(ctx.error)) [[unlikely]]
                  return;

               if (!matched) {
                  if constexpr (Opts.error_on_unknown_keys) {
                     ctx.error = error_code::unknown_key;
                     return;
                  }
                  skip_value<JSONB>::op<Opts>(ctx, it, stop);
                  if (bool(ctx.error)) [[unlikely]]
                     return;
               }
            }
            else if constexpr (Opts.error_on_unknown_keys) {
               ctx.error = error_code::unknown_key;
               return;
            }
            else {
               skip_value<JSONB>::op<Opts>(ctx, it, stop);
               if (bool(ctx.error)) [[unlikely]]
                  return;
            }
         }

         if (it != stop) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }

         if constexpr (Opts.error_on_missing_keys) {
            static constexpr auto req_fields = required_fields<DT, Opts>();
            if ((req_fields & fields) != req_fields) {
               for (size_t i = 0; i < N; ++i) {
                  if (!fields[i] && req_fields[i]) {
                     ctx.custom_error_message = reflect<DT>::keys[i];
                     break;
                  }
               }
               ctx.error = error_code::missing_key;
               return;
            }
         }

         check_self_constraint<JSONB, Opts>(value, ctx);
      }
   }

   // Reflected objects
   template <class T>
      requires((glaze_object_t<T> || reflectable<T>) && !custom_read<T>)
   struct from<JSONB, T> final
   {
      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         depth_guard g{ctx};
         if (!g) return;
         uint8_t tc{};
         uint64_t sz{};
         if (!jsonb::read_header(ctx, it, end, tc, sz)) return;
         if (tc != jsonb::type::object) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }
         if (static_cast<uint64_t>(end - it) < sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         const auto stop = it + sz;
         jsonb_detail::read_object_body<Opts>(value, ctx, it, stop);
      }
   };

   // Tuples
   template <class T>
      requires(tuple_t<T> || is_std_tuple<T>)
   struct from<JSONB, T> final
   {
      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         depth_guard g{ctx};
         if (!g) return;
         uint8_t tc{};
         uint64_t sz{};
         if (!jsonb::read_header(ctx, it, end, tc, sz)) return;
         if (tc != jsonb::type::array) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }
         if (static_cast<uint64_t>(end - it) < sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         const auto stop = it + sz;

         static constexpr auto N = glz::tuple_size_v<std::decay_t<T>>;
         if constexpr (is_std_tuple<T>) {
            for_each<N>([&]<size_t I>() {
               if (bool(ctx.error)) return;
               parse<JSONB>::op<Opts>(std::get<I>(value), ctx, it, end);
            });
         }
         else {
            for_each<N>([&]<size_t I>() {
               if (bool(ctx.error)) return;
               parse<JSONB>::op<Opts>(glz::get<I>(value), ctx, it, end);
            });
         }

         if (bool(ctx.error)) [[unlikely]]
            return;
         if (it != stop) [[unlikely]] {
            ctx.error = error_code::syntax_error;
         }
      }
   };

   // Glaze arrays
   template <class T>
      requires glaze_array_t<T>
   struct from<JSONB, T> final
   {
      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         depth_guard g{ctx};
         if (!g) return;
         uint8_t tc{};
         uint64_t sz{};
         if (!jsonb::read_header(ctx, it, end, tc, sz)) return;
         if (tc != jsonb::type::array) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }
         if (static_cast<uint64_t>(end - it) < sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         const auto stop = it + sz;

         for_each<reflect<T>::size>([&]<size_t I>() {
            if (bool(ctx.error)) return;
            parse<JSONB>::op<Opts>(get_member(value, get<I>(reflect<T>::values)), ctx, it, end);
         });

         if (bool(ctx.error)) [[unlikely]]
            return;
         if (it != stop) [[unlikely]] {
            ctx.error = error_code::syntax_error;
         }
      }
   };

   // Optional / unique_ptr / shared_ptr
   template <nullable_like T>
   struct from<JSONB, T> final
   {
      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         if (it >= end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         uint8_t initial;
         std::memcpy(&initial, it, 1);

         // Accept any null element (size 0 or, per spec, non-zero payload that a legacy
         // reader must still interpret as null). Delegate to the null reader so it handles
         // the full header + optional payload skip.
         if (jsonb::get_type(initial) == jsonb::type::null_) {
            std::nullptr_t n;
            from<JSONB, std::nullptr_t>::template op<Opts>(n, ctx, it, end);
            if (bool(ctx.error)) return;
            if constexpr (requires { value.reset(); }) {
               value.reset();
            }
            return;
         }

         if (!value) {
            if constexpr (constructible<T>) {
               value = meta_construct_v<T>();
            }
            else if constexpr (requires { value.emplace(); }) {
               value.emplace();
            }
            else {
               ctx.error = error_code::invalid_nullable_read;
               return;
            }
         }
         parse<JSONB>::op<Opts>(*value, ctx, it, end);
      }
   };

   // nullable_value_t (e.g. std::optional without full nullable_like)
   template <class T>
      requires(nullable_value_t<T> && !nullable_like<T> && !is_expected<T> && !custom_read<T>)
   struct from<JSONB, T> final
   {
      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         if (it >= end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         uint8_t initial;
         std::memcpy(&initial, it, 1);
         if (jsonb::get_type(initial) == jsonb::type::null_) {
            std::nullptr_t n;
            from<JSONB, std::nullptr_t>::template op<Opts>(n, ctx, it, end);
            if (bool(ctx.error)) return;
            if constexpr (requires { value.reset(); }) {
               value.reset();
            }
            return;
         }
         if (!value.has_value()) {
            if constexpr (constructible<T>) {
               value = meta_construct_v<T>();
            }
            else if constexpr (requires { value.emplace(); }) {
               value.emplace();
            }
            else {
               ctx.error = error_code::invalid_nullable_read;
               return;
            }
         }
         parse<JSONB>::op<Opts>(value.value(), ctx, it, end);
      }
   };

   // std::expected — on read, peek the first payload bytes to decide whether we're looking
   // at an error wrapper ({"unexpected": ...}) or the value itself.
   template <is_expected T>
   struct from<JSONB, T> final
   {
      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         depth_guard g{ctx};
         if (!g) return;
         if (it >= end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         auto parse_val = [&] {
            if constexpr (not std::is_void_v<typename std::decay_t<T>::value_type>) {
               if (value) {
                  parse<JSONB>::op<Opts>(*value, ctx, it, end);
               }
               else {
                  value.emplace();
                  parse<JSONB>::op<Opts>(*value, ctx, it, end);
               }
            }
            else {
               value.emplace();
            }
         };

         // Peek the outer type code without advancing.
         uint8_t initial;
         std::memcpy(&initial, it, 1);
         if (jsonb::get_type(initial) != jsonb::type::object) {
            // Not an object → must be the value directly.
            parse_val();
            return;
         }

         // It's an object. We need to decide: is it {"unexpected": <error>} or a value that
         // happens to be an object? Save the position, consume the object header, then look
         // at the first key.
         const auto start = it;
         uint8_t obj_tc{};
         uint64_t obj_sz{};
         if (!jsonb::read_header(ctx, it, end, obj_tc, obj_sz)) return;
         if (static_cast<uint64_t>(end - it) < obj_sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         const auto payload_end = it + obj_sz;

         if (obj_sz == 0) {
            // Empty object: for void-value expected, emplace success; otherwise rewind and
            // let the value type decide (maybe it's an empty object-typed value).
            if constexpr (std::is_void_v<typename std::decay_t<T>::value_type>) {
               value.emplace();
               return;
            }
            it = start;
            parse_val();
            return;
         }

         // Try to read the first key. If it's TEXT/TEXTRAW equal to "unexpected", this is an
         // error wrapper. Otherwise rewind to `start` and parse as value.
         auto key_scan_it = it;
         uint8_t key_tc{};
         uint64_t key_sz{};
         if (!jsonb::read_header(ctx, key_scan_it, payload_end, key_tc, key_sz)) return;

         static constexpr sv unexpected_key = "unexpected";
         const bool is_literal_text = (key_tc == jsonb::type::text || key_tc == jsonb::type::textraw);
         if (is_literal_text && key_sz == unexpected_key.size() &&
             static_cast<uint64_t>(payload_end - key_scan_it) >= key_sz &&
             std::memcmp(key_scan_it, unexpected_key.data(), key_sz) == 0) {
            // It's an unexpected wrapper. Advance past the key and parse the error value.
            key_scan_it += key_sz;
            it = key_scan_it;
            using error_type = typename std::decay_t<T>::error_type;
            std::decay_t<error_type> error{};
            parse<JSONB>::op<Opts>(error, ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return;
            if (it != payload_end) [[unlikely]] {
               ctx.error = error_code::syntax_error;
               return;
            }
            value = glz::unexpected(std::move(error));
            return;
         }

         // Not an unexpected wrapper. Rewind and parse as the value.
         it = start;
         parse_val();
      }
   };

   namespace jsonb_detail
   {
      // JSONB variant alternative category traits. Distinct from the JSON-side traits
      // because JSONB carries enough type information on the wire to tell INT from FLOAT,
      // so we can auto-deduce variant<int, double> here even though JSON cannot.
      template <class T>
      struct is_jsonb_variant_int : std::bool_constant<int_t<T>>
      {};
      template <class T>
      struct is_jsonb_variant_float : std::bool_constant<std::floating_point<std::remove_cvref_t<T>>>
      {};
      template <class T>
      struct is_jsonb_variant_bool : std::bool_constant<bool_t<T>>
      {};
      template <class T>
      struct is_jsonb_variant_null : std::bool_constant<null_t<T>>
      {};
      template <class T>
      struct is_jsonb_variant_str : std::bool_constant<str_t<T>>
      {};
      // A range of pairs is a category of its own: it is an object, or an array when `concatenate` is off
      template <class T>
      struct is_jsonb_variant_pair_range : std::bool_constant<pair_range_t<T>>
      {};
      template <class T>
      struct is_jsonb_variant_array : std::bool_constant<(writable_array_t<T> || readable_array_t<T> || tuple_t<T> ||
                                                          is_std_tuple<T> || glaze_array_t<T>) &&
                                                         not pair_range_t<T>>
      {};
      template <class T>
      struct is_jsonb_variant_object : std::bool_constant<writable_map_t<T> || readable_map_t<T> || pair_t<T> ||
                                                          glaze_object_t<T> || reflectable<T>>
      {};

      // First alternative index whose type matches Trait, or std::variant_npos if none.
      // Local copy so jsonb/read.hpp doesn't need to include json/read.hpp just for this.
      template <class Variant, template <class> class Trait>
      struct first_index_impl;

      template <template <class> class Trait, class... Ts>
      struct first_index_impl<std::variant<Ts...>, Trait>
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
      constexpr size_t first_index_v = first_index_impl<Variant, Trait>::value;

      // True if the variant can be deduced from the JSONB type code byte. Each scalar
      // category (bool, int, float, string, array, null) may have at most one
      // alternative. Multiple object alternatives are allowed only when `tag_v<T>` is
      // non-empty — the tag picks among them on read. A range of pairs carries no tag, so only
      // one is allowed even then. It is an object if Concatenate, and an array otherwise.
      template <is_variant T, bool Concatenate>
      consteval bool variant_jsonb_auto_deducible()
      {
         // Adjacent tagging names the alternative outright, so nothing has to be deduced.
         if (not content_v<T>.empty()) {
            return true;
         }
         constexpr auto N = std::variant_size_v<T>;
         size_t bools = 0, ints = 0, floats = 0, strings = 0, arrays = 0, objects = 0, nulls = 0, pair_ranges = 0;
         [&]<size_t... I>(std::index_sequence<I...>) {
            (([&]<size_t Idx>() {
                using V = std::decay_t<std::variant_alternative_t<Idx, T>>;
                bools += is_jsonb_variant_bool<V>::value;
                ints += is_jsonb_variant_int<V>::value;
                floats += is_jsonb_variant_float<V>::value;
                strings += is_jsonb_variant_str<V>::value;
                arrays += is_jsonb_variant_array<V>::value;
                objects += is_jsonb_variant_object<V>::value;
                nulls += is_jsonb_variant_null<V>::value;
                pair_ranges += is_jsonb_variant_pair_range<V>::value;
             }.template operator()<I>()),
             ...);
         }(std::make_index_sequence<N>{});
         (Concatenate ? objects : arrays) += pair_ranges;
         if (pair_ranges > 1) {
            return false;
         }
         const bool object_ok = objects <= 1 || not tag_v<T>.empty();
         return bools <= 1 && ints <= 1 && floats <= 1 && strings <= 1 && arrays <= 1 && nulls <= 1 && object_ok;
      }
   }

   // Variants — JSON-style: serialize the active alternative directly, deduce on read
   // from the JSONB type code byte.
   template <is_variant T>
   struct from<JSONB, T> final
   {
      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         static_assert(jsonb_detail::variant_jsonb_auto_deducible<T, check_concatenate(Opts)>(),
                       "JSONB variant alternatives must be unique per JSONB category "
                       "(at most one each of: bool, int, float, string, array, object, null). "
                       "A range of pairs is an object, or an array if the concatenate option is off.");

         depth_guard g{ctx};
         if (!g) return;

         // Only variants that declare `content` reach for variant_tagging, which also rejects internal
         // tagging of non-object alternatives. JSONB has written those bare, and still reads them.
         if constexpr (not content_v<T>.empty()) {
            static_assert(adjacently_tagged_v<T>);
            read_adjacent<Opts>(value, ctx, it, end);
         }
         else {
            read_deduced<Opts>(value, ctx, it, end);
         }
      }

      // Adjacent tagging: {tag: id, content: value}, with the keys in either order. Nothing is deduced,
      // so this works for alternatives of any shape, including several that share one. Unlike JSON a
      // JSONB object is length-prefixed and its values can be stepped over, so one walk finds both
      // keys, and a rejected object leaves `value` as it was.
      template <auto Opts>
      static void read_adjacent(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         uint8_t obj_tc{};
         uint64_t obj_sz{};
         if (!jsonb::read_header(ctx, it, end, obj_tc, obj_sz)) return;
         if (obj_tc != jsonb::type::object) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }
         if (static_cast<uint64_t>(end - it) < obj_sz) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         const auto stop = it + obj_sz;

         using id_type = std::decay_t<decltype(ids_v<T>[0])>;
         std::string scratch;
         size_t index = std::variant_size_v<T>;
         bool tag_seen = false;
         auto content_it = it;
         bool content_seen = false;

         while (it < stop) {
            sv key{};
            if (!jsonb_detail::read_string_key(ctx, it, stop, scratch, key)) return;
            if (it >= stop) [[unlikely]] {
               ctx.error = error_code::syntax_error;
               return;
            }

            if (!tag_seen && key == tag_v<T>) {
               size_t id_index{};
               if constexpr (std::integral<id_type>) {
                  id_type id{};
                  parse<JSONB>::op<Opts>(id, ctx, it, stop);
                  if (bool(ctx.error)) [[unlikely]]
                     return;
                  id_index = variant_id_to_index<T>::op(id);
               }
               else {
                  sv id{};
                  if (!jsonb_detail::read_string_key(ctx, it, stop, scratch, id)) return;
                  id_index = variant_id_to_index<T>::op(id.data(), id.data() + id.size(), id.size());
               }
               index = variant_index_from_id<T>(id_index);
               tag_seen = true;
               continue;
            }
            if (!content_seen && key == content_v<T>) {
               content_it = it;
               content_seen = true;
            }
            else if constexpr (Opts.error_on_unknown_keys) {
               // Only the two declared keys belong in an adjacently tagged object, and each only
               // once. Anything else is the caller reading data this variant did not describe.
               ctx.error = error_code::unknown_key;
               return;
            }
            skip_value<JSONB>::op<Opts>(ctx, it, stop);
            if (bool(ctx.error)) [[unlikely]]
               return;
         }

         if (!tag_seen) [[unlikely]] {
            ctx.error = error_code::missing_key;
            ctx.custom_error_message = variant_ids_string_v<T>;
            return;
         }
         if (index >= std::variant_size_v<T>) [[unlikely]] {
            ctx.error = error_code::no_matching_variant_type;
            ctx.custom_error_message = variant_ids_string_v<T>;
            return;
         }
         if (!content_seen) [[unlikely]] {
            ctx.error = error_code::missing_key;
            ctx.custom_error_message = content_v<T>;
            return;
         }

         if (value.index() != index) {
            emplace_runtime_variant(value, index);
         }
         it = content_it;
         std::visit([&](auto& v) { parse<JSONB>::op<Opts>(v, ctx, it, stop); }, value);
         if (bool(ctx.error)) [[unlikely]]
            return;
         it = stop; // the content entry need not be the last one
      }

      template <auto Opts>
      static void read_deduced(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         if (it >= end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         const uint8_t tc = jsonb::get_type(static_cast<uint8_t>(*it));

         using V = std::decay_t<decltype(value)>;
         constexpr size_t bool_idx = jsonb_detail::first_index_v<V, jsonb_detail::is_jsonb_variant_bool>;
         constexpr size_t int_idx = jsonb_detail::first_index_v<V, jsonb_detail::is_jsonb_variant_int>;
         constexpr size_t float_idx = jsonb_detail::first_index_v<V, jsonb_detail::is_jsonb_variant_float>;
         constexpr size_t str_idx = jsonb_detail::first_index_v<V, jsonb_detail::is_jsonb_variant_str>;
         constexpr size_t pair_range_idx = jsonb_detail::first_index_v<V, jsonb_detail::is_jsonb_variant_pair_range>;
         // An array goes to a range of pairs, which also reads a list of one-entry objects, only if there is no
         // other alternative for it.
         constexpr size_t first_array_idx = jsonb_detail::first_index_v<V, jsonb_detail::is_jsonb_variant_array>;
         constexpr size_t array_idx = first_array_idx != std::variant_npos ? first_array_idx : pair_range_idx;
         constexpr size_t first_object_idx = jsonb_detail::first_index_v<V, jsonb_detail::is_jsonb_variant_object>;
         // The alternative for an object without a tag
         constexpr size_t untagged_idx = check_concatenate(Opts) ? pair_range_idx : std::variant_npos;
         constexpr size_t object_idx = first_object_idx != std::variant_npos ? first_object_idx : untagged_idx;
         constexpr size_t null_idx = jsonb_detail::first_index_v<V, jsonb_detail::is_jsonb_variant_null>;

         auto dispatch = [&]<size_t Idx>() {
            if constexpr (Idx == std::variant_npos) {
               ctx.error = error_code::no_matching_variant_type;
            }
            else {
               if (value.index() != Idx) {
                  emplace_runtime_variant(value, Idx);
               }
               std::visit([&](auto& v) { parse<JSONB>::op<Opts>(v, ctx, it, end); }, value);
            }
         };

         switch (tc) {
         case jsonb::type::null_:
            dispatch.template operator()<null_idx>();
            return;
         case jsonb::type::true_:
         case jsonb::type::false_:
            dispatch.template operator()<bool_idx>();
            return;
         case jsonb::type::int_:
         case jsonb::type::int5:
            // Prefer integer alternative; fall back to float if the variant has only float.
            if constexpr (int_idx != std::variant_npos) {
               dispatch.template operator()<int_idx>();
            }
            else {
               dispatch.template operator()<float_idx>();
            }
            return;
         case jsonb::type::float_:
         case jsonb::type::float5:
            // Prefer float alternative; fall back to int if the variant has only int.
            if constexpr (float_idx != std::variant_npos) {
               dispatch.template operator()<float_idx>();
            }
            else {
               dispatch.template operator()<int_idx>();
            }
            return;
         case jsonb::type::text:
         case jsonb::type::textj:
         case jsonb::type::text5:
         case jsonb::type::textraw:
            dispatch.template operator()<str_idx>();
            return;
         case jsonb::type::array:
            dispatch.template operator()<array_idx>();
            return;
         case jsonb::type::object:
            if constexpr (not tag_v<V>.empty()) {
               // Tagged dispatch: read the OBJECT header, then the first (key, value)
               // pair which must carry the tag and resolve to a type id. The remaining
               // body is parsed into the resolved alternative with the tag key skipped.
               // A range of pairs is written without a tag, so it takes an object that has none.
               const auto object_start = it;
               uint8_t obj_tc{};
               uint64_t obj_sz{};
               if (!jsonb::read_header(ctx, it, end, obj_tc, obj_sz)) return;
               if (static_cast<uint64_t>(end - it) < obj_sz) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
               const auto stop = it + obj_sz;
               const auto body_start = it;

               if constexpr (untagged_idx != std::variant_npos) {
                  if (obj_sz == 0) {
                     it = object_start;
                     dispatch.template operator()<untagged_idx>();
                     return;
                  }
               }

               // First key — must be the tag.
               uint8_t key_tc{};
               uint64_t key_sz{};
               if (!jsonb::read_header(ctx, it, stop, key_tc, key_sz)) return;
               if (static_cast<uint64_t>(stop - it) < key_sz) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
               const bool literal_key = (key_tc == jsonb::type::text || key_tc == jsonb::type::textraw);
               std::string key_scratch;
               sv first_key{};
               if (literal_key) {
                  first_key = sv{reinterpret_cast<const char*>(it), static_cast<size_t>(key_sz)};
                  it += key_sz;
               }
               else if (key_tc == jsonb::type::textj || key_tc == jsonb::type::text5) {
                  jsonb_detail::decode_text(ctx, key_tc, it, stop, static_cast<size_t>(key_sz), key_scratch);
                  if (bool(ctx.error)) [[unlikely]]
                     return;
                  it += key_sz;
                  first_key = sv{key_scratch.data(), key_scratch.size()};
               }
               else [[unlikely]] {
                  ctx.error = error_code::syntax_error;
                  return;
               }

               if (first_key != tag_v<V>) [[unlikely]] {
                  // Tag must be the first key — Glaze's writer always puts it first.
                  if constexpr (untagged_idx != std::variant_npos) {
                     it = object_start;
                     dispatch.template operator()<untagged_idx>();
                  }
                  else {
                     ctx.error = error_code::no_matching_variant_type;
                  }
                  return;
               }

               using id_type = std::decay_t<decltype(ids_v<V>[0])>;
               size_t type_index{};
               if constexpr (std::integral<id_type>) {
                  id_type id{};
                  parse<JSONB>::op<Opts>(id, ctx, it, stop);
                  if (bool(ctx.error)) [[unlikely]]
                     return;
                  type_index = variant_id_to_index<V>::op(id);
               }
               else {
                  std::string id_buf;
                  parse<JSONB>::op<Opts>(id_buf, ctx, it, stop);
                  if (bool(ctx.error)) [[unlikely]]
                     return;
                  type_index = variant_id_to_index<V>::op(id_buf.data(), id_buf.data() + id_buf.size(), id_buf.size());
               }

               if (type_index >= std::variant_size_v<V>) [[unlikely]] {
                  ctx.error = error_code::no_matching_variant_type;
                  return;
               }
               if (value.index() != type_index) {
                  emplace_runtime_variant(value, type_index);
               }

               // Parse the rest of the object body into the resolved alternative.
               // We rewind to body_start so a tag-as-also-a-field case still picks up the
               // value; the helper silently skips any second occurrence of the tag key.
               it = body_start;
               std::visit(
                  [&](auto& v) {
                     using V_alt = std::decay_t<decltype(v)>;
                     if constexpr (glaze_object_t<V_alt> || reflectable<V_alt>) {
                        jsonb_detail::read_object_body<Opts>(v, ctx, it, stop, tag_v<V>);
                     }
                     else {
                        // Non-object alternative resolved by tag — invalid encoding.
                        ctx.error = error_code::no_matching_variant_type;
                     }
                  },
                  value);
               return;
            }
            else {
               dispatch.template operator()<object_idx>();
               return;
            }
         default:
            ctx.error = error_code::syntax_error;
            return;
         }
      }
   };

   // Glaze value wrapper
   template <class T>
      requires(glaze_value_t<T> && !custom_read<T>)
   struct from<JSONB, T>
   {
      template <auto Opts, class Value, is_context Ctx, class It0, class It1>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, It0&& it, It1 end)
      {
         using V = std::decay_t<decltype(get_member(std::declval<Value>(), meta_wrapper_v<T>))>;
         from<JSONB, V>::template op<Opts>(get_member(std::forward<Value>(value), meta_wrapper_v<T>),
                                           std::forward<Ctx>(ctx), std::forward<It0>(it), end);
      }
   };

   // Enums
   template <glaze_enum_t T>
   struct from<JSONB, T>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto& value, is_context auto& ctx, auto& it, auto end) noexcept
      {
         using V = std::underlying_type_t<std::decay_t<T>>;
         V tmp{};
         from<JSONB, V>::template op<Opts>(tmp, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;
         value = static_cast<std::decay_t<T>>(tmp);
      }
   };

   template <class T>
      requires(std::is_enum_v<T> && !glaze_enum_t<T>)
   struct from<JSONB, T>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto& value, is_context auto& ctx, auto& it, auto end) noexcept
      {
         using V = std::underlying_type_t<std::decay_t<T>>;
         V tmp{};
         from<JSONB, V>::template op<Opts>(tmp, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;
         value = static_cast<std::decay_t<T>>(tmp);
      }
   };

   // Member function pointers
   template <is_member_function_pointer T>
   struct from<JSONB, T>
   {
      template <auto Opts>
      static void op(auto&&, is_context auto&&, auto&&, auto&&) noexcept
      {}
   };

   // Hidden
   template <>
   struct from<JSONB, hidden>
   {
      template <auto Opts>
      static void op(auto&&, is_context auto&& ctx, auto&&...) noexcept
      {
         ctx.error = error_code::attempt_read_hidden;
      }
   };

   // Generic JSON value — peek the type code and dispatch to the appropriate variant alternative.
   template <num_mode Mode, template <class> class MapType>
   struct from<JSONB, generic_json<Mode, MapType>> final
   {
      template <auto Opts>
      static void op(auto& value, is_context auto& ctx, auto& it, auto end)
      {
         if (it >= end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         using G = std::decay_t<decltype(value)>;
         using array_t = typename G::array_t;
         using object_t = typename G::object_t;

         // Peek the type code without advancing.
         uint8_t initial;
         std::memcpy(&initial, it, 1);
         const uint8_t tc = jsonb::get_type(initial);

         switch (tc) {
         case jsonb::type::null_: {
            std::nullptr_t n;
            from<JSONB, std::nullptr_t>::template op<Opts>(n, ctx, it, end);
            if (bool(ctx.error)) return;
            value.data = nullptr;
            return;
         }
         case jsonb::type::true_:
         case jsonb::type::false_: {
            bool b = false;
            from<JSONB, bool>::template op<Opts>(b, ctx, it, end);
            if (bool(ctx.error)) return;
            value.data = b;
            return;
         }
         case jsonb::type::int_:
         case jsonb::type::int5: {
            // Which alternative an integer lands in follows the JSON reader, where the alternatives
            // are tried in declaration order: the widest exact one for the mode, falling back to the
            // next when the magnitude or the sign does not fit. JSONB stores an integer as its ASCII
            // text, so a mismatch shows up as a parse failure and the element is re-read from the
            // start rather than partially consumed.
            const auto start = it;
            const auto try_alternative = [&]<class V>(std::type_identity<V>) {
               ctx.error = error_code::none;
               ctx.custom_error_message = {}; // else the rejected attempt's message outlives its error
               it = start;
               V v{};
               from<JSONB, V>::template op<Opts>(v, ctx, it, end);
               if (bool(ctx.error)) return false;
               value.data = v;
               return true;
            };

            if constexpr (Mode == num_mode::u64) {
               // A negative value has no unsigned alternative, and a magnitude past uint64_t has no
               // integer alternative at all, so the search runs to the end of the list either way.
               if (!try_alternative(std::type_identity<uint64_t>{}) &&
                   !try_alternative(std::type_identity<int64_t>{})) {
                  try_alternative(std::type_identity<double>{});
               }
            }
            else if constexpr (Mode == num_mode::i64) {
               if (!try_alternative(std::type_identity<int64_t>{})) {
                  try_alternative(std::type_identity<double>{}); // past int64_t's range
               }
            }
            else {
               try_alternative(std::type_identity<double>{});
            }
            return;
         }
         case jsonb::type::float_:
         case jsonb::type::float5: {
            double d{};
            from<JSONB, double>::template op<Opts>(d, ctx, it, end);
            if (bool(ctx.error)) return;
            value.data = d;
            return;
         }
         case jsonb::type::text:
         case jsonb::type::textj:
         case jsonb::type::text5:
         case jsonb::type::textraw: {
            std::string s;
            from<JSONB, std::string>::template op<Opts>(s, ctx, it, end);
            if (bool(ctx.error)) return;
            value.data = std::move(s);
            return;
         }
         case jsonb::type::array: {
            array_t a;
            from<JSONB, array_t>::template op<Opts>(a, ctx, it, end);
            if (bool(ctx.error)) return;
            value.data = std::move(a);
            return;
         }
         case jsonb::type::object: {
            object_t o;
            from<JSONB, object_t>::template op<Opts>(o, ctx, it, end);
            if (bool(ctx.error)) return;
            value.data = std::move(o);
            return;
         }
         default:
            ctx.error = error_code::syntax_error;
            return;
         }
      }
   };

   // ===== High-level read APIs =====
   //
   // Per the SQLite JSONB spec: "A valid JSONB BLOB consists of a single JSON element.
   // The element must exactly fill the BLOB." Glaze's core parse only advances across
   // one element; trailing bytes after a valid top-level element would otherwise be
   // silently ignored. Enforce the spec at the public boundary by comparing bytes
   // consumed (ec.count) against the input size.
   namespace jsonb_detail
   {
      template <class Buffer>
      error_ctx enforce_exact_fill(const Buffer& buffer, error_ctx ec) noexcept
      {
         if (!ec && ec.count != buffer.size()) [[unlikely]] {
            return {ec.count, error_code::syntax_error};
         }
         return ec;
      }
   }

   template <read_supported<JSONB> T, class Buffer>
   [[nodiscard]] inline error_ctx read_jsonb(T&& value, Buffer&& buffer)
   {
      auto ec = read<opts{.format = JSONB}>(value, buffer);
      return jsonb_detail::enforce_exact_fill(buffer, ec);
   }

   template <read_supported<JSONB> T, class Buffer>
   [[nodiscard]] inline expected<T, error_ctx> read_jsonb(Buffer&& buffer)
   {
      T value{};
      auto ec = read<opts{.format = JSONB}>(value, buffer);
      ec = jsonb_detail::enforce_exact_fill(buffer, ec);
      if (ec) [[unlikely]] {
         return unexpected(ec);
      }
      return value;
   }

   template <auto Opts = opts{}, read_supported<JSONB> T>
   [[nodiscard]] inline error_ctx read_file_jsonb(T& value, const sv file_name, auto&& buffer)
   {
      context ctx{};
      ctx.current_file = file_name;
      const auto file_error = file_to_buffer(buffer, ctx.current_file);
      if (bool(file_error)) [[unlikely]] {
         return error_ctx{0, file_error};
      }
      // The buffer was sized to the file, so the caller's is_padded promise does not cover it.
      auto ec = read<is_padded_off<set_jsonb<Opts>()>()>(value, buffer, ctx);
      return jsonb_detail::enforce_exact_fill(buffer, ec);
   }
}
