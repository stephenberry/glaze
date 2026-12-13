// Glaze Library
// For the license information refer to glaze.ixx
// glz:header path="glaze/eetf/defs.hpp"
// glz:header std=<concepts>
export module glaze.eetf.defs;

import std;

import glaze.core.common;
import glaze.eetf.types;

export namespace glz
{
   inline constexpr int eetf_magic_version = 131;

   template <class T>
   concept atom_t = string_t<T> && std::same_as<typename T::tag, eetf::tag_atom>;
} // namespace glz
