// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <algorithm>
#include <chrono>
#include <limits>
#include <utility>

#include "glaze/core/buffer_traits.hpp"
#include "glaze/core/chrono.hpp"
#include "glaze/core/opts.hpp"
#include "glaze/core/reflect.hpp"
#include "glaze/core/seek.hpp"
#include "glaze/core/to.hpp"
#include "glaze/core/write.hpp"
#include "glaze/json/generic_fwd.hpp"
#include "glaze/msgpack/common.hpp"
#include "glaze/util/dump.hpp"
#include "glaze/util/for_each.hpp"
#include "glaze/util/string_literal.hpp"
#include "glaze/util/variant.hpp"

namespace glz::msgpack::detail
{
   template <class B>
   GLZ_ALWAYS_INLINE void write_nil(B& b, size_t& ix) noexcept(not vector_like<B>)
   {
      dump(std::byte{nil}, b, ix);
   }

   template <class B>
   GLZ_ALWAYS_INLINE bool write_nil(is_context auto& ctx, B& b, size_t& ix)
   {
      if (!ensure_space(ctx, b, ix + 1 + write_padding_bytes)) [[unlikely]] {
         return false;
      }
      dump(std::byte{nil}, b, ix);
      return true;
   }

   template <class B>
   GLZ_ALWAYS_INLINE void write_bool(const bool value, B& b, size_t& ix) noexcept(not vector_like<B>)
   {
      dump(std::byte{static_cast<uint8_t>(value ? bool_true : bool_false)}, b, ix);
   }

   template <class B>
   GLZ_ALWAYS_INLINE bool write_bool(is_context auto& ctx, const bool value, B& b, size_t& ix)
   {
      if (!ensure_space(ctx, b, ix + 1 + write_padding_bytes)) [[unlikely]] {
         return false;
      }
      dump(std::byte{static_cast<uint8_t>(value ? bool_true : bool_false)}, b, ix);
      return true;
   }

   template <class B>
   GLZ_ALWAYS_INLINE void write_unsigned(uint64_t value, B& b, size_t& ix) noexcept(not vector_like<B>)
   {
      if (value <= 0x7F) {
         dump(std::byte{static_cast<uint8_t>(value)}, b, ix);
      }
      else if (value <= (std::numeric_limits<uint8_t>::max)()) {
         dump(std::byte{uint8}, b, ix);
         dump_uint8(static_cast<uint8_t>(value), b, ix);
      }
      else if (value <= (std::numeric_limits<uint16_t>::max)()) {
         dump(std::byte{uint16}, b, ix);
         dump_uint16(static_cast<uint16_t>(value), b, ix);
      }
      else if (value <= (std::numeric_limits<uint32_t>::max)()) {
         dump(std::byte{uint32}, b, ix);
         dump_uint32(static_cast<uint32_t>(value), b, ix);
      }
      else {
         dump(std::byte{uint64}, b, ix);
         dump_uint64(value, b, ix);
      }
   }

   template <class B>
   GLZ_ALWAYS_INLINE bool write_unsigned(is_context auto& ctx, uint64_t value, B& b, size_t& ix)
   {
      // Max size is 9 bytes (1 byte type + 8 bytes value)
      if (!ensure_space(ctx, b, ix + 9 + write_padding_bytes)) [[unlikely]] {
         return false;
      }
      if (value <= 0x7F) {
         dump(std::byte{static_cast<uint8_t>(value)}, b, ix);
      }
      else if (value <= (std::numeric_limits<uint8_t>::max)()) {
         dump(std::byte{uint8}, b, ix);
         dump_uint8(static_cast<uint8_t>(value), b, ix);
      }
      else if (value <= (std::numeric_limits<uint16_t>::max)()) {
         dump(std::byte{uint16}, b, ix);
         dump_uint16(static_cast<uint16_t>(value), b, ix);
      }
      else if (value <= (std::numeric_limits<uint32_t>::max)()) {
         dump(std::byte{uint32}, b, ix);
         dump_uint32(static_cast<uint32_t>(value), b, ix);
      }
      else {
         dump(std::byte{uint64}, b, ix);
         dump_uint64(value, b, ix);
      }
      return true;
   }

   template <class B>
   GLZ_ALWAYS_INLINE void write_signed(int64_t value, B& b, size_t& ix) noexcept(not vector_like<B>)
   {
      if (value >= -32 && value <= 127) {
         dump(std::byte{static_cast<uint8_t>(value)}, b, ix);
      }
      else if (value >= (std::numeric_limits<int8_t>::min)() && value <= (std::numeric_limits<int8_t>::max)()) {
         dump(std::byte{int8}, b, ix);
         dump_uint8(static_cast<uint8_t>(value), b, ix);
      }
      else if (value >= (std::numeric_limits<int16_t>::min)() && value <= (std::numeric_limits<int16_t>::max)()) {
         dump(std::byte{int16}, b, ix);
         dump_uint16(static_cast<uint16_t>(value), b, ix);
      }
      else if (value >= (std::numeric_limits<int32_t>::min)() && value <= (std::numeric_limits<int32_t>::max)()) {
         dump(std::byte{int32}, b, ix);
         dump_uint32(static_cast<uint32_t>(value), b, ix);
      }
      else {
         dump(std::byte{int64}, b, ix);
         dump_uint64(static_cast<uint64_t>(value), b, ix);
      }
   }

   template <class B>
   GLZ_ALWAYS_INLINE bool write_signed(is_context auto& ctx, int64_t value, B& b, size_t& ix)
   {
      // Max size is 9 bytes (1 byte type + 8 bytes value)
      if (!ensure_space(ctx, b, ix + 9 + write_padding_bytes)) [[unlikely]] {
         return false;
      }
      if (value >= -32 && value <= 127) {
         dump(std::byte{static_cast<uint8_t>(value)}, b, ix);
      }
      else if (value >= (std::numeric_limits<int8_t>::min)() && value <= (std::numeric_limits<int8_t>::max)()) {
         dump(std::byte{int8}, b, ix);
         dump_uint8(static_cast<uint8_t>(value), b, ix);
      }
      else if (value >= (std::numeric_limits<int16_t>::min)() && value <= (std::numeric_limits<int16_t>::max)()) {
         dump(std::byte{int16}, b, ix);
         dump_uint16(static_cast<uint16_t>(value), b, ix);
      }
      else if (value >= (std::numeric_limits<int32_t>::min)() && value <= (std::numeric_limits<int32_t>::max)()) {
         dump(std::byte{int32}, b, ix);
         dump_uint32(static_cast<uint32_t>(value), b, ix);
      }
      else {
         dump(std::byte{int64}, b, ix);
         dump_uint64(static_cast<uint64_t>(value), b, ix);
      }
      return true;
   }

