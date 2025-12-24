#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "cmp.hpp"
#include "tags.hpp"

namespace glz::eetf
{
   struct tag_atom
   {};

   struct tag_string
   {};

   template <typename Tag>
   struct tagged_string : std::string
   {
      using tag = Tag;

      auto operator<=>(const tagged_string& rhs) const = default;
   };

   using atom = tagged_string<tag_atom>;
   constexpr atom operator""_atom(const char* str, std::size_t sz)
   {
      // TODO check if valid atom
      return atom(std::string(str, sz));
   }

   template <typename Tag>
   [[nodiscard]] constexpr bool is_atom(const Tag& tag) noexcept
   {
         return cmp::is<in, eetf_tags::ATOM, eetf_tags::SMALL_ATOM, eetf_tags::ATOM_UTF8, eetf_tags::SMALL_ATOM_UTF8>(
            tag);
   }

   template <typename Tag>
   [[nodiscard]] constexpr bool is_integer(const Tag& tag) noexcept
   {
         return cmp::is<in, eetf_tags::INTEGER, eetf_tags::SMALL_INTEGER, eetf_tags::SMALL_BIG, eetf_tags::LARGE_BIG>(
            tag);
   }

   template <typename Tag>
   [[nodiscard]] constexpr bool is_floating_point(const Tag& tag) noexcept
   {
         return cmp::is<in, eetf_tags::FLOAT, eetf_tags::FLOAT_NEW>(tag);
   }

   template <typename Tag>
   [[nodiscard]] constexpr bool is_string(const Tag& tag) noexcept
   {
         return cmp::is<in, eetf_tags::STRING, eetf_tags::NIL>(tag);
   }

   template <typename Tag>
   [[nodiscard]] constexpr bool is_tuple(const Tag& tag) noexcept
   {
         return cmp::is<in, eetf_tags::SMALL_TUPLE, eetf_tags::LARGE_TUPLE>(tag);
   }

   template <typename Tag>
   [[nodiscard]] constexpr bool is_list(const Tag& tag) noexcept
   {
         return cmp::is<in, eetf_tags::LIST, eetf_tags::STRING, eetf_tags::NIL>(tag);
   }

   template <typename Tag>
   [[nodiscard]] constexpr bool is_map(const Tag& tag) noexcept
   {
         return cmp::is<in, eetf_tags::MAP>(tag);
   }

   template <typename Tag>
   [[nodiscard]] constexpr bool is_binary(const Tag& tag) noexcept
   {
         return cmp::is<in, eetf_tags::BINARY>(tag);
   }

} // namespace glz::eetf
