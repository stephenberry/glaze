#pragma once

#include <deque>
#include <string>
#include <variant>

#include "glaze/core/common.hpp"
#include "glaze/csv.hpp" // TODO: split out recorder specializations so this isn't necessary
#include "glaze/json.hpp" // TODO: split out recorder specializations so this isn't necessary
#include "glaze/util/string_literal.hpp"
#include "glaze/util/type_traits.hpp"
#include "glaze/util/variant.hpp"

namespace glz
{
   namespace detail
   {
      template <class Data>
      struct recorder_assigner
      {
         Data& data;
         sv name{};

         template <class T>
         void operator=(T& ref)
         {
            using container_type = std::decay_t<decltype(data[0].second.first)>;
            data.emplace_back(
               std::make_pair(name, std::make_pair(container_type{std::deque<std::decay_t<T>>{}}, &ref)));
         }
      };
   }

   /// <summary>
   /// recorder for saving state over the course of a run
   /// deques are used to avoid reallocation for large amounts of data as the recording length is typically unknown
   /// </summary>
   template <class... Ts>
   struct recorder
   {
      static constexpr auto glaze_reflect = false;

      using container_type = std::variant<std::deque<Ts>...>;

      std::deque<std::pair<std::string, std::pair<container_type, const void*>>> data;

      auto operator[](const sv name) { return detail::recorder_assigner<decltype(data)>{data, name}; }

      void update()
      {
         for (auto& [name, value] : data) {
            auto* ptr = value.second;
            std::visit(
               [&](auto&& container) {
                  using ContainerType = std::decay_t<decltype(container)>;
                  using T = typename ContainerType::value_type;

                  container.emplace_back(*static_cast<const T*>(ptr));
               },
               value.first);
         }
      }
   };

   template <class T>
   concept is_recorder = is_specialization_v<T, recorder>;

   template <is_recorder T>
   struct to<JSON, T>
   {
      template <auto Opts, class B>
      static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix)
      {
         if (!detail::emit_object_open<Opts>(ctx, b, ix)) [[unlikely]] {
            return;
         }

         const size_t n = value.data.size();
         for (size_t i = 0; i < n; ++i) {
            auto& [name, v] = value.data[i];
            serialize<JSON>::op<Opts>(name, ctx, b, ix); // write name as key
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }

            if (!detail::emit_text(ctx, Opts.prettify ? ": " : ":", b, ix)) [[unlikely]] {
               return;
            }

            serialize<JSON>::op<Opts>(v.first, ctx, b, ix); // write deque
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            if (i < n - 1) {
               if (!detail::emit_char(ctx, ',', b, ix)) [[unlikely]] {
                  return;
               }
            }

            if constexpr (Opts.prettify) {
               if (!detail::emit_newline_indent<Opts>(ctx, b, ix)) [[unlikely]] {
                  return;
               }
            }
         }

         std::ignore = detail::emit_object_close<Opts>(ctx, b, ix);
      }
   };

   template <is_recorder T>
   struct from<JSON, T>
   {
      template <auto Options>
      static void op(auto&& value, is_context auto&& ctx, auto&& it, auto end)
      {
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         constexpr auto Opts = opening_handled_off<ws_handled_off<Options>()>();

         if constexpr (!check_opening_handled(Options)) {
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
            if (match_invalid_end<'{', Opts>(ctx, it, end)) {
               return;
            }
         }

         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }

         // we read into available containers, we do not initialize here
         const size_t n = value.data.size();
         for (size_t i = 0; i < n; ++i) {
            if (*it == '}') [[unlikely]] {
               ctx.error = error_code::expected_brace;
            }

            // find the string, escape characters are not supported for recorders
            if (skip_ws<Opts>(ctx, it, end)) {
               return;
            }
            const auto name = parse_key(ctx, it, end);

            auto& [str, v] = value.data[i];
            if (name != str) {
               ctx.error = error_code::name_mismatch; // Recorder read of name does not match initialized state
               return;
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

            std::visit([&](auto&& deq) { parse<JSON>::op<Opts>(deq, ctx, it, end); }, v.first);

            if (i < n - 1) {
               if (skip_ws<Opts>(ctx, it, end)) {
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

         if (skip_ws<Opts>(ctx, it, end)) {
            return;
         }
         match<'}'>(ctx, it);
      }
   };

   template <is_recorder T>
   struct to<CSV, T>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& b, auto& ix)
      {
         if constexpr (Opts.layout == rowwise) {
            const size_t n = value.data.size();
            for (size_t i = 0; i < n; ++i) {
               auto& [name, v] = value.data[i];
               if (!detail::emit_text(ctx, name, b, ix) || !detail::emit_char(ctx, ',', b, ix)) [[unlikely]] {
                  return;
               }

               std::visit(
                  [&](auto& x) {
                     serialize<CSV>::op<Opts>(x, ctx, b, ix); // write deque
                  },
                  v.first);
               if (bool(ctx.error)) [[unlikely]] {
                  return;
               }

               if (i < n - 1) {
                  if (!detail::emit_char(ctx, '\n', b, ix)) [[unlikely]] {
                     return;
                  }
               }
            }
         }
         else {
            // dump titles
            const auto n = value.data.size();
            size_t i = 0;
            for (auto& [name, data] : value.data) {
               if (!detail::emit_text(ctx, name, b, ix)) [[unlikely]] {
                  return;
               }
               ++i;
               if (i < n) {
                  if (!detail::emit_char(ctx, ',', b, ix)) [[unlikely]] {
                     return;
                  }
               }
            }

            if (!detail::emit_char(ctx, '\n', b, ix)) [[unlikely]] {
               return;
            }

            size_t row = 0;
            bool end = false;
            while (true) {
               i = 0;
               for (auto& [name, data] : value.data) {
                  bool breakout = false;
                  std::visit(
                     [&](auto& v) {
                        if (row >= v.size()) {
                           end = true;
                           breakout = true;
                           return;
                        }
                        serialize<CSV>::op<Opts>(v[row], ctx, b, ix); // write deque
                     },
                     data.first);
                  if (bool(ctx.error)) [[unlikely]] {
                     return;
                  }

                  if (breakout) {
                     break;
                  }

                  ++i;
                  if (i < n) {
                     if (!detail::emit_char(ctx, ',', b, ix)) [[unlikely]] {
                        return;
                     }
                  }
               }

               if (end) {
                  break;
               }

               if (!detail::emit_char(ctx, '\n', b, ix)) [[unlikely]] {
                  return;
               }

               ++row;
            }
         }
      }
   };
}
