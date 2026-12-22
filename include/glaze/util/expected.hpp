// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <concepts>
#include <expected>
#include <utility>
#include <version>

namespace glz
{
   template <class Expected, class Unexpected>
   using expected = std::expected<Expected, Unexpected>;

   template <class T>
   concept is_expected =
      std::same_as<std::remove_cvref_t<T>, expected<typename T::value_type, typename T::error_type> >;

#ifdef __clang__
   template <class Unexpected>
   struct unexpected : public std::unexpected<Unexpected>
   {
      using std::unexpected<Unexpected>::unexpected;
   };
   template <class Unexpected>
   unexpected(Unexpected) -> unexpected<Unexpected>;
#else
   // Name the standard template directly instead of aliasing it: VS2026's
   // IntelliSense parser (cpfe.dll) dies on alias-template CTAD for
   // std::unexpected (Microsoft DevCommunity t/11179578). A using-declaration
   // is not an alias and keeps the same type identity.
   using std::unexpected;
#endif
}