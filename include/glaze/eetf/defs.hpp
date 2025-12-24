#pragma once

#include <glaze/core/common.hpp>

#include "types.hpp"

namespace glz
{
   // This is magic number not exposed in erlang sources.
   // If this will be changed in future - need to not forget to change it here.
   inline constexpr int eetf_magic_version = 131;

   inline constexpr auto max_atom_len = 256u;
   inline constexpr auto max_utf8_atom_len = 255u * 4 + 1;

   template <class T>
   concept atom_t = string_t<T> && std::same_as<typename T::tag, eetf::tag_atom>;
} // namespace glz
