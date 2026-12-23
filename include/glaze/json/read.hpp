// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <algorithm>
#include <charconv>
#include <climits>
#include <cwchar>
#include <deque>
#include <filesystem>
#include <iterator>
#include <ranges>
#include <type_traits>

#include "glaze/core/chrono.hpp"
#include "glaze/core/common.hpp"
#include "glaze/core/custom_meta.hpp"
#include "glaze/core/filesystem_path.hpp"
#include "glaze/core/opts.hpp"
#include "glaze/core/read.hpp"
#include "glaze/core/reflect.hpp"
#include "glaze/file/file_ops.hpp"
#include "glaze/json/json_concepts.hpp"
#include "glaze/json/skip.hpp"
#include "glaze/util/for_each.hpp"
#include "glaze/util/glaze_fast_float.hpp"
#include "glaze/util/nullable_traits.hpp"
#include "glaze/util/simple_float.hpp"
#include "glaze/util/type_traits.hpp"
#include "glaze/util/variant.hpp"

#if defined(_MSC_VER) && !defined(__clang__)
// Turn off MSVC warning for unreachable code due to constexpr branching
#pragma warning(push)
#pragma warning(disable : 4702)
#endif

namespace glz
{
   // forward declare from json/wrappers.hpp to avoid circular include
   template <class T>
   struct quoted_t;

   // Note: custom_num_t, custom_str_t, custom_bool_t concepts are defined in core/custom_meta.hpp

   template <>
   struct parse<JSON>
   {
      template <auto Opts, class T, is_context Ctx, class It0, class It1>
      GLZ_ALWAYS_INLINE static void op(T&& value, Ctx&& ctx, It0&& it, It1&& end)
      {
         if constexpr (const_value_v<T>) {
            if constexpr (check_error_on_const_read(Opts)) {
               ctx.error = error_code::attempt_const_read;
            }
            else {
               // do not read anything into the const value
               skip_value<JSON>::op<Opts>(std::forward<Ctx>(ctx), std::forward<It0>(it), end);
            }
         }
         else {
            using V = std::remove_cvref_t<T>;
            from<JSON, V>::template op<Opts>(std::forward<T>(value), std::forward<Ctx>(ctx), std::forward<It0>(it),
                                             end);
            resync_window_end(ctx, end); // a streaming read may have refilled
         }
      }

      // This unknown key handler should not be given unescaped keys, that is for the user to handle.
      template <auto Opts, class T, is_context Ctx, class It0, class It1>
      static void handle_unknown(const sv& key, T&& value, Ctx&& ctx, It0&& it, It1 end)
      {
         using ValueType = std::decay_t<decltype(value)>;
         if constexpr (has_unknown_reader<ValueType>) {
            constexpr auto& reader = meta_unknown_read_v<ValueType>;
            using ReaderType = meta_unknown_read_t<ValueType>;
            if constexpr (std::is_member_object_pointer_v<ReaderType>) {
               using MemberType = typename member_value<ReaderType>::type;
               if constexpr (map_subscriptable<MemberType>) {
                  // Convert the `sv` key to the map's key_type when needed
                  using Key = typename MemberType::key_type;
                  if constexpr (std::is_same_v<Key, sv>) {
                     parse<JSON>::op<Opts>((value.*reader)[key], ctx, it, end);
                  }
                  else if constexpr (std::is_constructible_v<Key, sv>) {
                     parse<JSON>::op<Opts>((value.*reader)[Key{key}], ctx, it, end);
                  }
                  else if constexpr (std::is_constructible_v<Key, const char*, size_t>) {
                     parse<JSON>::op<Opts>((value.*reader)[Key{key.data(), key.size()}], ctx, it, end);
                  }
                  else if constexpr (std::is_constructible_v<Key, std::string_view>) {
                     parse<JSON>::op<Opts>((value.*reader)[Key{std::string_view{key}}], ctx, it, end);
                  }
                  else {
                     static_assert(false_v<T>, "unknown_read key type not handled");
                  }
               }
               else {
                  static_assert(false_v<T>, "target must have subscript operator");
               }
            }
            else if constexpr (std::is_member_function_pointer_v<ReaderType>) {
               using ReturnType = typename return_type<ReaderType>::type;
               if constexpr (std::is_void_v<ReturnType>) {
                  using TupleType = typename inputs_as_tuple<ReaderType>::type;
                  if constexpr (glz::tuple_size_v<TupleType> == 2) {
                     // The key is a view of the input, and a streaming read may refill over it while
                     // reading the value, so that read keeps a copy.
                     const std::conditional_t<has_streaming_state<Ctx>, std::string, sv> held_key{key};
                     std::decay_t<glz::tuple_element_t<1, TupleType>> input{};
                     parse<JSON>::op<Opts>(input, ctx, it, end);
                     if (parse_failed(ctx.error)) [[unlikely]]
                        return;
                     // Convert `sv` key to the method's first parameter type when needed
                     using KeyParam = std::decay_t<glz::tuple_element_t<0, TupleType>>;
                     if constexpr (std::is_same_v<KeyParam, sv>) {
                        (value.*reader)(sv{held_key}, input);
                     }
                     else if constexpr (std::is_constructible_v<KeyParam, sv>) {
                        (value.*reader)(KeyParam{sv{held_key}}, input);
                     }
                     else if constexpr (std::is_constructible_v<KeyParam, const char*, size_t>) {
                        (value.*reader)(KeyParam{held_key.data(), held_key.size()}, input);
                     }
                     else if constexpr (std::is_constructible_v<KeyParam, std::string_view>) {
                        (value.*reader)(KeyParam{std::string_view{held_key}}, input);
                     }
                     else {
                        static_assert(false_v<T>, "unknown_read key parameter type not handled");
                     }
                  }
                  else {
                     static_assert(false_v<T>, "method must have 2 args");
                  }
               }
               else {
                  static_assert(false_v<T>, "method must have void return");
               }
            }
            else {
               static_assert(false_v<T>, "unknown_read type not handled");
            }
         }
         else {
            skip_unknown<Opts>(ctx, it, end);
         }
      }

      // Skips the value of an unknown key. It depends on no type, so it is kept out of line: every
      // type read with the same options shares one copy of the skipper instead of inlining its own.
      template <auto Opts, is_context Ctx, class It0, class It1>
      GLZ_NO_INLINE static void skip_unknown(Ctx&& ctx, It0&& it, It1 end)
      {
         skip_value<JSON>::op<Opts>(ctx, it, end);
      }
   };

   template <class T>
      requires(glaze_value_t<T> && !custom_read<T>)
   struct from<JSON, T>
   {
      template <auto Opts, class Value, is_context Ctx, class It0, class It1>
      GLZ_ALWAYS_INLINE static void op(Value&& value, Ctx&& ctx, It0&& it, It1 end)
      {
         using V = std::decay_t<decltype(get_member(std::declval<Value>(), meta_wrapper_v<T>))>;
         from<JSON, V>::template op<Opts>(get_member(std::forward<Value>(value), meta_wrapper_v<T>),
                                          std::forward<Ctx>(ctx), std::forward<It0>(it), end);
      }
   };

   template <auto Opts>
   GLZ_ALWAYS_INLINE bool parse_ws_colon(is_context auto& ctx, auto&& it, auto end) noexcept
   {
      if (skip_ws<Opts>(ctx, it, end)) {
         return true;
      }
      if (match_invalid_end<':', Opts>(ctx, it, end)) {
         return true;
      }
      if (skip_ws<Opts>(ctx, it, end)) {
         return true;
      }
      return false;
   }

   // Reads an unknown key and the colon after it. Returns true on error, like parse_ws_colon.
   template <auto Opts>
   GLZ_ALWAYS_INLINE bool parse_unknown_key(sv& key, is_context auto&& ctx, auto&& it, auto end)
   {
      auto* start = it;
      uint64_t ascii_acc{};
      skip_string_view(ctx, it, end, ascii_acc);
      if (bool(ctx.error)) [[unlikely]]
         return true;
      if (validate_utf8_span<Opts>(ctx, start, it, ascii_acc)) [[unlikely]]
         return true;
      key = {start, size_t(it - start)};
      ++it;
      if constexpr (not Opts.null_terminated) {
         if (it == end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return true;
         }
      }
      return parse_ws_colon<Opts>(ctx, it, end);
   }

   // Skips an unknown key and its value, for a type with no unknown_read. Out of line like
   // parse<JSON>::skip_unknown: every type read with the same options shares one copy.
   template <auto Opts>
   GLZ_NO_INLINE void skip_unknown_key(is_context auto&& ctx, auto&& it, auto end)
   {
      sv key{};
      if (parse_unknown_key<Opts>(key, ctx, it, end)) {
         return;
      }
      parse<JSON>::skip_unknown<Opts>(ctx, it, end);
   }

   // Extracted from decode_index to reduce code duplication across instantiations.
   // This path handles unknown keys and doesn't depend on the field index I.
   template <auto Opts, class T, class Value>
      requires(glaze_object_t<T> || reflectable<T>)
   void decode_index_unknown_key(Value&& value, is_context auto&& ctx, auto&& it, auto end)
   {
      if constexpr (Opts.error_on_unknown_keys) {
         ctx.error = error_code::unknown_key;
      }
      else if constexpr (not has_unknown_reader<std::decay_t<Value>>) {
         skip_unknown_key<Opts>(ctx, it, end);
      }
      else {
         sv key{};
         if (parse_unknown_key<Opts>(key, ctx, it, end)) {
            return;
         }
         parse<JSON>::handle_unknown<Opts>(key, value, ctx, it, end);
      }
   }

   // Linear search for key matching - eliminates hash tables for smaller binaries
   // Returns the index of the matching key, or N if not found
   // Advances it past the key and closing quote
   template <class T>
   GLZ_ALWAYS_INLINE size_t decode_linear(is_context auto&& ctx, auto&& it, auto&& end)
   {
      static constexpr auto N = reflect<T>::size;
      static constexpr auto& keys = reflect<T>::keys;

      auto key_start = it;
      skip_string_view(ctx, it, end);
      if (bool(ctx.error)) [[unlikely]]
         return N;
      const sv key{key_start, size_t(it - key_start)};
      ++it; // skip closing quote

      // Linear search through known keys
      for (size_t i = 0; i < N; ++i) {
         if (keys[i] == key) {
            return i;
         }
      }

      return N; // not found
   }

