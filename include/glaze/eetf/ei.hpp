#pragma once

#include <ranges>

#include <ei.h>

#include "defs.hpp"
#include "types.hpp"

#include <glaze/concepts/container_concepts.hpp>
#include <glaze/core/common.hpp>
#include <glaze/core/context.hpp>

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

   using header_pair = std::pair<std::size_t, std::size_t>;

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
         static void read(V&& v, is_context auto&& ctx, auto&& it, auto&& end)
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
         }

         template <int_t V>
         static void reada(V&& v, auto&& ctx, auto&& it, auto&& end)
         {
            read<V>(v, ctx, it, end);
            if (bool(ctx.error)) {
               return;
            }

            std::advance(it, sizeof(V));
         }
      };

      using lereader = reader<LittleEndian>;
      using bereader = reader<BigEndian>;

      template <class F, is_context Ctx, class It0, class It1>
      GLZ_ALWAYS_INLINE void decode_impl(F&& func, Ctx&& ctx, It0&& it, It1&& end)
      {
         int index{};
         if (func(reinterpret_cast<const char*>(it), &index) < 0) [[unlikely]] {
            ctx.error = error_code::parse_number_failure;
            return;
         }

         if (check_invalid_offset(ctx, it, end, index)) return;
         std::advance(it, index);
      }

      template <output_buffer B, class IX>
      [[nodiscard]] GLZ_ALWAYS_INLINE std::size_t resize_buffer(B&& b, IX&& ix, std::size_t index)
      {
         if (b.size() < ix + index) {
            b.resize((std::max)(b.size() * 2, ix + index));
         }

         return ix;
      }

      template <typename Endian = LittleEndian>
      GLZ_ALWAYS_INLINE void write_type(auto&& value, auto&& /* ctx */, auto&& b, auto&& ix)
      {
         using V = std::decay_t<decltype(value)>;
         constexpr auto n = sizeof(V);
         ix = resize_buffer(b, ix, n);

         constexpr auto is_volatile = std::is_volatile_v<std::remove_reference_t<decltype(value)>>;
         if constexpr (std::is_same_v<Endian, LittleEndian>) {
            if constexpr (is_volatile) {
               const V temp = value;
               std::memcpy(&b[ix], &temp, n);
            }
            else {
               std::memcpy(&b[ix], &value, n);
            }
         }
         else {
            if constexpr (is_volatile) {
               const V temp = value;
               const auto view = std::views::counted(reinterpret_cast<const uint8_t*>(&temp), n);
               std::copy(std::ranges::rbegin(view), std::ranges::rend(view), &b[ix]);
            }
            else {
               const auto view = std::views::counted(reinterpret_cast<const uint8_t*>(&value), n);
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
         const auto check_min_value = [value]() -> bool {
            if constexpr (std::is_signed_v<V>) {
               return value >= std::numeric_limits<int32_t>::min();
            }
            else {
               return true;
            }
         };

         if (value < 256 && value >= 0) {
            write_type(eetf_tag::SMALL_INTEGER, ctx, b, ix);
            write_type(static_cast<uint8_t>(value), ctx, b, ix);
         }
         else if (value <= std::numeric_limits<int32_t>::max() && check_min_value()) {
            // TODO tests
            write_type(eetf_tag::INTEGER, ctx, b, ix);
            write_type(static_cast<int32_t>(value), ctx, b, ix);
         }
         else {
            // TODO tests
            uint8_t arity = 0;

            using UV = std::make_unsigned_t<std::remove_cvref_t<V>>;
            UV uv = [value]() -> UV {
               if constexpr (std::is_signed_v<V>) {
                  return static_cast<UV>(std::abs(value));
               }
               else {
                  return value;
               }
            }();

            write_type(eetf_tag::SMALL_BIG, ctx, b, ix);
            auto arity_ix = ix; // store index to write later
            write_type(arity, ctx, b, ix);
            write_type(uint8_t(value < 0), ctx, b, ix);
            while (uv) {
               write_type(static_cast<uint8_t>(uv & 0xFF), ctx, b, ix);
               uv >>= 8;
               arity++;
            }
            write_type(arity, ctx, b, arity_ix);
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

            case eetf_tag::FLOAT_NEW:
               type = eetf_tag::FLOAT;
               break;

            case eetf_tag::LARGE_TUPLE:
            case eetf_tag::LIST:
            case eetf_tag::MAP:
            case eetf_tag::BINARY:
            case eetf_tag::BIT_BINARY: {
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


            case eetf_tag::INTEGER:
            case eetf_tag::SMALL_INTEGER:
            case eetf_tag::NIL:
               break;

            case eetf_tag::FLOAT: // unsupported string float format (yet)
            case eetf_tag::NEW_PID:
            case eetf_tag::V4_PORT:
            case eetf_tag::NEW_PORT:
            case eetf_tag::NEWER_REFERENCE:
            case eetf_tag::PORT:
            case eetf_tag::PID:
            case eetf_tag::EXPORT:
            case eetf_tag::NEW_REFERENCE:
            case eetf_tag::REFERENCE:
            case eetf_tag::NEW_FUN:
            case eetf_tag::FUN:
            default:
               ctx.error = error_code::feature_not_supported;
               break;
            }
         }

         void advance(is_context auto&& ctx, auto&& it, auto&& end)
         {
            if (check_invalid_offset(ctx, it, end, off_)) return;
            std::advance(it, off_);
         }

         size_t sz;
         eetf_tag type;

        private:
         ptrdiff_t off_;
      };

      template <has_size V, class It0, class It1>
      GLZ_ALWAYS_INLINE void mem_copy(glz::eetf_tag type, std::size_t sz, V&& value, is_context auto&& ctx, It0&& it, It1&& end)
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

   } // namespace detail

   template <class It0, class It1>
   GLZ_ALWAYS_INLINE eetf_tag get_type(size_t& s, is_context auto&& ctx, It0&& it, It1&& end, bool advance = false)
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
      detail::lereader::reada(v, ctx, it, end);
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
   auto skip_term(is_context auto&& ctx, It0&& it, It1&& end) noexcept
   {
      int index{};
      if (ei_skip_term(reinterpret_cast<const char*>(it), &index) < 0) {
         ctx.error = error_code::syntax_error;
         index = 0;
      }

      if (check_invalid_offset(ctx, it, end, index)) return;
      std::advance(it, index);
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
         std::uint64_t v;
         detail::bereader::reada(v, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         if constexpr (std::floating_point<V>) {
            if constexpr (sizeof(V) == sizeof(std::uint64_t))
               std::memcpy(&value, &v, sizeof(v));
            else
               ctx.error = error_code::elements_not_convertible_to_design;
         }
         else {
            value = static_cast<V>(v);
         }
         return;
      } else if (type == eetf_tag::INTEGER) {
         std::uint32_t v;
         detail::bereader::reada(v, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         value = static_cast<V>(v);
      } else if (type == eetf_tag::SMALL_INTEGER) {
         std::uint8_t v;
         detail::lereader::reada(v, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         value = static_cast<V>(v);
      }

      // Cast the scratch value through V (the decayed value type), never T. T is a forwarding
      // reference, so static_cast<T>(v) forms a reference cast that fails to compile when the
      // scratch type (long / long long) is a distinct type of the same width as V -- e.g. on
      // platforms where int64_t is long long while long is also 64-bit (macOS/LLP64-style).
      // if constexpr (std::floating_point<V>) {
      //    double v;
      //    detail::decode_impl([&](const char* buf, int* index) { return ei_decode_double(buf, index, &v); },
      //                        std::forward<Ctx>(ctx), std::forward<It0>(it), std::forward<It1>(end));
      //    value = static_cast<V>(v);
      // }
      // else {
      // if constexpr (sizeof(V) > sizeof(long)) {
      //    if constexpr (std::is_signed_v<V>) {
      //       long long v;
      //       detail::decode_impl([&](const char* buf, int* index) { return ei_decode_longlong(buf, index, &v); },
      //                           std::forward<Ctx>(ctx), std::forward<It0>(it), std::forward<It1>(end));
      //       value = static_cast<V>(v);
      //    }
      //    else {
      //       unsigned long long v;
      //       detail::decode_impl([&](const char* buf, int* index) { return ei_decode_ulonglong(buf, index, &v); },
      //                           std::forward<Ctx>(ctx), std::forward<It0>(it), std::forward<It1>(end));
      //       value = static_cast<V>(v);
      //    }
      // }
      // else {
      //    if constexpr (std::is_signed_v<V>) {
      //       long v;
      //       detail::decode_impl([&](const char* buf, int* index) { return ei_decode_long(buf, index, &v); },
      //                           std::forward<Ctx>(ctx), std::forward<It0>(it), std::forward<It1>(end));
      //       value = static_cast<V>(v);
      //    }
      //    else {
      //       unsigned long v;
      //       detail::decode_impl([&](const char* buf, int* index) { return ei_decode_ulong(buf, index, &v); },
      //                           std::forward<Ctx>(ctx), std::forward<It0>(it), std::forward<It1>(end));
      //       value = static_cast<V>(v);
      //    }
      // }
      // }
   }

   template <has_size V, is_context Ctx, class It0, class It1>
   GLZ_ALWAYS_INLINE void decode_token(V&& value, Ctx&& ctx, It0&& it, It1&& end)
   {
      std::size_t sz;
      const auto type = get_type(sz, ctx, it, end, true);
      if (bool(ctx.error)) [[unlikely]] {
         return;
      }

      detail::mem_copy(type, sz, std::forward<V>(value), std::forward<Ctx>(ctx), std::forward<It0>(it), std::forward<It1>(end));
   }

   template <class It0, class It1>
   GLZ_ALWAYS_INLINE void decode_boolean(auto&& value, is_context auto&& ctx, It0&& it, It1&& end) noexcept
   {
      std::array<char, 6> tmp{0, 0, 0, 0, 0, 0};
      decode_token(tmp, ctx, it, end);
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

      [[maybe_unused]] long szl{};
      if constexpr (sizeof(V) == sizeof(std::uint8_t)) {
         detail::decode_impl(
            [&](const char* buf, int* index) { return ei_decode_binary(buf, index, value.data(), &szl); }, ctx, it,
            end);
      }
      else {
         std::vector<std::uint8_t> buff(sz);
         detail::decode_impl(
            [&](const char* buf, int* index) { return ei_decode_binary(buf, index, buff.data(), &szl); }, ctx, it, end);
         std::copy(buff.begin(), buff.end(), value.begin());
      }
   }

   template <is_context Ctx, class It>
   GLZ_ALWAYS_INLINE auto decode_list_header(Ctx&& ctx, It&& it) noexcept
   {
      int arity{};
      int index{};
      if (ei_decode_list_header(reinterpret_cast<const char*>(it), &index, &arity) < 0) [[unlikely]] {
         ctx.error = error_code::syntax_error;
         return header_pair(-1ull, -1ull);
      }

      return header_pair(static_cast<std::size_t>(arity), static_cast<std::size_t>(index));
   }

   template <auto Opts, class T>
   GLZ_ALWAYS_INLINE void decode_list(T&& value, is_context auto&& ctx, auto&& it, auto&& end)
   {
      using V = range_value_t<std::decay_t<T>>;

      auto [arity, index] = decode_list_header(ctx, it);
      if (bool(ctx.error)) {
         return;
      }

      if constexpr (resizable<T>) {
         value.resize(arity);
         if constexpr (check_shrink_to_fit(Opts) && has_shrink_to_fit<T>) {
            value.shrink_to_fit();
         }
      }
      else {
         if (static_cast<std::size_t>(arity) > value.size()) {
            ctx.error = error_code::syntax_error;
            return;
         }
      }

      if (check_invalid_offset(ctx, it, end, index)) return;
      std::advance(it, index);

      for (std::size_t idx = 0; idx < arity; idx++) {
         V v;
         from<EETF, V>::template op<Opts>(v, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         value[idx] = std::move(v);
      }

      // handle elang list endings
      // TODO get flag from decode header?
      const auto t = get_type(arity, ctx, it, end);
      if (bool(ctx.error)) [[unlikely]] {
         return;
      }
      if (t == eetf_tag::NIL) {
         skip_term(ctx, it, end);
      }
   }

   template <auto Opts, class T, is_context Ctx, class It0, class It1>
   GLZ_ALWAYS_INLINE void decode_sequence(T&& value, Ctx&& ctx, It0&& it, It1&& end)
   {
      std::size_t sz{};
      const auto type = get_type(sz, ctx, it, end);
      if (bool(ctx.error)) [[unlikely]] {
         return;
      }

      if (eetf::is_binary(type)) {
         decode_binary<Opts>(std::forward<T>(value), static_cast<std::size_t>(sz), std::forward<Ctx>(ctx),
                             std::forward<It0>(it), std::forward<It1>(end));
      }
      else if (eetf::is_list(type)) {
         if (eetf::is_string(type)) {
            std::string buff;
            decode_token(buff, std::forward<Ctx>(ctx), std::forward<It0>(it),
                             std::forward<It1>(end));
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
               if (static_cast<std::size_t>(sz) > value.size()) {
                  ctx.error = error_code::syntax_error;
                  return;
               }
            }
            std::copy(buff.begin(), buff.end(), value.begin());
         }
         else {
            decode_list<Opts>(std::forward<T>(value), std::forward<Ctx>(ctx), std::forward<It0>(it), std::forward<It1>(end));
         }
      }
      // else if tuple?
      else {
         ctx.error = error_code::elements_not_convertible_to_design;
      }
   }

   template <is_context Ctx, class It>
   GLZ_ALWAYS_INLINE auto decode_map_header(Ctx&& ctx, It&& it) noexcept
   {
      int arity{};
      int index{};
      if (ei_decode_map_header(reinterpret_cast<const char*>(it), &index, &arity) < 0) [[unlikely]] {
         ctx.error = error_code::syntax_error;
         return header_pair(-1ull, -1ull);
      }

      return header_pair(static_cast<std::size_t>(arity), static_cast<std::size_t>(index));
   }

   template <is_context Ctx, class It>
   GLZ_ALWAYS_INLINE auto decode_tuple_header(Ctx&& ctx, It&& it) noexcept
   {
      int arity{};
      int index{};
      if (ei_decode_tuple_header(reinterpret_cast<const char*>(it), &index, &arity) < 0) [[unlikely]] {
         ctx.error = error_code::syntax_error;
         return header_pair(-1ull, -1ull);
      }

      return header_pair(static_cast<std::size_t>(arity), static_cast<std::size_t>(index));
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_version(Args&&... args)
   {
      detail::write_type(static_cast<std::uint8_t>(eetf_magic_version), std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_boolean(const bool value, Args&&... args)
   {
      detail::write_type(eetf_tag::SMALL_ATOM_UTF8, std::forward<Args>(args)...);

      using namespace std::string_view_literals;
      const std::string_view v{value ? "true"sv : "false"sv};
      detail::write_type(static_cast<uint8_t>(v.size()), std::forward<Args>(args)...);
      detail::write_buffer(v, std::forward<Args>(args)...);
   }

   template <class T, class... Args>
   GLZ_ALWAYS_INLINE void encode_number(T&& value, Args&&... args)
   {
      using V = std::remove_cvref_t<T>;
      if constexpr (std::floating_point<V>) {
         detail::write_type(eetf_tag::FLOAT_NEW, std::forward<Args>(args)...);
         detail::write_type<detail::BigEndian>(value, std::forward<Args>(args)...);
      }
      else {
         detail::write_integer(value, std::forward<Args>(args)...);
      }
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_atom_len(auto&& value, std::size_t sz, is_context auto&& ctx, auto&& b, auto&& ix)
   {
      if (sz > max_atom_len) {
         ctx.error = error_code::seek_failure;
         return;
      }

      detail::write_type(eetf_tag::ATOM_UTF8, ctx, b, ix);
      detail::write_type<detail::BigEndian>(static_cast<uint16_t>(sz), ctx, b, ix);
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
         detail::write_type(eetf_tag::NIL, std::forward<Args>(args)...);
         return;
      }

      // TODO tests
      if (len <= 0xFFFF) {
         detail::write_type(eetf_tag::STRING, std::forward<Args>(args)...);
         detail::write_type<detail::BigEndian>(static_cast<uint16_t>(len), std::forward<Args>(args)...);
         detail::write_buffer(value, std::forward<Args>(args)...);
         return;
      }

      // TODO tests
      detail::write_type(eetf_tag::LIST, std::forward<Args>(args)...);
      detail::write_type<detail::BigEndian>(len, std::forward<Args>(args)...);

      for (const auto & c : value) {
         detail::write_type(eetf_tag::SMALL_INTEGER, std::forward<Args>(args)...);
         detail::write_type(c, std::forward<Args>(args)...);
      }

      detail::write_type(eetf_tag::NIL, std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_tuple_header(std::uint32_t arity, Args&&... args)
   {
      if (arity <= 0xFF) {
         detail::write_type(eetf_tag::SMALL_TUPLE, std::forward<Args>(args)...);
         detail::write_type(static_cast<uint8_t>(arity), std::forward<Args>(args)...);
      } else {
         // TODO tests
         detail::write_type(eetf_tag::LARGE_TUPLE, std::forward<Args>(args)...);
         detail::write_type<detail::BigEndian>(arity, std::forward<Args>(args)...);
      }
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_list_header(std::uint32_t arity, Args&&... args)
   {
      if (arity == 0) {
         detail::write_type(eetf_tag::NIL, std::forward<Args>(args)...);
         return;
      }

      detail::write_type(eetf_tag::LIST, std::forward<Args>(args)...);
      detail::write_type<detail::BigEndian>(arity, std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_list_tail(Args&&... args)
   {
      encode_list_header(0u, std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_map_header(std::uint32_t arity, Args&&... args)
   {
      detail::write_type(eetf_tag::MAP, std::forward<Args>(args)...);
      detail::write_type<detail::BigEndian>(arity, std::forward<Args>(args)...);
   }

} // namespace glz
