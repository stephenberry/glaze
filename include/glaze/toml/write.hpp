// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include "glaze/core/buffer_traits.hpp"
#include "glaze/core/chrono.hpp"
#include "glaze/core/opts.hpp"
#include "glaze/core/reflect.hpp"
#include "glaze/core/to.hpp"
#include "glaze/core/wrappers.hpp"
#include "glaze/core/write.hpp"
#include "glaze/core/write_chars.hpp"
#include "glaze/core/write_wrappers.hpp"
#include "glaze/toml/common.hpp"
#include "glaze/util/dump.hpp"
#include "glaze/util/for_each.hpp"
#include "glaze/util/itoa.hpp"
#include "glaze/util/non_finite.hpp"
#include "glaze/util/parse.hpp"
#include "glaze/util/variant.hpp"

namespace glz
{
   // TOML-specific options - inherits from opts to allow TOML-specific configuration
   // without modifying the base opts struct
   struct toml_opts : opts
   {
      bool inline_arrays = false; // Use inline [{...}, {...}] instead of [[array]] syntax

      constexpr toml_opts() : opts{.format = TOML} {}
      constexpr explicit toml_opts(bool inline_arr) : opts{.format = TOML}, inline_arrays(inline_arr) {}
   };

   // TOML bare keys admit only [A-Za-z0-9_-]. A runtime map key holding any other
   // byte (a dot, whitespace, '=', a quote, a line break, an empty key) is not a
   // bare key: written verbatim it splices into the document, turning one entry
   // into a different structure or several forged entries. Detect the bare case so
   // ordinary keys stay byte-identical.
   GLZ_ALWAYS_INLINE constexpr bool toml_key_is_bare(const sv key) noexcept
   {
      if (key.empty()) return false;
      for (const char c : key) {
         const auto u = uint8_t(c);
         const bool ok =
            (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9') || u == '_' || u == '-';
         if (!ok) return false;
      }
      return true;
   }

   // Write a TOML map key. A bare key is written unquoted (output unchanged);
   // anything else becomes a quoted basic string. Characters with a short escape use
   // it, control bytes without one go out as \u00XX, so the key round-trips instead
   // of altering the surrounding structure or reparsing as invalid TOML.
   template <class B>
   GLZ_ALWAYS_INLINE void write_toml_key(const sv key, is_context auto&& ctx, B&& b, auto& ix) noexcept
   {
      if (toml_key_is_bare(key)) {
         if (!ensure_space(ctx, b, ix + key.size() + write_padding_bytes)) [[unlikely]] {
            return;
         }
         std::memcpy(&b[ix], key.data(), key.size());
         ix += key.size();
         return;
      }
      // Quoted basic string. Worst case a control byte with no short escape
      // expands to a six-character \u00XX sequence.
      if (!ensure_space(ctx, b, ix + 6 * key.size() + 2 + write_padding_bytes)) [[unlikely]] {
         return;
      }
      std::memcpy(&b[ix], "\"", 1);
      ++ix;
      for (const char c : key) {
         if (const auto escaped = char_escape_table[uint8_t(c)]; escaped) {
            std::memcpy(&b[ix], &escaped, 2);
            ix += 2;
         }
         else if (toml::is_toml_control(c)) {
            // A control byte with no two-character escape must go out as \u00XX,
            // otherwise it would sit raw in the basic string and reparse as invalid TOML.
            // TOML excludes DEL (0x7F) from basic strings alongside the C0 range, so it
            // is escaped here too.
            char unicode_escape[6] = {'\\', 'u', '0', '0', '0', '0'};
            constexpr char hex_digits[] = "0123456789ABCDEF";
            unicode_escape[4] = hex_digits[(uint8_t(c) >> 4) & 0xF];
            unicode_escape[5] = hex_digits[uint8_t(c) & 0xF];
            std::memcpy(&b[ix], unicode_escape, 6);
            ix += 6;
         }
         else {
            std::memcpy(&b[ix], &c, 1);
            ++ix;
         }
      }
      std::memcpy(&b[ix], "\"", 1);
      ++ix;
   }

   template <bool IsBare, class B>
   GLZ_ALWAYS_INLINE void write_toml_struct_key(const sv key, is_context auto&& ctx, B&& b, auto& ix) noexcept
   {
      if constexpr (IsBare) {
         std::memcpy(&b[ix], key.data(), key.size());
         ix += key.size();
      }
      else {
         write_toml_key(key, ctx, b, ix);
      }
   }

   // Append a TOML key to a dotted table path.
   inline void append_toml_key(std::string& out, const sv key, is_context auto&& ctx)
   {
      if (toml_key_is_bare(key)) {
         out.append(key);
         return;
      }
      size_t ix = out.size();
      write_toml_key(key, ctx, out, ix);
      out.resize(ix);
   }

   template <>
   struct serialize<TOML>
   {
      template <auto Opts, class T, is_context Ctx, class B, class IX>
      static void op(T&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         to<TOML, std::remove_cvref_t<T>>::template op<Opts>(std::forward<T>(value), std::forward<Ctx>(ctx),
                                                             std::forward<B>(b), std::forward<IX>(ix));
      }
   };

   template <class T>
      requires(glaze_value_t<T> && !custom_write<T>)
   struct to<TOML, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         using V = std::remove_cvref_t<decltype(get_member(std::declval<Value>(), meta_wrapper_v<T>))>;
         to<TOML, V>::template op<Opts>(get_member(std::forward<Value>(value), meta_wrapper_v<T>),
                                        std::forward<Ctx>(ctx), std::forward<B>(b), std::forward<IX>(ix));
      }
   };

   template <nullable_like T>
   struct to<TOML, T>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& b, auto& ix)
      {
         if (value) {
            serialize<TOML>::op<Opts>(*value, ctx, b, ix);
         }
      }
   };

   // std::nullptr_t support for variants containing null types
   // TOML doesn't have a native null type, so we write an empty string
   // This is primarily used when serializing variants like glz::generic_json
   template <>
   struct to<TOML, std::nullptr_t>
   {
      template <auto Opts, class B>
      static void op(std::nullptr_t, is_context auto&& ctx, B&& b, auto& ix)
      {
         // Write empty string as placeholder for null
         // Note: TOML doesn't support null natively
         if (!ensure_space(ctx, b, ix + 2 + write_padding_bytes)) [[unlikely]] {
            return;
         }
         dump("\"\"", b, ix);
      }
   };

   template <boolean_like T>
   struct to<TOML, T>
   {
      template <auto Opts, class B>
      static void op(const bool value, is_context auto&& ctx, B&& b, auto& ix)
      {
         static constexpr auto checked = not check_write_unchecked(Opts);
         if constexpr (checked) {
            if (!ensure_space(ctx, b, ix + 8)) [[unlikely]] {
               return;
            }
         }

         if constexpr (check_bools_as_numbers(Opts)) {
            if (value) {
               std::memcpy(&b[ix], "1", 1);
            }
            else {
               std::memcpy(&b[ix], "0", 1);
            }
            ++ix;
         }
         else {
            if (value) {
               std::memcpy(&b[ix], "true", 4);
               ix += 4;
            }
            else {
               std::memcpy(&b[ix], "false", 5);
               ix += 5;
            }
         }
      }
   };

   template <num_t T>
   struct to<TOML, T>
   {
      template <auto Opts, class B>
      static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix)
      {
         // Numbers can be up to ~25 chars for doubles
         if (!ensure_space(ctx, b, ix + 32 + write_padding_bytes)) [[unlikely]] {
            return;
         }
         if constexpr (check_quoted_num(Opts)) {
            std::memcpy(&b[ix], "\"", 1);
            ++ix;
            write_number<Opts>(value, ctx, b, ix);
            std::memcpy(&b[ix], "\"", 1);
            ++ix;
         }
         else {
            write_number<Opts>(value, ctx, b, ix);
         }
      }

      // write_chars writes JSON's null for a non-finite float, which TOML cannot read back.
      // TOML spells these values inf, -inf and nan.
      template <auto Opts, class B>
      static void write_number(auto&& value, is_context auto&& ctx, B&& b, auto& ix)
      {
         if constexpr (std::floating_point<std::remove_cvref_t<T>>) {
            if (detail::write_non_finite_float(value, "nan", "inf", "-inf", b, ix)) {
               return;
            }
         }
         write_chars::op<Opts>(value, ctx, b, ix);
      }
   };

   // Enum with glz::meta/glz::enumerate - writes string representation
   template <class T>
      requires((glaze_enum_t<T> || (meta_keys<T> && std::is_enum_v<std::decay_t<T>>)) && not custom_write<T>)
   struct to<TOML, T>
   {
      template <auto Opts, class B>
      static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix)
      {
         const sv str = get_enum_name(value);
         if (str.empty()) [[unlikely]] {
            // Not enumerated, so it could not be read back
            ctx.error = error_code::unexpected_enum;
            return;
         }
         // Write as quoted string for TOML
         if (!ensure_space(ctx, b, ix + str.size() + 3 + write_padding_bytes)) [[unlikely]] {
            return;
         }
         if constexpr (not check_unquoted(Opts)) {
            dump<false>('"', b, ix);
         }
         dump<false>(str, b, ix);
         if constexpr (not check_unquoted(Opts)) {
            dump<false>('"', b, ix);
         }
      }
   };

   // Raw enum (without glz::meta) - writes as underlying numeric type
   template <class T>
      requires(!meta_keys<T> && std::is_enum_v<std::decay_t<T>> && !glaze_enum_t<T> && !custom_write<T>)
   struct to<TOML, T>
   {
      template <auto Opts, class... Args>
      static void op(auto&& value, is_context auto&& ctx, Args&&... args)
      {
         // serialize as underlying number
         serialize<TOML>::op<Opts>(static_cast<std::underlying_type_t<std::decay_t<T>>>(value), ctx,
                                   std::forward<Args>(args)...);
      }
   };

   // ============================================
   // std::chrono serialization
   // ============================================

   // Duration: serialized generically (as the bare rep count) by the
   // to<uint32_t Format, is_duration T> specialization in core/chrono.hpp.

   // system_clock / utc_clock time_point: serialize as TOML native datetime (RFC 3339)
   // TOML datetimes are NOT quoted - they're native values
   // Output format: YYYY-MM-DDTHH:MM:SS[.fraction]Z, with a utc_clock leap second as :60
   template <is_calendar_time_point T>
      requires(not custom_write<T>)
   struct to<TOML, T>
   {
      template <auto Opts, class B>
      static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix) noexcept
      {
         using Period = typename std::remove_cvref_t<T>::duration::period;
         if (!ensure_space(ctx, b, ix + chrono_detail::iso_timestamp_size<Period> + write_padding_bytes)) [[unlikely]] {
            return;
         }

         // Always the full datetime: a bare date would read back as a TOML Local Date.
         chrono_detail::write_iso_timestamp<false>(value, ctx, b, ix);
      }
   };

   // year_month_day: serialize as TOML Local Date (YYYY-MM-DD)
   template <is_year_month_day T>
      requires(not custom_write<T>)
   struct to<TOML, T>
   {
      template <auto Opts, class B>
      static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix) noexcept
      {
         if (!ensure_space(ctx, b, ix + chrono_detail::iso_date_max_size + write_padding_bytes)) [[unlikely]] {
            return;
         }
         chrono_detail::write_iso_date<false>(static_cast<int>(value.year()), static_cast<unsigned>(value.month()),
                                              static_cast<unsigned>(value.day()), ctx, b, ix);
      }
   };

   // hh_mm_ss: serialize as TOML Local Time (HH:MM:SS[.fraction])
   template <is_hh_mm_ss T>
      requires(not custom_write<T>)
   struct to<TOML, T>
   {
      template <auto Opts, class B>
      static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix) noexcept
      {
         using namespace std::chrono;
         using Precision = typename std::remove_cvref_t<T>::precision;

         const auto hr = static_cast<unsigned>(value.hours().count());
         const auto mi = static_cast<unsigned>(value.minutes().count());
         const auto sc = static_cast<unsigned>(value.seconds().count());

         // Calculate fractional digits based on precision
         constexpr size_t frac_digits = []() constexpr {
            using Period = typename Precision::period;
            if constexpr (std::ratio_greater_equal_v<Period, std::ratio<1>>) {
               return 0; // seconds or coarser
            }
            else if constexpr (std::ratio_greater_equal_v<Period, std::milli>) {
               return 3; // milliseconds
            }
            else if constexpr (std::ratio_greater_equal_v<Period, std::micro>) {
               return 6; // microseconds
            }
            else {
               return 9; // nanoseconds or finer
            }
         }();

         // HH:MM:SS.nnnnnnnnn = max 18 chars
         constexpr size_t max_size = 8 + (frac_digits > 0 ? 1 + frac_digits : 0);
         if (!ensure_space(ctx, b, ix + max_size + write_padding_bytes)) [[unlikely]] {
            return;
         }

         // Helper to write N-digit zero-padded number
         auto write_digits = [&]<size_t N>(uint64_t val) {
            for (size_t i = N; i > 0; --i) {
               b[ix + i - 1] = static_cast<char>('0' + val % 10);
               val /= 10;
            }
            ix += N;
         };

         write_digits.template operator()<2>(hr);
         b[ix++] = ':';
         write_digits.template operator()<2>(mi);
         b[ix++] = ':';
         write_digits.template operator()<2>(sc);

         // Write fractional seconds if precision is finer than seconds
         if constexpr (frac_digits > 0) {
            b[ix++] = '.';
            const auto subsec = value.subseconds();
            if constexpr (frac_digits == 3) {
               write_digits.template operator()<3>(static_cast<uint64_t>(duration_cast<milliseconds>(subsec).count()));
            }
            else if constexpr (frac_digits == 6) {
               write_digits.template operator()<6>(static_cast<uint64_t>(duration_cast<microseconds>(subsec).count()));
            }
            else {
               write_digits.template operator()<9>(static_cast<uint64_t>(duration_cast<nanoseconds>(subsec).count()));
            }
         }
      }
   };

   // steady_clock / high_resolution_clock time_points: serialized generically (as the bare
   // count) by the to<uint32_t Format, is_count_time_point T> specialization in core/chrono.hpp.

   template <class T>
      requires str_t<T> || char_t<T>
   struct to<TOML, T>
   {
      template <auto Opts, class B>
      static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix)
      {
         if constexpr (check_string_as_number(Opts)) {
            const sv str = [&]() -> const sv {
               if constexpr (char_t<T>) {
                  return sv{&value, 1};
               }
               else {
                  return str_view<T>(value);
               }
            }();
            if (!ensure_space(ctx, b, ix + str.size() + write_padding_bytes)) [[unlikely]] {
               return;
            }
            dump_maybe_empty(value, b, ix);
         }
         else if constexpr (char_t<T>) {
            if constexpr (check_unquoted(Opts)) {
               if (!ensure_space(ctx, b, ix + 1 + write_padding_bytes)) [[unlikely]] {
                  return;
               }
               dump(value, b, ix);
            }
            else {
               if (!ensure_space(ctx, b, ix + 8 + write_padding_bytes)) [[unlikely]] {
                  return;
               }

               std::memcpy(&b[ix], "\"", 1);
               ++ix;
               if (const auto escaped = char_escape_table[uint8_t(value)]; escaped) {
                  std::memcpy(&b[ix], &escaped, 2);
                  ix += 2;
               }
               else if (value == '\0') {
                  // null character treated as empty string
               }
               else if constexpr (check_escape_control_characters(Opts)) {
                  if (toml::is_toml_control(value)) {
                     char unicode_escape[6] = {'\\', 'u', '0', '0', '0', '0'};
                     constexpr char hex_digits[] = "0123456789ABCDEF";
                     unicode_escape[4] = hex_digits[(uint8_t(value) >> 4) & 0xF];
                     unicode_escape[5] = hex_digits[uint8_t(value) & 0xF];
                     std::memcpy(&b[ix], unicode_escape, 6);
                     ix += 6;
                  }
                  else {
                     std::memcpy(&b[ix], &value, 1);
                     ++ix;
                  }
               }
               else {
                  std::memcpy(&b[ix], &value, 1);
                  ++ix;
               }
               std::memcpy(&b[ix], "\"", 1);
               ++ix;
            }
         }
         else {
            if constexpr (check_raw_string(Opts)) {
               const sv str = str_view<T>(value);

               if (!ensure_space(ctx, b, ix + 8 + str.size() + write_padding_bytes)) [[unlikely]] {
                  return;
               }

               std::memcpy(&b[ix], "\"", 1);
               ++ix;
               if (str.size()) [[likely]] {
                  const auto n = str.size();
                  std::memcpy(&b[ix], str.data(), n);
                  ix += n;
               }
               std::memcpy(&b[ix], "\"", 1);
               ++ix;
            }
            else {
               const sv str = [&]() -> const sv {
                  if constexpr (array_char_t<T>) {
                     return sv{value.data(), value.size()};
                  }
                  else {
                     return str_view<T>(value);
                  }
               }();
               const auto n = str.size();
               if constexpr (check_escape_control_characters(Opts)) {
                  // Worst case: every char is a control byte written as \u00XX, plus quotes
                  if (!ensure_space(ctx, b, ix + 10 + 6 * n + write_padding_bytes)) [[unlikely]] {
                     return;
                  }
               }
               // Worst case: each char becomes 2 chars when escaped, plus quotes
               else if (!ensure_space(ctx, b, ix + 10 + 2 * n + write_padding_bytes)) [[unlikely]] {
                  return;
               }

               if constexpr (check_unquoted(Opts)) {
                  const auto n = str.size();
                  if (n) {
                     std::memcpy(&b[ix], str.data(), n);
                     ix += n;
                  }
               }
               else {
                  std::memcpy(&b[ix], "\"", 1);
                  ++ix;
                  const auto* c = str.data();
                  const auto* const e = c + n;
                  const auto start = &b[ix];
                  auto data = start;

                  // By default control characters are not escaped, for the same reason as in
                  // JSON: the check costs on every string and the developer owns what they
                  // hand the writer. A control byte with no two-character escape then leaves
                  // null bytes in the output, making it invalid TOML that the reader rejects.
                  // Enable `escape_control_characters` to emit them as \u00XX instead.

                  // Escape handler: writes the escaped form of *c into data, advances both
                  auto write_escape = [&]() {
                     if constexpr (check_escape_control_characters(Opts)) {
                        if (const auto escaped = char_escape_table[uint8_t(*c)]; escaped) {
                           std::memcpy(data, &escaped, 2);
                           data += 2;
                        }
                        else {
                           char unicode_escape[6] = {'\\', 'u', '0', '0', '0', '0'};
                           constexpr char hex_digits[] = "0123456789ABCDEF";
                           unicode_escape[4] = hex_digits[(uint8_t(*c) >> 4) & 0xF];
                           unicode_escape[5] = hex_digits[uint8_t(*c) & 0xF];
                           std::memcpy(data, unicode_escape, 6);
                           data += 6;
                        }
                     }
                     else {
                        std::memcpy(data, &char_escape_table[uint8_t(*c)], 2);
                        data += 2;
                     }
                     ++c;
                  };

                  if (n > 7) {
                     for (const auto end_m7 = e - 7; c < end_m7;) {
                        std::memcpy(data, c, 8);
                        uint64_t swar;
                        std::memcpy(&swar, c, 8);
                        if constexpr (std::endian::native == std::endian::big) {
                           swar = std::byteswap(swar);
                        }

                        constexpr uint64_t lo7_mask = repeat_byte8(0b01111111);
                        const uint64_t lo7 = swar & lo7_mask;
                        const uint64_t quote = (lo7 ^ repeat_byte8('"')) + lo7_mask;
                        const uint64_t backslash = (lo7 ^ repeat_byte8('\\')) + lo7_mask;
                        const uint64_t less_32 = (swar & repeat_byte8(0b01100000)) + lo7_mask;
                        uint64_t match = quote & backslash & less_32;
                        if constexpr (check_escape_control_characters(Opts)) {
                           // TOML excludes DEL from basic strings, and the mask above only
                           // spots the C0 range, so give 0x7F its own equality term.
                           match &= (lo7 ^ repeat_byte8(0x7f)) + lo7_mask;
                        }
                        uint64_t next = ~(match | swar);

                        next &= repeat_byte8(0b10000000);
                        if (next == 0) {
                           data += 8;
                           c += 8;
                           continue;
                        }

                        const auto length = (countr_zero(next) >> 3);
                        c += length;
                        data += length;

                        write_escape();
                     }
                  }

                  for (; c < e; ++c) {
                     if (const auto escaped = char_escape_table[uint8_t(*c)]; escaped) {
                        std::memcpy(data, &escaped, 2);
                        data += 2;
                     }
                     else if constexpr (check_escape_control_characters(Opts)) {
                        if (toml::is_toml_control(*c)) {
                           char unicode_escape[6] = {'\\', 'u', '0', '0', '0', '0'};
                           constexpr char hex_digits[] = "0123456789ABCDEF";
                           unicode_escape[4] = hex_digits[(uint8_t(*c) >> 4) & 0xF];
                           unicode_escape[5] = hex_digits[uint8_t(*c) & 0xF];
                           std::memcpy(data, unicode_escape, 6);
                           data += 6;
                        }
                        else {
                           std::memcpy(data, c, 1);
                           ++data;
                        }
                     }
                     else {
                        std::memcpy(data, c, 1);
                        ++data;
                     }
                  }

                  ix += size_t(data - start);

                  std::memcpy(&b[ix], "\"", 1);
                  ++ix;
               }
            }
         }
      }
   };

   template <auto Opts, bool minified_check = true, class B>
      requires(Opts.format == TOML)
   inline void write_array_entry_separator(is_context auto&& ctx, B&& b, auto& ix)
   {
      if constexpr (minified_check) {
         if (!ensure_space(ctx, b, ix + 2)) [[unlikely]] {
            return;
         }
      }
      std::memcpy(&b[ix], ", ", 2);
      ix += 2;
      if constexpr (is_output_streaming<B>) {
         flush_buffer(b, ix);
      }
   }

   template <auto Opts, bool minified_check = true, class B>
      requires(Opts.format == TOML)
   inline void write_object_entry_separator(is_context auto&& ctx, B&& b, auto& ix)
   {
      if (!ensure_space(ctx, b, ix + 1)) [[unlikely]] {
         return;
      }
      std::memcpy(&b[ix], "\n", 1);
      ++ix;
      if constexpr (is_output_streaming<B>) {
         flush_buffer(b, ix);
      }
   }

   // ============================================
   // inline_table wrapper for TOML
   // Forces array-of-objects to serialize using inline table syntax {key = value}
   // instead of array-of-tables [[name]] syntax
   // ============================================

   template <class T>
   struct inline_table_t
   {
      static constexpr bool glaze_wrapper = true;
      static constexpr auto glaze_reflect = false;
      using value_type = T;
      T& val;
   };

   template <class T>
   inline_table_t(T&) -> inline_table_t<T>;

   // Helper to create wrapper from member pointer
   template <auto MemPtr>
   inline constexpr decltype(auto) inline_table_impl() noexcept
   {
      return [](auto&& val) { return inline_table_t<std::remove_reference_t<decltype(val.*MemPtr)>>{val.*MemPtr}; };
   }

   // Usage: glz::inline_table<&T::member>
   template <auto MemPtr>
   constexpr auto inline_table = inline_table_impl<MemPtr>();

   // Detect inline_table wrapper
   template <class T>
   struct is_inline_table : std::false_type
   {};

   template <class T>
   struct is_inline_table<inline_table_t<T>> : std::true_type
   {};

   template <class T>
   inline constexpr bool is_inline_table_v = is_inline_table<std::remove_cvref_t<T>>::value;

   // Forward declaration for inline object writer
   template <auto Opts, class T, class V, class B>
   void write_inline_object(V&& value, is_context auto&& ctx, B&& b, auto& ix);

   // Forward declaration for inline map writer
   template <auto Opts, class V, class B>
   void write_inline_map(V&& value, is_context auto&& ctx, B&& b, auto& ix);

   // Whether a keyed value (a struct field or map entry) is null: an always-null type, an empty
   // nullable, or a nullable, variant, or mimic (e.g. glz::generic) whose contents are null.
   // TOML has no null, so the struct and map writers drop such entries, key and all; writing
   // the key would leave `key = ` with nothing after the equals, which no TOML parser accepts.
   // Looking through engaged nullables and variants keeps the rule independent of how the null
   // is wrapped: std::optional<std::optional<int>>{std::optional<int>{}} and a glz::generic
   // holding null are dropped exactly as an empty std::optional<int> is.
   template <class V>
   GLZ_ALWAYS_INLINE constexpr bool toml_value_is_null(const V& val)
   {
      if constexpr (always_null_t<V>) {
         return true;
      }
      else if constexpr (nullable_like<V>) {
         return !bool(val) || toml_value_is_null(*val);
      }
      else if constexpr (nullable_value_t<V>) {
         return !val.has_value() || toml_value_is_null(val.value());
      }
      else if constexpr (is_variant<V>) {
         return std::visit([](const auto& alt) { return toml_value_is_null(alt); }, val);
      }
      else if constexpr (glaze_value_t<V> && !custom_write<V>) {
         return toml_value_is_null(get_member(val, meta_wrapper_v<V>));
      }
      else {
         return false;
      }
   }

   // An empty typed nullable (std::optional<int>, std::unique_ptr<T>, ...) in an array or tuple
   // slot has no TOML spelling: there is no key to drop, dropping the element would shift every
   // later index, and a "" placeholder would succeed on write and then fail to read back into
   // the same type. The write fails instead, rather than produce output its own type rejects.
   GLZ_ALWAYS_INLINE void report_unrepresentable_toml_null(is_context auto&& ctx) noexcept
   {
      ctx.error = error_code::feature_not_supported;
      ctx.custom_error_message = "TOML has no null; an empty nullable cannot be written as an array or tuple element";
   }

   // Whether toml_value_is_null can ever be true for a field of type V that is not itself a
   // null_t. A glz::custom getter is excluded: is_custom_field_null owns that case, since
   // invoking the getter needs the parent object and the context.
   template <class V>
   inline constexpr bool toml_may_hold_null_v =
      !is_specialization_v<V, custom_t> && (is_variant<V> || (glaze_value_t<V> && !custom_write<V>));

   // A range of pairs (or a C array of them), which the concatenate option writes as the table a map would be
   template <class T>
   concept toml_pair_range =
      (writable_array_t<T> && pair_t<range_value_t<T>>) || (std::is_array_v<T> && pair_t<std::remove_extent_t<T>>);

   // Dispatches a value to the appropriate writer for use inside an inline context
   // (the value of a key in an inline table, or an element of an inline array).
   // Inside such a context the value must be inline TOML: no multi-line `key = value`
   // pairs, no `[table]` / `[[array]]` headers. This routes structs, maps, variants,
   // and nullables to their inline writers; arrays go through the existing array
   // writer, which now invokes write_inline_value for each element so the inline
   // requirement cascades down arbitrary nesting.
   template <auto Opts, class V, class B>
   void write_inline_value(V&& val, is_context auto&& ctx, B&& b, auto& ix);

   // Specialization for inline_table_t wrapper - writes array of objects as inline tables
   // Example output: [{name = "foo", id = 1}, {name = "bar", id = 2}]
   template <class T>
   struct to<TOML, inline_table_t<T>>
   {
      template <auto Opts, class B>
      static void op(auto&& wrapper, is_context auto&& ctx, B&& b, auto& ix)
      {
         auto& value = wrapper.val;

         if (empty_range(value)) {
            if (!ensure_space(ctx, b, ix + 2 + write_padding_bytes)) [[unlikely]] {
               return;
            }
            dump("[]", b, ix);
            return;
         }

         if (!ensure_space(ctx, b, ix + 1 + write_padding_bytes)) [[unlikely]] {
            return;
         }
         dump('[', b, ix);

         bool first = true;
         for (auto&& element : value) {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }

            if (!first) {
               if (!ensure_space(ctx, b, ix + 2)) [[unlikely]] {
                  return;
               }
               dump(", ", b, ix);
            }
            else {
               first = false;
            }

            // Write inline object {key = value, ...}
            using element_t = std::remove_cvref_t<decltype(element)>;
            write_inline_object<Opts, element_t>(element, ctx, b, ix);
         }

         if (!ensure_space(ctx, b, ix + 1)) [[unlikely]] {
            return;
         }
         dump(']', b, ix);
      }
   };

   // Write an object in inline table format: {key1 = value1, key2 = value2}
   template <auto Options, class T, class V, class B>
   void write_inline_object(V&& value, is_context auto&& ctx, B&& b, auto& ix)
   {
      static constexpr auto N = reflect<T>::size;
      using Type = T;

      decltype(auto) t = [&]() -> decltype(auto) {
         if constexpr (reflectable<Type>) {
            return to_tie(value);
         }
         else {
            return nullptr;
         }
      }();

      if (!ensure_space(ctx, b, ix + 2 + write_padding_bytes)) [[unlikely]] {
         return;
      }
      dump('{', b, ix);

      bool first = true;
      for_each<N>([&]<size_t I>() {
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         using val_t = field_t<Type, I>;

         if constexpr (!skipped_on_write<Options, Type, I>) {
            if (skipped_by_skip_if<Type, I>(value, t)) {
               return;
            }

            // Check if nullable and null
            if constexpr (null_t<val_t>) {
               if constexpr (always_null_t<val_t>) {
                  return;
               }
               else {
                  decltype(auto) element = [&]() -> decltype(auto) {
                     if constexpr (reflectable<Type>) {
                        return get<I>(t);
                     }
                     else {
                        return get<I>(reflect<Type>::values);
                     }
                  };

                  bool is_null = false;
                  if constexpr (nullable_wrapper<val_t>)
                     is_null = !bool(element()(value).val);
                  else
                     is_null = toml_value_is_null(get_member(value, element()));

                  if (is_null) {
                     return;
                  }
               }
            }
            else if constexpr (custom_getter_returns_nullable<val_t>()) {
               // See is_null_field in write_toml_object_with_path: a null glz::custom getter
               // result leaves nothing to write, so the key is dropped.
               if (is_custom_field_null<Type, I>(value, t, ctx)) {
                  return;
               }
            }
            else if constexpr (toml_may_hold_null_v<val_t>) {
               // A variant or glz::generic field holding null; see toml_value_is_null.
               bool is_null = false;
               if constexpr (reflectable<Type>) {
                  is_null = toml_value_is_null(get_member(value, get<I>(t)));
               }
               else {
                  is_null = toml_value_is_null(get_member(value, get<I>(reflect<Type>::values)));
               }
               if (is_null) {
                  return;
               }
            }

            static constexpr auto key = glz::get<I>(reflect<Type>::keys);
            static constexpr bool is_bare = toml_key_is_bare(key);
            static constexpr auto padding = key.size() + 16;
            if (!ensure_space(ctx, b, ix + padding)) [[unlikely]] {
               return;
            }

            if (!first) {
               dump(", ", b, ix);
            }
            else {
               first = false;
            }

            write_toml_struct_key<is_bare>(key, ctx, b, ix);
            if constexpr (!is_bare) {
               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }
            }
            dump(" = ", b, ix);

            // Write the value through the inline dispatcher so nested structs, maps,
            // and arrays of either remain inline; otherwise multi-line content or
            // table headers from the standard writers would leak inside this `{...}`.
            if constexpr (reflectable<Type>) {
               write_inline_value<Options>(get_member(value, get<I>(t)), ctx, b, ix);
            }
            else {
               write_inline_value<Options>(get_member(value, get<I>(reflect<Type>::values)), ctx, b, ix);
            }
         }
      });

      if (!ensure_space(ctx, b, ix + 1)) [[unlikely]] {
         return;
      }
      dump('}', b, ix);
   }

   // Write a map in inline table format: {key1 = value1, key2 = value2}
   // Used when a map field appears as a value (inside a struct or another map),
   // since multi-line key = value pairs would be invalid TOML in that position.
   template <auto Options, class V, class B>
   void write_inline_map(V&& value, is_context auto&& ctx, B&& b, auto& ix)
   {
      if (!ensure_space(ctx, b, ix + 2 + write_padding_bytes)) [[unlikely]] {
         return;
      }
      dump('{', b, ix);

      bool first = true;
      for (auto&& [key, val] : value) {
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         // Dropped like a null struct field; see toml_value_is_null.
         if (toml_value_is_null(val)) {
            continue;
         }

         if (!first) {
            if (!ensure_space(ctx, b, ix + 2 + write_padding_bytes)) [[unlikely]] {
               return;
            }
            dump(", ", b, ix);
         }
         else {
            first = false;
         }

         write_toml_key(key, ctx, b, ix);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         if (!ensure_space(ctx, b, ix + 3 + write_padding_bytes)) [[unlikely]] {
            return;
         }
         dump(" = ", b, ix);

         write_inline_value<Options>(val, ctx, b, ix);
      }

      if (!ensure_space(ctx, b, ix + 1)) [[unlikely]] {
         return;
      }
      dump('}', b, ix);
   }

   template <auto Options, class V, class B>
   void write_inline_value(V&& val, is_context auto&& ctx, B&& b, auto& ix)
   {
      using val_t = std::remove_cvref_t<V>;
      // A struct field or map entry holding a null never reaches the null branches below; its
      // writer drops the entry whole, key and all (see toml_value_is_null). What does reach them
      // is a null with no key to drop: an array or tuple element, or a variant alternative.
      // Emitting nothing there corrupts the structure around the value: [1, , 3] parses
      // nowhere, and [1, ] parses everywhere as the one-element [1], silently losing an element.
      if constexpr (always_null_t<val_t>) {
         // The null alternative of a variant such as glz::generic: written as the "" placeholder
         // the std::nullptr_t writer documents, which keeps the element count and reads back
         // into glz::generic.
         to<TOML, std::nullptr_t>::template op<Options>(nullptr, ctx, b, ix);
      }
      else if constexpr (nullable_like<val_t>) {
         // bool / dereferencing access (raw pointers, smart pointers, std::optional, ...).
         if (val) {
            write_inline_value<Options>(*val, ctx, b, ix);
         }
         else {
            report_unrepresentable_toml_null(ctx);
         }
      }
      else if constexpr (nullable_value_t<val_t>) {
         // .has_value() / .value() access for optional-like types that don't
         // expose operator bool / operator*. Aligns with the broader null_t
         // coverage used at the struct field level.
         if (val.has_value()) {
            write_inline_value<Options>(val.value(), ctx, b, ix);
         }
         else {
            report_unrepresentable_toml_null(ctx);
         }
      }
      else if constexpr (is_variant<val_t>) {
         std::visit([&](auto&& alt) { write_inline_value<Options>(alt, ctx, b, ix); }, val);
      }
      else if constexpr (writable_map_t<val_t> || (toml_pair_range<val_t> && check_concatenate(Options))) {
         write_inline_map<Options>(std::forward<V>(val), ctx, b, ix);
      }
      else if constexpr (glaze_object_t<val_t> || reflectable<val_t>) {
         write_inline_object<Options, val_t>(std::forward<V>(val), ctx, b, ix);
      }
      else if constexpr (resolvable_write_wrapper<val_t>) {
         // A mimic glaze_value_t or glz::custom getter: unwrap to the value it serializes as so
         // a wrapped object/map/array stays inline here, rather than dispatching through its
         // multi-line writer and leaking `key = value` lines or `[table]` headers (issue #2595).
         unwrap_write_value(std::forward<V>(val), ctx,
                            [&](auto&& inner) { write_inline_value<Options>(inner, ctx, b, ix); });
      }
      else {
         // Arrays land here and dispatch into the array writer, which wraps `[...]`
         // and routes each element back through write_inline_value via write_element.
         to<TOML, val_t>::template op<Options>(std::forward<V>(val), ctx, b, ix);
      }
   }

   // Type trait to detect if a type is an array of objects (for array-of-tables)
   template <class T>
   constexpr bool is_array_of_objects_v = []() constexpr {
      if constexpr (writable_array_t<T> && !str_t<T>) {
         using element_t = range_value_t<T>;
         return glaze_object_t<element_t> || reflectable<element_t>;
      }
      return false;
   }();

   // Helper to check if inline_arrays option is set (works with both opts and toml_opts)
   template <auto Opts>
   constexpr bool use_inline_arrays()
   {
      if constexpr (requires { Opts.inline_arrays; }) {
         return Opts.inline_arrays;
      }
      return false;
   }

   // Forward declaration for recursive calls with path
   template <auto Options, class T, class V, class B>
   void write_toml_object_with_path(V&& value, is_context auto&& ctx, B&& b, auto& ix, std::string_view path_prefix);

   template <class T>
      requires(glaze_object_t<T> || reflectable<T>)
   struct to<TOML, T>
   {
      template <auto Options, class V, class B>
         requires(not std::is_pointer_v<std::remove_cvref_t<V>>)
      static void op(V&& value, is_context auto&& ctx, B&& b, auto& ix)
      {
         // Call the path-aware version with empty prefix for top-level
         write_toml_object_with_path<Options, T>(std::forward<V>(value), ctx, b, ix, "");
      }
   };

   // Implementation of path-aware TOML object writer
   template <auto Options, class T, class V, class B>
   void write_toml_object_with_path(V&& value, is_context auto&& ctx, B&& b, auto& ix, std::string_view path_prefix)
   {
      static constexpr auto N = reflect<T>::size;
      decltype(auto) t = [&]() -> decltype(auto) {
         if constexpr (reflectable<T>) {
            return to_tie(value);
         }
         else {
            return nullptr;
         }
      }();

      static constexpr auto padding = round_up_to_nearest_16(maximum_key_size<T> + write_padding_bytes);
      bool first = true;

      // Helper lambda to check if nullable field is null
      auto is_null_field = [&]<size_t I>() -> bool {
         using val_t = field_t<T, I>;
         if constexpr (null_t<val_t>) {
            if constexpr (always_null_t<val_t>) {
               return true;
            }
            else {
               decltype(auto) element = [&]() -> decltype(auto) {
                  if constexpr (reflectable<T>) {
                     return get<I>(t);
                  }
                  else {
                     return get<I>(reflect<T>::values);
                  }
               };

               if constexpr (nullable_wrapper<val_t>)
                  return !bool(element()(value).val);
               else
                  return toml_value_is_null(get_member(value, element()));
            }
         }
         else if constexpr (custom_getter_returns_nullable<val_t>()) {
            // A glz::custom getter yielding a null optional has nothing to put to the right of
            // `=`, so the key is dropped exactly as a plain nullable field would be.
            return is_custom_field_null<T, I>(value, t, ctx);
         }
         else if constexpr (toml_may_hold_null_v<val_t>) {
            // A variant or glz::generic field holding null; see toml_value_is_null.
            if constexpr (reflectable<T>) {
               return toml_value_is_null(get_member(value, get<I>(t)));
            }
            else {
               return toml_value_is_null(get_member(value, get<I>(reflect<T>::values)));
            }
         }
         else { // else used to fix MSVC unreachable code warning
            return false;
         }
      };

      // Helper lambda to write a key-value pair where the value sits at the right
      // of `=` and therefore must be inline TOML. Routing through write_inline_value
      // covers the cases where the field type is itself a wrapper (optional, variant)
      // around a struct or map; without this, those wrappers would dispatch through
      // their multi-line writers and emit content invalid in value position.
      auto write_scalar_field = [&]<size_t I>() {
         if (!ensure_space(ctx, b, ix + padding)) [[unlikely]] {
            return;
         }

         if (!first) {
            std::memcpy(&b[ix], "\n", 1);
            ++ix;
         }
         else {
            first = false;
         }
         static constexpr auto key = glz::get<I>(reflect<T>::keys);
         static constexpr bool is_bare = toml_key_is_bare(key);
         write_toml_struct_key<is_bare>(key, ctx, b, ix);
         if constexpr (!is_bare) {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
         }

         std::memcpy(&b[ix], " = ", 3);
         ix += 3;

         if constexpr (reflectable<T>) {
            write_inline_value<Options>(get_member(value, get<I>(t)), ctx, b, ix);
         }
         else {
            write_inline_value<Options>(get_member(value, get<I>(reflect<T>::values)), ctx, b, ix);
         }
      };

      // Helper lambda to write an empty array of tables in Pass 1 so it stays inside the
      // current table instead of landing inside a preceding [table] or [[array]] section.
      auto write_empty_array_field = [&]<size_t I>() {
         if (!ensure_space(ctx, b, ix + padding + 5)) [[unlikely]] {
            return;
         }

         if (!first) {
            std::memcpy(&b[ix], "\n", 1);
            ++ix;
         }
         else {
            first = false;
         }
         static constexpr auto key = glz::get<I>(reflect<T>::keys);
         static constexpr bool is_bare = toml_key_is_bare(key);
         write_toml_struct_key<is_bare>(key, ctx, b, ix);
         if constexpr (!is_bare) {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
         }
         std::memcpy(&b[ix], " = []", 5);
         ix += 5;
      };

      // Helper lambda to write a map field as an inline table: key = {subkey = value, ...}
      // TOML spec does not allow multi-line key = value pairs as a value, so a map field
      // appearing inside a struct must be serialized in inline form here.
      auto write_inline_map_field = [&]<size_t I>() {
         if (!ensure_space(ctx, b, ix + padding)) [[unlikely]] {
            return;
         }

         if (!first) {
            std::memcpy(&b[ix], "\n", 1);
            ++ix;
         }
         else {
            first = false;
         }
         static constexpr auto key = glz::get<I>(reflect<T>::keys);
         static constexpr bool is_bare = toml_key_is_bare(key);
         write_toml_struct_key<is_bare>(key, ctx, b, ix);
         if constexpr (!is_bare) {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
         }
         std::memcpy(&b[ix], " = ", 3);
         ix += 3;

         if constexpr (reflectable<T>) {
            write_inline_map<Options>(get_member(value, get<I>(t)), ctx, b, ix);
         }
         else {
            write_inline_map<Options>(get_member(value, get<I>(reflect<T>::values)), ctx, b, ix);
         }
      };

      // Helper lambda to write a nested table [table] - not used when inside array-of-tables context
      auto write_table_field = [&]<size_t I>() {
         static constexpr auto key = glz::get<I>(reflect<T>::keys);

         // Build new path prefix for header and nested content, quoting non-bare keys
         std::string new_prefix;
         if (path_prefix.empty()) {
            new_prefix.reserve(key.size());
         }
         else {
            new_prefix.reserve(path_prefix.size() + 1 + key.size());
            new_prefix.append(path_prefix.data(), path_prefix.size());
            new_prefix += '.';
         }
         append_toml_key(new_prefix, key, ctx);

         if (!ensure_space(ctx, b, ix + new_prefix.size() + 4 + write_padding_bytes)) [[unlikely]] {
            return;
         }

         if (!first) {
            std::memcpy(&b[ix], "\n", 1);
            ++ix;
         }
         else {
            first = false;
         }

         // Write [new_prefix]\n
         std::memcpy(&b[ix], "[", 1);
         ++ix;
         std::memcpy(&b[ix], new_prefix.data(), new_prefix.size());
         ix += new_prefix.size();
         std::memcpy(&b[ix], "]\n", 2);
         ix += 2;

         // Serialize the nested object with the new path, looking through any transparent write
         // wrapper (mimic glaze_value_t / glz::custom getter) so the unwrapped object is what
         // receives the [table] body rather than being mistaken for a scalar (issue #2595).
         auto&& member = [&]() -> decltype(auto) {
            if constexpr (reflectable<T>) {
               return get_member(value, get<I>(t));
            }
            else {
               return get_member(value, get<I>(reflect<T>::values));
            }
         }();
         unwrap_write_value(member, ctx, [&](auto&& inner) {
            write_toml_object_with_path<Options, std::remove_cvref_t<decltype(inner)>>(inner, ctx, b, ix, new_prefix);
         });
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         // Add an extra newline to separate this table section from following keys.
         if (!ensure_space(ctx, b, ix + 1)) [[unlikely]] {
            return;
         }
         std::memcpy(&b[ix], "\n", 1);
         ++ix;
      };

      // Helper lambda to write an array of tables [[array]]
      auto write_array_of_tables_field = [&]<size_t I>() {
         using val_t = field_t<T, I>;
         using element_t = range_value_t<val_t>;

         decltype(auto) arr = [&]() -> decltype(auto) {
            if constexpr (reflectable<T>) {
               return get_member(value, get<I>(t));
            }
            else {
               return get_member(value, get<I>(reflect<T>::values));
            }
         }();

         if (empty_range(arr)) {
            // Already written as `key = []` in Pass 1.
            return;
         }

         static constexpr auto key = glz::get<I>(reflect<T>::keys);

         // Build the full path for array-of-tables header, quoting non-bare keys
         std::string full_path;
         if (path_prefix.empty()) {
            full_path.reserve(key.size());
         }
         else {
            full_path.reserve(path_prefix.size() + 1 + key.size());
            full_path.append(path_prefix.data(), path_prefix.size());
            full_path += '.';
         }
         append_toml_key(full_path, key, ctx);

         for (auto&& element : arr) {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }

            if (!ensure_space(ctx, b, ix + full_path.size() + 6 + write_padding_bytes)) [[unlikely]] {
               return;
            }

            if (!first) {
               std::memcpy(&b[ix], "\n", 1);
               ++ix;
            }
            else {
               first = false;
            }

            // Write [[full_path]]
            std::memcpy(&b[ix], "[[", 2);
            ix += 2;
            std::memcpy(&b[ix], full_path.data(), full_path.size());
            ix += full_path.size();
            std::memcpy(&b[ix], "]]\n", 3);
            ix += 3;

            // Serialize the element with the full_path as prefix for nested arrays
            write_toml_object_with_path<Options, element_t>(element, ctx, b, ix, full_path);
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }

            // Add newline after element
            if (!ensure_space(ctx, b, ix + 1)) [[unlikely]] {
               return;
            }
            std::memcpy(&b[ix], "\n", 1);
            ++ix;
         }
      };

      // Check if inline_arrays mode is enabled
      constexpr bool inline_mode = use_inline_arrays<Options>();

      // PASS 1: Write all scalar fields first (TOML spec conformance)
      // In inline_mode, arrays of objects are treated as scalars (written inline).
      // Empty arrays of objects are also written here as `key = []` so they stay in
      // the current table rather than falling under a preceding [table] header.
      for_each<N>([&]<size_t I>() {
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         using val_t = field_t<T, I>;

         if constexpr (!skipped_on_write<Options, T, I>) {
            if (skipped_by_skip_if<T, I>(value, t)) {
               return;
            }

            // Skip null fields
            if (is_null_field.template operator()<I>()) {
               return;
            }

            // Only process scalar fields in this pass (not objects or arrays of objects).
            // is_object looks through transparent write wrappers (mimic glaze_value_t /
            // glz::custom getters) so a wrapped object is laid out as a [table] rather than
            // emitting malformed multi-line `key = value` content in value position (issue
            // #2595). Arrays and maps stay classified by the wrapper type so a wrapped sequence
            // or map falls into the scalar path, where write_inline_value unwraps it into a
            // valid inline array / inline table that also round-trips through the reader (the
            // TOML reader cannot feed a [[array]] header into a glz::custom setter).
            // Exception: in inline_mode, arrays of objects are written as inline arrays.
            // Map fields are written as inline tables here so multi-line key = value
            // pairs do not leak out as the value of a struct field.
            constexpr bool is_object =
               glaze_object_t<resolve_write_type_t<val_t>> || reflectable<resolve_write_type_t<val_t>>;
            constexpr bool is_map = writable_map_t<val_t>;
            constexpr bool is_aot = !is_object && !is_map && is_array_of_objects_v<val_t> && !inline_mode;
            constexpr bool is_scalar = !is_object && !is_map && !is_aot;
            if constexpr (is_map) {
               write_inline_map_field.template operator()<I>();
            }
            else if constexpr (is_scalar) {
               write_scalar_field.template operator()<I>();
            }
            else if constexpr (is_aot) {
               decltype(auto) arr = [&]() -> decltype(auto) {
                  if constexpr (reflectable<T>) {
                     return get_member(value, get<I>(t));
                  }
                  else {
                     return get_member(value, get<I>(reflect<T>::values));
                  }
               }();
               if (empty_range(arr)) {
                  write_empty_array_field.template operator()<I>();
               }
            }
         }
      });

      // PASS 2: Write nested tables [table] and arrays of tables [[array]]
      // In inline_mode, arrays of objects are skipped here (already written in pass 1)
      for_each<N>([&]<size_t I>() {
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         using val_t = field_t<T, I>;

         if constexpr (!skipped_on_write<Options, T, I>) {
            if (skipped_by_skip_if<T, I>(value, t)) {
               return;
            }

            // Skip null fields
            if (is_null_field.template operator()<I>()) {
               return;
            }

            // Process nested objects and arrays of objects. is_object looks through transparent
            // write wrappers so a wrapped object gets a [table] body (issue #2595); arrays-of-
            // objects stay classified by the wrapper type and are handled inline in pass 1 when
            // wrapped (see the pass 1 note above).
            if constexpr (glaze_object_t<resolve_write_type_t<val_t>> || reflectable<resolve_write_type_t<val_t>>) {
               write_table_field.template operator()<I>();
            }
            else if constexpr (is_array_of_objects_v<val_t> && !inline_mode) {
               write_array_of_tables_field.template operator()<I>();
            }
         }
      });
   }

   template <class T>
      requires(writable_array_t<T> || writable_map_t<T>)
   struct to<TOML, T>
   {
      static constexpr bool map_like_array = toml_pair_range<T>;

      // Array elements always sit inside `[ ... ]`, which only admits inline TOML.
      // Routing through write_inline_value forces nested structs, maps, arrays, and
      // variants to stay inline, regardless of the document-level inline_arrays
      // setting; without this, an object or map element would dispatch to its
      // multi-line writer and emit content the array bracket cannot contain.
      template <auto Opts, class V, class B>
      static void write_element(V&& element, is_context auto&& ctx, B&& b, auto& ix)
      {
         write_inline_value<Opts>(std::forward<V>(element), ctx, b, ix);
      }

      // --- Array-like container writer ---
      template <auto Opts, class B>
         requires(writable_array_t<T> && (map_like_array ? check_concatenate(Opts) == false : true))
      static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix)
      {
         if (empty_range(value)) {
            if (!ensure_space(ctx, b, ix + 2 + write_padding_bytes)) [[unlikely]] {
               return;
            }
            dump("[]", b, ix);
         }
         else {
            if constexpr (has_size<T>) {
               const auto n = value.size();
               // Use 2 bytes per separator (", ")
               static constexpr auto comma_padding = 2;
               if (!ensure_space(ctx, b, ix + n * comma_padding + write_padding_bytes)) [[unlikely]] {
                  return;
               }
               std::memcpy(&b[ix], "[", 1);
               ++ix;
               auto it = std::begin(value);
               write_element<Opts>(*it, ctx, b, ix);
               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }
               ++it;
               for (const auto fin = std::end(value); it != fin; ++it) {
                  write_array_entry_separator<Opts>(ctx, b, ix);
                  if (bool(ctx.error)) [[unlikely]] {
                     return;
                  }
                  write_element<Opts>(*it, ctx, b, ix);
                  if (bool(ctx.error)) [[unlikely]] {
                     return;
                  }
               }
               if (!ensure_space(ctx, b, ix + 1)) [[unlikely]] {
                  return;
               }
               std::memcpy(&b[ix], "]", 1);
               ++ix;
            }
            else {
               if (!ensure_space(ctx, b, ix + write_padding_bytes)) [[unlikely]] {
                  return;
               }
               std::memcpy(&b[ix], "[", 1);
               ++ix;
               auto it = std::begin(value);
               write_element<Opts>(*it, ctx, b, ix);
               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }
               ++it;
               for (const auto fin = std::end(value); it != fin; ++it) {
                  write_array_entry_separator<Opts>(ctx, b, ix);
                  if (bool(ctx.error)) [[unlikely]] {
                     return;
                  }
                  write_element<Opts>(*it, ctx, b, ix);
                  if (bool(ctx.error)) [[unlikely]] {
                     return;
                  }
               }
               if (!ensure_space(ctx, b, ix + 1)) [[unlikely]] {
                  return;
               }
               dump(']', b, ix);
            }
         }
      }

      // --- Map-like container writer ---
      template <auto Opts, class B>
         requires(writable_map_t<T> || (map_like_array && check_concatenate(Opts) == true))
      static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix)
      {
         bool first = true;
         for (auto&& [key, val] : value) {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            // Dropped like a null struct field; see toml_value_is_null.
            if (toml_value_is_null(val)) {
               continue;
            }
            if (!first) {
               write_object_entry_separator<Opts>(ctx, b, ix);
               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }
            }
            else {
               first = false;
            }
            // Write the key, quoting it when it is not a valid TOML bare key.
            write_toml_key(key, ctx, b, ix);
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            if (!ensure_space(ctx, b, ix + 3 + write_padding_bytes)) [[unlikely]] {
               return;
            }
            std::memcpy(&b[ix], " = ", 3);
            ix += 3;

            // The map writer emits each entry as a top-level `key = value` line,
            // so the value occupies the same position as a struct field's value:
            // it must be inline TOML. write_inline_value enforces that for maps,
            // structs, arrays, variants, and nullables.
            write_inline_value<Opts>(val, ctx, b, ix);
         }
      }
   };

   // (The remainder of the code – for C arrays, tuples, includers, etc. – is unchanged.)
   template <nullable_t T>
      requires(std::is_array_v<T>)
   struct to<TOML, T>
   {
      template <auto Opts, class V, size_t N, class... Args>
      static void op(const V (&value)[N], is_context auto&& ctx, Args&&... args)
      {
         serialize<TOML>::op<Opts>(std::span{value, N}, ctx, std::forward<Args>(args)...);
      }
   };

   template <class T>
      requires glaze_array_t<T> || tuple_t<std::decay_t<T>> || is_std_tuple<T>
   struct to<TOML, T>
   {
      template <auto Opts, class B>
      static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix)
      {
         static constexpr auto N = []() constexpr {
            if constexpr (glaze_array_t<std::decay_t<T>>) {
               return glz::tuple_size_v<meta_t<std::decay_t<T>>>;
            }
            else {
               return glz::tuple_size_v<std::decay_t<T>>;
            }
         }();

         if (!ensure_space(ctx, b, ix + 2 + write_padding_bytes)) [[unlikely]] {
            return;
         }
         dump('[', b, ix);
         using V = std::decay_t<T>;
         // Tuple/glaze_array elements live inside `[ ... ]` and so must be inline
         // TOML, exactly like the array-of-elements case above. Routing through
         // write_inline_value keeps struct/map/optional/variant elements legal.
         for_each<N>([&]<size_t I>() {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            if constexpr (glaze_array_t<V>) {
               write_inline_value<Opts>(get_member(value, glz::get<I>(meta_v<T>)), ctx, b, ix);
            }
            else if constexpr (is_std_tuple<T>) {
               write_inline_value<Opts>(std::get<I>(value), ctx, b, ix);
            }
            else {
               write_inline_value<Opts>(glz::get<I>(value), ctx, b, ix);
            }
            constexpr bool needs_comma = I < N - 1;
            if constexpr (needs_comma) {
               write_array_entry_separator<Opts>(ctx, b, ix);
            }
         });
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         if (!ensure_space(ctx, b, ix + 1)) [[unlikely]] {
            return;
         }
         dump(']', b, ix);
      }
   };

   template <is_includer T>
   struct to<TOML, T>
   {
      template <auto Opts, class B>
      static void op(auto&&, is_context auto&& ctx, B&& b, auto& ix)
      {
         if (!ensure_space(ctx, b, ix + 2 + write_padding_bytes)) [[unlikely]] {
            return;
         }
         dump<R"("")">(b, ix); // dump an empty string
      }
   };

   // Variant support for TOML
   // Serializes the active variant alternative using the appropriate TOML type
   template <is_variant T>
      requires(not custom_write<T>)
   struct to<TOML, T>
   {
      template <auto Opts, class B>
      static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix)
      {
         std::visit(
            [&](auto&& val) {
               using V = std::decay_t<decltype(val)>;
               to<TOML, V>::template op<Opts>(val, ctx, b, ix);
            },
            value);
      }
   };

   template <write_supported<TOML> T, output_buffer Buffer>
   [[nodiscard]] error_ctx write_toml(T&& value, Buffer&& buffer)
   {
      return write<opts{.format = TOML}>(std::forward<T>(value), std::forward<Buffer>(buffer));
   }

   template <write_supported<TOML> T, raw_buffer Buffer>
   [[nodiscard]] glz::expected<size_t, error_ctx> write_toml(T&& value, Buffer&& buffer)
   {
      // Unpack explicitly: converting error_ctx to expected<size_t> goes through operator bool, which reports
      // a failed write as success.
      const auto ec = write<opts{.format = TOML}>(std::forward<T>(value), std::forward<Buffer>(buffer));
      if (bool(ec)) [[unlikely]] {
         return glz::unexpected(ec);
      }
      return ec.count;
   }

   template <write_supported<TOML> T>
   [[nodiscard]] glz::expected<std::string, error_ctx> write_toml(T&& value)
   {
      return write<opts{.format = TOML}>(std::forward<T>(value));
   }

   template <auto Opts = opts{.format = TOML}, write_supported<TOML> T>
   [[nodiscard]] error_ctx write_file_toml(T&& value, const sv file_name, auto&& buffer)
   {
      const auto ec = write<set_toml<Opts>()>(std::forward<T>(value), buffer);
      if (bool(ec)) [[unlikely]] {
         return ec;
      }
      const auto file_ec = buffer_to_file(buffer, file_name);
      if (bool(file_ec)) [[unlikely]] {
         return {0, file_ec};
      }
      return {buffer.size(), error_code::none};
   }
}