   template <class B>
   GLZ_ALWAYS_INLINE void write_floating(const auto value, B& b, size_t& ix) noexcept(not vector_like<B>)
   {
      using T = std::decay_t<decltype(value)>;
      if constexpr (sizeof(T) <= sizeof(float)) {
         dump(std::byte{float32}, b, ix);
         dump_float32(static_cast<float>(value), b, ix);
      }
      else {
         dump(std::byte{float64}, b, ix);
         dump_float64(static_cast<double>(value), b, ix);
      }
   }

   template <class B>
   GLZ_ALWAYS_INLINE bool write_floating(is_context auto& ctx, const auto value, B& b, size_t& ix)
   {
      using T = std::decay_t<decltype(value)>;
      // Max size is 9 bytes (1 byte type + 8 bytes value)
      if (!ensure_space(ctx, b, ix + 9 + write_padding_bytes)) [[unlikely]] {
         return false;
      }
      if constexpr (sizeof(T) <= sizeof(float)) {
         dump(std::byte{float32}, b, ix);
         dump_float32(static_cast<float>(value), b, ix);
      }
      else {
         dump(std::byte{float64}, b, ix);
         dump_float64(static_cast<double>(value), b, ix);
      }
      return true;
   }

   template <class B>
   GLZ_ALWAYS_INLINE void write_str_header(size_t size, B& b, size_t& ix) noexcept(not vector_like<B>)
   {
      if (size <= 31) {
         dump(std::byte{static_cast<uint8_t>(fixstr_bits | size)}, b, ix);
      }
      else if (size <= (std::numeric_limits<uint8_t>::max)()) {
         dump(std::byte{str8}, b, ix);
         dump_uint8(static_cast<uint8_t>(size), b, ix);
      }
      else if (size <= (std::numeric_limits<uint16_t>::max)()) {
         dump(std::byte{str16}, b, ix);
         dump_uint16(static_cast<uint16_t>(size), b, ix);
      }
      else {
         dump(std::byte{str32}, b, ix);
         dump_uint32(static_cast<uint32_t>(size), b, ix);
      }
   }

   template <class B>
   GLZ_ALWAYS_INLINE bool write_str_header(is_context auto& ctx, size_t size, B& b, size_t& ix)
   {
      // Max header size is 5 bytes (1 byte type + 4 bytes length)
      if (!ensure_space(ctx, b, ix + 5 + write_padding_bytes)) [[unlikely]] {
         return false;
      }
      if (size <= 31) {
         dump(std::byte{static_cast<uint8_t>(fixstr_bits | size)}, b, ix);
      }
      else if (size <= (std::numeric_limits<uint8_t>::max)()) {
         dump(std::byte{str8}, b, ix);
         dump_uint8(static_cast<uint8_t>(size), b, ix);
      }
      else if (size <= (std::numeric_limits<uint16_t>::max)()) {
         dump(std::byte{str16}, b, ix);
         dump_uint16(static_cast<uint16_t>(size), b, ix);
      }
      else {
         dump(std::byte{str32}, b, ix);
         dump_uint32(static_cast<uint32_t>(size), b, ix);
      }
      return true;
   }

   template <class B>
   GLZ_ALWAYS_INLINE void write_array_header(size_t size, B& b, size_t& ix) noexcept(not vector_like<B>)
   {
      if (size <= 15) {
         dump(std::byte{static_cast<uint8_t>(fixarray_bits | size)}, b, ix);
      }
      else if (size <= (std::numeric_limits<uint16_t>::max)()) {
         dump(std::byte{array16}, b, ix);
         dump_uint16(static_cast<uint16_t>(size), b, ix);
      }
      else {
         dump(std::byte{array32}, b, ix);
         dump_uint32(static_cast<uint32_t>(size), b, ix);
      }
   }

   template <class B>
   GLZ_ALWAYS_INLINE bool write_array_header(is_context auto& ctx, size_t size, B& b, size_t& ix)
   {
      // Max header size is 5 bytes (1 byte type + 4 bytes length)
      if (!ensure_space(ctx, b, ix + 5 + write_padding_bytes)) [[unlikely]] {
         return false;
      }
      if (size <= 15) {
         dump(std::byte{static_cast<uint8_t>(fixarray_bits | size)}, b, ix);
      }
      else if (size <= (std::numeric_limits<uint16_t>::max)()) {
         dump(std::byte{array16}, b, ix);
         dump_uint16(static_cast<uint16_t>(size), b, ix);
      }
      else {
         dump(std::byte{array32}, b, ix);
         dump_uint32(static_cast<uint32_t>(size), b, ix);
      }
      return true;
   }

   template <class B>
   GLZ_ALWAYS_INLINE void write_map_header(size_t size, B& b, size_t& ix) noexcept(not vector_like<B>)
   {
      if (size <= 15) {
         dump(std::byte{static_cast<uint8_t>(fixmap_bits | size)}, b, ix);
      }
      else if (size <= (std::numeric_limits<uint16_t>::max)()) {
         dump(std::byte{map16}, b, ix);
         dump_uint16(static_cast<uint16_t>(size), b, ix);
      }
      else {
         dump(std::byte{map32}, b, ix);
         dump_uint32(static_cast<uint32_t>(size), b, ix);
      }
   }

   template <class B>
   GLZ_ALWAYS_INLINE bool write_map_header(is_context auto& ctx, size_t size, B& b, size_t& ix)
   {
      // Max header size is 5 bytes (1 byte type + 4 bytes length)
      if (!ensure_space(ctx, b, ix + 5 + write_padding_bytes)) [[unlikely]] {
         return false;
      }
      if (size <= 15) {
         dump(std::byte{static_cast<uint8_t>(fixmap_bits | size)}, b, ix);
      }
      else if (size <= (std::numeric_limits<uint16_t>::max)()) {
         dump(std::byte{map16}, b, ix);
         dump_uint16(static_cast<uint16_t>(size), b, ix);
      }
      else {
         dump(std::byte{map32}, b, ix);
         dump_uint32(static_cast<uint32_t>(size), b, ix);
      }
      return true;
   }

