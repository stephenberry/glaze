#pragma once

#include <glaze/core/opts.hpp>

namespace glz::toml
{

   enum struct opts_internal : uint32_t {
      none = 0,
      internal_struct = 1 << 0, // Currently in an inner struct
      value_position = 1 << 1, // Reading the value of a key, where a table can only be an inline table `{...}`
   };

   struct toml_opts
   {
      uint32_t format = TOML;
      bool error_on_unknown_keys{true};

      uint32_t internal{}; // default to 0
   };

   consteval bool check_is_internal(auto&& o) { return o.internal & uint32_t(opts_internal::internal_struct); }

   consteval bool check_is_value_position(auto&& o) { return o.internal & uint32_t(opts_internal::value_position); }

   template <auto Opts>
   constexpr auto is_internal_on()
   {
      auto ret = Opts;
      ret.internal |= uint32_t(opts_internal::internal_struct);
      return ret;
   }

   // For the value of a key. Everything nested in a value is a value too, so this is never turned off again.
   template <auto Opts>
   constexpr auto value_position_on()
   {
      auto ret = is_internal_on<Opts>();
      ret.internal |= uint32_t(opts_internal::value_position);
      return ret;
   }

} // namespace glz::toml
