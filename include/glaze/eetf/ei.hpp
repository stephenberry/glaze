#pragma once

#include <ranges>

#include <glaze/concepts/container_concepts.hpp>
#include <glaze/core/common.hpp>
#include <glaze/core/context.hpp>

#include "defs.hpp"
#include "types.hpp"

namespace glz
{

   template <class Ctx, class It0, class It1>
   [[nodiscard]] GLZ_ALWAYS_INLINE bool check_invalid_offset(Ctx&& ctx, It0&& it, It1&& end, size_t off) noexcept
   {
      // Callers maintain it <= end (every advance is bounds-checked or followed by invalid_end),
      // so end - it is non-negative. Computing the remaining size as a subtraction avoids the
      // out-of-bounds pointer arithmetic that (it + off) > end would incur for a large off.
      if (static_cast<size_t>(end - it) < off) [[unlikely]] {
         ctx.error = error_code::unexpected_end;
         return true;
      }
      return false;
   }

   namespace detail
   {
      struct BigEndian
      {};
      struct LittleEndian
      {};

      template <typename Endian = BigEndian>
      struct reader
      {
         template <int_t V>
         static void read(V&& v, is_context auto&& ctx, auto&& it, auto&& end, bool advance = false)
         {
            if (check_invalid_offset(ctx, it, end, sizeof(V))) return;

            if constexpr (std::is_same_v<Endian, BigEndian>) {
               const auto dst = std::views::counted(reinterpret_cast<std::uint8_t*>(&v), sizeof(V));
               const auto view = std::views::counted(reinterpret_cast<const uint8_t*>(it), sizeof(V));
               std::copy(std::ranges::rbegin(view), std::ranges::rend(view), std::ranges::begin(dst));
            }
            else {
               std::memcpy(&v, it, sizeof(V));
            }

            if (advance) std::advance(it, sizeof(V));
         }
      };

      using lereader = reader<LittleEndian>;
      using bereader = reader<BigEndian>;

      template <output_buffer B, class IX>
      [[nodiscard]] GLZ_ALWAYS_INLINE std::size_t resize_buffer(B&& b, IX&& ix, std::size_t index)
      {
         if (b.size() < ix + index) {
            b.resize((std::max)(b.size() * 2, ix + index));
         }

         return ix;
      }

      template <typename Endian = LittleEndian>
      GLZ_ALWAYS_INLINE void write_unit(auto&& unit, auto&& /* ctx */, auto&& b, auto&& ix)
      {
         using V = std::decay_t<decltype(unit)>;
         constexpr auto n = sizeof(V);
         ix = resize_buffer(b, ix, n);

         constexpr auto is_volatile = std::is_volatile_v<std::remove_reference_t<decltype(unit)>>;
         if constexpr (std::is_same_v<Endian, LittleEndian>) {
            if constexpr (is_volatile) {
               const V temp = unit;
               std::memcpy(&b[ix], &temp, n);
            }
            else {
               std::memcpy(&b[ix], &unit, n);
            }
         }
         else {
            if constexpr (is_volatile) {
               const V temp = unit;
               const auto view = std::views::counted(reinterpret_cast<const uint8_t*>(&temp), n);
               std::copy(std::ranges::rbegin(view), std::ranges::rend(view), &b[ix]);
            }
            else {
               const auto view = std::views::counted(reinterpret_cast<const uint8_t*>(&unit), n);
               std::copy(std::ranges::rbegin(view), std::ranges::rend(view), &b[ix]);
            }
         }
         ix += n;
      }

      GLZ_ALWAYS_INLINE void write_buffer(contiguous auto&& buffer, auto&& /* ctx */, auto&& b, auto&& ix)
      {
         const size_t n = buffer.size();
         ix = resize_buffer(b, ix, n);

         std::memcpy(&b[ix], buffer.data(), n);
         ix += n;
      }

