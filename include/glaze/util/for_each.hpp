// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <tuple>
#include <utility>

#include "glaze/util/inline.hpp"

// We do not mark these functions noexcept so that it can be used in exception contexts
// Furthermore, adding noexcept can increase assembly size because exceptions need to cause termination

namespace glz
{
   // There is no benefit to perfectly forward the lambda (in the internal lambda) because it is immediately invoked
   // It actually removes an assembly instruction on GCC and Clang to pass by reference with O0
   // With O0 GCC and Clang produce better assembly using the templated I approach rather than
   // the approach that passes std::integral_constant

   // clang rejects a fold expression with more than 256 arguments, so ranges above that are
   // split recursively. A 300-value enum expands to 300 indices.
   template <size_t Begin, size_t End>
   inline constexpr void for_each_range(auto&& lambda)
   {
      constexpr size_t count = End - Begin;
      if constexpr (count <= 128) {
         [&]<size_t... I>(std::index_sequence<I...>) {
            (void)(lambda.template operator()<Begin + I>(), ...);
         }(std::make_index_sequence<count>{});
      }
      else {
         constexpr size_t middle = Begin + count / 2;
         for_each_range<Begin, middle>(lambda);
         for_each_range<middle, End>(lambda);
      }
   }

   // Compile time iterate over I indices
   template <size_t N>
   inline constexpr void for_each(auto&& lambda)
   {
      if constexpr (N > 0) {
         // Explicit sizes for small N to help the compiler and make debugging easier
         // These generate less assembly with O0, but make no difference for higher optimization
         if constexpr (N == 1) {
            lambda.template operator()<0>();
         }
         else if constexpr (N == 2) {
            lambda.template operator()<0>();
            lambda.template operator()<1>();
         }
         else if constexpr (N == 3) {
            lambda.template operator()<0>();
            lambda.template operator()<1>();
            lambda.template operator()<2>();
         }
         else if constexpr (N == 4) {
            lambda.template operator()<0>();
            lambda.template operator()<1>();
            lambda.template operator()<2>();
            lambda.template operator()<3>();
         }
         else {
            for_each_range<0, N>(lambda);
         }
      }
   }

   // Runtime short circuiting if function returns true, return false to continue evaluation
   template <size_t Begin, size_t End>
   inline constexpr bool for_each_short_circuit_range(auto&& lambda)
   {
      constexpr size_t count = End - Begin;
      if constexpr (count <= 128) {
         return [&]<size_t... I>(std::index_sequence<I...>) {
            return (lambda.template operator()<Begin + I>() || ...);
         }(std::make_index_sequence<count>{});
      }
      else {
         constexpr size_t middle = Begin + count / 2;
         if (for_each_short_circuit_range<Begin, middle>(lambda)) {
            return true;
         }
         return for_each_short_circuit_range<middle, End>(lambda);
      }
   }

   template <size_t N>
   constexpr void for_each_short_circuit(auto&& lambda)
   {
      if constexpr (N > 0) {
         (void)for_each_short_circuit_range<0, N>(lambda);
      }
   }

   template <size_t Begin, size_t End, class Func, class Tuple>
   constexpr void for_each_apply_range(Func&& f, Tuple&& t)
   {
      constexpr size_t count = End - Begin;
      if constexpr (count <= 128) {
         [&]<size_t... I>(std::index_sequence<I...>) { (f(std::get<Begin + I>(t)), ...); }(
            std::make_index_sequence<count>{});
      }
      else {
         constexpr size_t middle = Begin + count / 2;
         for_each_apply_range<Begin, middle>(f, t);
         for_each_apply_range<middle, End>(f, t);
      }
   }

   template <class Func, class Tuple>
   constexpr void for_each_apply(Func&& f, Tuple&& t)
   {
      constexpr size_t N = std::tuple_size_v<std::decay_t<Tuple>>;
      for_each_apply_range<0, N>(f, t);
   }

   template <size_t I, class Lambda>
   constexpr auto make_jump_function()
   {
      return +[](Lambda& l) { l.template operator()<I>(); };
   }

