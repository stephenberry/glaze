// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <type_traits>

#include "glaze/core/custom.hpp"
#include "glaze/core/opts.hpp"
#include "glaze/core/wrappers.hpp"
#include "glaze/json/read.hpp"
#include "glaze/json/write.hpp"

namespace glz
{
   template <class T>
   struct from<JSON, quoted_t<T>>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         if constexpr (nullable_like<T>) {
            if constexpr (!check_ws_handled(Opts)) {
               if (skip_ws<Opts>(ctx, it, end)) {
                  return;
               }
            }
            if (*it == 'n') {
               parse<JSON>::op<ws_handled<Opts>()>(value.val, ctx, it, end);
               return;
            }
         }

         ctx.scratch.clear();
         parse<JSON>::op<Opts>(ctx.scratch, ctx, it, end);
         // is_padded is the caller's promise about their own buffer, not the scratch one.
         auto pe = glz::read<is_padded_off<Opts>()>(value.val, ctx.scratch);
         if (pe) [[unlikely]] {
            ctx.error = pe.ec;
         }
      }
   };

   template <class T>
   struct to<JSON, quoted_t<T>>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& b, auto& ix)
      {
         std::string s{};
         size_t oix = 0; // overwrite index
         using Value = core_t<decltype(value.val)>;
         to<JSON, Value>::template op<Opts>(value.val, ctx, s, oix);
         s.resize(oix);
         using S = core_t<decltype(s)>;
         to<JSON, S>::template op<Opts>(s, ctx, b, ix);
      }
   };

   template <class T>
   struct from<JSON, escape_bytes_t<T>>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         ctx.scratch.clear();
         parse<JSON>::op<Opts>(ctx.scratch, ctx, it, end);

         if (bool(ctx.error)) return;

         using V = std::remove_reference_t<T>;
         if constexpr (std::is_array_v<V>) {
            if (ctx.scratch.size() > std::extent_v<V>) {
               ctx.error = error_code::exceeded_static_array_size;
               return;
            }
            std::memcpy(value.val, ctx.scratch.data(), ctx.scratch.size());
            if (ctx.scratch.size() < std::extent_v<V>) {
               std::memset(value.val + ctx.scratch.size(), 0, std::extent_v<V> - ctx.scratch.size());
            }
         }
         else if constexpr (resizable<V>) {
            value.val.resize(ctx.scratch.size());
            std::memcpy(value.val.data(), ctx.scratch.data(), ctx.scratch.size());
         }
      }
   };

   template <class T>
   struct to<JSON, escape_bytes_t<T>>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& b, auto& ix)
      {
         const auto sv = [&]() -> std::string_view {
            using V = std::remove_reference_t<T>;
            if constexpr (std::is_array_v<V>) {
               return std::string_view{value.val, std::extent_v<V>};
            }
            else {
               return std::string_view{value.val};
            }
         }();
         to<JSON, std::string_view>::template op<opt_true<Opts, escape_control_characters_opt_tag{}>>(sv, ctx, b, ix);
      }
   };

   template <is_opts_wrapper T>
   struct from<JSON, T>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto&& value, auto&&... args)
      {
         parse<JSON>::op<opt_true<Opts, T::opts_member>>(value.val, args...);
      }
   };

   template <is_opts_wrapper T>
   struct to<JSON, T>
   {
      template <auto Opts>
      GLZ_ALWAYS_INLINE static void op(auto&& value, is_context auto&& ctx, auto&&... args)
      {
         using Value = core_t<decltype(value.val)>;
         to<JSON, Value>::template op<opt_true<Opts, T::opts_member>>(value.val, ctx, args...);
      }
   };

   template <auto MemPtr>
   inline constexpr decltype(auto) quoted_impl() noexcept
   {
      return [](auto&& val) { return quoted_t<std::remove_reference_t<decltype(val.*MemPtr)>>{val.*MemPtr}; };
   }

   // Read a value as a string and unescape, to avoid the user having to parse twice
   template <auto MemPtr>
   constexpr auto quoted = quoted_impl<MemPtr>();
}