      template <typename V>
      GLZ_ALWAYS_INLINE void write_integer(V&& value, auto&& ctx, auto&& b, auto&& ix)
      {
         using T = std::remove_cvref_t<V>;
         constexpr bool signed_v = std::is_signed_v<T>;

         const auto fits_in_int32 = [value]() -> bool {
            if constexpr (signed_v) {
               return value >= std::numeric_limits<int32_t>::min();
            }
            else {
               return true;
            }
         };

         if (value < 256 && value >= 0) {
            write_unit(eetf_tag::SMALL_INTEGER, ctx, b, ix);
            write_unit(static_cast<uint8_t>(value), ctx, b, ix);
         }
         else if (value <= std::numeric_limits<int32_t>::max() && fits_in_int32()) {
            write_unit(eetf_tag::INTEGER, ctx, b, ix);
            write_unit<BigEndian>(static_cast<int32_t>(value), ctx, b, ix);
         }
         else {
            // magnitude of value in the unsigned domain; -(value + 1) + 1
            // keeps INTn_MIN representable (std::abs of it is UB)
            using UV = std::make_unsigned_t<T>;
            UV uv = signed_v && value < 0 ? static_cast<UV>(-(value + 1)) + 1 : static_cast<UV>(value);

            // ETF stores big-integer digits least-significant byte first
            uint8_t digits[sizeof(UV)];
            std::size_t n = 0;
            while (uv) {
               digits[n++] = static_cast<uint8_t>(uv & 0xFF);
               uv >>= 8;
            }

            write_unit(eetf_tag::SMALL_BIG, ctx, b, ix);
            write_unit(static_cast<uint8_t>(n), ctx, b, ix);
            write_unit(uint8_t(value < 0), ctx, b, ix);
            for (std::size_t i = 0; i < n; ++i) {
               write_unit(digits[i], ctx, b, ix);
            }
         }
      }

      struct type_extract
      {
         type_extract(is_context auto&& ctx, auto&& it, auto&& end) : sz{0}, off_{sizeof(uint8_t)}
         {
            std::uint8_t t;
            lereader::read(t, ctx, it, end);
            if (bool(ctx.error)) {
               return;
            }
            type = static_cast<eetf_tag>(t);

            auto next = it + off_;
            switch (type) {
            case eetf_tag::SMALL_ATOM:
            case eetf_tag::SMALL_ATOM_UTF8:
               type = eetf_tag::ATOM_UTF8;
               [[fallthrough]];
            case eetf_tag::SMALL_TUPLE: {
               std::uint8_t o;
               lereader::read(o, ctx, next, end);
               sz = o;
               off_ += sizeof(std::uint8_t);
               break;
            }

            case eetf_tag::ATOM_UTF8:
               type = eetf_tag::ATOM;
               [[fallthrough]];
            case eetf_tag::ATOM:
            case eetf_tag::STRING: {
               std::uint16_t o;
               bereader::read(o, ctx, next, end);
               sz = o;
               off_ += sizeof(std::uint16_t);
               break;
            }

            case eetf_tag::BIT_BINARY:
               off_ += 1; // bits
               [[fallthrough]];
            case eetf_tag::LARGE_TUPLE:
            case eetf_tag::LIST:
            case eetf_tag::MAP:
            case eetf_tag::BINARY: {
               std::uint32_t o;
               bereader::read(o, ctx, next, end);
               sz = o;
               off_ += sizeof(std::uint32_t);
               break;
            }

            case eetf_tag::SMALL_BIG: {
               std::uint8_t o;
               lereader::read(o, ctx, next, end);
               sz = o;
               off_ += sizeof(std::uint8_t);
               break;
            }

            case eetf_tag::LARGE_BIG: {
               std::uint32_t o;
               bereader::read(o, ctx, next, end);
               sz = o;
               off_ += sizeof(std::uint32_t);
               break;
            }

            // Tag only: the fixed payload (integer digits, the 31-byte ASCII or the 8-byte IEEE
            // float representation) follows it and is read or skipped by the specific decoder.
            case eetf_tag::INTEGER:
            case eetf_tag::FLOAT:
            case eetf_tag::FLOAT_NEW:
            case eetf_tag::SMALL_INTEGER:
            case eetf_tag::NIL:
            case eetf_tag::EXPORT:
            case eetf_tag::V4_PORT:
            case eetf_tag::NEW_PORT:
            case eetf_tag::PORT:
            case eetf_tag::NEW_PID:
            case eetf_tag::PID:
               break;

            case eetf_tag::NEWER_REFERENCE:
            case eetf_tag::NEW_REFERENCE:
               std::uint16_t len;
               bereader::read(len, ctx, next, end);
               sz = len;
               break;

            case eetf_tag::NEW_FUN:
               // the size field counts from itself to the end of the term, so
               // tag + o is the whole term
               std::uint32_t o;
               bereader::read(o, ctx, next, end);
               sz = o;
               off_ += o;
               break;

            default:
               ctx.error = error_code::elements_not_convertible_to_design;
               break;
            }
         }