   // Parse the value of field I once the ':' and the whitespace around it have been consumed.
   // Shared by the hash-dispatch and the linear-search object paths. `FieldOpts` is what the field's
   // own parser receives: the hash path has already consumed the leading whitespace (ws_handled),
   // the linear path passes Opts through unchanged to avoid a second set of instantiations.
   //
   // `meta::skip` is a compile-time decision, so the field's reader lives in the `else` branch rather
   // than after an early `return`. A `return` inside an `if constexpr` stops the field from being read
   // at runtime, but the code that follows it is still instantiated -- which defeats skipping a field
   // precisely because its type has no reader (no `from` specialization, or a non-owning view that
   // GLZ_ASSERT_OWNS_ITS_BYTES rejects for a streaming read).
   template <auto Opts, auto FieldOpts, class T, size_t I, class Value, class... SelectedIndex>
      requires(glaze_object_t<T> || reflectable<T>)
   GLZ_ALWAYS_INLINE void decode_field_value(Value&& value, is_context auto&& ctx, auto&& it, auto&& end,
                                             SelectedIndex&&... selected_index)
   {
      // Check for null value skipping on read
      if constexpr (check_skip_null_members_on_read(Opts)) {
         if (*it == 'n') {
            ++it;
            if constexpr (not Opts.null_terminated) {
               if (it == end) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
            }
            match<"ull", Opts>(ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return;
            // Successfully matched "null", skip it
            if constexpr (Opts.error_on_missing_keys || Opts.partial_read) {
               ((selected_index = I), ...); // Mark as handled even if skipped
            }
            return;
         }
      }

      if constexpr (skipped_by_meta<T, I, operation::parse>) {
         skip_value<JSON>::op<Opts>(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return; // Propagate error from skip_value
      }
      else {
         using V = refl_t<T, I>;

         if constexpr (const_value_v<V>) {
            if constexpr (check_error_on_const_read(Opts)) {
               ctx.error = error_code::attempt_const_read;
            }
            else {
               // do not read anything into the const value
               skip_value<JSON>::op<Opts>(ctx, it, end);
            }
         }
         else if constexpr (is_function_ptr_or_ref<V>) {
            // Function pointers cannot be deserialized from JSON.
            // When write_function_pointers is enabled the writer emits a type-name string,
            // but there is nothing meaningful to reconstruct on read — just skip the value.
            // When write_function_pointers is off the key is never written, so this branch
            // is unreachable in that case.
            skip_value<JSON>::op<Opts>(ctx, it, end);
         }
         else if constexpr (glaze_object_t<T>) {
            from<JSON, std::remove_cvref_t<V>>::template op<FieldOpts>(get_member(value, get<I>(reflect<T>::values)),
                                                                       ctx, it, end);
         }
         else {
            from<JSON, std::remove_cvref_t<V>>::template op<FieldOpts>(get_member(value, get<I>(to_tie(value))), ctx,
                                                                       it, end);
         }
      }

      // The key was present and handled, even when the value itself was skipped
      if constexpr (Opts.error_on_missing_keys || Opts.partial_read) {
         ((selected_index = I), ...);
      }
   }

   template <auto Opts, class T, size_t I, class Value, class... SelectedIndex>
      requires(glaze_object_t<T> || reflectable<T>)
   void decode_index(Value&& value, is_context auto&& ctx, auto&& it, auto&& end, SelectedIndex&&... selected_index)
   {
      static constexpr auto Key = get<I>(reflect<T>::keys);
      static constexpr auto KeyWithEndQuote = join_v<Key, chars<"\"">>;
      static constexpr auto Length = KeyWithEndQuote.size();

      // Compared as a count rather than by forming `it + Length` first: a pointer past one-past-the-end
      // is undefined even when it is never dereferenced, and a key near the end of a short buffer
      // reaches this with fewer than `Length` bytes left. Signed, so a cursor that has overshot
      // `end` does not read as room.
      if (((end - it) > std::ptrdiff_t(Length)) && comparitor<KeyWithEndQuote>(it)) [[likely]] {
         it += Length;
         if constexpr (not Opts.null_terminated) {
            if (it == end) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return;
            }
         }

         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }
         if (match_invalid_end<':', Opts>(ctx, it, end)) {
            return;
         }
         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }

         // The hash path has already consumed the whitespace before the value
         decode_field_value<Opts, ws_handled<Opts>(), T, I>(value, ctx, it, end, selected_index...);
      }
      else [[unlikely]] {
         decode_index_unknown_key<Opts, T>(value, ctx, it, end);
      }
   }

   template <auto Opts, class T, size_t I, class Value>
      requires(glaze_enum_t<T> || (meta_keys<T> && std::is_enum_v<T>))
   void decode_index(Value&& value, is_context auto&& ctx, auto&& it, auto end) noexcept
   {
      static constexpr auto TargetKey = glz::get<I>(reflect<T>::keys);
      static constexpr auto Length = TargetKey.size();

      // A count, not a formed pointer -- see the note in the object overload above.
      if (((end - it) > std::ptrdiff_t(Length)) && comparitor<TargetKey>(it)) [[likely]] {
         it += Length;
         if (*it != '"') [[unlikely]] {
            ctx.error = error_code::unexpected_enum;
            return;
         }
         value = get<I>(reflect<T>::values);

         ++it;
         if constexpr (not Opts.null_terminated) {
            if (it == end) {
               ctx.error = error_code::end_reached;
               return;
            }
         }
      }
      else [[unlikely]] {
         ctx.error = error_code::unexpected_enum;
         return;
      }
   }

   template <auto Opts, class T, class Value, class... SelectedIndex>
      requires(glaze_object_t<T> || reflectable<T>)
   GLZ_ALWAYS_INLINE constexpr void parse_and_invoke(Value&& value, is_context auto&& ctx, auto&& it, auto&& end,
                                                     SelectedIndex&&... selected_index)
   {
      constexpr auto N = reflect<T>::size;

      if constexpr (N == 1) {
         decode_index<Opts, T, 0>(value, ctx, it, end, selected_index...);
      }
      else if constexpr (check_linear_search(Opts)) {
         // Linear search path
         auto key_start = it;
         const auto index = decode_linear<T>(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;

         if (index >= N) [[unlikely]] {
            if constexpr (Opts.error_on_unknown_keys) {
               ctx.error = error_code::unknown_key;
               return;
            }
            else {
               // it sits one past the closing quote, so the raw key spans [key_start, it - 1)
               if (validate_utf8_span<Opts>(ctx, key_start, it - 1)) [[unlikely]] {
                  return;
               }
               const sv key{key_start, size_t(it - key_start - 1)};
               if constexpr (not Opts.null_terminated) {
                  if (it == end) [[unlikely]] {
                     ctx.error = error_code::unexpected_end;
                     return;
                  }
               }
               if (parse_ws_colon<Opts>(ctx, it, end)) {
                  return;
               }
               parse<JSON>::handle_unknown<Opts>(key, value, ctx, it, end);
               return;
            }
         }

         if constexpr (not Opts.null_terminated) {
            if (it == end) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return;
            }
         }
         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }
         if (match_invalid_end<':', Opts>(ctx, it, end)) {
            return;
         }
         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }

         // Fold expression dispatch - avoids jump table overhead for smaller binary size.
         // For linear_search, pass Opts through to the field parser to avoid duplicate template
         // instantiations; the whitespace before the value has already been skipped either way.
         [&]<size_t... Is>(std::index_sequence<Is...>) {
            (void)(((index == Is ? (decode_field_value<Opts, Opts, T, Is>(value, ctx, it, end, selected_index...), true)
                                 : false) ||
                    ...));
         }(std::make_index_sequence<N>{});
      }
      else {
         // Hash-based lookup
         constexpr auto& HashInfo = hash_info<T>;
         constexpr auto type = HashInfo.type;
         static_assert(bool(type), "invalid hash algorithm");

         const auto index = decode_hash<JSON, T, HashInfo, HashInfo.type>::op(it, end);

         if (index >= N) [[unlikely]] {
            decode_index_unknown_key<Opts, T>(value, ctx, it, end);
            return;
         }

         if constexpr (N == 2) {
            if (index == 0) {
               decode_index<Opts, T, 0>(value, ctx, it, end, selected_index...);
            }
            else {
               decode_index<Opts, T, 1>(value, ctx, it, end, selected_index...);
            }
         }
         else {
            visit<N>([&]<size_t I>() { decode_index<Opts, T, I>(value, ctx, it, end, selected_index...); }, index);
         }
      }
   }

   template <is_member_function_pointer T>
   struct from<JSON, T>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto&&, is_context auto&& ctx, auto&&...) noexcept
      {
         ctx.error = error_code::attempt_member_func_read;
      }
   };

   template <is_includer T>
   struct from<JSON, T>
   {
      template <auto Opts, class... Args>
      static void op(auto&&, is_context auto&& ctx, auto&& it, auto end) noexcept
      {
         if constexpr (!check_ws_handled(Opts)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }

         match<R"("")", Opts>(ctx, it, end);
      }
   };

   template <is_bitset T>
   struct from<JSON, T>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end) noexcept
      {
         if (match_invalid_end<'"', Opts>(ctx, it, end)) {
            return;
         }

         const auto n = value.size();
         for (size_t i = 1; it < end; ++i, ++it) {
            if (*it == '"') {
               ++it;
               if constexpr (not Opts.null_terminated) {
                  if (it == end) {
                     ctx.error = error_code::end_reached;
                     return;
                  }
               }
               return;
            }

            if (i > n) {
               ctx.error = error_code::exceeded_static_array_size;
               return;
            }

            if (*it == '0') {
               value[n - i] = 0;
            }
            else if (*it == '1') {
               value[n - i] = 1;
            }
            else [[unlikely]] {
               ctx.error = error_code::syntax_error;
               return;
            }
         }

         ctx.error = error_code::expected_quote;
      }
   };

   template <>
   struct from<JSON, skip>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto&&, is_context auto&& ctx, auto&&... args) noexcept
      {
         skip_value<JSON>::op<Opts>(ctx, args...);
      }
   };

   template <is_reference_wrapper T>
   struct from<JSON, T>
   {
      template <auto Opts, class... Args>
      GLZ_ALWAYS_INLINE static void op(auto&& value, Args&&... args)
      {
         using V = std::decay_t<decltype(value.get())>;
         from<JSON, V>::template op<Opts>(value.get(), std::forward<Args>(args)...);
      }
   };

   template <>
   struct from<JSON, hidden>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto&&, is_context auto&& ctx, auto&&...) noexcept
      {
         ctx.error = error_code::attempt_read_hidden;
      }
   };

   template <complex_t T>
   struct from<JSON, T>
   {
      template <auto Options>
      static void op(auto&& v, is_context auto&& ctx, auto&& it, auto end) noexcept
      {
         constexpr auto Opts = ws_handled_off<Options>();
         if constexpr (!check_ws_handled(Options)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }
         if (match_invalid_end<'[', Opts>(ctx, it, end)) {
            return;
         }
         // one nesting level (see enter_depth): counted in both modes so the limit binds,
         // released at each syntactic close below
         if (enter_depth(ctx)) [[unlikely]] {
            return;
         }

         auto* ptr = reinterpret_cast<typename T::value_type*>(&v);
         static_assert(sizeof(T) == sizeof(typename T::value_type) * 2);
         parse<JSON>::op<Opts>(ptr[0], ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;

         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }

         if (match_invalid_end<',', Opts>(ctx, it, end)) {
            return;
         }

         parse<JSON>::op<Opts>(ptr[1], ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;

         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }
         match_close<']', Opts>(ctx, it);
         --ctx.depth;
      }
   };

   template <always_null_t T>
   struct from<JSON, T>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto&&, is_context auto&& ctx, auto&& it, auto end) noexcept
      {
         if constexpr (!check_ws_handled(Opts)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }
         static constexpr sv null_string = "null";
         if ((end - it < 4) || not comparitor<null_string>(it)) [[unlikely]] {
            ctx.error = error_code::syntax_error;
         }
         it += 4; // always advance for performance
      }
   };

   template <bool_t T>
   struct from<JSON, T>
   {
      template <auto Opts>
      static void op(bool_t auto&& value, is_context auto&& ctx, auto&& it, auto end) noexcept
      {
         if constexpr (check_quoted_num(Opts)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
            if (match_invalid_end<'"', Opts>(ctx, it, end)) {
               return;
            }
         }

         if constexpr (!check_ws_handled(Opts)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }

         if constexpr (check_bools_as_numbers(Opts)) {
            if (*it == '1') {
               value = true;
               ++it;
            }
            else if (*it == '0') {
               value = false;
               ++it;
            }
            else {
               ctx.error = error_code::syntax_error;
               return;
            }
         }
         else {
            if (end - it < 4) [[unlikely]] {
               ctx.error = error_code::expected_true_or_false;
               return;
            }

            uint32_t c;
            static constexpr uint32_t u_true = 0b01100101'01110101'01110010'01110100;
            static constexpr uint32_t u_fals = 0b01110011'01101100'01100001'01100110;
            std::memcpy(&c, it, 4);
            if constexpr (std::endian::native == std::endian::big) {
               c = std::byteswap(c);
            }
            it += 4;
            if (c == u_true) {
               value = true;
            }
            else if (it == end) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return;
            }
            else {
               if (c == u_fals && (*it == 'e')) [[likely]] {
                  value = false;
                  ++it;
               }
               else [[unlikely]] {
                  ctx.error = error_code::expected_true_or_false;
                  return;
               }
            }
         }

         if constexpr (check_quoted_num(Opts)) {
            if constexpr (not Opts.null_terminated) {
               if (it == end) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
            }
            if (match<'"'>(ctx, it)) {
               return;
            }
            if constexpr (not Opts.null_terminated) {
               if (it == end) {
                  ctx.error = error_code::end_reached;
                  return;
               }
            }
         }
         else {
            if constexpr (not Opts.null_terminated) {
               if (it == end) {
                  ctx.error = error_code::end_reached;
                  return;
               }
            }
         }
      }
   };

   template <num_t T>
   struct from<JSON, T>
   {
      template <auto Opts, class It>
      GLZ_ALWAYS_INLINE static void op(auto&& value, is_context auto&& ctx, It&& it, auto end) noexcept
      {
         if constexpr (check_quoted_num(Opts)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
            if (match_invalid_end<'"', Opts>(ctx, it, end)) {
               return;
            }
         }

         if constexpr (!check_ws_handled(Opts)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }

         using V = std::decay_t<decltype(value)>;
         if constexpr (int_t<V>) {
            static_assert(sizeof(*it) == sizeof(char));

            if constexpr (Opts.null_terminated) {
               if (not glz::atoi(value, it)) [[unlikely]] {
                  ctx.error = error_code::parse_number_failure;
                  return;
               }
            }
            else {
               if (not glz::atoi(value, it, end)) [[unlikely]] {
                  ctx.error = error_code::parse_number_failure;
                  return;
               }
            }
         }
         else {
// Every floating-point type that is not float or double is read with std::from_chars: 12-byte
// long double on i386, 16-byte long double elsewhere, and the 8-byte long double of MSVC/ARM,
// which is a distinct type even though it matches double's precision. libc++ has no long double
// overload, so long double cannot be read there.
#if !defined(_LIBCPP_VERSION)
            if constexpr (std::floating_point<V> && not is_any_of<V, float, double>) {
               // std::from_chars also takes forms JSON does not have, such as "nan", "01" and "1.", so the
               // number is delimited by the validating scan, which stops after a leading zero.
               const auto start = it;
               skip_number_with_validation(ctx, it, end);
               if (bool(ctx.error) || (it != end && is_digit(uint8_t(*it)))) [[unlikely]] {
                  ctx.error = error_code::parse_number_failure;
                  return;
               }
               const auto [ptr, ec] = std::from_chars(start, it, value);
               if (ec != std::errc() || ptr != it) {
                  ctx.error = error_code::parse_number_failure;
                  return;
               }
            }
            else
#endif
            {
               if constexpr (std::is_volatile_v<std::remove_reference_t<decltype(value)>>) {
                  // Hardware may interact with value changes, so we parse into a temporary and assign in one
                  // place
                  V temp;
                  if constexpr (is_size_optimized(Opts)) {
                     auto [ptr, ec] = simple_float::from_chars<Opts.null_terminated>(it, end, temp);
                     if (ec != std::errc{}) [[unlikely]] {
                        ctx.error = error_code::parse_number_failure;
                        return;
                     }
                     it = ptr;
                  }
                  else {
                     auto [ptr, ec] = glz::from_chars<Opts.null_terminated>(it, end, temp);
                     if (ec != std::errc()) [[unlikely]] {
                        ctx.error = error_code::parse_number_failure;
                        return;
                     }
                     it = ptr;
                  }
                  value = temp;
               }
               else {
                  if constexpr (is_size_optimized(Opts)) {
                     auto [ptr, ec] = simple_float::from_chars<Opts.null_terminated>(it, end, value);
                     if (ec != std::errc{}) [[unlikely]] {
                        ctx.error = error_code::parse_number_failure;
                        return;
                     }
                     it = ptr;
                  }
                  else {
                     auto [ptr, ec] = glz::from_chars<Opts.null_terminated>(it, end, value);
                     if (ec != std::errc()) [[unlikely]] {
                        ctx.error = error_code::parse_number_failure;
                        return;
                     }
                     it = ptr;
                  }
               }
            }
         }

         if constexpr (check_quoted_num(Opts)) {
            if constexpr (not Opts.null_terminated) {
               if (it == end) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
            }
            if (match<'"'>(ctx, it)) {
               return;
            }
            if constexpr (not Opts.null_terminated) {
               if (it == end) {
                  ctx.error = error_code::end_reached;
                  return;
               }
            }
         }
         else {
            if constexpr (not Opts.null_terminated) {
               if (it == end) {
                  ctx.error = error_code::end_reached;
                  return;
               }
            }
         }
      }
   };

   // ============================================================================
   // Streaming String Parsing Support
   // ============================================================================

   // Minimum bytes remaining before triggering a buffer refill.
   // Must be large enough for the longest escape sequence: surrogate pair \uXXXX\uXXXX (12 bytes)
   // plus some margin for lookahead. 16 is a convenient power of 2.
   inline constexpr size_t streaming_refill_threshold = 16;

   // State for tracking partial escape sequences across buffer refills
   struct string_streaming_state
   {
      uint8_t escape_bytes_pending = 0; // 0-12 bytes buffered
      char escape_buffer[12]{}; // Max: \uD800\uDC00 (12 bytes)
      bool in_escape = false;
   };

   // Refill the streaming buffer, updating iterators
   // Returns true if data is available after refill
   template <class Ctx>
   GLZ_ALWAYS_INLINE bool refill_streaming_buffer(Ctx& ctx, const char*& it, const char*& end) noexcept
   {
      if constexpr (has_streaming_state<std::remove_cvref_t<Ctx>>) {
         if (ctx.stream.enabled()) {
            const size_t consumed = static_cast<size_t>(it - ctx.stream.data());
            const char* new_it;
            const char* new_end;
            ctx.stream.consume_and_refill(consumed, new_it, new_end);
            it = new_it;
            end = new_end;
            return (it < end) || !ctx.stream.at_eof();
         }
      }
      return false;
   }

   // Complete a partial escape sequence after buffer refill
   // Returns: 0 = need more data, >0 = bytes written to output, -1 = error
   template <auto Opts>
   GLZ_ALWAYS_INLINE int complete_escape_sequence(auto& value, is_context auto& ctx, const char*& it, const char* end,
                                                  string_streaming_state& state) noexcept
   {
      // Continue filling escape buffer until we have a complete sequence
      while (state.escape_bytes_pending < 12 && it < end) {
         const char c = *it;

         // Check for different escape types based on what we have
         if (state.escape_bytes_pending == 1) {
            // We have just '\', need the escape character
            state.escape_buffer[1] = c;
            state.escape_bytes_pending = 2;
            ++it;

            if (c != 'u') {
               // Simple escape - complete
               const char unescaped = char_unescape_table[uint8_t(c)];
               if (unescaped == 0) [[unlikely]] {
                  ctx.error = error_code::invalid_escape;
                  return -1;
               }
               value.push_back(unescaped);
               state.escape_bytes_pending = 0;
               state.in_escape = false;
               return 1;
            }
            // Unicode escape - need 4 hex digits
            continue;
         }

         if (state.escape_bytes_pending >= 2 && state.escape_bytes_pending < 6) {
            // Collecting hex digits for first \uXXXX
            state.escape_buffer[state.escape_bytes_pending++] = c;
            ++it;

            if (state.escape_bytes_pending == 6) {
               // Have full \uXXXX - check if it's a high surrogate
               const uint32_t code = hex_to_u32(state.escape_buffer + 2);
               if (code == 0xFFFFFFFFu) [[unlikely]] {
                  ctx.error = error_code::u_requires_hex_digits;
                  return -1;
               }

               // Check for surrogate (using constants from glaze/util/parse.hpp)
               using namespace unicode;
               if ((code & generic_surrogate_mask) == generic_surrogate_value) {
                  // It's a surrogate - check if high
                  if ((code & surrogate_mask) != high_surrogate_value) [[unlikely]] {
                     ctx.error = error_code::unicode_escape_conversion_failure;
                     return -1;
                  }
                  // High surrogate - need low surrogate, continue collecting
                  continue;
               }

               // Not a surrogate - decode and output
               char utf8_buf[4];
               const uint32_t len = code_point_to_utf8(code, utf8_buf);
               if (len == 0) [[unlikely]] {
                  ctx.error = error_code::unicode_escape_conversion_failure;
                  return -1;
               }
               value.append(utf8_buf, len);
               state.escape_bytes_pending = 0;
               state.in_escape = false;
               return static_cast<int>(len);
            }
            continue;
         }

         if (state.escape_bytes_pending >= 6 && state.escape_bytes_pending < 12) {
            // Collecting second \uXXXX for surrogate pair
            state.escape_buffer[state.escape_bytes_pending++] = c;
            ++it;

            if (state.escape_bytes_pending == 12) {
               // Have full surrogate pair \uXXXX\uXXXX
               // Verify format: positions 6-7 should be '\u'
               if (state.escape_buffer[6] != '\\' || state.escape_buffer[7] != 'u') [[unlikely]] {
                  ctx.error = error_code::unicode_escape_conversion_failure;
                  return -1;
               }

               const uint32_t high = hex_to_u32(state.escape_buffer + 2);
               const uint32_t low = hex_to_u32(state.escape_buffer + 8);

               if (high == 0xFFFFFFFFu || low == 0xFFFFFFFFu) [[unlikely]] {
                  ctx.error = error_code::u_requires_hex_digits;
                  return -1;
               }

               // Verify low surrogate (using constants from glaze/util/parse.hpp)
               using namespace unicode;
               if ((low & surrogate_mask) != low_surrogate_value) [[unlikely]] {
                  ctx.error = error_code::unicode_escape_conversion_failure;
                  return -1;
               }

               // Decode surrogate pair
               uint32_t code_point = (high & surrogate_codepoint_mask) << surrogate_codepoint_bits;
               code_point |= (low & surrogate_codepoint_mask);
               code_point += surrogate_codepoint_offset;

               char utf8_buf[4];
               const uint32_t len = code_point_to_utf8(code_point, utf8_buf);
               if (len == 0) [[unlikely]] {
                  ctx.error = error_code::unicode_escape_conversion_failure;
                  return -1;
               }
               value.append(utf8_buf, len);
               state.escape_bytes_pending = 0;
               state.in_escape = false;
               return static_cast<int>(len);
            }
            continue;
         }
      }

      // Need more data
      return 0;
   }

   // Decode string content byte-by-byte (used near buffer boundaries)
   // Returns: true = continue parsing, false = end of string or error
   template <auto Opts>
   GLZ_ALWAYS_INLINE bool decode_byte_by_byte_streaming(auto& value, is_context auto& ctx, const char*& it,
                                                        const char* end, string_streaming_state& state) noexcept
   {
      while (it < end) {
         // First check if we have a partial escape to complete
         if (state.in_escape) {
            const int result = complete_escape_sequence<Opts>(value, ctx, it, end, state);
            if (result < 0) {
               return false; // Error
            }
            if (result == 0) {
               return true; // Need refill
            }
            continue;
         }

         const char c = *it;

         if (c == '"') {
            // End of string
            return false;
         }

         if ((static_cast<unsigned char>(c) < 0x20)) [[unlikely]] {
            // Control character - not allowed unescaped
            ctx.error = error_code::syntax_error;
            return false;
         }

         if (c != '\\') {
            // Regular character
            value.push_back(c);
            ++it;
            continue;
         }

         // Start of escape sequence
         ++it;
         if (it >= end) {
            // Backslash at buffer boundary - save state
            state.escape_buffer[0] = '\\';
            state.escape_bytes_pending = 1;
            state.in_escape = true;
            return true; // Need refill
         }

         const char escape_char = *it;
         ++it;

         if (escape_char == 'u') {
            // Unicode escape - check if we have enough bytes
            if (static_cast<size_t>(end - it) < 4) {
               // Not enough bytes - save state
               state.escape_buffer[0] = '\\';
               state.escape_buffer[1] = 'u';
               state.escape_bytes_pending = 2;
               // Copy available hex digits
               while (it < end && state.escape_bytes_pending < 6) {
                  state.escape_buffer[state.escape_bytes_pending++] = *it++;
               }
               state.in_escape = true;
               return true; // Need refill
            }

            // Have 4 hex digits available
            const uint32_t code = hex_to_u32(it);
            if (code == 0xFFFFFFFFu) [[unlikely]] {
               ctx.error = error_code::u_requires_hex_digits;
               return false;
            }
            it += 4;

            // Check for surrogate (using constants from glaze/util/parse.hpp)
            using namespace unicode;
            if ((code & generic_surrogate_mask) == generic_surrogate_value) {
               // Surrogate detected
               if ((code & surrogate_mask) != high_surrogate_value) [[unlikely]] {
                  ctx.error = error_code::unicode_escape_conversion_failure;
                  return false;
               }

               // High surrogate - need low surrogate
               if (static_cast<size_t>(end - it) < 6) {
                  // Not enough for \uXXXX - save state
                  state.escape_buffer[0] = '\\';
                  state.escape_buffer[1] = 'u';
                  // Encode high surrogate back to hex
                  constexpr char hex_digits[] = "0123456789ABCDEF";
                  state.escape_buffer[2] = hex_digits[(code >> 12) & 0xF];
                  state.escape_buffer[3] = hex_digits[(code >> 8) & 0xF];
                  state.escape_buffer[4] = hex_digits[(code >> 4) & 0xF];
                  state.escape_buffer[5] = hex_digits[code & 0xF];
                  state.escape_bytes_pending = 6;
                  // Copy available bytes of \uXXXX
                  while (it < end && state.escape_bytes_pending < 12) {
                     state.escape_buffer[state.escape_bytes_pending++] = *it++;
                  }
                  state.in_escape = true;
                  return true; // Need refill
               }

               // Have enough bytes - check for \u
               if (it[0] != '\\' || it[1] != 'u') [[unlikely]] {
                  ctx.error = error_code::unicode_escape_conversion_failure;
                  return false;
               }
               it += 2;

               const uint32_t low = hex_to_u32(it);
               if (low == 0xFFFFFFFFu) [[unlikely]] {
                  ctx.error = error_code::u_requires_hex_digits;
                  return false;
               }
               it += 4;

               if ((low & surrogate_mask) != low_surrogate_value) [[unlikely]] {
                  ctx.error = error_code::unicode_escape_conversion_failure;
                  return false;
               }

               // Decode surrogate pair
               uint32_t code_point = (code & surrogate_codepoint_mask) << surrogate_codepoint_bits;
               code_point |= (low & surrogate_codepoint_mask);
               code_point += surrogate_codepoint_offset;

               char utf8_buf[4];
               const uint32_t len = code_point_to_utf8(code_point, utf8_buf);
               value.append(utf8_buf, len);
            }
            else {
               // Not a surrogate - simple BMP character
               char utf8_buf[4];
               const uint32_t len = code_point_to_utf8(code, utf8_buf);
               value.append(utf8_buf, len);
            }
         }
         else {
            // Simple escape
            const char unescaped = char_unescape_table[uint8_t(escape_char)];
            if (unescaped == 0) [[unlikely]] {
               ctx.error = error_code::invalid_escape;
               return false;
            }
            value.push_back(unescaped);
         }
      }

      return true; // Buffer exhausted, need refill
   }

   // Main streaming string parser
   // Parses strings that may span multiple buffer refills
   template <auto Opts, class T, class Ctx>
   void parse_string_streaming(T& value, Ctx& ctx, const char*& it, const char*& end) noexcept
   {
      value.clear();
      string_streaming_state state{};

      // Main parsing loop
      while (true) {
         const size_t remaining = static_cast<size_t>(end - it);

         // Refill when buffer is getting low
         if (remaining < streaming_refill_threshold) {
            if (!refill_streaming_buffer(ctx, it, end)) {
               // No more data available
               if (state.in_escape) {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
               // Check if we're at end of string
               if (it < end && *it == '"') {
                  ++it;
                  return;
               }
               ctx.error = error_code::unexpected_end;
               return;
            }
         }

         // Use byte-by-byte parsing (simpler, handles all edge cases)
         // Could add SWAR fast path here for large chunks, but byte-by-byte
         // is sufficient for streaming where I/O is the bottleneck
         if (!decode_byte_by_byte_streaming<Opts>(value, ctx, it, end, state)) {
            if (bool(ctx.error)) {
               return;
            }
            // End of string found
            ++it; // Skip closing quote
            return;
         }

         // decode_byte_by_byte_streaming returned true = buffer exhausted, continue loop to refill
      }
   }

   template <class T>
      requires(string_t<T> && !u8str_t<T>)
   struct from<JSON, T>
   {
      template <auto Opts, class It, class End>
      static void op(auto& value, is_context auto&& ctx, It&& it, End end)
      {
         if constexpr (check_string_as_number(Opts)) {
            auto start = it;
            skip_number<Opts>(ctx, it, end);
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            if (start == it) [[unlikely]] {
               ctx.error = error_code::parse_number_failure;
               return;
            }
            value.append(start, size_t(it - start));
         }
         else {
            if constexpr (!check_opening_handled(Opts)) {
               if constexpr (!check_ws_handled(Opts)) {
                  if (skip_ws<Opts>(ctx, it, end)) {
                     return;
                  }
               }

               if (match_invalid_end<'"', Opts>(ctx, it, end)) {
                  return;
               }
            }

            // Streaming string path - handles strings larger than buffer
            if constexpr (has_streaming_state<std::remove_cvref_t<decltype(ctx)>>) {
               if (ctx.stream.enabled()) {
                  parse_string_streaming<Opts>(value, ctx, it, end);
                  return;
               }
            }

            if constexpr (not check_raw_string(Opts)) {
               static constexpr auto string_padding_bytes = 8;

               // How much buffer has to remain for an eight byte load at the cursor to stay inside
               // it. One on a padded input, where the last chunk is free to straddle the end of the
               // document, so the byte tails below are unreachable; eight otherwise, which costs the
               // final bytes of the buffer their chunked path and nothing else.
               const std::ptrdiff_t scan_min = chunk_min<8>(ctx.padded_input);

               if (size_t(end - it) >= 8) {
                  // The bound as a pointer, so the loops below spend a compare per chunk rather
                  // than a subtract and a compare. Well defined here and nowhere else in this
                  // reader: the branch has just established that at least eight bytes remain, and
                  // `scan_min` is at most eight.
                  const auto* const chunk_limit = end - scan_min;

                  auto start = it;
                  uint64_t ascii_acc{};
                  while (it <= chunk_limit) {
                     uint64_t chunk;
                     std::memcpy(&chunk, it, 8);
                     if constexpr (std::endian::native == std::endian::big) {
                        chunk = std::byteswap(chunk);
                     }
                     ascii_acc |= chunk;
                     const uint64_t test_chars = has_quote(chunk);
                     if (test_chars) {
                        it += (countr_zero(test_chars) >> 3);

                        auto* prev = it - 1;
                        while (*prev == '\\') {
                           --prev;
                        }
                        if (size_t(it - prev) % 2) {
                           goto continue_decode;
                        }
                        ++it; // skip the escaped quote
                     }
                     else {
                        it += 8;
                     }
                  }

                  while (it[-1] == '\\') [[unlikely]] {
                     // if we ended on an escape character then we need to rewind
                     // because we lost our context
                     --it;
                  }

                  // The byte-wise tail keeps feeding the accumulator: it has to cover every byte of
                  // the string, or a non-ASCII byte reached here would be waved through unvalidated.
                  for (; it < end; ++it) {
                     ascii_acc |= uint8_t(*it);
                     if (*it == '"') {
                        auto* prev = it - 1;
                        while (*prev == '\\') {
                           --prev;
                        }
                        if (size_t(it - prev) % 2) {
                           goto continue_decode;
                        }
                     }
                  }

                  ctx.error = error_code::unexpected_end;
                  return;

               continue_decode:

                  if (validate_utf8_span<Opts>(ctx, start, it, ascii_acc)) [[unlikely]] {
                     return;
                  }

                  auto n = size_t(it - start);

                  // The padding lets the chunked copy below run up to the closing quote. Skip it when it
                  // would be the only reason to allocate, as for a string that fits the small string
                  // buffer but not with eight bytes to spare.
                  bool pad = true;
                  if constexpr (requires { value.capacity(); }) {
                     const auto capacity = size_t(value.capacity());
                     pad = capacity >= n + string_padding_bytes || capacity < n;
                  }
                  resize_unfilled(value, pad ? n + string_padding_bytes : n);

                  auto* p = value.data();

                  // An error below returns with the tail of `value` still unwritten. Leave the size at
                  // what was actually written rather than at the padded length, which resize_unfilled
                  // did not fill.
                  auto* const written_begin = p;

                  // Without the padding, copy a chunk only while eight bytes remain before the quote.
                  // Unescaping never puts the output ahead of the input, so no store lands past the end.
                  const auto* const copy_end = pad ? it : it - (std::min)(n, size_t(7));

                  // Copy eight bytes at a time for as long as eight bytes are there to read, then
                  // finish the span below. The chunked form reads past the character it is looking
                  // at, so on an unpadded buffer it has to stop short of the end; splitting it this
                  // way keeps it for the body of every string rather than giving it up whenever the
                  // string happens to finish near the end of the buffer -- which, for a document
                  // that is itself one string, is every string.
                  while (start < copy_end && start <= chunk_limit) {
                     std::memcpy(p, start, 8);
                     uint64_t swar;
                     std::memcpy(&swar, p, 8);
                     if constexpr (std::endian::native == std::endian::big) {
                        swar = std::byteswap(swar);
                     }

                     constexpr uint64_t lo7_mask = repeat_byte8(0b01111111);
                     const uint64_t lo7 = swar & lo7_mask;
                     const uint64_t backslash = (lo7 ^ repeat_byte8('\\')) + lo7_mask;
                     const uint64_t less_32 = (swar & repeat_byte8(0b01100000)) + lo7_mask;
                     uint64_t next = ~((backslash & less_32) | swar);

                     next &= repeat_byte8(0b10000000);
                     if (next == 0) {
                        start += 8;
                        p += 8;
                        continue;
                     }

                     next = countr_zero(next) >> 3;
                     start += next;
                     if (start >= it) {
                        break;
                     }

                     if ((*start & 0b11100000) == 0) [[unlikely]] {
                        ctx.error = error_code::syntax_error;
                        value.resize(size_t(p - written_begin));
                        return;
                     }
                     ++start; // skip the escape
                     if (*start == 'u') {
                        ++start;
                        p += next;
                        const auto mark = start;
                        const auto decoded = handle_unicode_code_point(start, p, end);
                        if (decoded.written == 0) [[unlikely]] {
                           ctx.error = decoded.truncated ? error_code::unexpected_end
                                                         : error_code::unicode_escape_conversion_failure;
                           value.resize(size_t(p - written_begin));
                           return;
                        }
                        n += decoded.written;
                        // escape + u + unicode code points
                        n -= 2 + uint32_t(start - mark);
                     }
                     else {
                        p += next;
                        *p = char_unescape_table[uint8_t(*start)];
                        if (*p == 0) [[unlikely]] {
                           ctx.error = error_code::invalid_escape;
                           value.resize(size_t(p - written_begin));
                           return;
                        }
                        ++p;
                        ++start;
                        --n;
                     }
                  }

                  // Whatever the chunked copy could not reach. `p` and `start` stay in step across
                  // that loop, so this picks up exactly where it stopped.
                  while (start < it) {
                     if ((*start & 0b11100000) == 0) [[unlikely]] {
                        ctx.error = error_code::syntax_error;
                        value.resize(size_t(p - written_begin));
                        return;
                     }
                     if (*start == '\\') {
                        ++start; // skip the escape
                        if (*start == 'u') {
                           ++start;
                           const auto mark = start;
                           const auto decoded = handle_unicode_code_point(start, p, end);
                           if (decoded.written == 0) [[unlikely]] {
                              ctx.error = decoded.truncated ? error_code::unexpected_end
                                                            : error_code::unicode_escape_conversion_failure;
                              value.resize(size_t(p - written_begin));
                              return;
                           }
                           n += decoded.written;
                           n -= 2 + uint32_t(start - mark);
                        }
                        else {
                           *p = char_unescape_table[uint8_t(*start)];
                           if (*p == 0) [[unlikely]] {
                              ctx.error = error_code::invalid_escape;
                              value.resize(size_t(p - written_begin));
                              return;
                           }
                           ++p;
                           ++start;
                           --n;
                        }
                     }
                     else {
                        *p = *start;
                        ++p;
                        ++start;
                     }
                  }

                  value.resize(n);
                  ++it;
               }
               else {
                  // For short strings

                  std::array<char, 8> buffer{};

                  auto* p = buffer.data();
                  const auto* const utf8_start = it;

                  while (it < end) [[likely]] {
                     *p = *it;
                     if (*it == '"') {
                        if (validate_utf8_span<Opts>(ctx, utf8_start, it)) [[unlikely]] {
                           return;
                        }
                        const size_t n = size_t(p - buffer.data());
#if __has_cpp_attribute(assume) >= 202207L
                        [[assume(n <= sizeof(buffer))]];
#endif
                        value.assign(buffer.data(), n);
                        ++it;
                        if constexpr (not Opts.null_terminated) {
                           if (it == end) {
                              ctx.error = error_code::end_reached;
                              return;
                           }
                        }
                        return;
                     }
                     else if (*it == '\\') {
                        // Bounded whatever `null_terminated` says: a document cut off inside an
                        // escape has run out of input, and saying so beats blaming the terminator
                        // the cut exposed -- which is what reading on would find, and would report
                        // as a malformed escape.
                        ++it; // skip the escape
                        if (it == end) [[unlikely]] {
                           ctx.error = error_code::unexpected_end;
                           return;
                        }
                        if (*it == 'u') {
                           ++it;
                           if (it == end) [[unlikely]] {
                              ctx.error = error_code::unexpected_end;
                              return;
                           }
                           const auto decoded = handle_unicode_code_point(it, p, end);
                           if (decoded.written == 0) [[unlikely]] {
                              ctx.error = decoded.truncated ? error_code::unexpected_end
                                                            : error_code::unicode_escape_conversion_failure;
                              return;
                           }
                        }
                        else {
                           *p = char_unescape_table[uint8_t(*it)];
                           if (*p == 0) [[unlikely]] {
                              ctx.error = error_code::invalid_escape;
                              return;
                           }
                           ++p;
                           ++it;
                        }
                     }
                     else if ((*it & 0b11100000) == 0) [[unlikely]] {
                        ctx.error = error_code::syntax_error;
                        return;
                     }
                     else {
                        ++it;
                        ++p;
                     }
                  }

                  ctx.error = error_code::unexpected_end;
               }
            }
            else {
               // raw_string
               auto start = it;
               skip_string_view(ctx, it, end);
               if (bool(ctx.error)) [[unlikely]]
                  return;

               if (validate_utf8_span<Opts>(ctx, start, it)) [[unlikely]] {
                  return;
               }

               value.assign(start, size_t(it - start));
               ++it;
            }
         }
      }
   };

   // Specialization for u8string types (std::u8string)
   template <class T>
      requires(u8str_t<T> && !string_view_t<T>)
   struct from<JSON, T>
   {
      template <auto Opts, class It, class End>
      static void op(auto& value, is_context auto&& ctx, It&& it, End end)
      {
         if constexpr (check_string_as_number(Opts)) {
            auto start = it;
            skip_number<Opts>(ctx, it, end);
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            if (start == it) [[unlikely]] {
               ctx.error = error_code::parse_number_failure;
               return;
            }
            value.append(reinterpret_cast<const char8_t*>(start), size_t(it - start));
         }
         else {
            if constexpr (!check_opening_handled(Opts)) {
               if constexpr (!check_ws_handled(Opts)) {
                  if (skip_ws<Opts>(ctx, it, end)) {
                     return;
                  }
               }

               if (match_invalid_end<'"', Opts>(ctx, it, end)) {
                  return;
               }
            }

            if constexpr (not check_raw_string(Opts)) {
               static constexpr auto string_padding_bytes = 8;

               // How much buffer has to remain for an eight byte load at the cursor to stay inside
               // it. One on a padded input, where the last chunk is free to straddle the end of the
               // document, so the byte tails below are unreachable; eight otherwise, which costs the
               // final bytes of the buffer their chunked path and nothing else.
               const std::ptrdiff_t scan_min = chunk_min<8>(ctx.padded_input);

               if (size_t(end - it) >= 8) {
                  // The bound as a pointer, so the loops below spend a compare per chunk rather
                  // than a subtract and a compare. Well defined here and nowhere else in this
                  // reader: the branch has just established that at least eight bytes remain, and
                  // `scan_min` is at most eight.
                  const auto* const chunk_limit = end - scan_min;

                  auto start = it;
                  uint64_t ascii_acc{};
                  while (it <= chunk_limit) {
                     uint64_t chunk;
                     std::memcpy(&chunk, it, 8);
                     if constexpr (std::endian::native == std::endian::big) {
                        chunk = std::byteswap(chunk);
                     }
                     ascii_acc |= chunk;
                     const uint64_t test_chars = has_quote(chunk);
                     if (test_chars) {
                        it += (countr_zero(test_chars) >> 3);

                        auto* prev = it - 1;
                        while (*prev == '\\') {
                           --prev;
                        }
                        if (size_t(it - prev) % 2) {
                           goto continue_decode_u8;
                        }
                        ++it; // skip the escaped quote
                     }
                     else {
                        it += 8;
                     }
                  }

                  while (it[-1] == '\\') [[unlikely]] {
                     // if we ended on an escape character then we need to rewind
                     // because we lost our context
                     --it;
                  }

                  // The byte-wise tail keeps feeding the accumulator: it has to cover every byte of
                  // the string, or a non-ASCII byte reached here would be waved through unvalidated.
                  for (; it < end; ++it) {
                     ascii_acc |= uint8_t(*it);
                     if (*it == '"') {
                        auto* prev = it - 1;
                        while (*prev == '\\') {
                           --prev;
                        }
                        if (size_t(it - prev) % 2) {
                           goto continue_decode_u8;
                        }
                     }
                  }

                  ctx.error = error_code::unexpected_end;
                  return;

               continue_decode_u8:

                  if (validate_utf8_span<Opts>(ctx, start, it, ascii_acc)) [[unlikely]] {
                     return;
                  }

                  auto n = size_t(it - start);

                  // The padding lets the chunked copy below run up to the closing quote. Skip it when it
                  // would be the only reason to allocate, as for a string that fits the small string
                  // buffer but not with eight bytes to spare.
                  bool pad = true;
                  if constexpr (requires { value.capacity(); }) {
                     const auto capacity = size_t(value.capacity());
                     pad = capacity >= n + string_padding_bytes || capacity < n;
                  }
                  resize_unfilled(value, pad ? n + string_padding_bytes : n);

                  auto* p = reinterpret_cast<char*>(value.data());

                  // An error below returns with the tail of `value` still unwritten. Leave the size at
                  // what was actually written rather than at the padded length, which resize_unfilled
                  // did not fill.
                  auto* const written_begin = p;

                  // Without the padding, copy a chunk only while eight bytes remain before the quote.
                  // Unescaping never puts the output ahead of the input, so no store lands past the end.
                  const auto* const copy_end = pad ? it : it - (std::min)(n, size_t(7));

                  // Copy eight bytes at a time for as long as eight bytes are there to read, then
                  // finish the span below. The chunked form reads past the character it is looking
                  // at, so on an unpadded buffer it has to stop short of the end; splitting it this
                  // way keeps it for the body of every string rather than giving it up whenever the
                  // string happens to finish near the end of the buffer -- which, for a document
                  // that is itself one string, is every string.
                  while (start < copy_end && start <= chunk_limit) {
                     std::memcpy(p, start, 8);
                     uint64_t swar;
                     std::memcpy(&swar, p, 8);
                     if constexpr (std::endian::native == std::endian::big) {
                        swar = std::byteswap(swar);
                     }

                     constexpr uint64_t lo7_mask = repeat_byte8(0b01111111);
                     const uint64_t lo7 = swar & lo7_mask;
                     const uint64_t backslash = (lo7 ^ repeat_byte8('\\')) + lo7_mask;
                     const uint64_t less_32 = (swar & repeat_byte8(0b01100000)) + lo7_mask;
                     uint64_t next = ~((backslash & less_32) | swar);

                     next &= repeat_byte8(0b10000000);
                     if (next == 0) {
                        start += 8;
                        p += 8;
                        continue;
                     }

                     next = countr_zero(next) >> 3;
                     start += next;
                     if (start >= it) {
                        break;
                     }

                     if ((*start & 0b11100000) == 0) [[unlikely]] {
                        ctx.error = error_code::syntax_error;
                        value.resize(size_t(p - written_begin));
                        return;
                     }
                     ++start; // skip the escape
                     if (*start == 'u') {
                        ++start;
                        p += next;
                        const auto mark = start;
                        const auto decoded = handle_unicode_code_point(start, p, end);
                        if (decoded.written == 0) [[unlikely]] {
                           ctx.error = decoded.truncated ? error_code::unexpected_end
                                                         : error_code::unicode_escape_conversion_failure;
                           value.resize(size_t(p - written_begin));
                           return;
                        }
                        n += decoded.written;
                        // escape + u + unicode code points
                        n -= 2 + uint32_t(start - mark);
                     }
                     else {
                        p += next;
                        *p = char_unescape_table[uint8_t(*start)];
                        if (*p == 0) [[unlikely]] {
                           ctx.error = error_code::invalid_escape;
                           value.resize(size_t(p - written_begin));
                           return;
                        }
                        ++p;
                        ++start;
                        --n;
                     }
                  }

                  // Whatever the chunked copy could not reach. `p` and `start` stay in step across
                  // that loop, so this picks up exactly where it stopped.
                  while (start < it) {
                     if ((*start & 0b11100000) == 0) [[unlikely]] {
                        ctx.error = error_code::syntax_error;
                        value.resize(size_t(p - written_begin));
                        return;
                     }
                     if (*start == '\\') {
                        ++start; // skip the escape
                        if (*start == 'u') {
                           ++start;
                           const auto mark = start;
                           const auto decoded = handle_unicode_code_point(start, p, end);
                           if (decoded.written == 0) [[unlikely]] {
                              ctx.error = decoded.truncated ? error_code::unexpected_end
                                                            : error_code::unicode_escape_conversion_failure;
                              value.resize(size_t(p - written_begin));
                              return;
                           }
                           n += decoded.written;
                           n -= 2 + uint32_t(start - mark);
                        }
                        else {
                           *p = char_unescape_table[uint8_t(*start)];
                           if (*p == 0) [[unlikely]] {
                              ctx.error = error_code::invalid_escape;
                              value.resize(size_t(p - written_begin));
                              return;
                           }
                           ++p;
                           ++start;
                           --n;
                        }
                     }
                     else {
                        *p = *start;
                        ++p;
                        ++start;
                     }
                  }

                  value.resize(n);
                  ++it;
               }
               else {
                  // For short strings

                  std::array<char, 8> buffer{};

                  auto* p = buffer.data();
                  const auto* const utf8_start = it;

                  while (it < end) [[likely]] {
                     *p = *it;
                     if (*it == '"') {
                        if (validate_utf8_span<Opts>(ctx, utf8_start, it)) [[unlikely]] {
                           return;
                        }
                        value.assign(reinterpret_cast<const char8_t*>(buffer.data()), size_t(p - buffer.data()));
                        ++it;
                        if constexpr (not Opts.null_terminated) {
                           if (it == end) {
                              ctx.error = error_code::end_reached;
                              return;
                           }
                        }
                        return;
                     }
                     else if (*it == '\\') {
                        // Bounded whatever `null_terminated` says: a document cut off inside an
                        // escape has run out of input, and saying so beats blaming the terminator
                        // the cut exposed -- which is what reading on would find, and would report
                        // as a malformed escape.
                        ++it; // skip the escape
                        if (it == end) [[unlikely]] {
                           ctx.error = error_code::unexpected_end;
                           return;
                        }
                        if (*it == 'u') {
                           ++it;
                           if (it == end) [[unlikely]] {
                              ctx.error = error_code::unexpected_end;
                              return;
                           }
                           const auto decoded = handle_unicode_code_point(it, p, end);
                           if (decoded.written == 0) [[unlikely]] {
                              ctx.error = decoded.truncated ? error_code::unexpected_end
                                                            : error_code::unicode_escape_conversion_failure;
                              return;
                           }
                        }
                        else {
                           *p = char_unescape_table[uint8_t(*it)];
                           if (*p == 0) [[unlikely]] {
                              ctx.error = error_code::invalid_escape;
                              return;
                           }
                           ++p;
                           ++it;
                        }
                     }
                     else if ((*it & 0b11100000) == 0) [[unlikely]] {
                        ctx.error = error_code::syntax_error;
                        return;
                     }
                     else {
                        ++it;
                        ++p;
                     }
                  }

                  ctx.error = error_code::unexpected_end;
               }
            }
            else {
               // raw_string
               auto start = it;
               skip_string_view(ctx, it, end);
               if (bool(ctx.error)) [[unlikely]]
                  return;

               if (validate_utf8_span<Opts>(ctx, start, it)) [[unlikely]] {
                  return;
               }

               value.assign(reinterpret_cast<const char8_t*>(start), size_t(it - start));
               ++it;
            }
         }
      }
   };

   // `Transient` says the view being filled is consumed before this reader returns, so it never
   // outlives the window it points into and the streaming guard does not apply. Only readers that
   // borrow a view of what they just parsed set it, through parse_transient_string_view below; a
   // view the caller keeps leaves it false and is rejected under a streaming read.
   template <class T>
      requires(string_view_t<T> || char_array_t<T> || array_char_t<T> || static_string_t<T>)
   struct from<JSON, T>
   {
      template <auto Opts, bool Transient = false, class It, class End>
         requires(check_string_as_number(Opts))
      GLZ_ALWAYS_INLINE static void op(auto& value, is_context auto&& ctx, It&& it, End end) noexcept
      {
         auto start = it;
         skip_number<Opts>(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;
         if (start == it) [[unlikely]] {
            ctx.error = error_code::parse_number_failure;
            return;
         }

         const size_t n = size_t(it - start);
         if constexpr (string_view_t<T>) {
            if constexpr (!Transient) {
               GLZ_ASSERT_OWNS_ITS_BYTES(decltype(ctx));
            }
            using value_type = typename std::decay_t<T>::value_type;
            if constexpr (std::same_as<value_type, char8_t>) {
               value = {reinterpret_cast<const char8_t*>(start), n};
            }
            else {
               value = {start, n};
            }
         }
         else if constexpr (char_array_t<T>) {
            if ((n + 1) > sizeof(value)) {
               ctx.error = error_code::unexpected_end;
               return;
            }
            std::memcpy(value, start, n);
            value[n] = '\0';
         }
         else if constexpr (array_char_t<T>) {
            if (n > value.size()) {
               ctx.error = error_code::unexpected_end;
               return;
            }
            std::memcpy(value.data(), start, n);
            // JSON strings carry their length; zero the unused tail like the binary formats do.
            if (n < value.size()) {
               std::memset(value.data() + n, 0, value.size() - n);
            }
         }
         else if constexpr (static_string_t<T>) {
            if (n > value.capacity()) {
               ctx.error = error_code::unexpected_end;
               return;
            }
            value.assign(start, n);
         }
      }

      template <auto Opts, bool Transient = false, class It, class End>
         requires(!check_string_as_number(Opts))
      GLZ_ALWAYS_INLINE static void op(auto& value, is_context auto&& ctx, It&& it, End end) noexcept
      {
         if constexpr (!check_opening_handled(Opts)) {
            if constexpr (!check_ws_handled(Opts)) {
               if (skip_ws<Opts>(ctx, it, end)) {
                  return;
               }
            }

            if (match_invalid_end<'"', Opts>(ctx, it, end)) {
               return;
            }
         }

         auto start = it;
         skip_string_view(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;

         if (validate_utf8_span<Opts>(ctx, start, it)) [[unlikely]] {
            return;
         }

         if constexpr (string_view_t<T>) {
            if constexpr (!Transient) {
               GLZ_ASSERT_OWNS_ITS_BYTES(decltype(ctx));
            }
            using value_type = typename std::decay_t<T>::value_type;
            if constexpr (std::same_as<value_type, char8_t>) {
               value = {reinterpret_cast<const char8_t*>(start), size_t(it - start)};
            }
            else {
               value = {start, size_t(it - start)};
            }
         }
         else if constexpr (char_array_t<T>) {
            const size_t n = it - start;
            if ((n + 1) > sizeof(value)) {
               ctx.error = error_code::unexpected_end;
               return;
            }
            std::memcpy(value, start, n);
            value[n] = '\0';
         }
         else if constexpr (array_char_t<T>) {
            const size_t n = it - start;
            if (n > value.size()) {
               ctx.error = error_code::unexpected_end;
               return;
            }
            std::memcpy(value.data(), start, n);
            if (n < value.size()) {
               std::memset(value.data() + n, 0, value.size() - n);
            }
         }
         else if constexpr (static_string_t<T>) {
            const size_t n = it - start;
            if (n > value.capacity()) {
               ctx.error = error_code::unexpected_end;
               return;
            }
            value.assign(start, n);
         }
         ++it; // skip closing quote
         if constexpr (not Opts.null_terminated) {
            if (it == end) {
               ctx.error = error_code::end_reached;
               return;
            }
         }
      }
   };

   // Reads a JSON string as a view of the input window, for a reader that consumes it before
   // returning -- parsing a date out of it, say. Such a view cannot dangle: nothing refills the
   // window between the read below and the caller's use of it, which is why this is exempt from the
   // guard that rejects streaming into a view the caller keeps. Do not hand the view any further
   // than the calling reader; store what it parsed, never the view itself.
   template <auto Opts, class... Args>
   GLZ_ALWAYS_INLINE void parse_transient_string_view(std::string_view& value, Args&&... args) noexcept
   {
      from<JSON, std::string_view>::template op<Opts, true>(value, std::forward<Args>(args)...);
   }

   template <char_t T>
   struct from<JSON, T>
   {
      template <auto Opts>
      static void op(auto& value, is_context auto&& ctx, auto&& it, auto end) noexcept
      {
         if constexpr (!check_opening_handled(Opts)) {
            if constexpr (!check_ws_handled(Opts)) {
               if (skip_ws<Opts>(ctx, it, end)) {
                  return;
               }
            }

            if (match_invalid_end<'"', Opts>(ctx, it, end)) {
               return;
            }
         }

         // Handle empty string: "" should map to null character '\0'
         if (*it == '"') {
            value = '\0';
            ++it; // consume closing quote
            if constexpr (not Opts.null_terminated) {
               if (it == end) {
                  ctx.error = error_code::end_reached;
                  return;
               }
            }
            return;
         }

         if (*it == '\\') [[unlikely]] {
            ++it;
            if constexpr (not Opts.null_terminated) {
               if (it == end) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
            }
            switch (*it) {
            case '\0': {
               ctx.error = error_code::unexpected_end;
               return;
            }
            case '"':
            case '\\':
            case '/':
               value = *it++;
               break;
            case 'b':
               value = '\b';
               ++it;
               break;
            case 'f':
               value = '\f';
               ++it;
               break;
            case 'n':
               value = '\n';
               ++it;
               break;
            case 'r':
               value = '\r';
               ++it;
               break;
            case 't':
               value = '\t';
               ++it;
               break;
            case 'u': {
               ctx.error = error_code::unicode_escape_conversion_failure;
               return;
            }
            default: {
               ctx.error = error_code::invalid_escape;
               return;
            }
            }
         }
         else {
            if (it == end) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return;
            }
            value = *it++;
         }
         if constexpr (not Opts.null_terminated) {
            if (it == end) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return;
            }
         }
         if (match<'"'>(ctx, it)) {
            return;
         }
         if constexpr (not Opts.null_terminated) {
            if (it == end) {
               ctx.error = error_code::end_reached;
               return;
            }
         }
      }
   };

   template <class T>
      requires(is_named_enum<T>)
   struct from<JSON, T>
   {
      template <auto Opts>
      static void op(auto& value, is_context auto&& ctx, auto&& it, auto end) noexcept
      {
         if constexpr (!check_ws_handled(Opts)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }

         constexpr auto N = reflect<T>::size;

         if (*it != '"') [[unlikely]] {
            ctx.error = error_code::expected_quote;
            return;
         }
         ++it;
         if constexpr (not Opts.null_terminated) {
            if (it == end) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return;
            }
         }

         if constexpr (N == 1) {
            decode_index<Opts, T, 0>(value, ctx, it, end);
         }
         else if constexpr (check_linear_search(Opts)) {
            // Linear search path for enums - decode_linear advances past closing quote
            const auto index = decode_linear<T>(ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return;

            if (index >= N) [[unlikely]] {
               ctx.error = error_code::unexpected_enum;
               return;
            }

            // Simply assign the enum value - fold expression dispatch
            [&]<size_t... Is>(std::index_sequence<Is...>) {
               (void)(((index == Is ? (value = get<Is>(reflect<T>::values), true) : false) || ...));
            }(std::make_index_sequence<N>{});
         }
         else {
            static constexpr auto HashInfo = hash_info<T>;

            const auto index = decode_hash<JSON, T, HashInfo, HashInfo.type>::op(it, end);

            if (index >= N) [[unlikely]] {
               ctx.error = error_code::unexpected_enum;
               return;
            }

            visit<N>([&]<size_t I>() { decode_index<Opts, T, I>(value, ctx, it, end); }, index);
         }
      }
   };

   // Fallback handler for enums without explicit glz::meta
   // Reads as underlying integer unless reflect_enums option is enabled (P2996)
   template <class T>
      requires(std::is_enum_v<T> && !glaze_enum_t<T> && !meta_keys<T> && !custom_read<T>)
   struct from<JSON, T>
   {
      template <auto Opts>
      static void op(auto& value, is_context auto&& ctx, auto&& it, auto end) noexcept
      {
#if GLZ_REFLECTION26
         if constexpr (check_reflect_enums(Opts)) {
            // P2996 reflection using reflect_constant_array and expansion statements
            if constexpr (!check_ws_handled(Opts)) {
               if (skip_ws<Opts>(ctx, it, end)) {
                  return;
               }
            }

            if (*it != '"') [[unlikely]] {
               ctx.error = error_code::expected_quote;
               return;
            }
            ++it;
            if constexpr (not Opts.null_terminated) {
               if (it == end) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
            }

            // Extract the string key
            const auto start = it;
            while (it != end && *it != '"') {
               ++it;
            }
            if constexpr (not Opts.null_terminated) {
               if (it == end) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
            }
            const sv key{start, static_cast<size_t>(it - start)};
            ++it; // skip closing quote

            using V = std::decay_t<T>;
            auto result = string_to_enum<V>(key);
            if (result) {
               value = *result;
            }
            else [[unlikely]] {
               ctx.error = error_code::unexpected_enum;
            }
         }
         else
#endif
         {
            // Fallback: read as underlying integer
            std::underlying_type_t<std::decay_t<T>> x{};
            parse<JSON>::op<Opts>(x, ctx, it, end);
            value = static_cast<std::decay_t<T>>(x);
         }
      }
   };

   template <func_t T>
   struct from<JSON, T>
   {
      template <auto Opts>
      static void op(auto& /*value*/, is_context auto&& ctx, auto&& it, auto end)
      {
         if constexpr (!check_ws_handled(Opts)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }
         if (match_invalid_end<'"', Opts>(ctx, it, end)) {
            return;
         }
         skip_string_view(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;
         if (match<'"'>(ctx, it)) {
            return;
         }
         if constexpr (not Opts.null_terminated) {
            if (it == end) {
               ctx.error = error_code::end_reached;
               return;
            }
         }
      }
   };

   template <class T>
   struct from<JSON, basic_raw_json<T>>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         if constexpr (string_view_t<T>) {
            GLZ_ASSERT_OWNS_ITS_BYTES(decltype(ctx));
         }
         auto it_start = it;
         if (*it == 'n') {
            match<"null", Opts>(ctx, it, end);
         }
         else if (is_digit(uint8_t(*it))) {
            skip_number<Opts>(ctx, it, end);
         }
         else {
            skip_value_to<Opts>(value.str, ctx, it, end);
            return;
         }
         if (bool(ctx.error)) [[unlikely]]
            return;
         value.str = {it_start, static_cast<size_t>(it - it_start)};
      }
   };

   template <class T>
   struct from<JSON, basic_text<T>>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         if constexpr (string_view_t<T>) {
            GLZ_ASSERT_OWNS_ITS_BYTES(decltype(ctx));
         }
         // read entire contents as string
         if constexpr (has_streaming_state<decltype(ctx)>) {
            if (ctx.stream.enabled()) {
               std::string bytes{};
               do {
                  bytes.append(it, static_cast<size_t>(end - it));
                  it = end;
                  refill_window(ctx, it, end);
               } while (it < end);
               value.str = {bytes.data(), bytes.size()};
               return;
            }
         }
         value.str = {it, static_cast<size_t>(end - it)};
         it = end;
      }
   };

   // for set types
   template <class T>
      requires(readable_array_t<T> && !emplace_backable<T> && !resizable<T> && emplaceable<T>)
   struct from<JSON, T>
   {
      template <auto Options>
      static void op(auto& value, is_context auto&& ctx, auto&& it, auto end)
      {
         constexpr auto Opts = ws_handled_off<Options>();
         if constexpr (!check_ws_handled(Options)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }

         if (match_invalid_end<'[', Opts>(ctx, it, end)) {
            return;
         }
         // one nesting level (see enter_depth): counted in both modes so the limit binds,
         // released at each syntactic close below
         if (enter_depth(ctx)) [[unlikely]] {
            return;
         }
         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }

         value.clear();
         if (*it == ']') [[unlikely]] {
            --ctx.depth;
            ++it;
            return;
         }

         while (true) {
            using V = range_value_t<T>;
            V v;
            parse<JSON>::op<Opts>(v, ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return;
            value.emplace(std::move(v));
            if (!top_up_window<2>(ctx, it, end)) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return;
            }
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
            if (*it == ']') {
               --ctx.depth;
               ++it;
               return;
            }
            if (match_invalid_end<',', Opts>(ctx, it, end)) {
               return;
            }
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }
      }
   };

   // for types like std::vector, std::array, std::deque, etc.
   template <class T>
      requires(readable_array_t<T> && (emplace_backable<T> || is_inplace_vector<T> || !resizable<T>) && !emplaceable<T>)
   struct from<JSON, T>
   {
      template <auto Options>
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         constexpr auto Opts = ws_handled_off<Options>();
         if constexpr (!check_ws_handled(Options)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }

         if (match_invalid_end<'[', Opts>(ctx, it, end)) {
            return;
         }
         // one nesting level (see enter_depth): counted in both modes so the limit binds,
         // released at each syntactic close below
         if (enter_depth(ctx)) [[unlikely]] {
            return;
         }

         const auto ws_start = it;
         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }

         if (*it == ']') {
            --ctx.depth;
            ++it;
            if constexpr ((resizable<T> || is_inplace_vector<T>) && not check_append_arrays(Opts)) {
               value.clear();

               if constexpr (check_shrink_to_fit(Opts) && has_shrink_to_fit<T>) {
                  value.shrink_to_fit();
               }
            }
            return;
         }

         const size_t ws_size = size_t(it - ws_start);

         static constexpr bool should_append = (resizable<T> || is_inplace_vector<T>) && check_append_arrays(Opts);
         if constexpr (not should_append) {
            const auto n = value.size();

            auto value_it = value.begin();

            for (size_t i = 0; i < n; ++i) {
               parse<JSON>::op<ws_handled<Opts>()>(*value_it++, ctx, it, end);
               if (bool(ctx.error)) [[unlikely]]
                  return;
               if (!top_up_window<2>(ctx, it, end)) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
               if (skip_ws<Opts>(ctx, it, end)) {
                  return;
               }
               if (*it == ',') {
                  ++it;

                  if constexpr (!Opts.minified && !Opts.comments && !has_streaming_state<decltype(ctx)>) {
                     if (ws_size && ws_size < size_t(end - it)) {
                        skip_matching_ws(ws_start, it, ws_size);
                     }
                  }

                  if (skip_ws<Opts>(ctx, it, end)) {
                     return;
                  }
               }
               else if (*it == ']') {
                  --ctx.depth;
                  ++it;
                  if constexpr (erasable<T>) {
                     value.erase(value_it,
                                 value.end()); // use erase rather than resize for non-default constructible elements

                     if constexpr (check_shrink_to_fit(Opts) && has_shrink_to_fit<T>) {
                        value.shrink_to_fit();
                     }
                  }
                  return;
               }
               else [[unlikely]] {
                  ctx.error =
                     (Opts.null_terminated && *it == '\0') ? error_code::unexpected_end : error_code::expected_bracket;
                  return;
               }
            }
         }

         if constexpr (Opts.partial_read) {
            // partial_read stops early on a success path, so give the level back like the
            // syntactic-close paths do; otherwise it accumulates across reads sharing a context.
            --ctx.depth;
            return;
         }
         else {
            // growing
            if constexpr (emplace_backable<T> || has_try_emplace_back<T>) {
               while (it < end) {
                  // Streaming refill point: at start of each iteration, ensure buffer has data
                  if (!top_up_window<2>(ctx, it, end)) {
                     break; // No more data, exit loop normally
                  }

                  if constexpr (has_try_emplace_back<T>) {
                     if (value.try_emplace_back())
                        parse<JSON>::op<ws_handled<Opts>()>(value.back(), ctx, it, end);
                     else
                        ctx.error = error_code::exceeded_static_array_size;
                  }
                  else {
                     parse<JSON>::op<ws_handled<Opts>()>(value.emplace_back(), ctx, it, end);
                  }

                  if (bool(ctx.error)) [[unlikely]]
                     return;

                  // Streaming refill point: after parsing each element, refill if buffer is low
                  if (!top_up_window<4>(ctx, it, end)) [[unlikely]] {
                     ctx.error = error_code::unexpected_end;
                     return;
                  }

                  if (skip_ws<Opts>(ctx, it, end)) {
                     return;
                  }
                  if (*it == ',') [[likely]] {
                     ++it;

                     if constexpr (!Opts.minified && !Opts.comments && !has_streaming_state<decltype(ctx)>) {
                        if (ws_size && ws_size < size_t(end - it)) {
                           skip_matching_ws(ws_start, it, ws_size);
                        }
                     }

                     if (skip_ws<Opts>(ctx, it, end)) {
                        return;
                     }
                  }
                  else if (*it == ']') {
                     --ctx.depth;
                     ++it;
                     if constexpr (check_shrink_to_fit(Opts) && has_shrink_to_fit<T>) {
                        value.shrink_to_fit();
                     }
                     return;
                  }
                  else [[unlikely]] {
                     ctx.error = (Opts.null_terminated && *it == '\0') ? error_code::unexpected_end
                                                                       : error_code::expected_bracket;
                     return;
                  }
               }

               // A valid array always returns from inside the loop upon reaching ']'.
               // For a null-terminated buffer the loop can only exit here by falling
               // through when `it` reaches the terminator without a closing bracket,
               // which means the input was truncated (e.g. "[", "[1," or "[1,2,").
               // Non-null-terminated buffers surface this through skip_ws/depth
               // tracking (or the streaming refill break), so this guard is limited
               // to the null-terminated case.
               if constexpr (Opts.null_terminated) {
                  ctx.error = error_code::unexpected_end;
               }
            }
            else {
               ctx.error = error_code::exceeded_static_array_size;
            }
         }
      }

      // for types like std::vector<std::pair...> that can't look up with operator[]
      // Instead of hashing or linear searching, we just clear the input and overwrite the entire contents
      template <auto Options>
         requires(pair_t<range_value_t<T>> && check_concatenate(Options) == true)
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         static constexpr auto Opts = opening_handled_off<ws_handled_off<Options>()>();
         if constexpr (!check_opening_handled(Options)) {
            if constexpr (!check_ws_handled(Options)) {
               if (skip_ws<Opts>(ctx, it, end)) {
                  return;
               }
            }
            if (match_invalid_end<'{', Opts>(ctx, it, end)) {
               return;
            }
            if constexpr (not Opts.null_terminated) {
               if (it == end) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
            }
            // one nesting level (see enter_depth): counted in both modes so the limit binds,
            // released at each syntactic close below
            if (enter_depth(ctx)) [[unlikely]] {
               return;
            }
         }

         // clear all contents and repopulate
         value.clear();

         while (it < end) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }

            if (*it == '}') {
               ++it;
               --ctx.depth;
               if constexpr (not Opts.null_terminated) {
                  if (it == end) {
                     ctx.error = error_code::end_reached;
                     return;
                  }
               }
               return;
            }

            if constexpr (has_try_emplace_back<T>) {
               if (not value.try_emplace_back()) [[unlikely]] {
                  ctx.error = error_code::exceeded_static_array_size;
                  return;
               }
            }
            else {
               value.emplace_back();
            }
            auto& item = value.back();

            using V = std::decay_t<decltype(item)>;

            if constexpr (str_t<typename V::first_type> ||
                          (std::is_enum_v<typename V::first_type> && glaze_t<typename V::first_type>) ||
                          mimics_str_t<typename V::first_type>) {
               parse<JSON>::op<Opts>(item.first, ctx, it, end);
               if (bool(ctx.error)) [[unlikely]]
                  return;
            }
            else {
               std::string_view key;
               parse<JSON>::op<Opts>(key, ctx, it, end);
               if (bool(ctx.error)) [[unlikely]]
                  return;
               if constexpr (Opts.null_terminated) {
                  parse<JSON>::op<Opts>(item.first, ctx, key.data(), key.data() + key.size());
               }
               else {
                  if (size_t(end - it) == key.size()) [[unlikely]] {
                     ctx.error = error_code::unexpected_end;
                     return;
                  }
                  // For the non-null terminated case we just want one more character so that we don't parse
                  // until the end of the buffer and create an end_reached code (unless there is an error).
                  parse<JSON>::op<Opts>(item.first, ctx, key.data(), key.data() + key.size() + 1);
               }
               if (bool(ctx.error)) [[unlikely]]
                  return;
            }

            if (parse_ws_colon<Opts>(ctx, it, end)) {
               return;
            }

            parse<JSON>::op<Opts>(item.second, ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return;
            if (!top_up_window<2>(ctx, it, end)) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return;
            }

            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }

            if (*it == ',') {
               ++it;
               if constexpr (not Opts.null_terminated) {
                  if (it == end) [[unlikely]] {
                     ctx.error = error_code::unexpected_end;
                     return;
                  }
               }
            }
         }

         ctx.error = error_code::unexpected_end;
      }
   };

   // counts the number of JSON array elements
   // needed for classes that are resizable, but do not have an emplace_back
   // 'it' is copied so that it does not actually progress the iterator
   // expects the opening brace ([) to have already been consumed
   template <auto Opts>
   [[nodiscard]] size_t number_of_array_elements(is_context auto&& ctx, auto it, auto end) noexcept
   {
      skip_ws<Opts>(ctx, it, end);
      if (bool(ctx.error)) [[unlikely]]
         return {};

      if constexpr (not Opts.null_terminated) {
         if (it == end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return {};
         }
      }
      if (*it == ']') [[unlikely]] {
         return 0;
      }
      size_t count = 1;
      while (true) {
         // A null-terminated buffer falls out through the '\0' case below; a non-null-terminated
         // buffer has no sentinel, so bound the scan here before dereferencing.
         if constexpr (not Opts.null_terminated) {
            if (it == end) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return {};
            }
         }
         switch (*it) {
         case ',': {
            ++count;
            ++it;
            break;
         }
         case '/': {
            skip_comment(ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return {};
            break;
         }
         case '{':
            ++it;
            skip_until_closed<Opts, '{', '}'>(ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return {};
            break;
         case '[':
            ++it;
            skip_until_closed<Opts, '[', ']'>(ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return {};
            break;
         case '"': {
            skip_string<Opts>(ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return {};
            break;
         }
         case ']': {
            return count;
         }
         case '\0': {
            ctx.error = error_code::unexpected_end;
            return {};
         }
         default:
            ++it;
         }
      }
      std::unreachable();
   }

   // For types like std::forward_list
   template <class T>
      requires readable_array_t<T> && (!emplace_backable<T> && resizable<T>)
   struct from<JSON, T>
   {
      template <auto Options>
      static void op(auto& value, is_context auto&& ctx, auto&& it, auto end)
      {
         if constexpr (has_streaming_state<decltype(ctx)>) {
            if (ctx.stream.enabled()) {
               // Counting the elements to size the container looks ahead to the end of the array,
               // which the window may not hold. Read them into something that grows instead.
               std::deque<range_value_t<T>> elements{};
               parse<JSON>::op<Options>(elements, ctx, it, end);
               if (bool(ctx.error)) [[unlikely]]
                  return;
               value.resize(elements.size());
               std::ranges::move(elements, value.begin());
               return;
            }
         }

         constexpr auto Opts = ws_handled_off<Options>();
         if constexpr (!check_ws_handled(Options)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }

         if (match_invalid_end<'[', Opts>(ctx, it, end)) {
            return;
         }
         // one nesting level (see enter_depth): counted in both modes so the limit binds,
         // released at each syntactic close below
         if (enter_depth(ctx)) [[unlikely]] {
            return;
         }
         const auto n = number_of_array_elements<Opts>(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;
         value.resize(n);
         size_t i = 0;
         for (auto& x : value) {
            parse<JSON>::op<Opts>(x, ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return;

            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
            if (i < n - 1) {
               if (match_invalid_end<',', Opts>(ctx, it, end)) {
                  return;
               }
            }
            ++i;
         }
         match_close<']', Opts>(ctx, it);
         --ctx.depth;
      }
   };

   template <class T>
      requires glaze_array_t<T> || tuple_t<T> || is_std_tuple<T>
   struct from<JSON, T>
   {
      template <auto Opts>
      static void op(auto& value, is_context auto&& ctx, auto&& it, auto end)
      {
         static constexpr auto N = []() constexpr {
            if constexpr (glaze_array_t<T>) {
               return reflect<T>::size;
            }
            else {
               return glz::tuple_size_v<T>;
            }
         }();

         if constexpr (!check_ws_handled(Opts)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }

         if (match_invalid_end<'[', Opts>(ctx, it, end)) {
            return;
         }
         // one nesting level (see enter_depth): counted in both modes so the limit binds,
         // released at each syntactic close below
         if (enter_depth(ctx)) [[unlikely]] {
            return;
         }
         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }

         for_each_short_circuit<N>([&]<size_t I>() -> bool {
            if (bool(ctx.error)) [[unlikely]]
               return true;

            if (*it == ']') {
               if constexpr (check_error_on_missing_array_elements(Opts)) {
                  ctx.error = error_code::array_element_not_found;
               }
               return true;
            }
            if constexpr (I != 0) {
               if (match_invalid_end<',', Opts>(ctx, it, end)) {
                  return true;
               }
               if (skip_ws<Opts>(ctx, it, end)) {
                  return true;
               }
            }
            if constexpr (is_std_tuple<T>) {
               parse<JSON>::op<ws_handled<Opts>()>(std::get<I>(value), ctx, it, end);
               if (bool(ctx.error)) [[unlikely]]
                  return true;
            }
            else if constexpr (glaze_array_t<T>) {
               parse<JSON>::op<ws_handled<Opts>()>(get_member(value, glz::get<I>(meta_v<T>)), ctx, it, end);
               if (bool(ctx.error)) [[unlikely]]
                  return true;
            }
            else {
               parse<JSON>::op<ws_handled<Opts>()>(glz::get<I>(value), ctx, it, end);
               if (bool(ctx.error)) [[unlikely]]
                  return true;
            }
            if (!top_up_window<2>(ctx, it, end)) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return true;
            }
            if (skip_ws<Opts>(ctx, it, end)) {
               return true;
            }
            return false;
         });

         if constexpr (Opts.partial_read) {
            --ctx.depth; // as above: an early success still closes this level
            return;
         }
         else {
            if (bool(ctx.error)) [[unlikely]]
               return;
            match_close<']', Opts>(ctx, it);
            --ctx.depth;
            if constexpr (not Opts.null_terminated) {
               if (it == end) {
                  ctx.error = error_code::end_reached;
                  return;
               }
            }
         }
      }
   };

   template <glaze_flags_t T>
   struct from<JSON, T>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         if constexpr (!check_ws_handled(Opts)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }

         if (match_invalid_end<'[', Opts>(ctx, it, end)) {
            return;
         }
         // one nesting level (see enter_depth): counted in both modes so the limit binds,
         // released at each syntactic close below
         if (enter_depth(ctx)) [[unlikely]] {
            return;
         }

         constexpr auto& HashInfo = hash_info<T>;
         static_assert(bool(HashInfo.type));

         while (true) {
            parse<JSON>::op<ws_handled_off<Opts>()>(ctx.scratch, ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return;

            const auto index = decode_hash_with_size<JSON, T, HashInfo, HashInfo.type>::op(
               ctx.scratch.data(), ctx.scratch.data() + ctx.scratch.size(), ctx.scratch.size());

            // The hash narrows a string to one candidate flag but does not reject strings that are not
            // flag names, so the name itself has to match.
            constexpr auto N = reflect<T>::size;
            if (index < N && std::string_view{ctx.scratch} == reflect<T>::keys[index]) [[likely]] {
               visit<N>([&]<size_t I>() { get_member(value, get<I>(reflect<T>::values)) = true; }, index);
            }
            else [[unlikely]] {
               ctx.error = error_code::invalid_flag_input;
               return;
            }
            if (!top_up_window<2>(ctx, it, end)) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return;
            }

            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
            if (*it == ']') {
               --ctx.depth;
               ++it;
               if constexpr (not Opts.null_terminated) {
                  if (it == end) {
                     ctx.error = error_code::end_reached;
                     return;
                  }
               }
               return;
            }
            if (match_invalid_end<',', Opts>(ctx, it, end)) {
               return;
            }
         }
      }
   };

   template <class T>
   struct from<JSON, includer<T>>
   {
      template <auto Options>
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         constexpr auto Opts = ws_handled_off<Options>();
         std::string buffer{};
         parse<JSON>::op<Opts>(buffer, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;

         const auto file_path = relativize_if_not_absolute(std::filesystem::path(ctx.current_file).parent_path(),
                                                           std::filesystem::path{buffer});

         const auto string_file_path = file_path.string();
         const auto ec = file_to_buffer(buffer, string_file_path);

         if (bool(ec)) [[unlikely]] {
            ctx.error = error_code::includer_error;
            auto& error_msg = error_buffer();
            error_msg = "file failed to open: " + string_file_path;
            ctx.custom_error_message = error_msg;
            return;
         }

         auto outer_file = std::exchange(ctx.current_file, string_file_path);
         const bool outer_padded = ctx.padded_input;

         // We need to allocate a new buffer here because we could call another includer that uses the buffer
         std::string nested_buffer = buffer;
         // is_padded is the caller's promise about their own buffer; this one was sized to the file.
         static constexpr auto NestedOpts = opt_true<is_padded_off<Opts>(), &opts::null_terminated>;
         // The included file fills in part of the object we belong to, so its keys count toward
         // that object's missing key check rather than being required all over again here.
         const include_key_scope include_keys{ctx, &include_key_tag<std::remove_cvref_t<decltype(value.value)>>};
         const auto ecode = glz::read<NestedOpts>(value.value, nested_buffer, ctx);
         // The nested read set these for the included file; the parse resumes over the caller's.
         ctx.current_file = std::move(outer_file);
         ctx.padded_input = outer_padded;
         if (bool(ctx.error)) [[unlikely]] {
            ctx.error = error_code::includer_error;
            auto& error_msg = error_buffer();
            error_msg = glz::format_error(ecode, nested_buffer);
            ctx.custom_error_message = error_msg;
            return;
         }
      }
   };

   template <pair_t T>
   struct from<JSON, T>
   {
      template <auto Options, string_literal tag = "">
      static void op(T& value, is_context auto&& ctx, auto&& it, auto end)
      {
         constexpr auto Opts = opening_handled_off<ws_handled_off<Options>()>();
         if constexpr (!check_opening_handled(Options)) {
            if constexpr (!check_ws_handled(Options)) {
               if (skip_ws<Opts>(ctx, it, end)) {
                  return;
               }
            }
            if (match_invalid_end<'{', Opts>(ctx, it, end)) {
               return;
            }
            // one nesting level (see enter_depth): counted in both modes so the limit binds,
            // released at each syntactic close below
            if (enter_depth(ctx)) [[unlikely]] {
               return;
            }
         }
         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }

         if (*it == '}') {
            --ctx.depth;
            if constexpr (Opts.error_on_missing_keys) {
               ctx.error = error_code::missing_key;
            }
            return;
         }

         using first_type = typename T::first_type;
         if constexpr (str_t<first_type> || is_named_enum<first_type> || mimics_str_t<first_type>) {
            parse<JSON>::op<Opts>(value.first, ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return;
         }
         else {
            std::string_view key;
            parse<JSON>::op<Opts>(key, ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return;
            if constexpr (Opts.null_terminated) {
               parse<JSON>::op<Opts>(value.first, ctx, key.data(), key.data() + key.size());
            }
            else {
               if (size_t(end - it) == key.size()) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
               // For the non-null terminated case we just want one more character so that we don't parse
               // until the end of the buffer and create an end_reached code (unless there is an error).
               parse<JSON>::op<Opts>(value.first, ctx, key.data(), key.data() + key.size() + 1);
            }
            if (bool(ctx.error)) [[unlikely]]
               return;
         }

         if (parse_ws_colon<Opts>(ctx, it, end)) {
            return;
         }

         parse<JSON>::op<Opts>(value.second, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;

         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }

         match_close<'}', Opts>(ctx, it);
         --ctx.depth;
         if constexpr (not Opts.null_terminated) {
            if (it == end) {
               ctx.error = error_code::end_reached;
               return;
            }
         }
      }
   };

   template <class T, string_literal Tag>
   inline consteval bool contains_tag()
   {
      // Only object-like types expose reflect<T>::keys. Custom-read types (and other
      // non-reflectable variant alternatives) have no fields, so the tag can never be
      // one of their members and we must not touch reflect<T> (it may be incomplete).
      if constexpr (requires { reflect<T>::keys; }) {
         auto& keys = reflect<T>::keys;
         for (size_t i = 0; i < keys.size(); ++i) {
            if (Tag.sv() == keys[i]) {
               return true;
            }
         }
      }
      return false;
   }

   template <class T>
      requires((readable_map_t<T> || glaze_object_t<T> || reflectable<T>) && not custom_read<T>)
   struct from<JSON, T>
   {
      template <auto Options, string_literal tag = "">
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         static constexpr auto num_members = reflect<T>::size;

         static constexpr auto Opts = opening_handled_off<ws_handled_off<Options>()>();
         if constexpr (!check_opening_handled(Options)) {
            if constexpr (!check_ws_handled(Options)) {
               if (skip_ws<Opts>(ctx, it, end)) {
                  return;
               }
            }
            if (match_invalid_end<'{', Opts>(ctx, it, end)) {
               return;
            }
            if constexpr (not Opts.null_terminated) {
               if (it == end) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
            }
            // one nesting level (see enter_depth): counted in both modes so the limit binds,
            // released at each syntactic close below
            if (enter_depth(ctx)) [[unlikely]] {
               return;
            }
         }
         const auto ws_start = it;
         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }
         const size_t ws_size = size_t(it - ws_start);

         if constexpr ((glaze_object_t<T> || reflectable<T>) && num_members == 0 && Opts.error_on_unknown_keys) {
            if constexpr (not tag.sv().empty()) {
               if (*it == '"') {
                  ++it;
                  if constexpr (not Opts.null_terminated) {
                     if (it == end) [[unlikely]] {
                        ctx.error = error_code::unexpected_end;
                        return;
                     }
                  }

                  const auto start = it;
                  skip_string_view(ctx, it, end);
                  if (bool(ctx.error)) [[unlikely]]
                     return;
                  if (validate_utf8_span<Opts>(ctx, start, it)) [[unlikely]]
                     return;
                  const sv key{start, size_t(it - start)};
                  ++it;
                  if constexpr (not Opts.null_terminated) {
                     if (it == end) [[unlikely]] {
                        ctx.error = error_code::unexpected_end;
                        return;
                     }
                  }

                  if (key == tag.sv()) {
                     if (parse_ws_colon<Opts>(ctx, it, end)) {
                        return;
                     }

                     parse<JSON>::handle_unknown<Opts>(key, value, ctx, it, end);
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                     if (!top_up_window<4>(ctx, it, end)) [[unlikely]] {
                        ctx.error = error_code::unexpected_end;
                        return;
                     }

                     if (skip_ws<Opts>(ctx, it, end)) {
                        return;
                     }
                  }
                  else {
                     ctx.error = error_code::unknown_key;
                     return;
                  }
               }
            }

            if (*it == '}') [[likely]] {
               --ctx.depth;
               if constexpr (glaze_object_t<T> || reflectable<T>) {
                  if constexpr (has_self_constraint_v<T> && !check_skip_self_constraint(Opts)) {
                     auto wrapper = self_constraint_v<T>(value);
                     from<JSON, decltype(wrapper)>::template op<ws_handled<Opts>()>(wrapper, ctx, it, end);
                     if (bool(ctx.error)) {
                        return;
                     }
                  }
               }
               ++it;
               if constexpr (not Opts.null_terminated) {
                  if (it == end) {
                     ctx.error = error_code::end_reached;
                     return;
                  }
               }
               if constexpr (Opts.partial_read) {
                  ctx.error = error_code::partial_read_complete;
               }
               return;
            }
            ctx.error = error_code::unknown_key;
            return;
         }
         else {
            decltype(auto) fields = [&]() -> decltype(auto) {
               if constexpr ((glaze_object_t<T> || reflectable<T>) &&
                             (Opts.error_on_missing_keys || Opts.partial_read)) {
                  return bit_array<num_members>{};
               }
               else {
                  return nullptr;
               }
            }();

            // A file include merges an external document into this object, so with
            // error_on_missing_keys the keys have to be counted across both documents (see
            // context::key_bits). While this object parses, its bits are published for its
            // includer members to hand down; and if this parse is itself an included document,
            // it claims the bits of the object that included us and merges into them at the
            // closing brace instead of running a check of its own.
            static constexpr bool tracks_include_keys = [] {
               // Nested so that reflecting over the members is only asked for when it can matter
               if constexpr ((glaze_object_t<T> || reflectable<T>) && Opts.error_on_missing_keys) {
                  return has_includer_member<T>;
               }
               else {
                  return false;
               }
            }();
            [[maybe_unused]] bit_array<num_members>* include_bits{};
            if constexpr (tracks_include_keys) {
               if (ctx.include_key_type == &include_key_tag<T>) {
                  include_bits = static_cast<bit_array<num_members>*>(ctx.include_key_bits);
                  ctx.include_key_bits = nullptr;
                  ctx.include_key_type = nullptr;
               }
            }
            [[maybe_unused]] const std::conditional_t<tracks_include_keys,
                                                      key_bits_scope<std::remove_reference_t<decltype(ctx)>>,
                                                      inert_key_bits_scope> published_bits{
               ctx, [&]() -> void* {
                  if constexpr (tracks_include_keys) {
                     return &fields;
                  }
                  else {
                     return nullptr;
                  }
               }()};

            size_t read_count{}; // for partial_read

            bool first = true;
            while (true) {
               if constexpr ((glaze_object_t<T> || reflectable<T>) && Opts.partial_read) {
                  static constexpr bit_array<num_members> all_fields = [] {
                     bit_array<num_members> arr{};
                     for (size_t i = 0; i < num_members; ++i) {
                        arr[i] = true;
                     }
                     return arr;
                  }();

                  if ((all_fields & fields) == all_fields) {
                     ctx.error = error_code::partial_read_complete;
                     --ctx.depth; // as above: an early success still closes this level
                     return;
                  }
               }

               // Streaming refill point: at start of each iteration, ensure buffer has data
               if (!top_up_window<2>(ctx, it, end)) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }

               if (*it == '}') {
                  --ctx.depth;
                  if constexpr ((glaze_object_t<T> || reflectable<T>) && Opts.error_on_missing_keys) {
                     const bool defer_to_includer = [&] {
                        if constexpr (tracks_include_keys) {
                           if (include_bits) {
                              // An included document is a fragment: hand the keys it supplied to
                              // the object that included it, which checks the union of both.
                              *include_bits |= fields;
                              return true;
                           }
                        }
                        return false;
                     }();
                     constexpr auto req_fields = required_fields<T, Opts>();
                     if (not defer_to_includer && (req_fields & fields) != req_fields) {
                        for (size_t i = 0; i < num_members; ++i) {
                           if (not fields[i] && req_fields[i]) {
                              ctx.custom_error_message = reflect<T>::keys[i];
                              // We just return the first missing key in order to avoid heap allocations
                              break;
                           }
                        }

                        ctx.error = error_code::missing_key;
                        return;
                     }
                  }
                  if constexpr (glaze_object_t<T> || reflectable<T>) {
                     if constexpr (has_self_constraint_v<T> && !check_skip_self_constraint(Opts)) {
                        auto wrapper = self_constraint_v<T>(value);
                        from<JSON, decltype(wrapper)>::template op<ws_handled<Opts>()>(wrapper, ctx, it, end);
                        if (bool(ctx.error)) {
                           return;
                        }
                     }
                  }
                  ++it; // Increment after checking for missing keys so errors are within buffer bounds
                  if constexpr (not Opts.null_terminated) {
                     if (it == end) {
                        ctx.error = error_code::end_reached;
                        return;
                     }
                  }
                  return;
               }
               else if (first) {
                  first = false;
               }
               else {
                  if (match_invalid_end<',', Opts>(ctx, it, end)) {
                     return;
                  }
                  if constexpr (not Opts.null_terminated) {
                     if (it == end) [[unlikely]] {
                        ctx.error = error_code::unexpected_end;
                        return;
                     }
                  }

                  if constexpr ((not Opts.minified) && (num_members > 1 || not Opts.error_on_unknown_keys) &&
                                (!Opts.comments) && !has_streaming_state<decltype(ctx)>) {
                     if (ws_size && ws_size < size_t(end - it)) {
                        skip_matching_ws(ws_start, it, ws_size);
                     }
                  }

                  if (skip_ws<Opts>(ctx, it, end)) {
                     return;
                  }
               }

               constexpr auto reflection_type = glaze_object_t<T> || reflectable<T>;

               if constexpr (reflection_type && (num_members == 0)) {
                  if constexpr (Opts.error_on_unknown_keys) {
                     static_assert(false_v<T>, "This should be unreachable");
                  }
                  else {
                     if (match_invalid_end<'"', Opts>(ctx, it, end)) {
                        return;
                     }

                     // parsing to an empty object, but at this point the JSON presents keys

                     // Unknown key handler does not unescape keys. Unknown escaped keys are
                     // handled by the user.

                     const auto start = it;
                     uint64_t ascii_acc{};
                     skip_string_view(ctx, it, end, ascii_acc);
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                     if (validate_utf8_span<Opts>(ctx, start, it, ascii_acc)) [[unlikely]]
                        return;
                     const sv key{start, size_t(it - start)};
                     ++it;
                     if constexpr (not Opts.null_terminated) {
                        if (it == end) [[unlikely]] {
                           ctx.error = error_code::unexpected_end;
                           return;
                        }
                     }

                     if (parse_ws_colon<Opts>(ctx, it, end)) {
                        return;
                     }

                     // Check if this key is the variant tag that should be skipped
                     if constexpr (not tag.sv().empty()) {
                        if (key == tag.sv()) {
                           // Skip the tag value
                           skip_value<JSON>::op<Opts>(ctx, it, end);
                           if (bool(ctx.error)) [[unlikely]]
                              return;
                           if (skip_ws<Opts>(ctx, it, end)) {
                              return;
                           }
                           continue;
                        }
                     }

                     parse<JSON>::handle_unknown<Opts>(key, value, ctx, it, end);
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                     if (!top_up_window<4>(ctx, it, end)) [[unlikely]] {
                        ctx.error = error_code::unexpected_end;
                        return;
                     }
                     if constexpr (not Opts.null_terminated) {
                        if (it == end) [[unlikely]] {
                           ctx.error = error_code::unexpected_end;
                           return;
                        }
                     }
                     if (skip_ws<Opts>(ctx, it, end)) {
                        return;
                     }
                  }
               }
               else if constexpr (reflection_type) {
                  static_assert(bool(hash_info<T>.type));

                  if (*it != '"') [[unlikely]] {
                     ctx.error =
                        (Opts.null_terminated && *it == '\0') ? error_code::unexpected_end : error_code::expected_quote;
                     return;
                  }
                  ++it;
                  if constexpr (not Opts.null_terminated) {
                     if (it == end) [[unlikely]] {
                        ctx.error = error_code::unexpected_end;
                        return;
                     }
                  }

                  if constexpr (not tag.sv().empty() && not contains_tag<T, tag>()) {
                     // For tagged variants we first check to see if the key matches the tag
                     // We only need to do this if the tag is not part of the keys

                     const auto start = it;
                     uint64_t ascii_acc{};
                     skip_string_view(ctx, it, end, ascii_acc);
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                     if (validate_utf8_span<Opts>(ctx, start, it, ascii_acc)) [[unlikely]]
                        return;
                     const sv key{start, size_t(it - start)};
                     ++it;
                     if constexpr (not Opts.null_terminated) {
                        if (it == end) [[unlikely]] {
                           ctx.error = error_code::unexpected_end;
                           return;
                        }
                     }

                     if (key == tag.sv()) {
                        if (parse_ws_colon<Opts>(ctx, it, end)) {
                           return;
                        }

                        parse<JSON>::handle_unknown<Opts>(key, value, ctx, it, end);
                        if (bool(ctx.error)) [[unlikely]]
                           return;
                        if (!top_up_window<4>(ctx, it, end)) [[unlikely]] {
                           ctx.error = error_code::unexpected_end;
                           return;
                        }

                        if (skip_ws<Opts>(ctx, it, end)) {
                           return;
                        }
                        continue;
                     }
                     else {
                        it = start; // reset the iterator
                     }
                  }

                  if constexpr (Opts.error_on_missing_keys || Opts.partial_read) {
                     size_t index = num_members;
                     parse_and_invoke<Opts, T>(value, ctx, it, end, index);
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                     if (index < num_members) {
                        fields[index] = true;
                     }
                  }
                  else {
                     parse_and_invoke<Opts, T>(value, ctx, it, end);
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                  }
               }
               else {
                  // For types like std::map, std::unordered_map

                  auto reading = [&](auto&& key) {
                     if constexpr (Opts.partial_read) {
                        if (auto element = value.find(key); element != value.end()) {
                           ++read_count;
                           parse<JSON>::op<ws_handled<Opts>()>(element->second, ctx, it, end);
                        }
                        else {
                           skip_value<JSON>::op<Opts>(ctx, it, end);
                        }
                     }
                     else {
                        parse<JSON>::op<ws_handled<Opts>()>(value[key], ctx, it, end);
                     }
                  };

                  // using Key = std::conditional_t<heterogeneous_map<T>, sv, typename T::key_type>;
                  using Key = typename T::key_type;
                  if constexpr (std::is_same_v<Key, std::string>) {
                     ctx.scratch.clear();
                     parse<JSON>::op<Opts>(ctx.scratch, ctx, it, end);
                     if (bool(ctx.error)) [[unlikely]]
                        return;

                     if (parse_ws_colon<Opts>(ctx, it, end)) {
                        return;
                     }

                     reading(ctx.scratch);
                     if constexpr (Opts.partial_read) {
                        if (read_count == value.size()) {
                           return;
                        }
                     }
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                  }
                  else if constexpr (str_t<Key>) {
                     Key key;
                     parse<JSON>::op<Opts>(key, ctx, it, end);
                     if (bool(ctx.error)) [[unlikely]]
                        return;

                     if (parse_ws_colon<Opts>(ctx, it, end)) {
                        return;
                     }

                     reading(key);
                     if constexpr (Opts.partial_read) {
                        if (read_count == value.size()) {
                           return;
                        }
                     }
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                  }
                  else {
                     Key key_value{};
                     if constexpr (is_named_enum<Key> || mimics_str_t<Key>) {
                        parse<JSON>::op<Opts>(key_value, ctx, it, end);
                     }
                     else if constexpr (std::is_arithmetic_v<Key>) {
                        // prefer over quoted_t below to avoid double parsing of quoted_t
                        parse<JSON>::op<opt_true<Opts, quoted_num_opt_tag{}>>(key_value, ctx, it, end);
                     }
                     else {
                        parse<JSON>::op<opt_false<Opts, raw_string_opt_tag{}>>(quoted_t<Key>{key_value}, ctx, it, end);
                     }
                     if (bool(ctx.error)) [[unlikely]]
                        return;

                     if (parse_ws_colon<Opts>(ctx, it, end)) {
                        return;
                     }

                     reading(key_value);
                     if constexpr (Opts.partial_read) {
                        if (read_count == value.size()) {
                           return;
                        }
                     }
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                  }
               }

               // Streaming refill point: after parsing each key-value pair, refill if buffer is low
               if (!top_up_window<4>(ctx, it, end)) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }

               if (skip_ws<Opts>(ctx, it, end)) {
                  return;
               }
            }
         }
      }
   };

   template <is_variant T>
   consteval auto variant_is_auto_deducible()
   {
      // Contains at most one each of the basic json types bool, numeric, string, object, array
      // If all objects are meta-objects then we can attempt to deduce them as well either through a type tag or
      // unique combinations of keys
      // Also considers types with mimic declarations or custom read/write with inferable input types
      int bools{}, numbers{}, strings{}, objects{}, meta_objects{}, arrays{};
      constexpr auto N = std::variant_size_v<T>;
      for_each<N>([&]<auto I>() {
         using V = std::decay_t<std::variant_alternative_t<I, T>>;
         // Custom takes precedence over mimic (consistent with runtime behavior)
         if constexpr (has_custom_meta_v<V>) {
            bools += custom_bool_t<V>;
            numbers += custom_num_t<V>;
            strings += custom_str_t<V>;
         }
         else {
            bools += bool_t<V> || mimics_bool_t<V>;
            numbers += num_t<V> || mimics_num_t<V>;
            strings += str_t<V> || mimics_str_t<V>;
            strings += glaze_enum_t<V>;
         }
         objects += pair_t<V>;
         objects += (writable_map_t<V> || readable_map_t<V> || is_memory_object<V>);
         objects += glaze_object_t<V>;
         meta_objects += glaze_object_t<V> || reflectable<V> || is_memory_object<V>;
         arrays += glaze_array_t<V>;
         arrays += array_t<V>;
         // TODO null
      });
      return bools < 2 && numbers < 2 && strings < 2 && (objects < 2 || meta_objects == objects) && arrays < 2;
   }

   // ============================================================================
   // Variant type category traits (index-based, avoids expensive tuple_cat)
   // ============================================================================

   // Concepts for variant type classification
   template <class T>
   concept variant_bool_type = bool_t<remove_meta_wrapper_t<T>> || mimics_bool_t<T> || custom_bool_t<T>;

   template <class T>
   concept variant_num_type = num_t<remove_meta_wrapper_t<T>> || mimics_num_t<T> || custom_num_t<T>;

   template <class T>
   concept variant_str_type = str_t<remove_meta_wrapper_t<T>> || glaze_enum_t<remove_meta_wrapper_t<T>> ||
                              glaze_enum_t<T> || mimics_str_t<T> || custom_str_t<T>;

   template <class T>
   concept variant_object_type = json_object<T>;

   template <class T>
   concept variant_array_type = array_t<remove_meta_wrapper_t<T>> || glaze_array_t<T> || tuple_t<T> || is_std_tuple<T>;

   template <class T>
   concept variant_null_type = null_t<T>;

   template <class T>
   concept variant_nullable_object_type = is_memory_object<T>;

   // Type traits wrapping concepts for template template parameter use
   template <class T>
   struct is_variant_bool : std::bool_constant<variant_bool_type<T>>
   {};
   template <class T>
   struct is_variant_num : std::bool_constant<variant_num_type<T>>
   {};
   template <class T>
   struct is_variant_str : std::bool_constant<variant_str_type<T>>
   {};
   template <class T>
   struct is_variant_object : std::bool_constant<variant_object_type<T>>
   {};
   // Range-of-pairs alternatives parse as a JSON object only when the `concatenate` option is enabled (default).
   template <class T>
   struct is_variant_concat_object : std::bool_constant<json_pair_range_object<T>>
   {};
   template <class T>
   struct is_variant_array : std::bool_constant<variant_array_type<T>>
   {};
   template <class T>
   struct is_variant_null : std::bool_constant<variant_null_type<T>>
   {};
   template <class T>
   struct is_variant_nullable_object : std::bool_constant<variant_nullable_object_type<T>>
   {};

   // Count types in variant matching a trait (fold expression, very fast to compile)
   // Using helper struct instead of IIFE for MSVC compatibility
   template <class Variant, template <class> class Trait>
   struct variant_count_impl;

   template <template <class> class Trait, class... Ts>
   struct variant_count_impl<std::variant<Ts...>, Trait>
   {
      static constexpr size_t value = (size_t(Trait<Ts>::value) + ... + 0);
   };

   template <class Variant, template <class> class Trait>
   constexpr size_t variant_count_v = variant_count_impl<Variant, Trait>::value;

   // Get first index matching trait (or variant_npos if none)
   // Using helper struct instead of IIFE for MSVC compatibility
   template <class Variant, template <class> class Trait>
   struct variant_first_index_impl;

   template <template <class> class Trait, class... Ts>
   struct variant_first_index_impl<std::variant<Ts...>, Trait>
   {
      static constexpr size_t find()
      {
         size_t result = std::variant_npos;
         size_t idx = 0;
         // Short-circuit: find first match
         ((Trait<Ts>::value && result == std::variant_npos ? (result = idx, ++idx) : ++idx), ...);
         return result;
      }
      static constexpr size_t value = find();
   };

   template <class Variant, template <class> class Trait>
   constexpr size_t variant_first_index_v = variant_first_index_impl<Variant, Trait>::value;

   // Count types matching both category trait AND const/non-const filter
   // Using helper struct instead of IIFE for MSVC compatibility
   template <class Variant, template <class> class Trait, bool IsConst>
   struct variant_filtered_count_impl;

   template <template <class> class Trait, bool IsConst, class... Ts>
   struct variant_filtered_count_impl<std::variant<Ts...>, Trait, IsConst>
   {
      static constexpr size_t value = (size_t(Trait<Ts>::value && (glaze_const_value_t<Ts> == IsConst)) + ... + 0);
   };

   template <class Variant, template <class> class Trait, bool IsConst>
   constexpr size_t variant_filtered_count_v = variant_filtered_count_impl<Variant, Trait, IsConst>::value;

   // Variant type counts using fold expressions (replaces tuple-based variant_type_count)
   template <class T>
   struct variant_type_count
   {
      static constexpr auto n_bool = variant_count_v<T, is_variant_bool>;
      static constexpr auto n_number = variant_count_v<T, is_variant_num>;
      static constexpr auto n_string = variant_count_v<T, is_variant_str>;
      static constexpr auto n_nullable_object = variant_count_v<T, is_variant_nullable_object>;
      static constexpr auto n_object = variant_count_v<T, is_variant_object> + n_nullable_object;
      static constexpr auto n_array = variant_count_v<T, is_variant_array>;
      static constexpr auto n_null = variant_count_v<T, is_variant_null>;
   };

   // Number of variant alternatives that should be treated as JSON objects under the active options.
   // Includes range-of-pair alternatives only when `concatenate` is enabled (default).
   //
   // Note: this preserves the existing predicate used by the variant '{' fast path. Because
   // `variant_type_count::n_object` already includes `n_nullable_object`, adding
   // `n_nullable_object` again effectively excludes nullable-object alternatives from the
   // single-candidate fast path (which only knows how to dispatch a non-nullable object index).
   template <auto Opts, class T>
   constexpr size_t variant_object_candidate_count_v =
      variant_type_count<T>::n_object + variant_type_count<T>::n_nullable_object +
      (check_concatenate(Opts) ? variant_count_v<T, is_variant_concat_object> : 0);

   // First variant index that is an object candidate under the active options. Prefers a true
   // `is_variant_object` match; falls back to `is_variant_concat_object` when concatenate is enabled.
   template <auto Opts, class T>
   constexpr size_t variant_first_object_candidate_v = []() {
      constexpr auto obj_idx = variant_first_index_v<T, is_variant_object>;
      if constexpr (obj_idx != std::variant_npos)
         return obj_idx;
      else if constexpr (check_concatenate(Opts))
         return variant_first_index_v<T, is_variant_concat_object>;
      else
         return std::variant_npos;
   }();

   // Restores a nesting-depth snapshot after a rejected variant alternative, alongside the iterator
   // rewind. A rejected alternative that bailed out inside a container left its level counted (see
   // enter_depth), and without this, trying N alternatives could spend N levels of the recursion
   // budget -- a long array of variants would eventually report exceeded_max_recursive_depth.
   //
   // The exception is a truncation signal on a non-null-terminated buffer: there ctx.depth is also
   // the completion counter, and leaving that level counted is precisely what tells
   // finalize_read_context the buffer ended mid-value rather than exactly at a clean close.
   //
   // Nesting past the limit is excluded in both modes, and for a third reason: handing the next
   // alternative a fresh budget lets it re-descend to the limit and fail identically, so the retry
   // re-parses the whole subtree once per alternative at every level of the nest, which is
   // exponential. `variant_alternative_exhausted` below stops the retry outright.
   template <auto Opts>
   GLZ_ALWAYS_INLINE void rewind_depth(is_context auto& ctx, const uint32_t depth) noexcept
   {
      if (ctx.error == error_code::exceeded_max_recursive_depth) [[unlikely]] {
         return;
      }
      if constexpr (Opts.null_terminated) {
         ctx.depth = depth;
      }
      else {
         if (ctx.error != error_code::end_reached && ctx.error != error_code::unexpected_end) {
            ctx.depth = depth;
         }
      }
   }

   // True once a failure means no further alternative is worth trying: nesting past the depth limit
   // is a property of the input rather than of the alternative, so retrying only multiplies the work.
   GLZ_ALWAYS_INLINE bool variant_alternative_exhausted(is_context auto& ctx) noexcept
   {
      return ctx.error == error_code::exceeded_max_recursive_depth;
   }

   // Go back to where a rejected variant alternative began, nesting level included, so that the next
   // one can be tried from there. False when a streaming read has already released those bytes, which
   // leaves nothing more to try. The error then says so, unless this was the last alternative: with
   // nothing left to retry, what that one failed on is the better report.
   template <auto Opts>
   [[nodiscard]] GLZ_ALWAYS_INLINE bool rewind_alternative(is_context auto&& ctx, const auto& start,
                                                           const uint32_t depth, auto&& it, auto&& end,
                                                           const bool last) noexcept
   {
      const auto error = ctx.error;
      const auto message = ctx.custom_error_message;
      const bool rewound = start.rewind(ctx, it, end);
      if (!rewound && last) {
         ctx.error = error;
         ctx.custom_error_message = message;
      }
      rewind_depth<Opts>(ctx, depth);
      return rewound;
   }

   // Process variant alternatives by iterating directly over variant indices
   // (replaces tuple_cat + tuple iteration approach)
   template <class Variant, template <class> class Trait>
   struct process_variant_alternatives
   {
      template <auto Options>
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         constexpr auto category_count = variant_count_v<Variant, Trait>;

         if constexpr (category_count == 0) {
            ctx.error = error_code::no_matching_variant_type;
         }
         else {
            constexpr auto N = std::variant_size_v<Variant>;
            constexpr auto const_count = variant_filtered_count_v<Variant, Trait, true>;
            constexpr auto non_const_count = variant_filtered_count_v<Variant, Trait, false>;

            bool found_match{};
            // Set when the speculative parsing budget runs out; see charge_speculation. An ambiguous
            // nest re-parses the same subtree per alternative at every level, which is exponential,
            // so the budget stops it and the failure already in hand is reported.
            bool exhausted{};

            // First pass: const glaze types in this category
            if constexpr (const_count > 0) {
               for_each<N>([&]<size_t I>() {
                  if (found_match || exhausted || variant_alternative_exhausted(ctx)) {
                     return;
                  }
                  using V = std::variant_alternative_t<I, Variant>;
                  if constexpr (Trait<V>::value && glaze_const_value_t<V>) {
                     // run time substitute to compare to const value
                     std::remove_const_t<std::remove_pointer_t<std::remove_const_t<meta_wrapper_t<V>>>> substitute{};
                     const auto start = make_rewind_anchor(ctx, it);
                     // A rejected alternative may have bailed out inside a container, which leaves its
                     // nesting level counted (see enter_depth). Rewind the depth with the iterator so
                     // trying N alternatives cannot spend N levels of the recursion budget.
                     const auto copy_depth{ctx.depth};
                     parse<JSON>::op<ws_handled<Options>()>(substitute, ctx, it, end);
                     static constexpr auto const_value{*meta_wrapper_v<V>};
                     if (substitute == const_value) {
                        found_match = true;
                        if (!std::holds_alternative<V>(value)) {
                           value = V{};
                        }
                     }
                     else {
                        // Rejected: charge the bytes it parsed before we rewind. See charge_speculation.
                        if (!charge_speculation(ctx, start.distance(ctx, it))) {
                           exhausted = true;
                        }
                        if constexpr (not Options.null_terminated) {
                           if (ctx.error == error_code::end_reached && not exhausted) {
                              ctx.error = error_code::none;
                           }
                        }
                        if (!rewind_alternative<Options>(ctx, start, copy_depth, it, end, false)) [[unlikely]] {
                           exhausted = true;
                        }
                     }
                  }
               });
               if (found_match) {
                  return;
               }
            }

            // Second pass: non-const types in this category
            if constexpr (non_const_count > 0) {
               // Track position within matching types for "is last" check.
               // We iterate over all variant indices but only process matching types,
               // so we need runtime tracking (vs the old tuple-based approach where
               // the loop index directly corresponded to position in filtered set).
               // This has negligible cost: one increment per matching type.
               size_t non_const_idx = 0;

               for_each<N>([&]<size_t I>() {
                  if (found_match || exhausted || variant_alternative_exhausted(ctx)) {
                     return;
                  }
                  using V = std::variant_alternative_t<I, Variant>;
                  if constexpr (Trait<V>::value && !glaze_const_value_t<V>) {
                     const auto start = make_rewind_anchor(ctx, it);
                     const auto copy_depth{ctx.depth}; // rewound with `it`; see the note above
                     if (!std::holds_alternative<V>(value)) {
                        value = V{};
                     }
                     parse<JSON>::op<ws_handled<Options>()>(std::get<V>(value), ctx, it, end);
                     if (bool(ctx.error) && !charge_speculation(ctx, start.distance(ctx, it))) {
                        exhausted = true; // only rejected attempts are charged; see charge_speculation
                     }
                     if (!bool(ctx.error)) {
                        found_match = true;
                     }
                     else if constexpr (not Options.null_terminated) {
                        constexpr bool is_complete_type =
                           num_t<V> || bool_t<V> || string_t<V> || std::is_enum_v<V> || tuple_t<V> || is_std_tuple<V>;

                        if constexpr (is_complete_type) {
                           if (ctx.error == error_code::end_reached && start.distance(ctx, it) > 0 &&
                               not speculation_exhausted(ctx)) {
                              found_match = true;
                              ctx.error = error_code::none;
                           }
                           else {
                              if (!rewind_alternative<Options>(ctx, start, copy_depth, it, end,
                                                               non_const_idx + 1 == non_const_count)) [[unlikely]] {
                                 exhausted = true;
                              }
                              if (non_const_idx + 1 < non_const_count && not exhausted &&
                                  not variant_alternative_exhausted(ctx)) {
                                 ctx.error = error_code::none;
                              }
                           }
                        }
                        else {
                           if (!rewind_alternative<Options>(ctx, start, copy_depth, it, end,
                                                            non_const_idx + 1 == non_const_count)) [[unlikely]] {
                              exhausted = true;
                           }
                           if (non_const_idx + 1 < non_const_count && not exhausted &&
                               not variant_alternative_exhausted(ctx)) {
                              ctx.error = error_code::none;
                           }
                        }
                     }
                     else {
                        if (!rewind_alternative<Options>(ctx, start, copy_depth, it, end,
                                                         non_const_idx + 1 == non_const_count)) [[unlikely]] {
                           exhausted = true;
                        }
                        if (non_const_idx + 1 < non_const_count && not exhausted &&
                            not variant_alternative_exhausted(ctx)) {
                           ctx.error = error_code::none;
                        }
                     }
                     ++non_const_idx;
                  }
               });
               if (!found_match) {
                  if constexpr (non_const_count == 1) {
                     // Keep the specific error from the single type we tried
                  }
                  else if (not exhausted && not variant_alternative_exhausted(ctx)) {
                     // Over-nested input is not a failure of the alternative set; keep saying so.
                     ctx.error = error_code::no_matching_variant_type;
                  }
               }
            }
            else {
               ctx.error = error_code::no_matching_variant_type;
            }
         }
      }
   };

   template <is_variant T>
      requires(not custom_read<T>)
   struct from<JSON, T>
   {
      static constexpr size_t variant_size = std::variant_size_v<T>;

      // The tagging representation is a property of the variant, decided once for every alternative.
      static constexpr auto tagging = variant_tagging_v<T>;

      // Adjacent tagging: {tag: id, content: value}. Nothing needs to be deduced here -- the
      // discriminator names the alternative outright -- so this path is wholly independent of the
      // structural deduction machinery below and works for alternatives of any shape, including
      // several that share one. That is the point of the form: `variant<vector<double>,
      // deque<double>>` round-trips under it, where internal tagging cannot even represent it.
      //
      // The two keys may arrive in either order, so the object is walked twice: once to find the
      // discriminator, once to read the content into the alternative it named. Both walks are over
      // an object that in practice has exactly two members, so the second costs one extra skip.
      template <auto Options>
      static void read_adjacent(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         constexpr auto Opts = ws_handled_off<Options>();
         if constexpr (not check_ws_handled(Options)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }
         if (match_invalid_end<'{', Opts>(ctx, it, end)) {
            return;
         }

         // Adjacent values nest (the content of one variant may be another), so this reader has to
         // count depth itself rather than leaning on the object parser it never calls. Counted by
         // hand rather than with depth_guard: the non-null-terminated readers rely on depth staying
         // elevated when a read bails out, because finalize_read_context only downgrades
         // `end_reached` to success at depth 0. An RAII restore turns a truncated stream into a
         // silent success with the destination untouched. Only the success path below decrements.
         if (ctx.depth >= max_recursive_depth_limit) [[unlikely]] {
            ctx.error = error_code::exceeded_max_recursive_depth;
            return;
         }
         ++ctx.depth;

         // Adjacent tagging reads the object twice -- once to find the discriminator, once to read
         // the content into the alternative it named -- so `walk` returns here at the start of each
         // pass. Under a streaming read those two passes straddle refills, which is what the anchor
         // is for; a raw pointer would address relocated bytes by the second one.
         auto obj_start = make_rewind_anchor(ctx, it);

         // Walk the members, handing each key to `on_key`, which must consume that key's value.
         // Leaves `it` just past the closing brace. Returns false once an error has been set.
         const auto walk = [&](auto&& on_key) {
            if (!obj_start.rewind(ctx, it, end)) {
               return false;
            }
            if (skip_ws<Opts>(ctx, it, end)) {
               return false;
            }
            bool first_key = true;
            while (*it != '}') {
               if (!first_key) {
                  if (match_invalid_end<',', Opts>(ctx, it, end)) {
                     return false;
                  }
                  if (skip_ws<Opts>(ctx, it, end)) {
                     return false;
                  }
               }
               if (match_invalid_end<'"', Opts>(ctx, it, end)) {
                  return false;
               }
               auto* key_start = it;
               skip_string_view(ctx, it, end);
               if (bool(ctx.error)) [[unlikely]] {
                  return false;
               }
               if (validate_utf8_span<Opts>(ctx, key_start, it)) [[unlikely]] {
                  return false;
               }
               const sv key{key_start, size_t(it - key_start)};
               if (match_invalid_end<'"', Opts>(ctx, it, end)) {
                  return false;
               }
               if (parse_ws_colon<Opts>(ctx, it, end)) {
                  return false;
               }
               if (!on_key(key)) {
                  return false;
               }
               // on_key consumed a value, and a streaming read refills inside one, which leaves the
               // window edge this frame is holding behind.
               resync_window_end(ctx, end);
               first_key = false;
               if (skip_ws<Opts>(ctx, it, end)) {
                  return false;
               }
            }
            if (match_close<'}', Opts>(ctx, it)) {
               return false;
            }
            return true;
         };

         using id_type = std::decay_t<decltype(ids_v<T>[0])>;
         size_t type_index = ids_v<T>.size();
         bool tag_seen = false;
         bool content_scanned = false;

         if (!walk([&](const sv key) {
                if (!tag_seen && key == tag_v<T>) {
                   std::conditional_t<std::integral<id_type>, id_type, sv> type_id{};
                   if constexpr (std::integral<id_type>) {
                      from<JSON, id_type>::template op<ws_handled<Opts>()>(type_id, ctx, it, end);
                   }
                   else {
                      // The id is turned into an index below and never leaves this reader, so the
                      // view of the window it borrows cannot outlive that window.
                      parse_transient_string_view<ws_handled<Opts>()>(type_id, ctx, it, end);
                   }
                   if (bool(ctx.error)) [[unlikely]] {
                      return false;
                   }
                   if constexpr (std::integral<id_type>) {
                      type_index = variant_id_to_index<T>::op(type_id);
                   }
                   else {
                      type_index =
                         variant_id_to_index<T>::op(type_id.data(), type_id.data() + type_id.size(), type_id.size());
                   }
                   tag_seen = true;
                   return true;
                }
                if (!content_scanned && key == content_v<T>) {
                   content_scanned = true;
                   skip_value<JSON>::op<Opts>(ctx, it, end);
                   return !bool(ctx.error);
                }
                if constexpr (Opts.error_on_unknown_keys) {
                   // Only the two declared keys belong in an adjacently tagged object, and each only
                   // once. Anything else is the caller reading data this variant did not describe.
                   ctx.error = error_code::unknown_key;
                   return false;
                }
                skip_value<JSON>::op<Opts>(ctx, it, end);
                return !bool(ctx.error);
             })) {
            return;
         }

         if (!tag_seen) [[unlikely]] {
            ctx.error = error_code::missing_key;
            ctx.custom_error_message = variant_ids_string_v<T>;
            return;
         }

         size_t resolved = variant_size;
         if (type_index < ids_v<T>.size()) [[likely]] {
            resolved = type_index;
         }
         else if constexpr (ids_v<T>.size() < variant_size) {
            // Fewer ids than alternatives: the first unlabeled alternative is the default for an
            // unrecognized id, matching the internally tagged reader.
            resolved = ids_v<T>.size();
         }
         if (resolved >= variant_size) [[unlikely]] {
            ctx.error = error_code::no_matching_variant_type;
            ctx.custom_error_message = variant_ids_string_v<T>;
            return;
         }

         if (value.index() != resolved) {
            emplace_runtime_variant(value, resolved);
         }

         bool content_seen = false;
         if (!walk([&](const sv key) {
                if (!content_seen && key == content_v<T>) {
                   content_seen = true;
                   std::visit([&](auto&& v) { parse<JSON>::op<ws_handled<Opts>()>(v, ctx, it, end); }, value);
                   return !bool(ctx.error);
                }
                skip_value<JSON>::op<Opts>(ctx, it, end);
                return !bool(ctx.error);
             })) {
            return;
         }

         if (!content_seen) [[unlikely]] {
            ctx.error = error_code::missing_key;
            ctx.custom_error_message = content_v<T>;
            return;
         }
         --ctx.depth;
      }

      // Note that items in the variant are required to be default constructable for us to switch types
      template <auto Options>
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         if constexpr (tagging == variant_tagging_kind::adjacent) {
            read_adjacent<Options>(value, ctx, it, end);
         }
         else {
            read_deduced<Options>(value, ctx, it, end);
         }
      }

      template <auto Options>
      static void read_deduced(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         // In the reader rather than on the variant, because the choice only exists here: writing such
         // a variant is unambiguous, and code that only writes one has nothing to fix.
         using indistinguishable = variant_indistinguishable_alternatives<T>;
         static_assert(not indistinguishable::found ||
                          detail::variant_alternatives_are_indistinguishable<T, typename indistinguishable::first,
                                                                             typename indistinguishable::second>::value,
                       "Two alternatives of this variant have the same keys holding the same types and no "
                       "discriminator, so reading JSON into it cannot tell them apart: every read would silently "
                       "produce the first, whichever was written. Declare `tag` and `ids` in glz::meta for the "
                       "variant, or remove one of the two. They are the last two template arguments of "
                       "variant_alternatives_are_indistinguishable in the instantiation backtrace.");

         constexpr auto Opts = ws_handled_off<Options>();
         if constexpr (variant_is_auto_deducible<T>()) {
            if constexpr (not check_ws_handled(Options)) {
               if (skip_ws<Opts>(ctx, it, end)) {
                  return;
               }
            }

            switch (*it) {
            case '\0':
               ctx.error = error_code::unexpected_end;
               return;
            case '{': {
               // This branch consumes the brace itself and hands the object to a reader with
               // `opening_handled`, which therefore does not count the level -- but does release it at
               // the closing brace. So the level is taken here, in both buffer modes, and paid back by
               // the reader below.
               if (enter_depth(ctx)) [[unlikely]] {
                  return;
               }

               ++it;
               if constexpr (not Opts.null_terminated) {
                  if (it == end) [[unlikely]] {
                     ctx.error = error_code::unexpected_end;
                     return;
                  }
               }
               using type_counts = variant_type_count<T>;
               constexpr auto n_object_candidates = variant_object_candidate_count_v<Opts, T>;
               if constexpr (n_object_candidates < 1) {
                  ctx.error = error_code::no_matching_variant_type;
                  return;
               }
               else if constexpr (n_object_candidates == 1 && tag_v<T>.empty()) {
                  constexpr auto first_idx = variant_first_object_candidate_v<Opts, T>;
                  using V = std::variant_alternative_t<first_idx, T>;
                  if (!std::holds_alternative<V>(value)) value = V{};
                  parse<JSON>::op<opening_handled<Opts>()>(std::get<V>(value), ctx, it, end);
                  return;
               }
               else {
                  auto possible_types = bit_array<std::variant_size_v<T>>{}.flip();
                  static constexpr auto& deduction_bits = variant_deduction_bits<T>;
                  static constexpr size_t deduction_key_count = variant_deduction_key_count<T>;
                  static constexpr auto tag_literal = string_literal_from_view<tag_v<T>.size()>(tag_v<T>);

                  // Track if we've encountered a tag and what value it had
                  std::optional<size_t> tag_specified_index{};

                  if (skip_ws<Opts>(ctx, it, end)) {
                     return;
                  }
                  // Once the reader knows which alternative this object holds it may have to read
                  // it again from here. Anchor the position rather than keep the pointer: the scan
                  // below skips values, and a streaming skip refills, which moves the window out
                  // from under a raw pointer (see rewind_anchor).
                  auto start = make_rewind_anchor(ctx, it);
                  bool first_key = true;
                  // Parse bifurcation for tagged variants:
                  //
                  // Without this optimization, tagged variant parsing always uses two passes:
                  //   1. Scan all keys to find the tag (e.g. "type"), skipping values
                  //   2. Reset `it = start` and re-parse the entire object into the resolved type
                  //
                  // When the tag is the first key, the second pass redundantly re-reads every
                  // field that follows it. This lambda avoids that: if the tag was the first key,
                  // it advances past the trailing comma so the object parser picks up at the
                  // second field. If the tag was found later, it falls back to the full re-parse.
                  //
                  // One exception: if the tag name is also a field on the resolved struct
                  // (contains_tag), we must re-parse regardless so the value is stored in
                  // the struct field. This override is applied inside each std::visit lambda.
                  //
                  // Either way the rewind can fail under a streaming read: the window only holds so
                  // much, and an object wider than it has no start left to return to.
                  auto position_after_tag = [&] {
                     if (first_key) {
                        if (*it == ',') ++it; // skip comma; handles tag-only objects where *it == '}'
                        return true;
                     }
                     return start.rewind(ctx, it, end); // tag came later, re-parse from the beginning
                  };
                  // `first_key` also answers "were we reset to the object start", which is what
                  // position_after_tag does for every key but the first.
                  for (; *it != '}'; first_key = false) {
                     if (!first_key) {
                        if (match_invalid_end<',', Opts>(ctx, it, end)) {
                           return;
                        }
                     }

                     if (skip_ws<Opts>(ctx, it, end)) {
                        return;
                     }
                     if (match_invalid_end<'"', Opts>(ctx, it, end)) {
                        return;
                     }

                     auto* key_start = it;
                     skip_string_view(ctx, it, end);
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                     if (validate_utf8_span<Opts>(ctx, key_start, it)) [[unlikely]]
                        return;
                     const sv key = {key_start, size_t(it - key_start)};

                     if (match_invalid_end<'"', Opts>(ctx, it, end)) {
                        return;
                     }

                     if constexpr (deduction_key_count > 0) {
                        // We first check if a tag is defined and see if the key matches the tag
                        if constexpr (not tag_v<T>.empty()) {
                           if (key == tag_v<T>) {
                              if (parse_ws_colon<Opts>(ctx, it, end)) {
                                 return;
                              }

                              using id_type = std::decay_t<decltype(ids_v<T>[0])>;

                              std::conditional_t<std::integral<id_type>, id_type, sv> type_id{};
                              if constexpr (std::integral<id_type>) {
                                 from<JSON, id_type>::template op<ws_handled<Opts>()>(type_id, ctx, it, end);
                              }
                              else {
                                 // The id is turned into an index below and never leaves this
                                 // reader, so the view of the window it borrows cannot outlive it.
                                 parse_transient_string_view<ws_handled<Opts>()>(type_id, ctx, it, end);
                              }
                              if (bool(ctx.error)) [[unlikely]]
                                 return;
                              if (skip_ws<Opts>(ctx, it, end)) {
                                 return;
                              }
                              if (!(*it == ',' || *it == '}')) [[unlikely]] {
                                 ctx.error = error_code::syntax_error;
                                 return;
                              }

                              size_t type_index;
                              if constexpr (std::integral<id_type>) {
                                 type_index = variant_id_to_index<T>::op(type_id);
                              }
                              else {
                                 type_index = variant_id_to_index<T>::op(
                                    type_id.data(), type_id.data() + type_id.size(), type_id.size());
                              }
                              if (type_index < ids_v<T>.size()) [[likely]] {
                                 // Check if the deduced types include the tag-specified type
                                 // If not, the tag doesn't match the fields
                                 // We're already inside if constexpr (deduction_registry.size()), so we know deduction
                                 // is happening. At this point, possible_types has been narrowed by field deduction.
                                 // Check if the tag-specified type is still possible
                                 const bool type_is_possible = possible_types[type_index];
                                 if (!type_is_possible) {
                                    // Tag specifies a type that doesn't match the fields seen so far
                                    ctx.error = error_code::no_matching_variant_type;
                                    return;
                                 }

                                 if (!position_after_tag()) return;
                                 tag_specified_index = type_index; // Store the tag-specified type
                                 if (value.index() != type_index) emplace_runtime_variant(value, type_index);
                                 std::visit(
                                    [&](auto&& v) {
                                       using V = std::decay_t<decltype(v)>;
                                       constexpr bool is_object =
                                          (glaze_object_t<V> || reflectable<V>) && not custom_read<V>;
                                       if constexpr (variant_unit_alternative<V>) {
                                          // A unit alternative carries no data; its object holds only the
                                          // discriminator. Consume that body through an empty reflected object so
                                          // unknown-key policy and terminator handling match every other alternative.
                                          detail::variant_unit_body unit_body{};
                                          from<JSON, detail::variant_unit_body>::template op<opening_handled<Opts>(),
                                                                                             tag_literal>(unit_body,
                                                                                                          ctx, it, end);
                                       }
                                       else if constexpr (is_object) {
                                          if constexpr (contains_tag<V, tag_literal>()) {
                                             // tag is a struct field, must re-parse
                                             if (!start.rewind(ctx, it, end)) return;
                                          }
                                          from<JSON, V>::template op<opening_handled<Opts>(), tag_literal>(v, ctx, it,
                                                                                                           end);
                                       }
                                       else if constexpr (is_memory_object<V>) {
                                          if (!v) {
                                             if constexpr (is_specialization_v<V, std::optional>) {
                                                if constexpr (requires { v.emplace(); }) {
                                                   v.emplace();
                                                }
                                                else {
                                                   v = typename V::value_type{};
                                                }
                                             }
                                             else if constexpr (is_specialization_v<V, std::unique_ptr>)
                                                v = std::make_unique<typename V::element_type>();
                                             else if constexpr (is_specialization_v<V, std::shared_ptr>)
                                                v = std::make_shared<typename V::element_type>();
                                             else if constexpr (constructible<V>) {
                                                v = meta_construct_v<V>();
                                             }
                                             else if constexpr (std::is_pointer_v<V> &&
                                                                can_allocate_raw_pointer<Opts,
                                                                                         std::decay_t<decltype(ctx)>>) {
                                                if (!try_allocate_raw_pointer<Opts>(v, ctx)) {
                                                   return;
                                                }
                                             }
                                             else {
                                                ctx.error = error_code::invalid_nullable_read;
                                                return;
                                                // Cannot read into unset nullable that is not std::optional,
                                                // std::unique_ptr, or std::shared_ptr
                                             }
                                          }
                                          if constexpr (contains_tag<memory_type<V>, tag_literal>()) {
                                             // tag is a struct field, must re-parse
                                             if (!start.rewind(ctx, it, end)) return;
                                          }
                                          from<JSON, memory_type<V>>::template op<opening_handled<Opts>(), tag_literal>(
                                             *v, ctx, it, end);
                                       }
                                       else if constexpr (custom_read<V>) {
                                          // Custom handlers parse the remaining body themselves and do not
                                          // accept the tag template parameter; the tag was already consumed.
                                          // This only works when the tag was the first key. If it came later,
                                          // we were reset to the object start and the custom handler would
                                          // absorb the tag, so error rather than corrupt the value.
                                          if (!first_key) {
                                             ctx.error = error_code::feature_not_supported;
                                             ctx.custom_error_message =
                                                "the tag must be the first key for a custom variant alternative";
                                             return;
                                          }
                                          from<JSON, V>::template op<opening_handled<Opts>()>(v, ctx, it, end);
                                       }
                                    },
                                    value);

                                 return; // we've decoded our target type
                              }
                              else [[unlikely]] {
                                 // Check if we have a default type (ids array shorter than variant)
                                 constexpr auto ids_size = ids_v<T>.size();
                                 constexpr auto variant_size = std::variant_size_v<T>;
                                 if constexpr (ids_size < variant_size) {
                                    // Use the first unlabeled type as the default
                                    const auto default_type_index = ids_size;

                                    if (!position_after_tag()) return;
                                    tag_specified_index = default_type_index; // Store the default type index
                                    if (value.index() != default_type_index)
                                       emplace_runtime_variant(value, default_type_index);
                                    std::visit(
                                       [&](auto&& v) {
                                          using V = std::decay_t<decltype(v)>;
                                          constexpr bool is_object =
                                             (glaze_object_t<V> || reflectable<V>) && not custom_read<V>;
                                          if constexpr (variant_unit_alternative<V>) {
                                             // A unit alternative carries no data; its object holds only the
                                             // discriminator. Consume that body through an empty reflected object so
                                             // unknown-key policy and terminator handling match every other
                                             // alternative.
                                             detail::variant_unit_body unit_body{};
                                             from<JSON, detail::variant_unit_body>::template op<opening_handled<Opts>(),
                                                                                                tag_literal>(
                                                unit_body, ctx, it, end);
                                          }
                                          else if constexpr (is_object) {
                                             if constexpr (contains_tag<V, tag_literal>()) {
                                                // tag is a struct field, must re-parse
                                                if (!start.rewind(ctx, it, end)) return;
                                             }
                                             from<JSON, V>::template op<opening_handled<Opts>()>(v, ctx, it, end);
                                          }
                                          else if constexpr (is_memory_object<V>) {
                                             if (!v) {
                                                if constexpr (is_specialization_v<V, std::optional>) {
                                                   if constexpr (requires { v.emplace(); }) {
                                                      v.emplace();
                                                   }
                                                   else {
                                                      v = typename V::value_type{};
                                                   }
                                                }
                                                else if constexpr (is_specialization_v<V, std::unique_ptr>)
                                                   v = std::make_unique<typename V::element_type>();
                                                else if constexpr (is_specialization_v<V, std::shared_ptr>)
                                                   v = std::make_shared<typename V::element_type>();
                                                else if constexpr (constructible<V>) {
                                                   v = meta_construct_v<V>();
                                                }
                                                else if constexpr (std::is_pointer_v<V> &&
                                                                   can_allocate_raw_pointer<
                                                                      Opts, std::decay_t<decltype(ctx)>>) {
                                                   if (!try_allocate_raw_pointer<Opts>(v, ctx)) {
                                                      return;
                                                   }
                                                }
                                                else {
                                                   ctx.error = error_code::invalid_nullable_read;
                                                   return;
                                                }
                                             }
                                             if constexpr (contains_tag<memory_type<V>, tag_literal>()) {
                                                // tag is a struct field, must re-parse
                                                if (!start.rewind(ctx, it, end)) return;
                                             }
                                             from<JSON, memory_type<V>>::template op<opening_handled<Opts>()>(*v, ctx,
                                                                                                              it, end);
                                          }
                                          else if constexpr (custom_read<V>) {
                                             // Custom handlers parse the remaining body themselves; this only
                                             // works when the tag was the first key (see above). If it came
                                             // later we were reset to the object start, so error rather than
                                             // let the custom handler absorb the tag.
                                             if (!first_key) {
                                                ctx.error = error_code::feature_not_supported;
                                                ctx.custom_error_message =
                                                   "the tag must be the first key for a custom variant alternative";
                                                return;
                                             }
                                             from<JSON, V>::template op<opening_handled<Opts>()>(v, ctx, it, end);
                                          }
                                       },
                                       value);

                                    return;
                                 }
                                 else {
                                    ctx.error = error_code::no_matching_variant_type;
                                    ctx.custom_error_message = variant_ids_string_v<T>;
                                    return;
                                 }
                              }
                           }
                        }

                        // Inline decode_hash lookup for variant deduction
                        using deduction_keys_t = keys_wrapper<variant_deduction_keys<T>>;
                        constexpr auto& DeductionHashInfo = hash_info<deduction_keys_t>;
                        const auto deduction_index =
                           decode_hash_with_size<JSON, deduction_keys_t, DeductionHashInfo, DeductionHashInfo.type>::op(
                              key.data(), key.data() + key.size(), key.size());
                        if (deduction_index < deduction_key_count && variant_deduction_keys<T>[deduction_index] == key)
                           [[likely]] {
                           possible_types &= deduction_bits[deduction_index];
                        }
                        else if constexpr (Opts.error_on_unknown_keys) {
                           ctx.error = error_code::unknown_key;
                           return;
                        }
                     }
                     else if constexpr (not tag_v<T>.empty()) {
                        // empty object case for variant, if there are no normal elements
                        if (key == tag_v<T>) {
                           if (parse_ws_colon<Opts>(ctx, it, end)) {
                              return;
                           }

                           // The id is turned into an index below and never leaves this reader,
                           // so the view of the window it borrows cannot outlive that window.
                           std::string_view type_id{};
                           parse_transient_string_view<ws_handled<Opts>()>(type_id, ctx, it, end);
                           if (bool(ctx.error)) [[unlikely]]
                              return;
                           if (skip_ws<Opts>(ctx, it, end)) {
                              return;
                           }

                           const auto type_index = variant_id_to_index<T>::op(
                              type_id.data(), type_id.data() + type_id.size(), type_id.size());
                           if (type_index < ids_v<T>.size()) [[likely]] {
                              if (!position_after_tag()) return;
                              tag_specified_index = type_index; // Store the tag-specified type
                              if (value.index() != type_index) emplace_runtime_variant(value, type_index);
                           }
                           else {
                              // Check if we have a default type (ids array shorter than variant)
                              constexpr auto ids_size = ids_v<T>.size();
                              constexpr auto variant_size = std::variant_size_v<T>;
                              if constexpr (ids_size < variant_size) {
                                 // Use the first unlabeled type as the default
                                 if (!position_after_tag()) return;
                                 const auto default_index = ids_size;
                                 tag_specified_index = default_index; // Store the default type index
                                 if (value.index() != default_index) emplace_runtime_variant(value, default_index);
                              }
                              else {
                                 ctx.error = error_code::no_matching_variant_type;
                                 ctx.custom_error_message = variant_ids_string_v<T>;
                                 return;
                              }
                           }
                           // Parse the type (handles tag skipping and unknown keys)
                           std::visit(
                              [&](auto&& v) {
                                 using V = std::decay_t<decltype(v)>;
                                 if constexpr (custom_read<V>) {
                                    // Custom handlers parse the remaining object body themselves and do not
                                    // accept the tag template parameter that reflected objects use to skip an
                                    // interior tag key. That only works when the tag is the first key (it was
                                    // just consumed). If the tag came after other keys, position_after_tag()
                                    // reset us to the object start and the custom handler would absorb the tag
                                    // into its value, so error here rather than corrupt the result.
                                    if (!first_key) {
                                       ctx.error = error_code::feature_not_supported;
                                       ctx.custom_error_message =
                                          "the tag must be the first key for a custom variant alternative";
                                       return;
                                    }
                                    from<JSON, V>::template op<opening_handled<Opts>()>(v, ctx, it, end);
                                 }
                                 else {
                                    if constexpr (contains_tag<V, tag_literal>()) {
                                       // tag is a struct field, must re-parse
                                       if (!start.rewind(ctx, it, end)) return;
                                    }
                                    from<JSON, V>::template op<opening_handled<Opts>(), tag_literal>(v, ctx, it, end);
                                 }
                              },
                              value);
                           return;
                        }
                        else if constexpr (Opts.error_on_unknown_keys) {
                           ctx.error = error_code::unknown_key;
                           return;
                        }
                        else {
                           // Skip unknown key's value (non-tag key in empty variant)
                           if (parse_ws_colon<Opts>(ctx, it, end)) {
                              return;
                           }
                           skip_value<JSON>::op<Opts>(ctx, it, end);
                           if (bool(ctx.error)) [[unlikely]]
                              return;
                           if (skip_ws<Opts>(ctx, it, end)) {
                              return;
                           }
                           continue; // Continue loop to find the tag
                        }
                     }
                     else if constexpr (Opts.error_on_unknown_keys) {
                        ctx.error = error_code::unknown_key;
                        return;
                     }

                     auto matching_types = possible_types.popcount();
                     if (matching_types == 0) {
                        ctx.error = error_code::no_matching_variant_type;
                        return;
                     }
                     // Only short-circuit for variants without tags
                     else if constexpr (tag_v<T>.empty()) {
                        if (matching_types == 1) {
                           if (!start.rewind(ctx, it, end)) return;
                           const auto type_index = possible_types.countr_zero();

                           if (value.index() != static_cast<size_t>(type_index))
                              emplace_runtime_variant(value, type_index);
                           std::visit(
                              [&](auto&& v) {
                                 using V = std::decay_t<decltype(v)>;
                                 constexpr bool is_object = (glaze_object_t<V> || reflectable<V>) && not custom_read<V>;
                                 if constexpr (variant_unit_alternative<V>) {
                                    // A unit alternative carries no data; its object holds only the discriminator.
                                    // Consume that body through an empty reflected object so unknown-key policy and
                                    // terminator handling match every other alternative.
                                    detail::variant_unit_body unit_body{};
                                    from<JSON, detail::variant_unit_body>::template op<opening_handled<Opts>(),
                                                                                       tag_literal>(unit_body, ctx, it,
                                                                                                    end);
                                 }
                                 else if constexpr (is_object) {
                                    from<JSON, V>::template op<opening_handled<Opts>(), tag_literal>(v, ctx, it, end);
                                 }
                                 else if constexpr (is_memory_object<V>) {
                                    if (!v) {
                                       if constexpr (is_specialization_v<V, std::optional>) {
                                          if constexpr (requires { v.emplace(); }) {
                                             v.emplace();
                                          }
                                          else {
                                             v = typename V::value_type{};
                                          }
                                       }
                                       else if constexpr (is_specialization_v<V, std::unique_ptr>)
                                          v = std::make_unique<typename V::element_type>();
                                       else if constexpr (is_specialization_v<V, std::shared_ptr>)
                                          v = std::make_shared<typename V::element_type>();
                                       else if constexpr (constructible<V>) {
                                          v = meta_construct_v<V>();
                                       }
                                       else if constexpr (std::is_pointer_v<V> &&
                                                          can_allocate_raw_pointer<Opts, std::decay_t<decltype(ctx)>>) {
                                          if (!try_allocate_raw_pointer<Opts>(v, ctx)) {
                                             return;
                                          }
                                       }
                                       else {
                                          ctx.error = error_code::invalid_nullable_read;
                                          return;
                                          // Cannot read into unset nullable that is not std::optional,
                                          // std::unique_ptr, or std::shared_ptr
                                       }
                                    }
                                    from<JSON, memory_type<V>>::template op<opening_handled<Opts>(), tag_literal>(
                                       *v, ctx, it, end);
                                 }
                                 else if constexpr (custom_read<V>) {
                                    // Custom handlers parse the remaining body themselves.
                                    from<JSON, V>::template op<opening_handled<Opts>()>(v, ctx, it, end);
                                 }
                              },
                              value);

                           return; // we've decoded our target type
                        }
                     }
                     // For tagged variants, continue processing to validate tags
                     if (parse_ws_colon<Opts>(ctx, it, end)) {
                        return;
                     }

                     skip_value<JSON>::op<Opts>(ctx, it, end);
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                     if (skip_ws<Opts>(ctx, it, end)) {
                        return;
                     }
                  }
                  // Only apply ambiguous variant resolution if we have multiple object types
                  if constexpr ((type_counts::n_object + type_counts::n_nullable_object) > 1) {
                     // After parsing all keys, check if we have multiple matching types
                     // If so, choose the one with the fewest fields
                     auto final_matching = possible_types.popcount();
                     if (final_matching == 0) {
                        ctx.error = error_code::no_matching_variant_type;
                     }
                     else if (final_matching == 1) {
                        // Single type remains after field deduction
                        const auto type_index = possible_types.countr_zero();

                        // Validate against tag if one was specified
                        if (tag_specified_index.has_value() &&
                            tag_specified_index.value() != static_cast<size_t>(type_index)) {
                           ctx.error = error_code::no_matching_variant_type;
                           return;
                        }

                        if (!start.rewind(ctx, it, end)) return;
                        if (value.index() != static_cast<size_t>(type_index))
                           emplace_runtime_variant(value, type_index);
                        std::visit(
                           [&](auto&& v) {
                              using V = std::decay_t<decltype(v)>;
                              constexpr bool is_object = (glaze_object_t<V> || reflectable<V>) && not custom_read<V>;
                              if constexpr (variant_unit_alternative<V>) {
                                 // A unit alternative carries no data; its object holds only the discriminator.
                                 // Consume that body through an empty reflected object so unknown-key policy and
                                 // terminator handling match every other alternative.
                                 detail::variant_unit_body unit_body{};
                                 from<JSON, detail::variant_unit_body>::template op<opening_handled<Opts>(),
                                                                                    tag_literal>(unit_body, ctx, it,
                                                                                                 end);
                              }
                              else if constexpr (is_object) {
                                 from<JSON, V>::template op<opening_handled<Opts>(), tag_literal>(v, ctx, it, end);
                              }
                              else if constexpr (is_memory_object<V>) {
                                 if (!v) {
                                    if constexpr (is_specialization_v<V, std::optional>) {
                                       if constexpr (requires { v.emplace(); }) {
                                          v.emplace();
                                       }
                                       else {
                                          v = typename V::value_type{};
                                       }
                                    }
                                    else if constexpr (is_specialization_v<V, std::unique_ptr>)
                                       v = std::make_unique<typename V::element_type>();
                                    else if constexpr (is_specialization_v<V, std::shared_ptr>)
                                       v = std::make_shared<typename V::element_type>();
                                    else if constexpr (constructible<V>) {
                                       v = meta_construct_v<V>();
                                    }
                                    else if constexpr (std::is_pointer_v<V> &&
                                                       can_allocate_raw_pointer<Opts, std::decay_t<decltype(ctx)>>) {
                                       if (!try_allocate_raw_pointer<Opts>(v, ctx)) {
                                          return;
                                       }
                                    }
                                    else {
                                       ctx.error = error_code::invalid_nullable_read;
                                       return;
                                    }
                                 }
                                 from<JSON, memory_type<V>>::template op<opening_handled<Opts>(), tag_literal>(*v, ctx,
                                                                                                               it, end);
                              }
                              else if constexpr (custom_read<V>) {
                                 // Custom handlers parse the remaining body themselves.
                                 from<JSON, V>::template op<opening_handled<Opts>()>(v, ctx, it, end);
                              }
                           },
                           value);
                     }
                     else if (final_matching > 1) {
                        constexpr auto N = std::variant_size_v<T>;

                        // Compile-time array of field counts for each variant type
                        constexpr auto field_counts = []<size_t... I>(std::index_sequence<I...>) {
                           return std::array<size_t, N> {
                              ([]<size_t J = I>() -> size_t {
                                 using V = std::decay_t<std::variant_alternative_t<J, T>>;
                                 if constexpr (glaze_object_t<V> || reflectable<V>) {
                                    return reflect<V>::size;
                                 }
                                 else if constexpr (is_memory_object<V>) {
                                    using X = memory_type<V>;
                                    if constexpr (glaze_object_t<X> || reflectable<X>) {
                                       return reflect<X>::size;
                                    }
                                    else {
                                       return (std::numeric_limits<size_t>::max)();
                                    }
                                 }
                                 else {
                                    return (std::numeric_limits<size_t>::max)();
                                 }
                              }.template operator()<I>())...
                           };
                        }(std::make_index_sequence<N>{});

                        // Find the type with minimum field count among the possible types
                        size_t min_fields = (std::numeric_limits<size_t>::max)();
                        size_t chosen_index = N; // Invalid index initially

                        for (size_t i = 0; i < N; ++i) {
                           if (possible_types[i] && field_counts[i] < min_fields) {
                              min_fields = field_counts[i];
                              chosen_index = i;
                           }
                        }

                        if (chosen_index < N) {
                           // Validate against tag if one was specified
                           if (tag_specified_index.has_value() && tag_specified_index.value() != chosen_index) {
                              ctx.error = error_code::no_matching_variant_type;
                              return;
                           }

                           if (!start.rewind(ctx, it, end)) return;
                           if (value.index() != chosen_index) emplace_runtime_variant(value, chosen_index);
                           std::visit(
                              [&](auto&& v) {
                                 using V = std::decay_t<decltype(v)>;
                                 constexpr bool is_object = (glaze_object_t<V> || reflectable<V>) && not custom_read<V>;
                                 if constexpr (variant_unit_alternative<V>) {
                                    // A unit alternative carries no data; its object holds only the discriminator.
                                    // Consume that body through an empty reflected object so unknown-key policy and
                                    // terminator handling match every other alternative.
                                    detail::variant_unit_body unit_body{};
                                    from<JSON, detail::variant_unit_body>::template op<opening_handled<Opts>(),
                                                                                       tag_literal>(unit_body, ctx, it,
                                                                                                    end);
                                 }
                                 else if constexpr (is_object) {
                                    from<JSON, V>::template op<opening_handled<Opts>(), tag_literal>(v, ctx, it, end);
                                 }
                                 else if constexpr (is_memory_object<V>) {
                                    if (!v) {
                                       if constexpr (is_specialization_v<V, std::optional>) {
                                          if constexpr (requires { v.emplace(); }) {
                                             v.emplace();
                                          }
                                          else {
                                             v = typename V::value_type{};
                                          }
                                       }
                                       else if constexpr (is_specialization_v<V, std::unique_ptr>)
                                          v = std::make_unique<typename V::element_type>();
                                       else if constexpr (is_specialization_v<V, std::shared_ptr>)
                                          v = std::make_shared<typename V::element_type>();
                                       else if constexpr (constructible<V>) {
                                          v = meta_construct_v<V>();
                                       }
                                       else if constexpr (std::is_pointer_v<V> &&
                                                          can_allocate_raw_pointer<Opts, std::decay_t<decltype(ctx)>>) {
                                          if (!try_allocate_raw_pointer<Opts>(v, ctx)) {
                                             return;
                                          }
                                       }
                                       else {
                                          ctx.error = error_code::invalid_nullable_read;
                                          return;
                                       }
                                    }
                                    from<JSON, memory_type<V>>::template op<opening_handled<Opts>(), tag_literal>(
                                       *v, ctx, it, end);
                                 }
                                 else if constexpr (custom_read<V>) {
                                    // Custom handlers parse the remaining body themselves.
                                    from<JSON, V>::template op<opening_handled<Opts>()>(v, ctx, it, end);
                                 }
                              },
                              value);
                        }
                        else {
                           ctx.error = error_code::no_matching_variant_type;
                        }
                     }
                  }
                  else {
                     // For variants with 0 or 1 object types, use the original error handling
                     ctx.error = error_code::no_matching_variant_type;
                  }
               }
               break;
            }
            case '[':
               // As with '{' above: the array reader each alternative goes through counts the level.
               process_variant_alternatives<T, is_variant_array>::template op<Opts>(value, ctx, it, end);
               break;
            case '"': {
               process_variant_alternatives<T, is_variant_str>::template op<Opts>(value, ctx, it, end);
               break;
            }
            case 't':
            case 'f': {
               process_variant_alternatives<T, is_variant_bool>::template op<Opts>(value, ctx, it, end);
               break;
            }
            case 'n':
               if constexpr (variant_count_v<T, is_variant_null> == 0) {
                  ctx.error = error_code::no_matching_variant_type;
               }
               else {
                  constexpr auto first_idx = variant_first_index_v<T, is_variant_null>;
                  using V = std::variant_alternative_t<first_idx, T>;
                  if (!std::holds_alternative<V>(value)) value = V{};
                  match<"null", Opts>(ctx, it, end);
               }
               break;
            default: {
               // Not bool, string, object, or array so must be number or null
               process_variant_alternatives<T, is_variant_num>::template op<Opts>(value, ctx, it, end);
            }
            }
         }
         else {
            // For non-auto-deducible variants, try each type until one succeeds
            constexpr auto N = std::variant_size_v<T>;
            bool parsed = false;
            bool exhausted = false; // speculation budget spent; see charge_speculation

            for_each<N>([&]<size_t I>() {
               if (parsed || exhausted || variant_alternative_exhausted(ctx)) return;

               const auto start = make_rewind_anchor(ctx, it);
               // A rejected alternative may have bailed out inside a container, which leaves its
               // nesting level counted (see enter_depth), so the depth rewinds with the iterator.
               const auto copy_depth = ctx.depth;

               // Try parsing as this type
               if (value.index() != I) {
                  emplace_runtime_variant(value, I);
               }

               // The alternative is known to be I here. A std::visit would instantiate the parser
               // of every alternative for each one tried, quadratic in the number of alternatives.
               parse<JSON>::op<Options>(std::get<I>(value), ctx, it, end);
               if (bool(ctx.error) && !charge_speculation(ctx, start.distance(ctx, it))) {
                  exhausted = true; // only rejected attempts are charged; see charge_speculation
               }

               if (!bool(ctx.error)) {
                  parsed = true;
               }
               else if constexpr (not Options.null_terminated) {
                  // In non-null-terminated mode, if we hit end_reached after advancing the iterator,
                  // it means we successfully parsed the value but couldn't skip trailing whitespace
                  if (ctx.error == error_code::end_reached && start.distance(ctx, it) > 0 &&
                      not speculation_exhausted(ctx)) {
                     // We advanced the iterator, so we did parse something -- unless what advanced it
                     // was an abandoned attempt, which is what a spent speculation budget means.
                     parsed = true;
                     ctx.error = error_code::none;
                  }
                  else {
                     // Reset for next attempt (unless this is the last type)
                     if (!rewind_alternative<Options>(ctx, start, copy_depth, it, end, I + 1 == N)) [[unlikely]] {
                        exhausted = true;
                     }
                     if constexpr (I + 1 < N) {
                        if (not exhausted && not variant_alternative_exhausted(ctx)) {
                           ctx.error = error_code::none; // Clear error for next attempt
                        }
                     }
                  }
               }
               else {
                  // Reset for next attempt (unless this is the last type)
                  if (!rewind_alternative<Options>(ctx, start, copy_depth, it, end, I + 1 == N)) [[unlikely]] {
                     exhausted = true;
                  }
                  if constexpr (I + 1 < N) {
                     if (not exhausted && not variant_alternative_exhausted(ctx)) {
                        ctx.error = error_code::none; // Clear error for next attempt
                     }
                  }
               }
            });
         }
      }
   };

   template <class T>
   struct from<JSON, array_variant_wrapper<T>>
   {
      template <auto Options>
      static void op(auto&& wrapper, is_context auto&& ctx, auto&& it, auto end)
      {
         auto& value = wrapper.value;

         constexpr auto Opts = ws_handled_off<Options>();
         if constexpr (!check_ws_handled(Options)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }

         if (match_invalid_end<'[', Opts>(ctx, it, end)) {
            return;
         }
         // one nesting level (see enter_depth): counted in both modes so the limit binds,
         // released at each syntactic close below
         if (enter_depth(ctx)) [[unlikely]] {
            return;
         }
         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }

         // TODO Use key parsing for compiletime known keys
         if (match_invalid_end<'"', Opts>(ctx, it, end)) {
            return;
         }
         auto start = it;
         skip_string_view(ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;
         sv type_id = {start, size_t(it - start)};
         if (match<'"'>(ctx, it)) {
            return;
         }
         if constexpr (not Opts.null_terminated) {
            if (it == end) {
               ctx.error = error_code::end_reached;
               return;
            }
         }

         const auto type_index =
            variant_id_to_index<T>::op(type_id.data(), type_id.data() + type_id.size(), type_id.size());
         if (type_index < ids_v<T>.size()) [[likely]] {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
            if (match_invalid_end<',', Opts>(ctx, it, end)) {
               return;
            }
            if (value.index() != type_index) emplace_runtime_variant(value, type_index);
            std::visit([&](auto&& v) { parse<JSON>::op<Opts>(v, ctx, it, end); }, value);
            if (bool(ctx.error)) [[unlikely]]
               return;
         }
         else {
            ctx.error = error_code::no_matching_variant_type;
            return;
         }

         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }
         match_close<']', Opts>(ctx, it);
         --ctx.depth;
      }
   };

   template <is_expected T>
   struct from<JSON, T>
   {
      template <auto Opts, class... Args>
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         if constexpr (!check_ws_handled(Opts)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }

         auto parse_val = [&] {
            if constexpr (not std::is_void_v<decltype(*value)>) {
               if (value) {
                  parse<JSON>::op<Opts>(*value, ctx, it, end);
               }
               else {
                  value.emplace();
                  parse<JSON>::op<Opts>(*value, ctx, it, end);
               }
            }
            else {
               value.emplace();
            }
         };

         if (*it == '{') {
            // One level, held only while this reader scans the wrapper. Every path below releases it:
            // the two that rewind to `start` do so before delegating, since the reader they hand the
            // object to counts the level itself, and the {"unexpected": value} branch releases at the
            // closing brace. Releasing on all three matters because this is the ordinary path -- a
            // flat array of a few hundred expected values would otherwise spend the whole budget --
            // and holding it on the error paths is what keeps a truncated wrapper from finalizing as
            // success on a non-null-terminated buffer.
            if (enter_depth(ctx)) [[unlikely]] {
               return;
            }
            auto start = it;
            ++it;
            if constexpr (not Opts.null_terminated) {
               if (it == end) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
            }
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
            if (*it == '}') {
               --ctx.depth; // released before delegating; parse_val re-reads the object and counts it
               it = start;
               // empty object
               parse_val();
            }
            else {
               // either we have an unexpected value or we are decoding an object
               ctx.scratch.clear();
               parse<JSON>::op<Opts>(ctx.scratch, ctx, it, end);
               if (bool(ctx.error)) [[unlikely]]
                  return;
               if (ctx.scratch == "unexpected") {
                  if (skip_ws<Opts>(ctx, it, end)) {
                     return;
                  }
                  if (match_invalid_end<':', Opts>(ctx, it, end)) {
                     return;
                  }
                  // read in unexpected value
                  if (!value) {
                     parse<JSON>::op<Opts>(value.error(), ctx, it, end);
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                  }
                  else {
                     // set value to unexpected
                     using error_ctx = typename std::decay_t<decltype(value)>::error_type;
                     std::decay_t<error_ctx> error{};
                     parse<JSON>::op<Opts>(error, ctx, it, end);
                     if (bool(ctx.error)) [[unlikely]]
                        return;
                     value = glz::unexpected(error);
                  }
                  if (skip_ws<Opts>(ctx, it, end)) {
                     return;
                  }
                  match_close<'}', Opts>(ctx, it);
                  --ctx.depth;
               }
               else {
                  --ctx.depth; // as above: released before delegating
                  it = start;
                  parse_val();
               }
            }
         }
         else {
            // this is not an object and therefore cannot be an unexpected value
            parse_val();
         }
      }
   };

   template <nullable_t T>
      requires(std::is_array_v<T>)
   struct from<JSON, T>
   {
      template <auto Opts, class V, size_t N>
      GLZ_ALWAYS_INLINE static void op(V (&value)[N], is_context auto&& ctx, auto&& it, auto end) noexcept
      {
         parse<JSON>::op<Opts>(std::span{value, N}, ctx, it, end);
      }
   };

   template <class T>
      requires((nullable_like<T> || nullable_value_t<T>) && not is_expected<T> && not std::is_array_v<T> &&
               not custom_read<T>) // is_expected and is_array_v are redundant with nullable_like but needed for
                                   // nullable_value_t
   struct from<JSON, T>
   {
      template <auto Options>
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         constexpr auto Opts = ws_handled_off<Options>();
         if constexpr (!check_ws_handled(Options)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
         }

         if (*it == 'n') {
            ++it;
            if constexpr (not Opts.null_terminated) {
               if (it == end) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
            }
            match<"ull", Opts>(ctx, it, end);
            if (bool(ctx.error)) [[unlikely]]
               return;
            if constexpr (requires { value.reset(); }) {
               value.reset();
            }
         }
         else {
            if constexpr (nullable_value_t<T>) {
               if (not value.has_value()) {
                  if constexpr (constructible<T>) {
                     value = meta_construct_v<T>();
                  }
                  else if constexpr (requires { value.emplace(); }) {
                     value.emplace();
                  }
                  else {
                     static_assert(false_v<T>,
                                   "Your nullable type must have `emplace()` or be glz::meta constructible, or "
                                   "create a custom glz::from specialization");
                  }
               }
               parse<JSON>::op<Opts>(value.value(), ctx, it, end);
            }
            else {
               if (!value) {
                  if (!nullable_emplace<Opts>(value, ctx)) {
                     return;
                  }
               }
               parse<JSON>::op<Opts>(*value, ctx, it, end);
            }
         }
      }
   };

   template <filesystem_path T>
   struct from<JSON, T>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         ctx.scratch.clear();
         parse<JSON>::op<Opts>(ctx.scratch, ctx, it, end);
         if (parse_failed(ctx.error)) [[unlikely]] {
            return;
         }
         if (!detail::assign_utf8_path(value, ctx.scratch)) [[unlikely]] {
            ctx.error = error_code::invalid_utf8;
         }
      }
   };

   // ============================================
   // std::chrono deserialization
   // ============================================

   // Duration: parsed generically (from the bare rep count) by the
   // from<uint32_t Format, is_duration T> specialization in core/chrono.hpp.

   // system_clock / utc_clock time_point: parse from ISO 8601 string (utc_clock also accepts a
   // leap second, :60).
   // Time points whose Duration period is exactly `days` (e.g. std::chrono::sys_days)
   // also accept the bare "YYYY-MM-DD" date form; full ISO 8601 datetimes are still
   // accepted in that case and floored to days precision. Coarser periods (weeks,
   // months, years) intentionally fall through to the full ISO 8601 parser so that
   // user-supplied dates are not silently snapped to a multi-day boundary.
   template <is_calendar_time_point T>
      requires(not custom_read<T>)
   struct from<JSON, T>
   {
      template <auto Opts, class It0, class It1>
      static void op(auto&& value, is_context auto&& ctx, It0&& it, It1 end) noexcept
      {
         std::string_view str;
         parse_transient_string_view<Opts>(str, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;

         using Duration = typename std::remove_cvref_t<T>::duration;
         using Period = typename Duration::period;
         if constexpr (std::ratio_equal_v<Period, std::ratio<86400>>) {
            if (str.size() == 10) {
               std::chrono::year_month_day ymd{};
               chrono_detail::parse_ymd(str, ymd, ctx.error);
               if (bool(ctx.error)) [[unlikely]]
                  return;
               value = std::chrono::time_point_cast<Duration>(std::chrono::sys_days{ymd});
               return;
            }
         }
         chrono_detail::parse_iso8601(str, value, ctx.error);
      }
   };

   // year_month_day: parse from "YYYY-MM-DD" JSON string
   template <is_year_month_day T>
      requires(not custom_read<T>)
   struct from<JSON, T>
   {
      template <auto Opts, class It0, class It1>
      static void op(auto&& value, is_context auto&& ctx, It0&& it, It1 end) noexcept
      {
         std::string_view str;
         parse_transient_string_view<Opts>(str, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;
         chrono_detail::parse_ymd(str, value, ctx.error);
      }
   };

   // steady_clock / high_resolution_clock time_points: parsed generically (from the bare
   // count) by the from<uint32_t Format, is_count_time_point T> specialization in core/chrono.hpp.

   // epoch_time wrapper: parse as numeric Unix timestamp
   template <class Duration>
      requires(not custom_read<epoch_time<Duration>>)
   struct from<JSON, epoch_time<Duration>>
   {
      template <auto Opts, class It0, class It1>
      GLZ_ALWAYS_INLINE static void op(auto&& wrapper, is_context auto&& ctx, It0&& it, It1 end) noexcept
      {
         using Rep = typename Duration::rep;
         Rep count{};
         from<JSON, Rep>::template op<Opts>(count, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]]
            return;
         // Use duration_cast to handle precision differences between Duration and system_clock::duration
         using sys_duration = std::chrono::system_clock::duration;
         wrapper.value =
            std::chrono::system_clock::time_point{std::chrono::duration_cast<sys_duration>(Duration{count})};
      }
   };

   struct opts_validate : opts
   {
      bool validate_skipped = true;
      bool validate_trailing_whitespace = true;
   };

   template <is_buffer Buffer>
   [[nodiscard]] error_ctx validate_json(Buffer&& buffer) noexcept
   {
      context ctx{};
      glz::skip skip_value{};
      return read<opts_validate{}>(skip_value, std::forward<Buffer>(buffer), ctx);
   }

   template <is_buffer Buffer>
   [[nodiscard]] error_ctx validate_jsonc(Buffer&& buffer) noexcept
   {
      context ctx{};
      glz::skip skip_value{};
      return read<opts_validate{{opts{.comments = true}}}>(skip_value, std::forward<Buffer>(buffer), ctx);
   }

   template <read_supported<JSON> T, is_buffer Buffer>
      requires(!is_input_streaming<std::remove_reference_t<Buffer>>)
   [[nodiscard]] error_ctx read_json(T& value, Buffer&& buffer)
   {
      context ctx{};
      return read<opts{}>(value, std::forward<Buffer>(buffer), ctx);
   }

   // Overload for streaming input buffers (istream_buffer)
   template <read_supported<JSON> T, class Buffer>
      requires is_input_streaming<std::remove_reference_t<Buffer>>
   [[nodiscard]] error_ctx read_json(T& value, Buffer&& buffer)
   {
      return read_streaming<opts{}>(value, std::forward<Buffer>(buffer));
   }

   template <read_supported<JSON> T, is_buffer Buffer>
      requires(!is_input_streaming<std::remove_reference_t<Buffer>>)
   [[nodiscard]] expected<T, error_ctx> read_json(Buffer&& buffer)
   {
      T value{};
      context ctx{};
      const error_ctx ec = read<opts{}>(value, std::forward<Buffer>(buffer), ctx);
      if (ec) {
         return unexpected<error_ctx>(ec);
      }
      return value;
   }

   // Overload for streaming input buffers (istream_buffer)
   template <read_supported<JSON> T, class Buffer>
      requires is_input_streaming<std::remove_reference_t<Buffer>>
   [[nodiscard]] expected<T, error_ctx> read_json(Buffer&& buffer)
   {
      T value{};
      const error_ctx ec = read_streaming<opts{}>(value, std::forward<Buffer>(buffer));
      if (ec) {
         return unexpected<error_ctx>(ec);
      }
      return value;
   }

   template <read_supported<JSON> T, is_buffer Buffer>
   [[nodiscard]] error_ctx read_jsonc(T& value, Buffer&& buffer)
   {
      context ctx{};
      return read<opts{.comments = true}>(value, std::forward<Buffer>(buffer), ctx);
   }

   template <read_supported<JSON> T, is_buffer Buffer>
   [[nodiscard]] expected<T, error_ctx> read_jsonc(Buffer&& buffer)
   {
      T value{};
      context ctx{};
      const error_ctx ec = read<opts{.comments = true}>(value, std::forward<Buffer>(buffer), ctx);
      if (ec) {
         return unexpected<error_ctx>(ec);
      }
      return value;
   }

   template <auto Opts = opts{}, read_supported<JSON> T, is_buffer Buffer>
   [[nodiscard]] error_ctx read_file_json(T& value, const sv file_name, Buffer&& buffer)
   {
      context ctx{};
      ctx.current_file = file_name;

      const auto ec = file_to_buffer(buffer, ctx.current_file);

      if (bool(ec)) {
         return {0, ec};
      }

      // The buffer was sized to the file, so the caller's is_padded promise does not cover it.
      return read<is_padded_off<set_json<Opts>()>()>(value, buffer, ctx);
   }

   template <auto Opts = opts{}, read_supported<JSON> T, is_buffer Buffer>
   [[nodiscard]] error_ctx read_file_jsonc(T& value, const sv file_name, Buffer&& buffer)
   {
      context ctx{};
      ctx.current_file = file_name;

      const auto ec = file_to_buffer(buffer, ctx.current_file);

      if (bool(ec)) {
         return {0, ec};
      }

      // The buffer was sized to the file, so the caller's is_padded promise does not cover it.
      constexpr auto Options = opt_true<is_padded_off<set_json<Opts>()>(), &opts::comments>;
      return read<Options>(value, buffer, ctx);
   }
}

#if defined(_MSC_VER) && !defined(__clang__)
// restore disabled warnings
#pragma warning(pop)
#endif