   // Important: index must be less than N. No check is made in release builds: the dispatch assumes an
   // in-range index, so an out-of-range one is undefined behavior. Callers passing an index derived from
   // input must validate it first. Debug builds assert it.
   template <size_t N>
   inline constexpr void visit(auto&& lambda, const size_t index)
   {
      if constexpr (N > 0) {
         assert(index < N && "glz::visit index out of range");
         // Explicit sizes for small N to help the compiler and make debugging easier
         if constexpr (N == 1) {
            (void)index;
            (void)(lambda.template operator()<0>());
         }
         else if constexpr (N == 2) {
            switch (index) {
            case 0:
               lambda.template operator()<0>();
               break;
            case 1:
               lambda.template operator()<1>();
               break;
            default:
               std::unreachable();
            }
         }
         else if constexpr (N == 3) {
            switch (index) {
            case 0:
               lambda.template operator()<0>();
               break;
            case 1:
               lambda.template operator()<1>();
               break;
            case 2:
               lambda.template operator()<2>();
               break;
            default:
               std::unreachable();
            }
         }
         else if constexpr (N == 4) {
            switch (index) {
            case 0:
               lambda.template operator()<0>();
               break;
            case 1:
               lambda.template operator()<1>();
               break;
            case 2:
               lambda.template operator()<2>();
               break;
            case 3:
               lambda.template operator()<3>();
               break;
            default:
               std::unreachable();
            }
         }
         else if constexpr (N == 5) {
            switch (index) {
            case 0:
               lambda.template operator()<0>();
               break;
            case 1:
               lambda.template operator()<1>();
               break;
            case 2:
               lambda.template operator()<2>();
               break;
            case 3:
               lambda.template operator()<3>();
               break;
            case 4:
               lambda.template operator()<4>();
               break;
            default:
               std::unreachable();
            }
         }
         else if constexpr (N == 6) {
            switch (index) {
            case 0:
               lambda.template operator()<0>();
               break;
            case 1:
               lambda.template operator()<1>();
               break;
            case 2:
               lambda.template operator()<2>();
               break;
            case 3:
               lambda.template operator()<3>();
               break;
            case 4:
               lambda.template operator()<4>();
               break;
            case 5:
               lambda.template operator()<5>();
               break;
            default:
               std::unreachable();
            }
         }
         else if constexpr (N == 7) {
            switch (index) {
            case 0:
               lambda.template operator()<0>();
               break;
            case 1:
               lambda.template operator()<1>();
               break;
            case 2:
               lambda.template operator()<2>();
               break;
            case 3:
               lambda.template operator()<3>();
               break;
            case 4:
               lambda.template operator()<4>();
               break;
            case 5:
               lambda.template operator()<5>();
               break;
            case 6:
               lambda.template operator()<6>();
               break;
            default:
               std::unreachable();
            }
         }
         else if constexpr (N == 8) {
            switch (index) {
            case 0:
               lambda.template operator()<0>();
               break;
            case 1:
               lambda.template operator()<1>();
               break;
            case 2:
               lambda.template operator()<2>();
               break;
            case 3:
               lambda.template operator()<3>();
               break;
            case 4:
               lambda.template operator()<4>();
               break;
            case 5:
               lambda.template operator()<5>();
               break;
            case 6:
               lambda.template operator()<6>();
               break;
            case 7:
               lambda.template operator()<7>();
               break;
            default:
               std::unreachable();
            }
         }
         else if constexpr (N == 9) {
            switch (index) {
            case 0:
               lambda.template operator()<0>();
               break;
            case 1:
               lambda.template operator()<1>();
               break;
            case 2:
               lambda.template operator()<2>();
               break;
            case 3:
               lambda.template operator()<3>();
               break;
            case 4:
               lambda.template operator()<4>();
               break;
            case 5:
               lambda.template operator()<5>();
               break;
            case 6:
               lambda.template operator()<6>();
               break;
            case 7:
               lambda.template operator()<7>();
               break;
            case 8:
               lambda.template operator()<8>();
               break;
            default:
               std::unreachable();
            }
         }
         else if constexpr (N == 10) {
            switch (index) {
            case 0:
               lambda.template operator()<0>();
               break;
            case 1:
               lambda.template operator()<1>();
               break;
            case 2:
               lambda.template operator()<2>();
               break;
            case 3:
               lambda.template operator()<3>();
               break;
            case 4:
               lambda.template operator()<4>();
               break;
            case 5:
               lambda.template operator()<5>();
               break;
            case 6:
               lambda.template operator()<6>();
               break;
            case 7:
               lambda.template operator()<7>();
               break;
            case 8:
               lambda.template operator()<8>();
               break;
            case 9:
               lambda.template operator()<9>();
               break;
            default:
               std::unreachable();
            }
         }
         else {
#ifdef _MSC_VER
            using Lambda = std::decay_t<decltype(lambda)>;
            static const auto jump_table = []<size_t... I>(std::index_sequence<I...>) {
               return std::array{make_jump_function<I, Lambda>()...};
            }(std::make_index_sequence<N>{});
#else
            static constexpr auto jump_table = []<size_t... I>(std::index_sequence<I...>) {
               return std::array{+[](std::decay_t<decltype(lambda)>& l) { l.template operator()<I>(); }...};
            }(std::make_index_sequence<N>{});
#endif

#if defined(__clang__)
            [[assume(index < N)]];
#endif
            jump_table[index](lambda);

            // This code runs significantly slower on Clang
            // Simple tests with assembly show that this should be faster,
            // but full Glaze assembly need to be looked into
            /*[&, index]<size_t... I>(std::index_sequence<I...>) {
               (void)((index == I ? lambda.template operator()<I>() : void()), ...);
            }(std::make_index_sequence<N>{});*/
         }
      }
   }
}