         void advance(is_context auto&& ctx, auto&& it, auto&& end)
         {
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            if (check_invalid_offset(ctx, it, end, off_)) return;
            std::advance(it, off_);
         }

         std::size_t sz;
         eetf_tag type;

        private:
         std::ptrdiff_t off_;
      };

      template <has_size V, class It0, class It1>
      GLZ_ALWAYS_INLINE void copy_token(glz::eetf_tag type, std::size_t sz, V&& value, is_context auto&& ctx, It0&& it,
                                        It1&& end)
      {
         using Dst = std::remove_cvref_t<V>;
         if (eetf::is_atom(type)) {
            // Decode into a bounded scratch buffer (the
            // size ei itself uses for atom names; ei_decode_atom caps its own write at MAXATOMLEN and
            // errors rather than overrunning) and copy out the real length, so we neither overrun nor
            // leave trailing bytes.

            if (check_invalid_offset(ctx, it, end, sz)) return;

            const auto s = std::min<std::size_t>(max_utf8_atom_len - 1, sz);
            char buffer[max_utf8_atom_len];
            std::char_traits<char>::copy(buffer, it, s);
            if (value.size() < s) {
               if constexpr (resizable<Dst>) {
                  value.resize(s);
               }
               else {
                  ctx.error = error_code::constraint_violated;
                  return;
               }
            }
            std::char_traits<char>::copy(value.data(), buffer, s);
            std::advance(it, s);
         }
         else if (eetf::is_string(type)) {
            if (check_invalid_offset(ctx, it, end, sz)) return;

            if (value.size() < sz) {
               if constexpr (resizable<Dst>) {
                  value.resize(sz);
                  std::char_traits<char>::copy(value.data(), it, sz);
                  std::advance(it, sz);
               }
               else {
                  ctx.error = error_code::constraint_violated;
                  return;
               }
            }
         }
         else {
            const auto offset = sz * sizeof(uint16_t);
            if (check_invalid_offset(ctx, it, end, offset)) return;
            const auto filter_small_int = [](const uint16_t& pair) -> bool {
               return static_cast<eetf_tag>(*(reinterpret_cast<const uint8_t*>(&pair) + 0)) == eetf_tag::SMALL_INTEGER;
            };

            const auto extract = [](const uint16_t& pair) -> char {
               return *(reinterpret_cast<const uint8_t*>(&pair) + 1);
            };
            auto view = std::views::counted(reinterpret_cast<const uint16_t*>(it), sz) |
                        std::views::filter(filter_small_int) | std::views::transform(extract);
            if (value.size() < sz) {
               if constexpr (has_reserve<Dst>) {
                  value.reserve(sz);
                  std::copy(std::ranges::begin(view), std::ranges::end(view), std::back_inserter(value));
                  if (sz != value.size()) {
                     ctx.error = error_code::parse_error;
                     return;
                  }

                  std::advance(it, offset);
               }
               else {
                  ctx.error = error_code::constraint_violated;
                  return;
               }
            }
         }
      }

