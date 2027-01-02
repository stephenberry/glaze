#pragma once

#include <ei.h>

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

   // The ei API takes no buffer length. ei_get_type and every ei_decode_* read the bytes that
   // follow the cursor with nothing to stop at, so a check_invalid_offset placed after such a
   // call reports an over-read that has already happened. The two helpers below bound a term
   // against `end` before it is handed to ei: header_extent for the fixed leading bytes a
   // decoder reads to learn a term's length, term_extent for the whole term.
   //
   // A read that runs past `end` is unexpected_end and a tag ei does not know is syntax_error,
   // which is what ei itself would have reported, only before it touched memory it does not own.

   namespace detail
   {
      // Bytes after the tag that hold its fixed-width fields or its length field, or size_t(-1)
      // for a tag ei does not define. Nil has none. The nested-atom types (pid, port, reference)
      // and export only ever reach ei_get_type from here, which reads their tag alone; every
      // other path through them goes via term_extent, which measures the nested terms itself.
      constexpr size_t tag_field_bytes(uint8_t tag) noexcept
      {
         switch (tag) {
         case ERL_SMALL_INTEGER_EXT:
         case ERL_SMALL_ATOM_EXT:
         case ERL_SMALL_ATOM_UTF8_EXT:
         case ERL_SMALL_BIG_EXT:
         case ERL_SMALL_TUPLE_EXT:
            return 1;
         case ERL_ATOM_EXT:
         case ERL_ATOM_UTF8_EXT:
         case ERL_STRING_EXT:
         case ERL_NEW_REFERENCE_EXT:
         case ERL_NEWER_REFERENCE_EXT:
            return 2;
         case ERL_INTEGER_EXT:
         case ERL_LARGE_BIG_EXT:
         case ERL_LIST_EXT:
         case ERL_LARGE_TUPLE_EXT:
         case ERL_MAP_EXT:
         case ERL_BINARY_EXT:
         case ERL_FUN_EXT:
         case ERL_NEW_FUN_EXT:
            return 4;
         case ERL_BIT_BINARY_EXT:
            return 5;
         case ERL_FLOAT_EXT:
            return 31;
         case NEW_FLOAT_EXT:
            return 8;
         case ERL_NIL_EXT:
         case ERL_PID_EXT:
         case ERL_NEW_PID_EXT:
         case ERL_PORT_EXT:
         case ERL_NEW_PORT_EXT:
         case ERL_V4_PORT_EXT:
         case ERL_REFERENCE_EXT:
         case ERL_EXPORT_EXT:
            return 0;
         default:
            return size_t(-1);
         }
      }
   }

   // The bytes ei reads for the leading fields of the term at `it`: its tag plus the fixed
   // width or length field that follows it. Enough for ei_get_type and the *_header decoders.
   template <class It, class End>
   [[nodiscard]] GLZ_ALWAYS_INLINE bool header_extent(is_context auto& ctx, const It& it, const End& end,
                                                      size_t& extent) noexcept
   {
      if (it >= end) [[unlikely]] {
         ctx.error = error_code::unexpected_end;
         return false;
      }
      const size_t field = detail::tag_field_bytes(static_cast<uint8_t>(*it));
      if (field == size_t(-1)) [[unlikely]] {
         ctx.error = error_code::syntax_error;
         return false;
      }
      if (static_cast<size_t>(end - it) < 1 + field) [[unlikely]] {
         ctx.error = error_code::unexpected_end;
         return false;
      }
      extent = 1 + field;
      return true;
   }

   // The bytes the whole term at `it` occupies. Walks containers iteratively the way
   // ei_skip_term does: `pending` counts the terms still to be consumed, the children of every
   // container entered and the tail of every list, so nesting costs no stack. Every read is
   // bounded by `end`, and since each pending term needs at least one byte a count larger than
   // what is left is refused at once rather than looped over.
   template <class It, class End>
   [[nodiscard]] bool term_extent(is_context auto& ctx, const It& it, const End& end, size_t& extent) noexcept
   {
      const size_t size = static_cast<size_t>(end - it);
      size_t pos{};
      uint64_t pending{1};

      // pos <= size always, so the subtraction in `fits` never wraps.
      auto fits = [&](size_t n) noexcept -> bool {
         if (size - pos < n) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return false;
         }
         return true;
      };
      auto byte_at = [&](size_t p) noexcept { return static_cast<uint8_t>(it[p]); };
      auto take8 = [&](uint64_t& v) noexcept -> bool {
         if (!fits(1)) return false;
         v = byte_at(pos);
         ++pos;
         return true;
      };
      auto take16 = [&](uint64_t& v) noexcept -> bool {
         if (!fits(2)) return false;
         v = (uint64_t(byte_at(pos)) << 8) | byte_at(pos + 1);
         pos += 2;
         return true;
      };
      auto take32 = [&](uint64_t& v) noexcept -> bool {
         if (!fits(4)) return false;
         v = (uint64_t(byte_at(pos)) << 24) | (uint64_t(byte_at(pos + 1)) << 16) | (uint64_t(byte_at(pos + 2)) << 8) |
             byte_at(pos + 3);
         pos += 4;
         return true;
      };
      // A length-prefixed run of `width` length bytes followed by `n` payload bytes.
      auto sized = [&](size_t width, uint64_t& n) noexcept -> bool {
         if (!fits(width)) return false;
         n = 0;
         for (size_t i = 0; i < width; ++i) {
            n = (n << 8) | byte_at(pos + i);
         }
         pos += width;
         if (!fits(static_cast<size_t>(n))) return false;
         pos += static_cast<size_t>(n);
         return true;
      };
      // The atom that pid, port and reference terms carry after their tag, measured the way
      // ei's get_atom reads it: its own tag, a one or two byte length, then the name.
      auto atom = [&]() noexcept -> bool {
         if (!fits(1)) return false;
         const uint8_t tag = byte_at(pos);
         ++pos;
         uint64_t n{};
         switch (tag) {
         case ERL_SMALL_ATOM_EXT:
         case ERL_SMALL_ATOM_UTF8_EXT:
            return sized(1, n);
         case ERL_ATOM_EXT:
         case ERL_ATOM_UTF8_EXT:
            return sized(2, n);
         default:
            ctx.error = error_code::syntax_error;
            return false;
         }
      };
      // A pid (atom, 4 + 4 + creation), port (atom, id + creation) or reference (atom, id +
      // creation), the creation being one byte in the old forms and four in the new.
      auto node_id = [&](size_t tail) noexcept -> bool { return atom() && fits(tail) && (pos += tail, true); };

      while (pending > 0) {
         --pending;
         uint64_t n{};
         if (!take8(n)) return false;
         const char tag = static_cast<char>(n);
         switch (tag) {
         case ERL_NIL_EXT:
            break;
         case ERL_SMALL_INTEGER_EXT:
            if (!fits(1)) return false;
            ++pos;
            break;
         case ERL_INTEGER_EXT:
            if (!fits(4)) return false;
            pos += 4;
            break;
         case ERL_FLOAT_EXT: // a formatted float, 31 bytes of text
            if (!fits(31)) return false;
            pos += 31;
            break;
         case NEW_FLOAT_EXT:
            if (!fits(8)) return false;
            pos += 8;
            break;
         case ERL_ATOM_EXT:
         case ERL_ATOM_UTF8_EXT:
            if (!sized(2, n)) return false;
            break;
         case ERL_SMALL_ATOM_EXT:
         case ERL_SMALL_ATOM_UTF8_EXT:
            if (!sized(1, n)) return false;
            break;
         case ERL_STRING_EXT:
         case ERL_BINARY_EXT:
            if (!sized(tag == ERL_STRING_EXT ? 2 : 4, n)) return false;
            break;
         case ERL_BIT_BINARY_EXT: // byte count, then the 1..8 used bits of the last byte
            if (!sized(4, n)) return false;
            if (!fits(1)) return false;
            ++pos;
            break;
         case ERL_SMALL_BIG_EXT: // digit bytes, then the sign
         case ERL_LARGE_BIG_EXT:
            if (!sized(tag == ERL_SMALL_BIG_EXT ? 1 : 4, n)) return false;
            if (!fits(1)) return false;
            ++pos;
            break;
         case ERL_PID_EXT:
            if (!node_id(9)) return false;
            break;
         case ERL_NEW_PID_EXT:
            if (!node_id(12)) return false;
            break;
         case ERL_PORT_EXT:
         case ERL_REFERENCE_EXT:
            if (!node_id(5)) return false;
            break;
         case ERL_NEW_PORT_EXT:
            if (!node_id(8)) return false;
            break;
         case ERL_V4_PORT_EXT:
            if (!node_id(12)) return false;
            break;
         case ERL_NEW_REFERENCE_EXT: // 2 byte count precedes the atom; one byte creation
         case ERL_NEWER_REFERENCE_EXT: // 2 byte count precedes the atom; four byte creation
            if (!take16(n)) return false;
            if (!atom()) return false;
            {
               // n is the count here, so the form comes from the tag
               const size_t body = (tag == ERL_NEW_REFERENCE_EXT ? 1 : 4) + 4 * static_cast<size_t>(n);
               if (!fits(body)) return false;
               pos += body;
            }
            break;
         case ERL_SMALL_TUPLE_EXT:
            if (!take8(n)) return false;
            pending += n;
            break;
         case ERL_LARGE_TUPLE_EXT:
            if (!take32(n)) return false;
            pending += n;
            break;
         case ERL_MAP_EXT:
            if (!take32(n)) return false;
            pending += 2 * n;
            break;
         case ERL_LIST_EXT: // n elements, then the tail term
            if (!take32(n)) return false;
            pending += n + 1;
            break;
         case ERL_FUN_EXT: // free variable count, then pid, module, index, uniq and the variables
            if (!take32(n)) return false;
            pending += 4 + n;
            break;
         case ERL_EXPORT_EXT: // module atom, function atom, arity
            pending += 3;
            break;
         case ERL_NEW_FUN_EXT: // a size covering everything after the tag, the size included
            if (!take32(n)) return false;
            if (n < 4) {
               ctx.error = error_code::syntax_error;
               return false;
            }
            if (!fits(static_cast<size_t>(n - 4))) return false;
            pos += static_cast<size_t>(n - 4);
            break;
         default:
            ctx.error = error_code::syntax_error;
            return false;
         }
         // Every pending term needs at least one byte, so one more pending than bytes left is a
         // truncated container. This also caps pending, keeping the additions above in range.
         if (pending > size - pos) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return false;
         }
      }
      extent = pos;
      return true;
   }

   using header_pair = std::pair<std::size_t, std::size_t>;

   namespace detail
   {
      template <class F, is_context Ctx, class It0, class It1>
      GLZ_ALWAYS_INLINE void decode_impl(F&& func, Ctx&& ctx, It0&& it, It1&& end) noexcept
      {
         // The decoder reads the term's whole body from the buffer (a bignum's digits, an atom's
         // name), so what it will touch has to be within `end` before it is called, not after.
         size_t extent{};
         if (!term_extent(ctx, it, end, extent)) return;

         int index{};
         if (func(reinterpret_cast<const char*>(it), &index) < 0) [[unlikely]] {
            ctx.error = error_code::parse_number_failure;
            return;
         }

         if (check_invalid_offset(ctx, it, end, index)) return;
         std::advance(it, index);
      }

      template <output_buffer B, class IX>
      [[nodiscard]] GLZ_ALWAYS_INLINE int resize_buffer(B&& b, IX&& ix, int index)
      {
         if (b.size() < static_cast<std::size_t>(index)) {
            b.resize((std::max)(b.size() * 2, static_cast<std::size_t>(index)));
         }

         return static_cast<int>(ix);
      }

      template <class F, is_context Ctx, class B, class IX>
      GLZ_ALWAYS_INLINE void encode_impl(F&& func, Ctx&& ctx, B&& b, IX&& ix)
      {
         int index{static_cast<int>(ix)};
         if (func(nullptr, &index) < 0) {
            ctx.error = error_code::seek_failure;
            return;
         }

         index = resize_buffer(b, ix, index);
         if (func(reinterpret_cast<char*>(b.data()), &index) < 0) {
            ctx.error = error_code::seek_failure;
            return;
         }

         ix = index;
      }

   } // namespace detail

   template <class It, class End>
   [[nodiscard]] GLZ_ALWAYS_INLINE int decode_version(is_context auto&& ctx, It&& it, End&& end) noexcept
   {
      if (it >= end) [[unlikely]] {
         ctx.error = error_code::unexpected_end;
         return -1;
      }

      int index{};
      int version{};
      if (ei_decode_version(reinterpret_cast<const char*>(it), &index, &version) < 0) [[unlikely]] {
         ctx.error = error_code::syntax_error;
         return -1;
      }

      std::advance(it, index);
      return version;
   }

   template <class It, class End>
   GLZ_ALWAYS_INLINE int get_type(is_context auto&& ctx, It&& it, End&& end) noexcept
   {
      size_t extent{};
      if (!header_extent(ctx, it, end, extent)) {
         return -1;
      }

      int type{};
      int size{};
      int index{};
      if (ei_get_type(reinterpret_cast<const char*>(it), &index, &type, &size) < 0) {
         ctx.error = error_code::syntax_error;
         return -1;
      }

      return type;
   }

   template <class It0, class It1>
   auto skip_term(is_context auto&& ctx, It0&& it, It1&& end) noexcept
   {
      // Not ei_skip_term: it walks the term with no end to stop at, so a truncated value would
      // be read past the buffer before any check on its index could run. term_extent performs
      // the same walk bounded by `end`, and the skip is then only the advance.
      size_t extent{};
      if (term_extent(ctx, it, end, extent)) {
         std::advance(it, extent);
      }
   }

   template <num_t T, class... Args>
   GLZ_ALWAYS_INLINE void decode_number(T&& value, Args&&... args) noexcept
   {
      using V = std::remove_cvref_t<T>;
      // Cast the scratch value through V (the decayed value type), never T. T is a forwarding
      // reference, so static_cast<T>(v) forms a reference cast that fails to compile when the
      // scratch type (long / long long) is a distinct type of the same width as V -- e.g. on
      // platforms where int64_t is long long while long is also 64-bit (macOS/LLP64-style).
      if constexpr (std::floating_point<std::remove_cvref_t<T>>) {
         double v;
         detail::decode_impl([&](const char* buf, int* index) { return ei_decode_double(buf, index, &v); },
                             std::forward<Args>(args)...);
         value = static_cast<std::remove_cvref_t<T>>(v);
      }
      else {
         if constexpr (sizeof(V) > sizeof(long)) {
            if constexpr (std::is_signed_v<V>) {
               long long v;
               detail::decode_impl([&](const char* buf, int* index) { return ei_decode_longlong(buf, index, &v); },
                                   std::forward<Args>(args)...);
               value = static_cast<V>(v);
            }
            else {
               unsigned long long v;
               detail::decode_impl([&](const char* buf, int* index) { return ei_decode_ulonglong(buf, index, &v); },
                                   std::forward<Args>(args)...);
               value = static_cast<V>(v);
            }
         }
         else {
            if constexpr (std::is_signed_v<V>) {
               long v;
               detail::decode_impl([&](const char* buf, int* index) { return ei_decode_long(buf, index, &v); },
                                   std::forward<Args>(args)...);
               value = static_cast<V>(v);
            }
            else {
               unsigned long v;
               detail::decode_impl([&](const char* buf, int* index) { return ei_decode_ulong(buf, index, &v); },
                                   std::forward<Args>(args)...);
               value = static_cast<V>(v);
            }
         }
      }
   }

   template <class It0, class It1>
   GLZ_ALWAYS_INLINE void decode_token(auto&& value, is_context auto&& ctx, It0&& it, It1&& end)
   {
      size_t extent{};
      if (!header_extent(ctx, it, end, extent)) return;

      int index{};
      int type{};
      int sz{};
      if (ei_get_type(reinterpret_cast<const char*>(it), &index, &type, &sz) < 0) [[unlikely]] {
         ctx.error = error_code::syntax_error;
         return;
      }

      if (check_invalid_offset(ctx, it, end, sz)) return;

      // ei_get_type reports sz as the on-wire token length without the terminating NUL, while
      // ei_decode_atom/ei_decode_string write the token plus a NUL. Sizing a buffer to exactly
      // sz would let that NUL be written one byte past the end (heap overflow on attacker-
      // controlled atoms/strings), so each branch must reserve room for the terminator.
      if (eetf::is_atom(type)) {
         // ei_decode_atom writes the Latin-1 name + a NUL; for a UTF-8 atom the decoded length is
         // <= sz, and the NUL is never counted in sz. Decode into a bounded scratch buffer (the
         // size ei itself uses for atom names; ei_decode_atom caps its own write at MAXATOMLEN and
         // errors rather than overrunning) and copy out the real length, so we neither overrun nor
         // leave trailing bytes.
         char buffer[MAXATOMLEN_UTF8];
         detail::decode_impl([&](const char* buf, int* index) { return ei_decode_atom(buf, index, buffer); }, ctx, it,
                             end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         const std::size_t len = std::char_traits<char>::length(buffer);
         value.resize(len);
         std::char_traits<char>::copy(value.data(), buffer, len);
      }
      else {
         // ei_decode_string writes sz bytes + a NUL; an Erlang string may contain embedded NULs,
         // so its length is sz, not strlen. Size to sz + 1 for the NUL, then trim it off.
         value.resize(static_cast<std::size_t>(sz) + 1);
         detail::decode_impl([&](const char* buf, int* index) { return ei_decode_string(buf, index, value.data()); },
                             ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         value.resize(static_cast<std::size_t>(sz));
      }
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void decode_boolean(auto&& value, Args&&... args) noexcept
   {
      int v{};
      detail::decode_impl([&](const char* buf, int* index) { return ei_decode_boolean(buf, index, &v); },
                          std::forward<Args>(args)...);
      value = v != 0;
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

   template <is_context Ctx, class It, class End>
   GLZ_ALWAYS_INLINE auto decode_list_header(Ctx&& ctx, It&& it, End&& end) noexcept
   {
      size_t extent{};
      if (!header_extent(ctx, it, end, extent)) {
         return header_pair(-1ull, -1ull);
      }

      int arity{};
      int index{};
      if (ei_decode_list_header(reinterpret_cast<const char*>(it), &index, &arity) < 0) [[unlikely]] {
         ctx.error = error_code::syntax_error;
         return header_pair(-1ull, -1ull);
      }

      return header_pair(static_cast<std::size_t>(arity), static_cast<std::size_t>(index));
   }

   // Whether the list header at `it` is followed, after its elements, by a tail. ERL_NIL_EXT, the other
   // header decode_list_header accepts, is the whole of the empty list. `it` must be readable.
   [[nodiscard]] GLZ_ALWAYS_INLINE bool has_list_tail(auto&& it) noexcept { return uint8_t(*it) == ERL_LIST_EXT; }

   // Consumes the tail of a list, which leaves `it` on whatever follows the list. Only a proper list is
   // accepted: any other tail is a further term that a sequence of elements has no place for.
   template <is_context Ctx, class It, class End>
   GLZ_ALWAYS_INLINE void decode_list_tail(Ctx&& ctx, It&& it, End&& end) noexcept
   {
      if (it >= end) [[unlikely]] {
         ctx.error = error_code::unexpected_end;
         return;
      }

      if (uint8_t(*it) != ERL_NIL_EXT) [[unlikely]] {
         ctx.error = error_code::syntax_error;
         return;
      }

      ++it;
   }

   template <auto Opts, class T>
   GLZ_ALWAYS_INLINE void decode_list(T&& value, is_context auto&& ctx, auto&& it, auto&& end)
   {
      using V = range_value_t<std::decay_t<T>>;

      auto [arity, index] = decode_list_header(ctx, it, end);
      if (bool(ctx.error)) {
         return;
      }
      const bool has_tail = has_list_tail(it);

      // Every element is at least one byte on the wire, so an arity larger than what the buffer
      // holds is a truncated list. Checked before the resize below, which would otherwise hand
      // the wire's count to the allocator: a six byte list header claiming 2^31 elements.
      if (check_invalid_offset(ctx, it, end, arity)) return;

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

      if (has_tail) {
         decode_list_tail(ctx, it, end);
      }
   }

   template <auto Opts, class T, is_context Ctx, class It0, class It1>
   GLZ_ALWAYS_INLINE void decode_sequence(T&& value, Ctx&& ctx, It0&& it, It1&& end)
   {
      size_t extent{};
      if (!header_extent(ctx, it, end, extent)) return;

      int index{};
      int type{};
      int sz{};
      if (ei_get_type(reinterpret_cast<const char*>(it), &index, &type, &sz) < 0) [[unlikely]] {
         ctx.error = error_code::syntax_error;
         return;
      }

      if (eetf::is_binary(type)) {
         decode_binary<Opts>(std::forward<T>(value), static_cast<std::size_t>(sz), std::forward<Ctx>(ctx),
                             std::forward<It0>(it), end);
      }
      else if (eetf::is_list(type)) {
         if (eetf::is_string(type)) {
            std::string buff;
            decode_token(buff, std::forward<Ctx>(ctx), std::forward<It0>(it), end);
            // A failed decode leaves buff at sz + 1 bytes (decode_token's room for the NUL), one more
            // than the sz elements value is given below, so it must not be copied out.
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
            decode_list<Opts>(std::forward<T>(value), std::forward<Ctx>(ctx), std::forward<It0>(it), end);
         }
      }
      // else if tuple?
      else {
         ctx.error = error_code::elements_not_convertible_to_design;
      }
   }

   template <is_context Ctx, class It, class End>
   GLZ_ALWAYS_INLINE auto decode_map_header(Ctx&& ctx, It&& it, End&& end) noexcept
   {
      size_t extent{};
      if (!header_extent(ctx, it, end, extent)) {
         return header_pair(-1ull, -1ull);
      }

      int arity{};
      int index{};
      if (ei_decode_map_header(reinterpret_cast<const char*>(it), &index, &arity) < 0) [[unlikely]] {
         ctx.error = error_code::syntax_error;
         return header_pair(-1ull, -1ull);
      }

      return header_pair(static_cast<std::size_t>(arity), static_cast<std::size_t>(index));
   }

   template <is_context Ctx, class It, class End>
   GLZ_ALWAYS_INLINE auto decode_tuple_header(Ctx&& ctx, It&& it, End&& end) noexcept
   {
      size_t extent{};
      if (!header_extent(ctx, it, end, extent)) {
         return header_pair(-1ull, -1ull);
      }

      int arity{};
      int index{};
      if (ei_decode_tuple_header(reinterpret_cast<const char*>(it), &index, &arity) < 0) [[unlikely]] {
         ctx.error = error_code::syntax_error;
         return header_pair(-1ull, -1ull);
      }

      return header_pair(static_cast<std::size_t>(arity), static_cast<std::size_t>(index));
   }

   template <class B, class IX>
   GLZ_ALWAYS_INLINE void encode_version(is_context auto&& ctx, B&& b, IX&& ix) noexcept
   {
      int index{static_cast<int>(ix)};
      if (ei_encode_version(reinterpret_cast<char*>(b.data()), &index) < 0) [[unlikely]] {
         ctx.error = error_code::unexpected_end;
         return;
      }

      ix = index;
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_boolean(const bool value, Args&&... args)
   {
      detail::encode_impl([&](char* buf, int* index) { return ei_encode_boolean(buf, index, value); },
                          std::forward<Args>(args)...);
   }

   template <class T, class... Args>
   GLZ_ALWAYS_INLINE void encode_number(T&& value, Args&&... args)
   {
      using V = std::remove_cvref_t<T>;
      if constexpr (std::floating_point<std::remove_cvref_t<T>>) {
         detail::encode_impl([&](char* buf, int* index) { return ei_encode_double(buf, index, value); },
                             std::forward<Args>(args)...);
      }
      else if constexpr (sizeof(T) > sizeof(long)) {
         if constexpr (std::is_signed_v<V>) {
            detail::encode_impl([&](char* buf, int* index) { return ei_encode_longlong(buf, index, value); },
                                std::forward<Args>(args)...);
         }
         else {
            detail::encode_impl([&](char* buf, int* index) { return ei_encode_ulonglong(buf, index, value); },
                                std::forward<Args>(args)...);
         }
      }
      else {
         if constexpr (std::is_signed_v<V>) {
            detail::encode_impl([&](char* buf, int* index) { return ei_encode_long(buf, index, value); },
                                std::forward<Args>(args)...);
         }
         else {
            detail::encode_impl([&](char* buf, int* index) { return ei_encode_ulong(buf, index, value); },
                                std::forward<Args>(args)...);
         }
      }
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_atom(auto&& value, Args&&... args)
   {
      detail::encode_impl([&](char* buf, int* index) { return ei_encode_atom(buf, index, value.data()); },
                          std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_atom_len(auto&& value, std::size_t sz, Args&&... args)
   {
      detail::encode_impl(
         [&](char* buf, int* index) { return ei_encode_atom_len(buf, index, value.data(), static_cast<int>(sz)); },
         std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_string(auto&& value, Args&&... args)
   {
      detail::encode_impl([&](char* buf, int* index) { return ei_encode_string(buf, index, value.data()); },
                          std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_tuple_header(std::size_t arity, Args&&... args)
   {
      detail::encode_impl(
         [&](char* buf, int* index) { return ei_encode_tuple_header(buf, index, static_cast<int>(arity)); },
         std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_list_header(std::size_t arity, Args&&... args)
   {
      detail::encode_impl(
         [&](char* buf, int* index) { return ei_encode_list_header(buf, index, static_cast<int>(arity)); },
         std::forward<Args>(args)...);
   }

   // Ends a list that has elements. An empty one has no tail to write: encode_list_header already emits
   // ERL_NIL_EXT, the whole of the empty list, for an arity of zero.
   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_list_tail(Args&&... args)
   {
      detail::encode_impl([&](char* buf, int* index) { return ei_encode_list_header(buf, index, 0); },
                          std::forward<Args>(args)...);
   }

   template <class... Args>
   GLZ_ALWAYS_INLINE void encode_map_header(std::size_t arity, Args&&... args)
   {
      detail::encode_impl(
         [&](char* buf, int* index) { return ei_encode_map_header(buf, index, static_cast<int>(arity)); },
         std::forward<Args>(args)...);
   }

} // namespace glz