   template <class B>
   GLZ_ALWAYS_INLINE void write_binary_header(size_t size, B& b, size_t& ix) noexcept(not vector_like<B>)
   {
      if (size <= (std::numeric_limits<uint8_t>::max)()) {
         dump(std::byte{bin8}, b, ix);
         dump_uint8(static_cast<uint8_t>(size), b, ix);
      }
      else if (size <= (std::numeric_limits<uint16_t>::max)()) {
         dump(std::byte{bin16}, b, ix);
         dump_uint16(static_cast<uint16_t>(size), b, ix);
      }
      else {
         dump(std::byte{bin32}, b, ix);
         dump_uint32(static_cast<uint32_t>(size), b, ix);
      }
   }

   template <class B>
   GLZ_ALWAYS_INLINE bool write_binary_header(is_context auto& ctx, size_t size, B& b, size_t& ix)
   {
      // Max header size is 5 bytes (1 byte type + 4 bytes length)
      if (!ensure_space(ctx, b, ix + 5 + write_padding_bytes)) [[unlikely]] {
         return false;
      }
      if (size <= (std::numeric_limits<uint8_t>::max)()) {
         dump(std::byte{bin8}, b, ix);
         dump_uint8(static_cast<uint8_t>(size), b, ix);
      }
      else if (size <= (std::numeric_limits<uint16_t>::max)()) {
         dump(std::byte{bin16}, b, ix);
         dump_uint16(static_cast<uint16_t>(size), b, ix);
      }
      else {
         dump(std::byte{bin32}, b, ix);
         dump_uint32(static_cast<uint32_t>(size), b, ix);
      }
      return true;
   }

   template <class B>
   GLZ_ALWAYS_INLINE bool dump_raw_bytes(is_context auto& ctx, const char* data, size_t size, B& b,
                                         size_t& ix) noexcept(not vector_like<B>)
   {
      if (size == 0) {
         return true;
      }
      if (!ensure_space(ctx, b, ix + size + write_padding_bytes)) [[unlikely]] {
         return false;
      }
      std::memcpy(&b[ix], data, size);
      ix += size;
      return true;
   }

}

namespace glz
{
   template <>
   struct serialize<MSGPACK>
   {
      template <auto Opts, class T, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(T&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         to<MSGPACK, std::remove_cvref_t<T>>::template op<Opts>(std::forward<T>(value), std::forward<Ctx>(ctx),
                                                                std::forward<B>(b), std::forward<IX>(ix));
      }
   };

   template <auto& Partial, auto Opts, class T, class Ctx, class B, class IX>
   concept write_msgpack_partial_invocable = requires(T&& value, Ctx&& ctx, B&& b, IX&& ix) {
      to_partial<MSGPACK, std::remove_cvref_t<T>>::template op<Partial, Opts>(
         std::forward<T>(value), std::forward<Ctx>(ctx), std::forward<B>(b), std::forward<IX>(ix));
   };

   template <>
   struct serialize_partial<MSGPACK>
   {
      template <auto& Partial, auto Opts, class T, is_context Ctx, class B, class IX>
      static void op(T&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         if constexpr (std::count(Partial.begin(), Partial.end(), "") > 0) {
            serialize<MSGPACK>::op<Opts>(std::forward<T>(value), std::forward<Ctx>(ctx), std::forward<B>(b),
                                         std::forward<IX>(ix));
         }
         else if constexpr (write_msgpack_partial_invocable<Partial, Opts, T, Ctx, B, IX>) {
            to_partial<MSGPACK, std::remove_cvref_t<T>>::template op<Partial, Opts>(
               std::forward<T>(value), std::forward<Ctx>(ctx), std::forward<B>(b), std::forward<IX>(ix));
         }
         else {
            static_assert(false_v<T>, "Glaze metadata is probably needed for your type");
         }
      }
   };