      template <int_t V, class It0, class It1>
      GLZ_ALWAYS_INLINE V read_number(std::size_t sz, is_context auto&& ctx, It0&& it, It1&& end)
      {
         std::int8_t sign{0};
         detail::lereader::read(sign, ctx, it, end, true);
         std::uint64_t u{0};
         std::uint8_t d{0};
         for (std::size_t i = 0; i < sz; ++i) {
            detail::lereader::read(d, ctx, it, end, true);
            if (bool(ctx.error)) [[unlikely]] {
               return 0;
            }
            if (i < 8) {
               u |= static_cast<std::uint64_t>(d) << (i * 8);
            }
            else {
               if (d != 0) {
                  ctx.error = error_code::parse_number_failure;
                  return 0;
               }
            }
         }

         // check for overflow
         if (sign) {
            constexpr auto max_to_negate = static_cast<std::uint64_t>(-std::numeric_limits<std::int64_t>::min());
            if (u > max_to_negate) {
               return -1;
            }
            return -static_cast<V>(u);
         }

         return static_cast<V>(u);
      }

      GLZ_ALWAYS_INLINE std::size_t check_list_header(eetf_tag type, std::size_t arity, is_context auto&& ctx)
      {
         if (type == eetf_tag::NIL) {
            return 0;
         }

         if (type != eetf_tag::LIST) {
            ctx.error = error_code::syntax_error;
            return 0;
         }

         return arity;
      }

      // TODO make strict or loose casting through Opts
      template <class D, class Src>
      GLZ_ALWAYS_INLINE D cast_number(Src&& src, is_context auto&& ctx)
      {
         using S = std::remove_cvref_t<Src>;
         if constexpr (std::is_same_v<S, D>) {
            return src;
         }
         else if constexpr (std::is_signed_v<S> && std::is_unsigned_v<D>) {
            if ((src < 0) || (static_cast<D>(src) > (std::numeric_limits<D>::max)())) {
               ctx.error = error_code::parse_number_failure;
               return {};
            }
            return static_cast<D>(src);
         }
         else if constexpr (std::is_unsigned_v<S> && std::is_signed_v<D>) {
            if (static_cast<D>(src) > (std::numeric_limits<D>::max)()) {
               ctx.error = error_code::parse_number_failure;
               return {};
            }
            return static_cast<D>(src);
         } else if constexpr (sizeof(S) > sizeof(D)) {
            if ((src > (std::numeric_limits<D>::max)()) || (src < (std::numeric_limits<D>::min()))) {
               ctx.error = error_code::parse_number_failure;
               return {};
            }
            else {
               return static_cast<D>(src);
            }
         }

         return static_cast<D>(src);
      }
   } // namespace detail

   template <class It0, class It1>
   GLZ_ALWAYS_INLINE eetf_tag get_type(std::size_t& s, is_context auto&& ctx, It0&& it, It1&& end, bool advance = false)
   {
      detail::type_extract tw(ctx, it, end);
      s = tw.sz;
      if (advance) tw.advance(ctx, it, end);
      return tw.type;
   }

   template <class It0, class It1>
   [[nodiscard]] GLZ_ALWAYS_INLINE bool decode_version(is_context auto&& ctx, It0&& it, It1&& end)
   {
      std::uint8_t v;
      detail::lereader::read(v, ctx, it, end, true);
      if (bool(ctx.error)) [[unlikely]] {
         return false;
      }

      if (v != eetf_magic_version) [[unlikely]] {
         ctx.error = error_code::version_mismatch;
         return false;
      }
      return true;
   }

   template <class It0, class It1>
   GLZ_ALWAYS_INLINE void skip_term(is_context auto&& ctx, It0&& it, It1&& end) noexcept
   {
      std::size_t sz;
      const auto type = get_type(sz, ctx, it, end, true);
      if (bool(ctx.error)) [[unlikely]] {
         return;
      }

      switch (type) {
      case eetf_tag::SMALL_BIG:
      case eetf_tag::LARGE_BIG:
         sz += 1; // add sign
         [[fallthrough]];
      case eetf_tag::SMALL_ATOM:
      case eetf_tag::SMALL_ATOM_UTF8:
      case eetf_tag::ATOM_UTF8:
      case eetf_tag::ATOM:
      case eetf_tag::STRING:
      case eetf_tag::BIT_BINARY:
      case eetf_tag::BINARY: {
         if (check_invalid_offset(ctx, it, end, sz)) return;
         std::advance(it, sz);
         break;
      }

      // fixed payloads left unconsumed by type_extract (it only reads count fields)
      case eetf_tag::SMALL_INTEGER:
         if (check_invalid_offset(ctx, it, end, 1)) return;
         std::advance(it, 1);
         break;

      case eetf_tag::INTEGER:
         if (check_invalid_offset(ctx, it, end, 4)) return;
         std::advance(it, 4);
         break;

      case eetf_tag::FLOAT:
         // legacy FLOAT_EXT: 31-byte ASCII representation
         if (check_invalid_offset(ctx, it, end, 31)) return;
         std::advance(it, 31);
         break;

      case eetf_tag::FLOAT_NEW:
         if (check_invalid_offset(ctx, it, end, 8)) return;
         std::advance(it, 8);
         break;

      case eetf_tag::SMALL_TUPLE:
      case eetf_tag::LARGE_TUPLE: {
         for (std::size_t i = 0; i < sz; ++i) {
            skip_term(ctx, it, end);
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
         }
         break;
      }

      case eetf_tag::LIST: {
         for (std::size_t i = 0; i < sz; ++i) {
            skip_term(ctx, it, end);
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
         }
         // a list term ends with its tail (NIL for a proper list)
         skip_term(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         break;
      }

      case eetf_tag::MAP: {
         for (std::size_t i = 0; i < sz * 2; ++i) {
            skip_term(ctx, it, end);
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
         }
         break;
      }

      case eetf_tag::NEWER_REFERENCE:
      case eetf_tag::NEW_REFERENCE: {
         // type_extract read the 16-bit counter into sz but only advanced past the tag
         if (check_invalid_offset(ctx, it, end, 2)) return;
         std::advance(it, 2);
         // Node (atom)
         skip_term(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         const std::size_t creation = (type == eetf_tag::NEWER_REFERENCE) ? 4u : 1u;
         const std::size_t rest = creation + sz * sizeof(std::uint32_t);
         if (check_invalid_offset(ctx, it, end, rest)) return;
         std::advance(it, rest);
         break;
      }

      case eetf_tag::EXPORT:
         // add N1, N2 (atom)
         skip_term(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         skip_term(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         // add N3 (small integer)
         skip_term(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         break;

      case eetf_tag::PORT:
      case eetf_tag::NEW_PORT:
      case eetf_tag::V4_PORT: {
         // Node (atom)
         skip_term(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         const std::size_t id = (type == eetf_tag::V4_PORT) ? 8u : 4u;
         const std::size_t creation = (type == eetf_tag::PORT) ? 1u : 4u;
         if (check_invalid_offset(ctx, it, end, id + creation)) return;
         std::advance(it, id + creation);
         break;
      }

      case eetf_tag::PID:
      case eetf_tag::NEW_PID: {
         // Node (atom)
         skip_term(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         // number (4) + serial (4) + creation
         const std::size_t creation = (type == eetf_tag::NEW_PID) ? 4u : 1u;
         if (check_invalid_offset(ctx, it, end, 8u + creation)) return;
         std::advance(it, 8u + creation);
         break;
      }

      case eetf_tag::NEW_FUN:
      case eetf_tag::NIL:
         // nothing left to skip: NEW_FUN was fully consumed by type_extract's
         // advance (tag + size field), NIL has no payload
         break;

      default:
         break;
      }
   }

   template <num_t T, is_context Ctx, class It0, class It1>
   GLZ_ALWAYS_INLINE void decode_number(T&& value, Ctx&& ctx, It0&& it, It1&& end) noexcept
   {
      std::size_t sz;
      const auto type = get_type(sz, ctx, it, end, true);
      if (bool(ctx.error)) [[unlikely]] {
         return;
      }

      using V = std::remove_cvref_t<T>;
      if (type == eetf_tag::FLOAT) {
         // legacy FLOAT_EXT: parsing error
         // deprecated and not supported
         ctx.error = error_code::elements_not_convertible_to_design;
         return;
      }
      else if (type == eetf_tag::FLOAT_NEW) {
         std::uint64_t v;
         detail::bereader::read(v, ctx, it, end, true);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         double d;
         std::memcpy(&d, &v, sizeof(d));
         value = detail::cast_number<V>(d, ctx);
         return;
      }
      else if (type == eetf_tag::INTEGER) {
         // INTEGER_EXT is a signed 32-bit two's-complement value
         std::int32_t v;
         detail::bereader::read(v, ctx, it, end, true);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         value = detail::cast_number<V>(v, ctx);
      }
      else if (type == eetf_tag::SMALL_INTEGER) {
         std::uint8_t v;
         detail::lereader::read(v, ctx, it, end, true);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         value = detail::cast_number<V>(v, ctx);
      }
      else if (type == eetf_tag::SMALL_BIG || type == eetf_tag::LARGE_BIG) {
         if constexpr (std::is_floating_point_v<V>) {
            auto n = detail::read_number<std::int64_t>(sz, ctx, it, end);
            value = detail::cast_number<V>(n, ctx);
         }
         else {
            if (sz > sizeof(V)) {
               ctx.error = error_code::parse_number_failure;
               return;
            }

            if constexpr (std::is_signed_v<V>) {
               auto n = detail::read_number<std::int64_t>(sz, ctx, it, end);
               value = detail::cast_number<V>(n, ctx);;
            }
            else {
               auto n = detail::read_number<std::uint64_t>(sz, ctx, it, end);
               value = detail::cast_number<V>(n, ctx);;
            }
         }
      }
      else {
         // a non-numeric term (atom, string, container, ...) into a number
         ctx.error = error_code::elements_not_convertible_to_design;
      }
   }

   template <has_size V, is_context Ctx, class It0, class It1>
   GLZ_ALWAYS_INLINE void decode_token(V&& value, Ctx&& ctx, It0&& it, It1&& end)
   {
      std::size_t sz;
      const auto type = get_type(sz, ctx, it, end, true);
      if (bool(ctx.error)) [[unlikely]] {
         return;
      }

      detail::copy_token(type, sz, std::forward<V>(value), std::forward<Ctx>(ctx), std::forward<It0>(it),
                         std::forward<It1>(end));
   }

   template <is_context Ctx, class It0, class It1>
   GLZ_ALWAYS_INLINE void decode_boolean(auto&& value, Ctx&& ctx, It0&& it, It1&& end) noexcept
   {
      std::size_t sz;
      const auto type = get_type(sz, ctx, it, end, true);
      if (bool(ctx.error)) [[unlikely]] {
         return;
      }

      if (!eetf::is_atom(type)) [[unlikely]] {
         ctx.error = error_code::elements_not_convertible_to_design;
         return;
      }

      std::array<char, 6> tmp{0, 0, 0, 0, 0, 0};
      detail::copy_token(type, sz, tmp, std::forward<Ctx>(ctx), std::forward<It0>(it), std::forward<It1>(end));
      if (bool(ctx.error)) {
         return;
      }

      if (std::memcmp(tmp.data(), "true", 5) == 0) {
         value = true;
      }
      else if (std::memcmp(tmp.data(), "false", 6) == 0) {
         value = false;
      }
      else {
         ctx.error = error_code::expected_true_or_false;
      }
   }

   template <auto Opts, class T, class It0>
   void decode_binary(T&& value, std::size_t sz, is_context auto&& ctx, It0&& it, auto&& end)
   {
      if (check_invalid_offset(ctx, it, end, sz * sizeof(std::uint8_t))) return;

      using V = range_value_t<std::decay_t<T>>;
      using Dst = std::remove_cvref_t<T>;

      if constexpr (resizable<Dst>) {
         value.resize(sz);
         if constexpr (check_shrink_to_fit(Opts) && has_shrink_to_fit<Dst>) {
            value.shrink_to_fit();
         }
      }
      else {
         if (sz > value.size()) {
            ctx.error = error_code::constraint_violated;
            return;
         }
      }

      if constexpr (sizeof(V) == sizeof(std::uint8_t)) {
         std::memcpy(value.data(), it, sz);
      }
      else {
         std::vector<std::uint8_t> buff(sz);
         std::memcpy(value.data(), it, sz);
         std::copy(buff.begin(), buff.end(), value.begin());
      }

      std::advance(it, sz);
   }

   template <is_context Ctx, class It0, class It1>
   GLZ_ALWAYS_INLINE std::size_t decode_list_header(Ctx&& ctx, It0&& it, It1&& end) noexcept
   {
      std::size_t arity;
      const auto type = get_type(arity, ctx, it, end, true);
      if (bool(ctx.error)) [[unlikely]] {
         return 0;
      }

      return detail::check_list_header(type, arity, ctx);
   }

   template <auto Opts, class T>
   GLZ_ALWAYS_INLINE void decode_list(std::size_t arity, T&& value, is_context auto&& ctx, auto&& it, auto&& end)
   {
      if constexpr (resizable<T>) {
         value.resize(arity);
         if constexpr (check_shrink_to_fit(Opts) && has_shrink_to_fit<T>) {
            value.shrink_to_fit();
         }
      }
      else {
         if (arity > value.size()) {
            ctx.error = error_code::syntax_error;
            return;
         }
      }

      using V = range_value_t<std::decay_t<T>>;
      for (std::size_t idx = 0; idx < arity; idx++) {
         V v;
         from<EETF, V>::template op<Opts>(v, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         value[idx] = std::move(v);
      }

      // a list decodable into a sequence must be proper: it ends with a NIL tail
      std::size_t tail{};
      const auto t = get_type(tail, ctx, it, end);
      if (bool(ctx.error)) [[unlikely]] {
         return;
      }
      if (t != eetf_tag::NIL) {
         ctx.error = error_code::syntax_error;
         return;
      }
      skip_term(ctx, it, end);
   }

   template <auto Opts, class T, is_context Ctx, class It0, class It1>
   GLZ_ALWAYS_INLINE void decode_sequence(T&& value, Ctx&& ctx, It0&& it, It1&& end)
   {
      std::size_t sz{};
      const auto type = get_type(sz, ctx, it, end, true);
      if (bool(ctx.error)) [[unlikely]] {
         return;
      }

      if (eetf::is_binary(type)) {
         decode_binary<Opts>(std::forward<T>(value), sz, std::forward<Ctx>(ctx),
                             std::forward<It0>(it), std::forward<It1>(end));
      }
      else if (eetf::is_list(type)) {
         if (eetf::is_string(type)) {
            std::string buff;
            detail::copy_token(type, sz, buff, std::forward<Ctx>(ctx), std::forward<It0>(it), std::forward<It1>(end));
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            if constexpr (resizable<T>) {
               value.resize(sz);
               if constexpr (check_shrink_to_fit(Opts) && has_shrink_to_fit<T>) {
                  value.shrink_to_fit();
               }
            }
            else {
               if (sz > value.size()) {
                  ctx.error = error_code::syntax_error;
                  return;
               }
            }
            std::copy(buff.begin(), buff.end(), value.begin());
         }
         else {
            sz = detail::check_list_header(type, sz, ctx);
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            decode_list<Opts>(sz, std::forward<T>(value), std::forward<Ctx>(ctx), std::forward<It0>(it),
                              std::forward<It1>(end));
         }
      }
      // else if tuple?
      else {
         ctx.error = error_code::elements_not_convertible_to_design;
      }
   }

   template <is_context Ctx, class It0, class It1>
   GLZ_ALWAYS_INLINE std::size_t decode_map_header(Ctx&& ctx, It0&& it, It1&& end) noexcept
   {
      std::size_t sz;
      const auto type = get_type(sz, ctx, it, end, true);
      if (bool(ctx.error)) [[unlikely]] {
         return 0;
      }

      if (type != eetf_tag::MAP) {
         ctx.error = error_code::syntax_error;
         return 0;
      }

      return sz;
   }

   template <is_context Ctx, class It0, class It1>
   GLZ_ALWAYS_INLINE std::size_t decode_tuple_header(Ctx&& ctx, It0&& it, It1&& end) noexcept
   {
      std::size_t sz;
      const auto type = get_type(sz, ctx, it, end, true);
      if (bool(ctx.error)) [[unlikely]] {
         return 0;
      }

      if (!eetf::is_tuple(type)) {
         ctx.error = error_code::syntax_error;
         return 0;
      }

      return sz;
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_version(Args&&... args)
   {
      detail::write_unit(static_cast<std::uint8_t>(eetf_magic_version), std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_boolean(const bool value, Args&&... args)
   {
      detail::write_unit(eetf_tag::SMALL_ATOM_UTF8, std::forward<Args>(args)...);

      using namespace std::string_view_literals;
      const std::string_view v{value ? "true"sv : "false"sv};
      detail::write_unit(static_cast<uint8_t>(v.size()), std::forward<Args>(args)...);
      detail::write_buffer(v, std::forward<Args>(args)...);
   }

   template <class T, class... Args>
   GLZ_ALWAYS_INLINE void encode_number(T&& value, Args&&... args)
   {
      using V = std::remove_cvref_t<T>;
      if constexpr (std::floating_point<V>) {
         double v = static_cast<double>(value);
         detail::write_unit(eetf_tag::FLOAT_NEW, std::forward<Args>(args)...);
         detail::write_unit<detail::BigEndian>(v, std::forward<Args>(args)...);
      }
      else {
         detail::write_integer(value, std::forward<Args>(args)...);
      }
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_atom_len(auto&& value, std::size_t sz, is_context auto&& ctx, auto&& b, auto&& ix)
   {
      if (sz > max_atom_len) {
         ctx.error = error_code::constraint_violated;
         return;
      }

      detail::write_unit(eetf_tag::ATOM_UTF8, ctx, b, ix);
      detail::write_unit<detail::BigEndian>(static_cast<uint16_t>(sz), ctx, b, ix);
      detail::write_buffer(value, ctx, b, ix);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_atom(auto&& value, Args&&... args)
   {
      encode_atom_len(value, value.size(), std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_string(auto&& value, Args&&... args)
   {
      const auto len = value.size();
      if (len == 0) {
         detail::write_unit(eetf_tag::NIL, std::forward<Args>(args)...);
         return;
      }

      // TODO tests
      if (len <= 0xFFFF) {
         detail::write_unit(eetf_tag::STRING, std::forward<Args>(args)...);
         detail::write_unit<detail::BigEndian>(static_cast<uint16_t>(len), std::forward<Args>(args)...);
         detail::write_buffer(value, std::forward<Args>(args)...);
         return;
      }

      // The LIST arity is exactly 4 bytes on the wire, so narrow the size first:
      // write_unit memcpys sizeof(the argument) bytes.
      detail::write_unit(eetf_tag::LIST, std::forward<Args>(args)...);
      detail::write_unit<detail::BigEndian>(static_cast<uint32_t>(len), std::forward<Args>(args)...);

      for (const auto& c : value) {
         detail::write_unit(eetf_tag::SMALL_INTEGER, std::forward<Args>(args)...);
         detail::write_unit(c, std::forward<Args>(args)...);
      }

      detail::write_unit(eetf_tag::NIL, std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_tuple_header(std::uint32_t arity, Args&&... args)
   {
      if (arity <= 0xFF) {
         detail::write_unit(eetf_tag::SMALL_TUPLE, std::forward<Args>(args)...);
         detail::write_unit(static_cast<uint8_t>(arity), std::forward<Args>(args)...);
      }
      else {
         // TODO tests
         detail::write_unit(eetf_tag::LARGE_TUPLE, std::forward<Args>(args)...);
         detail::write_unit<detail::BigEndian>(arity, std::forward<Args>(args)...);
      }
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_list_header(std::uint32_t arity, Args&&... args)
   {
      if (arity == 0) {
         detail::write_unit(eetf_tag::NIL, std::forward<Args>(args)...);
         return;
      }

      detail::write_unit(eetf_tag::LIST, std::forward<Args>(args)...);
      detail::write_unit<detail::BigEndian>(arity, std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_list_tail(Args&&... args)
   {
      encode_list_header(0u, std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_map_header(std::uint32_t arity, Args&&... args)
   {
      detail::write_unit(eetf_tag::MAP, std::forward<Args>(args)...);
      detail::write_unit<detail::BigEndian>(arity, std::forward<Args>(args)...);
   }

} // namespace glz