   template <class T>
      requires(glaze_value_t<T> && !custom_write<T>)
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         using V = std::remove_cvref_t<decltype(get_member(std::declval<Value>(), meta_wrapper_v<T>))>;
         to<MSGPACK, V>::template op<Opts>(get_member(std::forward<Value>(value), meta_wrapper_v<T>),
                                           std::forward<Ctx>(ctx), std::forward<B>(b), std::forward<IX>(ix));
      }
   };

   template <always_null_t T>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(auto&&, is_context auto&& ctx, B&& b, IX&& ix)
      {
         if (!msgpack::detail::write_nil(ctx, b, ix)) [[unlikely]] {
            return;
         }
      }
   };

   template <nullable_like T>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         if (!value) {
            if (!msgpack::detail::write_nil(ctx, b, ix)) [[unlikely]] {
               return;
            }
            return;
         }
         serialize<MSGPACK>::op<Opts>(*value, ctx, b, ix);
      }
   };

   template <class T>
      requires(nullable_value_t<T> && !nullable_like<T>)
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         if (!value.has_value()) {
            if (!msgpack::detail::write_nil(ctx, b, ix)) [[unlikely]] {
               return;
            }
            return;
         }
         serialize<MSGPACK>::op<Opts>(value.value(), ctx, b, ix);
      }
   };

   template <nullable_wrapper T>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         if (!value.val) {
            if (!msgpack::detail::write_nil(ctx, b, ix)) [[unlikely]] {
               return;
            }
            return;
         }
         serialize<MSGPACK>::op<Opts>(*value.val, ctx, b, ix);
      }
   };

   template <boolean_like T>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(const bool value, is_context auto&& ctx, B&& b, IX&& ix)
      {
         if (!msgpack::detail::write_bool(ctx, value, b, ix)) [[unlikely]] {
            return;
         }
      }
   };

   template <is_bitset T>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class B, class IX>
      static void op(auto&& value, is_context auto&& ctx, B&& b, IX&& ix)
      {
         const auto num_bytes = (value.size() + 7) / 8;
         std::vector<uint8_t> bytes(num_bytes);
         for (size_t byte_i{}, i{}; byte_i < num_bytes; ++byte_i) {
            for (size_t bit_i = 0; bit_i < 8 && i < value.size(); ++bit_i, ++i) {
               bytes[byte_i] |= uint8_t(value[i]) << uint8_t(bit_i);
            }
         }
         if (!msgpack::detail::write_binary_header(ctx, bytes.size(), b, ix)) [[unlikely]] {
            return;
         }
         msgpack::detail::dump_raw_bytes(ctx, reinterpret_cast<const char*>(bytes.data()), bytes.size(), b, ix);
      }
   };

   template <class T>
      requires(std::is_enum_v<T> && !glaze_enum_t<T> && !meta_keys<T> && !custom_write<T>)
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         using U = std::underlying_type_t<std::decay_t<T>>;
         to<MSGPACK, U>::template op<Opts>(static_cast<U>(value), ctx, b, ix);
      }
   };

   template <class T>
      requires((glaze_enum_t<T> || (meta_keys<T> && std::is_enum_v<T>)) && !custom_write<T>)
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         const sv str = get_enum_name(value);
         if (str.empty()) [[unlikely]] {
            // Not enumerated, so it could not be read back
            ctx.error = error_code::unexpected_enum;
            return;
         }
         if (!msgpack::detail::write_str_header(ctx, str.size(), b, ix)) [[unlikely]] {
            return;
         }
         msgpack::detail::dump_raw_bytes(ctx, str.data(), str.size(), b, ix);
      }
   };

   template <class T>
      requires(num_t<T> || char_t<T>)
   struct to<MSGPACK, T>
   {
      template <auto Opts, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(auto&& value, is_context auto&& ctx, B&& b, IX&& ix)
      {
         if constexpr (std::floating_point<std::remove_cvref_t<decltype(value)>>) {
            if (!msgpack::detail::write_floating(ctx, value, b, ix)) [[unlikely]] {
               return;
            }
         }
         else if constexpr (std::is_signed_v<std::remove_cvref_t<decltype(value)>>) {
            if (!msgpack::detail::write_signed(ctx, static_cast<int64_t>(value), b, ix)) [[unlikely]] {
               return;
            }
         }
         else {
            if (!msgpack::detail::write_unsigned(ctx, static_cast<uint64_t>(value), b, ix)) [[unlikely]] {
               return;
            }
         }
      }
   };

   // Every string-like type shares this one specialization, using the same idiom as BEVE and CBOR.
   // Splitting `string_t` and `static_string_t` out into their own specializations makes several
   // of them viable for the same type, which forces the compiler to partially order constrained
   // partial specializations. Normalizing these disjunction-heavy concepts for that subsumption
   // check is costly enough that clang 22 exhausts its stack on it (see issue #2742).
   template <str_t T>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         const sv str = str_view<T>(value);

         if (!msgpack::detail::write_str_header(ctx, str.size(), b, ix)) [[unlikely]] {
            return;
         }
         msgpack::detail::dump_raw_bytes(ctx, str.data(), str.size(), b, ix);
      }
   };

   // A struct is a keyed map: its member names are part of the data, as they are in JSON, CBOR, and
   // BEVE. A plain aggregate used to go through to_tie to the tuple writer instead, which spells it
   // as a positional array -- so the same struct was a map when it had a glz::meta and an array when
   // it did not, and an internally tagged variant over plain aggregates had no keys for its
   // discriminator to merge into. structs_as_arrays still selects the positional form, for both.
   template <class T>
      requires((glaze_object_t<T> || reflectable<T>) && !custom_write<T>)
   struct to<MSGPACK, T>
   {
      static constexpr auto N = reflect<T>::size;

      // A positional layout (structs_as_arrays) has no keys, so only a field's type can leave it out,
      // matching msgpack::detail::should_skip_field on the read side. meta<T>::skip names keys and
      // applies to the keyed layout.
      template <auto Opts, size_t I>
      static consteval bool should_skip_field()
      {
         if constexpr (check_structs_as_arrays(Opts)) {
            return always_skipped<field_t<T, I>>;
         }
         else {
            return skipped_on_write<Opts, T, I>;
         }
      }

      template <auto Opts>
      static consteval size_t count_members()
      {
         return []<size_t... I>(std::index_sequence<I...>) consteval {
            return (size_t{} + ... + (should_skip_field<Opts, I>() ? size_t{} : size_t{1}));
         }(std::make_index_sequence<N>{});
      }

      // Writes the members, with `prefix` emitted first so an internally tagged variant can splice its
      // discriminator into the same map. `Extra` is how many entries `prefix` adds to the header, so
      // the count stays a compile-time constant unless T has a skip_if.
      template <auto Opts, size_t Extra = 0, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void write_members(Value&& value, Ctx&& ctx, B&& b, IX&& ix, auto&& prefix)
      {
         [[maybe_unused]] decltype(auto) t = [&]() -> decltype(auto) {
            if constexpr (reflectable<T>) {
               return to_tie(value);
            }
            else {
               return nullptr;
            }
         }();

         // Only skip_if is decided per value here: this writer emits null and default members whatever
         // skip_null_members and skip_default_members say.
         size_t member_count = count_members<Opts>();
         if constexpr (meta_has_skip_if<T>) {
            for_each<N>([&]<size_t I>() {
               if constexpr (!should_skip_field<Opts, I>()) {
                  if (skipped_by_skip_if<T, I>(value, t)) {
                     --member_count;
                  }
               }
            });
         }

         if (!msgpack::detail::write_map_header(ctx, member_count + Extra, b, ix)) [[unlikely]] {
            return;
         }
         if constexpr (Extra) {
            prefix();
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
         }
         for_each<N>([&]<size_t I>() {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            if constexpr (!should_skip_field<Opts, I>()) {
               if (skipped_by_skip_if<T, I>(value, t)) {
                  return;
               }

               static constexpr sv key = reflect<T>::keys[I];
               if (!msgpack::detail::write_str_header(ctx, key.size(), b, ix)) [[unlikely]] {
                  return;
               }
               if (!msgpack::detail::dump_raw_bytes(ctx, key.data(), key.size(), b, ix)) [[unlikely]] {
                  return;
               }
               if constexpr (reflectable<T>) {
                  serialize<MSGPACK>::op<Opts>(get_member(value, get<I>(t)), ctx, b, ix);
               }
               else {
                  serialize<MSGPACK>::op<Opts>(get_member(value, get<I>(reflect<T>::values)), ctx, b, ix);
               }
               if constexpr (is_output_streaming<decltype(b)>) {
                  flush_buffer(b, ix);
               }
            }
         });
      }

      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         if constexpr (check_structs_as_arrays(Opts)) {
            [[maybe_unused]] decltype(auto) t = [&]() -> decltype(auto) {
               if constexpr (reflectable<T>) {
                  return to_tie(value);
               }
               else {
                  return nullptr;
               }
            }();

            if (!msgpack::detail::write_array_header(ctx, count_members<Opts>(), b, ix)) [[unlikely]] {
               return;
            }
            for_each<N>([&]<size_t I>() {
               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }
               if constexpr (!should_skip_field<Opts, I>()) {
                  if constexpr (reflectable<T>) {
                     serialize<MSGPACK>::op<Opts>(get_member(value, get<I>(t)), ctx, b, ix);
                  }
                  else {
                     serialize<MSGPACK>::op<Opts>(get_member(value, get<I>(reflect<T>::values)), ctx, b, ix);
                  }
                  if constexpr (is_output_streaming<decltype(b)>) {
                     flush_buffer(b, ix);
                  }
               }
            });
         }
         else {
            write_members<Opts>(std::forward<Value>(value), ctx, b, ix, [] {});
         }
      }
   };

   // A pair is a map with one entry, or with none when its value is a null that is skipped
   template <pair_t T>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         const auto& [k, v] = value;
         if (skip_member<Opts>(v)) {
            std::ignore = msgpack::detail::write_map_header(ctx, 0, b, ix);
            return;
         }
         if (!msgpack::detail::write_map_header(ctx, 1, b, ix)) [[unlikely]] {
            return;
         }
         serialize<MSGPACK>::op<Opts>(k, ctx, b, ix);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         serialize<MSGPACK>::op<Opts>(v, ctx, b, ix);
      }
   };

   namespace msgpack::detail
   {
      // Writes a map, or a range of pairs as if it were one.
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE void write_entries(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         using map_t = std::remove_cvref_t<Value>;
         using val_t = std::remove_cvref_t<glz::detail::iterator_second_type<map_t>>;
         constexpr bool may_skip = null_t<val_t> && Opts.skip_null_members;

         size_t count = value.size();
         if constexpr (may_skip) {
            count = 0;
            for (auto&& item : value) {
               if (!skip_member<Opts>(item.second)) ++count;
            }
         }

         if (!write_map_header(ctx, count, b, ix)) [[unlikely]] {
            return;
         }
         for (auto&& item : value) {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            if constexpr (may_skip) {
               if (skip_member<Opts>(item.second)) continue;
            }
            serialize<MSGPACK>::op<Opts>(item.first, ctx, b, ix);
            serialize<MSGPACK>::op<Opts>(item.second, ctx, b, ix);
            if constexpr (is_output_streaming<decltype(b)>) {
               flush_buffer(b, ix);
            }
         }
      }
   }

   template <writable_map_t T>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         msgpack::detail::write_entries<Opts>(value, ctx, b, ix);
      }
   };

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4702) // unreachable code from if constexpr
#endif
   template <writable_array_t T>
   struct to<MSGPACK, T>
   {
      // Pairs are written as one map, unless `concatenate` is off
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
         requires(pair_t<range_value_t<T>> && check_concatenate(Opts) == true)
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         msgpack::detail::write_entries<Opts>(value, ctx, b, ix);
      }

      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         if constexpr (msgpack::binary_range_v<Value>) {
            const size_t size = value.size();
            if (!msgpack::detail::write_binary_header(ctx, size, b, ix)) [[unlikely]] {
               return;
            }
            if (size == 0) {
               return;
            }
            const auto* data = reinterpret_cast<const char*>(value.data());
            msgpack::detail::dump_raw_bytes(ctx, data, size, b, ix);
            return;
         }

         if (!msgpack::detail::write_array_header(ctx, value.size(), b, ix)) [[unlikely]] {
            return;
         }
         for (auto&& element : value) {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            serialize<MSGPACK>::op<Opts>(element, ctx, b, ix);
            if constexpr (is_output_streaming<decltype(b)>) {
               flush_buffer(b, ix);
            }
         }
      }
#ifdef _MSC_VER
#pragma warning(pop)
#endif
   };

   template <>
   struct to<MSGPACK, msgpack::ext>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         const size_t len = value.data.size();
         const auto type_byte = static_cast<uint8_t>(value.type);

         // Calculate max header + data size and check upfront
         // Max header is 6 bytes (ext32: 1 byte type + 4 bytes len + 1 byte ext type)
         if (!ensure_space(ctx, b, ix + 6 + len + write_padding_bytes)) [[unlikely]] {
            return;
         }

         auto dump_payload = [&](auto&& emit_header) {
            emit_header();
            dump(std::byte{type_byte}, b, ix);
            if (len > 0) {
               const auto* data = reinterpret_cast<const char*>(value.data.data());
               std::memcpy(&b[ix], data, len);
               ix += len;
            }
         };

         switch (len) {
         case 1:
            dump_payload([&] { dump(std::byte{msgpack::fixext1}, b, ix); });
            return;
         case 2:
            dump_payload([&] { dump(std::byte{msgpack::fixext2}, b, ix); });
            return;
         case 4:
            dump_payload([&] { dump(std::byte{msgpack::fixext4}, b, ix); });
            return;
         case 8:
            dump_payload([&] { dump(std::byte{msgpack::fixext8}, b, ix); });
            return;
         case 16:
            dump_payload([&] { dump(std::byte{msgpack::fixext16}, b, ix); });
            return;
         default:
            break;
         }

         if (len <= (std::numeric_limits<uint8_t>::max)()) {
            dump_payload([&] {
               dump(std::byte{msgpack::ext8}, b, ix);
               msgpack::dump_uint8(static_cast<uint8_t>(len), b, ix);
            });
         }
         else if (len <= (std::numeric_limits<uint16_t>::max)()) {
            dump_payload([&] {
               dump(std::byte{msgpack::ext16}, b, ix);
               msgpack::dump_uint16(static_cast<uint16_t>(len), b, ix);
            });
         }
         else if (len <= (std::numeric_limits<uint32_t>::max)()) {
            dump_payload([&] {
               dump(std::byte{msgpack::ext32}, b, ix);
               msgpack::dump_uint32(static_cast<uint32_t>(len), b, ix);
            });
         }
         else {
            ctx.error = error_code::exceeded_static_array_size;
         }
      }
   };

   // MessagePack timestamp extension (type -1)
   // Chooses the most compact format:
   // - Timestamp 32: when nanoseconds == 0 and seconds fits in uint32
   // - Timestamp 64: when seconds fits in 34 bits (0 to 17179869183)
   // - Timestamp 96: for all other cases (including negative seconds)
   template <>
   struct to<MSGPACK, msgpack::timestamp>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         // Max size is 15 bytes (timestamp 96: 3 header + 12 payload)
         if (!ensure_space(ctx, b, ix + 15 + write_padding_bytes)) [[unlikely]] {
            return;
         }

         const auto type_byte = static_cast<uint8_t>(msgpack::timestamp_type);

         // Timestamp 32: seconds only, fits in uint32, no nanoseconds
         if (value.nanoseconds == 0 && value.seconds >= 0 &&
             value.seconds <= static_cast<int64_t>((std::numeric_limits<uint32_t>::max)())) {
            dump(std::byte{msgpack::fixext4}, b, ix);
            dump(std::byte{type_byte}, b, ix);
            msgpack::dump_uint32(static_cast<uint32_t>(value.seconds), b, ix);
         }
         // Timestamp 64: 30-bit nanoseconds + 34-bit seconds
         else if (value.seconds >= 0 && value.seconds <= 0x3FFFFFFFF && value.nanoseconds < (uint32_t{1} << 30)) {
            dump(std::byte{msgpack::fixext8}, b, ix);
            dump(std::byte{type_byte}, b, ix);
            // Upper 30 bits: nanoseconds, lower 34 bits: seconds
            const uint64_t val64 =
               (static_cast<uint64_t>(value.nanoseconds) << 34) | static_cast<uint64_t>(value.seconds);
            msgpack::dump_uint64(val64, b, ix);
         }
         // Timestamp 96: full range with signed seconds
         else {
            dump(std::byte{msgpack::ext8}, b, ix);
            msgpack::dump_uint8(12, b, ix); // 12 bytes payload
            dump(std::byte{type_byte}, b, ix);
            msgpack::dump_uint32(value.nanoseconds, b, ix);
            msgpack::dump_uint64(static_cast<uint64_t>(value.seconds), b, ix);
         }
      }
   };

   // std::chrono::system_clock::time_point support
   // Converts to msgpack::timestamp for serialization
   template <class T>
      requires std::same_as<std::remove_cvref_t<T>, std::chrono::system_clock::time_point>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         using namespace std::chrono;
         const auto epoch = value.time_since_epoch();
         auto secs = duration_cast<seconds>(epoch);
         auto nsecs = duration_cast<nanoseconds>(epoch - secs);
         // Floor the split: truncating toward zero leaves a pre-epoch fraction as a negative
         // count, which wraps in the uint32 field and reads back as a positive fraction.
         // Adjusting the parts keeps the field in [0, 1s) without the overflow that
         // floor<seconds>(epoch) hits at the clock's min().
         if (nsecs < nanoseconds{0}) {
            secs -= seconds{1};
            nsecs += seconds{1};
         }

         msgpack::timestamp ts;
         ts.seconds = secs.count();
         ts.nanoseconds = static_cast<uint32_t>(nsecs.count());

         to<MSGPACK, msgpack::timestamp>::template op<Opts>(ts, std::forward<Ctx>(ctx), std::forward<B>(b),
                                                            std::forward<IX>(ix));
      }
   };

   template <class T>
      requires(glaze_object_t<T> || writable_map_t<T> || reflectable<T>)
   struct to_partial<MSGPACK, T>
   {
      template <auto& Partial, auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         static constexpr auto sorted = sort_json_ptrs(Partial);
         static constexpr auto groups = glz::group_json_ptrs<sorted>();
         static constexpr auto N = glz::tuple_size_v<std::decay_t<decltype(groups)>>;

         if (!msgpack::detail::write_map_header(ctx, N, b, ix)) [[unlikely]] {
            return;
         }

         if constexpr (glaze_object_t<T>) {
            for_each<N>([&]<auto I>() {
               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }

               static constexpr auto group = glz::get<I>(groups);
               static constexpr auto key = get<0>(group);
               static constexpr auto sub_partial = get<1>(group);
               static constexpr auto index = key_index<T>(key);
               static_assert(index < reflect<T>::size, "Invalid key passed to partial write");

               if (!msgpack::detail::write_str_header(ctx, key.size(), b, ix)) [[unlikely]] {
                  return;
               }
               if (!msgpack::detail::dump_raw_bytes(ctx, key.data(), key.size(), b, ix)) [[unlikely]] {
                  return;
               }
               if constexpr (glaze_object_t<T>) {
                  static constexpr auto member = get<index>(reflect<T>::values);
                  serialize_partial<MSGPACK>::op<sub_partial, Opts>(get_member(value, member), ctx, b, ix);
               }
               else {
                  serialize_partial<MSGPACK>::op<sub_partial, Opts>(get_member(value, get<index>(to_tie(value))), ctx,
                                                                    b, ix);
               }
            });
         }
         else if constexpr (writable_map_t<T>) {
            for_each<N>([&]<auto I>() {
               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }

               static constexpr auto group = glz::get<I>(groups);
               static constexpr auto key_value = get<0>(group);
               static constexpr auto sub_partial = get<1>(group);

               if constexpr (findable<std::decay_t<Value>, decltype(key_value)>) {
                  serialize<MSGPACK>::op<Opts>(key_value, ctx, b, ix);
                  auto it = value.find(key_value);
                  if (it != value.end()) {
                     serialize_partial<MSGPACK>::op<sub_partial, Opts>(it->second, ctx, b, ix);
                  }
                  else {
                     ctx.error = error_code::invalid_partial_key;
                     return;
                  }
               }
               else {
                  auto k = typename std::decay_t<Value>::key_type(key_value); // TODO handle numeric pointer segments
                  serialize<MSGPACK>::op<Opts>(k, ctx, b, ix);
                  auto it = value.find(k);
                  if (it != value.end()) {
                     serialize_partial<MSGPACK>::op<sub_partial, Opts>(it->second, ctx, b, ix);
                  }
                  else {
                     ctx.error = error_code::invalid_partial_key;
                     return;
                  }
               }
            });
         }
      }
   };

   template <glaze_array_t T>
      requires(!custom_write<T>)
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         static constexpr auto N = reflect<T>::size;
         if (!msgpack::detail::write_array_header(ctx, N, b, ix)) [[unlikely]] {
            return;
         }
         for_each<N>([&]<size_t I>() {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            serialize<MSGPACK>::op<Opts>(get_member(value, get<I>(reflect<T>::values)), ctx, b, ix);
         });
      }
   };

   template <class T>
      requires(tuple_t<T> || is_std_tuple<T>)
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         static constexpr auto N = glz::tuple_size_v<T>;
         if (!msgpack::detail::write_array_header(ctx, N, b, ix)) [[unlikely]] {
            return;
         }
         if constexpr (is_std_tuple<T>) {
            [&]<size_t... I>(std::index_sequence<I...>) {
               ((void)(bool(ctx.error) ? void()
                                       : (serialize<MSGPACK>::op<Opts>(std::get<I>(value), ctx, b, ix), void())),
                ...);
            }(std::make_index_sequence<N>{});
         }
         else {
            [&]<size_t... I>(std::index_sequence<I...>) {
               ((void)(bool(ctx.error) ? void()
                                       : (serialize<MSGPACK>::op<Opts>(glz::get<I>(value), ctx, b, ix), void())),
                ...);
            }(std::make_index_sequence<N>{});
         }
      }
   };

   // A variant takes the shape its glz::meta declares, exactly as it does in JSON and BEVE:
   //
   //   internal   { tag : id, ...members }        `tag` declared alone
   //   adjacent   { tag : id, content : value }   `tag` and `content` declared
   //   none       the active alternative's own value, bare
   //
   // Nothing is invented for a variant the author did not describe. Glaze 8.3.0 and earlier wrote
   // the two element array [id, value] for every variant, where an undeclared id fell back to
   // glz::name_v -- the compiler's own spelling of the type. That made the output large, unreadable
   // by a build using another compiler, and meaningless to any other MessagePack implementation. An
   // index would have been smaller but no more self-describing; writing nothing at all is both.
   template <is_variant T>
      requires(not custom_write<T>)
   struct to<MSGPACK, T>
   {
      // The tagging representation is a property of the variant, decided once for every alternative.
      static constexpr auto tagging = variant_tagging_v<T>;

      template <class B, class IX>
      GLZ_ALWAYS_INLINE static bool write_str(is_context auto&& ctx, const sv s, B&& b, IX&& ix)
      {
         return msgpack::detail::write_str_header(ctx, s.size(), b, ix) &&
                msgpack::detail::dump_raw_bytes(ctx, s.data(), s.size(), b, ix);
      }

      // glz::meta may declare `ids` as strings or as integrals; the readers accept both.
      template <auto Opts, class B, class IX>
      GLZ_ALWAYS_INLINE static void write_id(is_context auto&& ctx, const size_t index, B&& b, IX&& ix)
      {
         if constexpr (std::integral<std::decay_t<decltype(ids_v<T>[0])>>) {
            serialize<MSGPACK>::op<Opts>(ids_v<T>[index], ctx, b, ix);
         }
         else {
            write_str(ctx, ids_v<T>[index], b, ix);
         }
      }

      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         if constexpr (tagging == variant_tagging_kind::none) {
            // A valueless variant has no alternative to write, and variant_npos is not an index.
            if (value.index() >= std::variant_size_v<std::remove_cvref_t<Value>>) [[unlikely]] {
               ctx.error = error_code::no_matching_variant_type;
               return;
            }
            std::visit([&](auto&& v) { serialize<MSGPACK>::op<Opts>(v, ctx, b, ix); }, value);
         }
         else if constexpr (check_structs_as_arrays(Opts)) {
            // Positional writes carry no keys, so adjacent tagging projects to the two element array
            // [id, value] -- the same projection BEVE makes -- and internal tagging has nothing to
            // project: its whole mechanism is a key.
            static_assert(
               tagging == variant_tagging_kind::adjacent || detail::beve_positional_tagging_needs_content<T>::value,
               "Positional writes (structs_as_arrays) have no keys, so there is nothing for "
               "internal tagging to merge a discriminator into. Declare `content` beside "
               "`tag` in glz::meta to select adjacent tagging, which projects positionally "
               "to the two element array [id, value].");
            if (variant_missing_id<T>(value, ctx)) [[unlikely]] {
               return;
            }
            if (!msgpack::detail::write_array_header(ctx, 2, b, ix)) [[unlikely]] {
               return;
            }
            write_id<Opts>(ctx, value.index(), b, ix);
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            std::visit([&](auto&& v) { serialize<MSGPACK>::op<Opts>(v, ctx, b, ix); }, value);
         }
         else if constexpr (tagging == variant_tagging_kind::adjacent) {
            if (variant_missing_id<T>(value, ctx)) [[unlikely]] {
               return;
            }
            if (!msgpack::detail::write_map_header(ctx, 2, b, ix)) [[unlikely]] {
               return;
            }
            if (!write_str(ctx, tag_v<T>, b, ix)) [[unlikely]] {
               return;
            }
            write_id<Opts>(ctx, value.index(), b, ix);
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            if (!write_str(ctx, content_v<T>, b, ix)) [[unlikely]] {
               return;
            }
            std::visit([&](auto&& v) { serialize<MSGPACK>::op<Opts>(v, ctx, b, ix); }, value);
         }
         else {
            if (variant_missing_id<T>(value, ctx)) [[unlikely]] {
               return;
            }
            const size_t id_index = value.index();

            std::visit(
               [&](auto&& v) {
                  using V = std::remove_cvref_t<decltype(v)>;
                  using X = variant_alternative_object_t<V>;

                  const auto prefix = [&] {
                     if (!write_str(ctx, tag_v<T>, b, ix)) [[unlikely]] {
                        return;
                     }
                     write_id<Opts>(ctx, id_index, b, ix);
                  };

                  if constexpr (alternative_declares_key<V>(tag_v<T>)) {
                     // The alternative carries the discriminator in a member of its own, so merging
                     // a second one would write the key twice.
                     serialize<MSGPACK>::op<Opts>(v, ctx, b, ix);
                  }
                  else if constexpr (variant_unit_alternative<V>) {
                     // No data to merge with: the discriminator alone is the whole object, which is
                     // the same object an empty struct alternative produces.
                     if (!msgpack::detail::write_map_header(ctx, 1, b, ix)) [[unlikely]] {
                        return;
                     }
                     prefix();
                  }
                  else if constexpr ((glaze_object_t<X> || reflectable<X>) && (not custom_write<V>)) {
                     if constexpr (is_memory_object<V>) {
                        if (!v) [[unlikely]] {
                           ctx.error = error_code::invalid_variant_object;
                           return;
                        }
                        to<MSGPACK, X>::template write_members<Opts, 1>(*v, ctx, b, ix, prefix);
                     }
                     else {
                        to<MSGPACK, X>::template write_members<Opts, 1>(v, ctx, b, ix, prefix);
                     }
                  }
                  else {
                     // A custom-serialized alternative is the one shape internal tagging promises but
                     // MessagePack cannot deliver: a map is length-prefixed and the member count of a
                     // body written by someone else's serializer is not knowable in advance. The JSON
                     // writer merges into such a body because JSON objects are not counted.
                     static_assert(detail::binary_internal_tagging_needs_reflected_alternative<T, V>::value,
                                   "Internal tagging (glz::meta `tag` without `content`) cannot be "
                                   "written to MessagePack for a custom-serialized alternative: a "
                                   "MessagePack map is length-prefixed and the member count of a custom "
                                   "body is not knowable in advance. Declare `content` beside `tag` to "
                                   "select adjacent tagging, which nests the custom value instead of "
                                   "merging into it. The offending alternative is the second template "
                                   "argument of binary_internal_tagging_needs_reflected_alternative in "
                                   "the instantiation backtrace.");
                  }
               },
               value);
         }
      }
   };

   template <class T>
      requires is_specialization_v<T, arr>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         using V = std::decay_t<decltype(value.value)>;
         static constexpr auto N = glz::tuple_size_v<V>;
         if (!msgpack::detail::write_array_header(ctx, N, b, ix)) [[unlikely]] {
            return;
         }
         for_each<N>([&]<size_t I>() {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            serialize<MSGPACK>::op<Opts>(glz::get<I>(value.value), ctx, b, ix);
         });
      }
   };

   template <class T>
      requires is_specialization_v<T, arr_copy>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         using V = std::decay_t<decltype(value.value)>;
         static constexpr auto N = glz::tuple_size_v<V>;
         if (!msgpack::detail::write_array_header(ctx, N, b, ix)) [[unlikely]] {
            return;
         }
         for_each<N>([&]<size_t I>() {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            serialize<MSGPACK>::op<Opts>(glz::get<I>(value.value), ctx, b, ix);
         });
      }
   };

   template <class T>
      requires is_specialization_v<T, obj>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         using V = std::decay_t<decltype(value.value)>;
         static constexpr auto N = glz::tuple_size_v<V> / 2;
         if (!msgpack::detail::write_map_header(ctx, N, b, ix)) [[unlikely]] {
            return;
         }
         for_each<N>([&]<size_t I>() {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            serialize<MSGPACK>::op<Opts>(glz::get<2 * I>(value.value), ctx, b, ix);
            serialize<MSGPACK>::op<Opts>(glz::get<2 * I + 1>(value.value), ctx, b, ix);
         });
      }
   };

   template <class T>
      requires is_specialization_v<T, obj_copy>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         using V = std::decay_t<decltype(value.value)>;
         static constexpr auto N = glz::tuple_size_v<V> / 2;
         if (!msgpack::detail::write_map_header(ctx, N, b, ix)) [[unlikely]] {
            return;
         }
         for_each<N>([&]<size_t I>() {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            serialize<MSGPACK>::op<Opts>(glz::get<2 * I>(value.value), ctx, b, ix);
            serialize<MSGPACK>::op<Opts>(glz::get<2 * I + 1>(value.value), ctx, b, ix);
         });
      }
   };

   template <class T>
      requires is_includer<T>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(auto&&, is_context auto&& ctx, B&& b, IX&& ix)
      {
         if (!msgpack::detail::write_str_header(ctx, 0, b, ix)) [[unlikely]] {
            return;
         }
      }
   };

   template <class T>
      requires func_t<T>
   struct to<MSGPACK, T>
   {
      template <auto Opts, class Value, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, B&& b, IX&& ix)
      {
         constexpr auto name = name_v<std::decay_t<decltype(value)>>;
         if (!msgpack::detail::write_str_header(ctx, name.size(), b, ix)) [[unlikely]] {
            return;
         }
         msgpack::detail::dump_raw_bytes(ctx, name.data(), name.size(), b, ix);
      }
   };

   template <write_supported<MSGPACK> T, output_buffer Buffer>
   [[nodiscard]] error_ctx write_msgpack(T&& value, Buffer&& buffer)
   {
      return write<opts{.format = MSGPACK}>(std::forward<T>(value), std::forward<Buffer>(buffer));
   }

   template <write_supported<MSGPACK> T, raw_buffer Buffer>
   [[nodiscard]] error_ctx write_msgpack(T&& value, Buffer&& buffer)
   {
      return write<opts{.format = MSGPACK}>(std::forward<T>(value), std::forward<Buffer>(buffer));
   }

   template <write_supported<MSGPACK> T>
   [[nodiscard]] glz::expected<std::string, error_ctx> write_msgpack(T&& value)
   {
      return write<opts{.format = MSGPACK}>(std::forward<T>(value));
   }

   template <auto& Partial, write_supported<MSGPACK> T, output_buffer Buffer>
   [[nodiscard]] error_ctx write_msgpack(T&& value, Buffer&& buffer)
   {
      return write<Partial, opts{.format = MSGPACK}>(std::forward<T>(value), std::forward<Buffer>(buffer));
   }

   template <auto& Partial, write_supported<MSGPACK> T, raw_buffer Buffer>
   [[nodiscard]] error_ctx write_msgpack(T&& value, Buffer&& buffer)
   {
      return write<Partial, opts{.format = MSGPACK}>(std::forward<T>(value), std::forward<Buffer>(buffer));
   }

   template <auto& Partial, write_supported<MSGPACK> T>
   [[nodiscard]] glz::expected<std::string, error_ctx> write_msgpack(T&& value)
   {
      std::string buffer{};
      const auto result = write<Partial, opts{.format = MSGPACK}>(std::forward<T>(value), buffer);
      if (result) [[unlikely]] {
         return glz::unexpected(static_cast<error_ctx>(result));
      }
      return {buffer};
   }

   template <auto Opts = opts{}, write_supported<MSGPACK> T>
   [[nodiscard]] error_ctx write_file_msgpack(T&& value, const sv file_name, auto&& buffer)
   {
      const auto ec = write<set_msgpack<Opts>()>(std::forward<T>(value), buffer);
      if (ec) {
         return ec;
      }
      if (auto file_ec = buffer_to_file(buffer, file_name); bool(file_ec)) {
         return {0, file_ec};
      }
      return {};
   }
}
