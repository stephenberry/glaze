// Glaze Library
// For the license information refer to glaze.ixx
// glz:header path="glaze/eetf/opts.hpp"
// glz:header std=<cstdint>
export module glaze.eetf.opts;

import std;

import glaze.core.opts;

using std::uint8_t;
using std::uint32_t;

export namespace glz
{
   namespace eetf
   {

      // layout erlang term
      inline constexpr uint8_t map_layout = 0;
      inline constexpr uint8_t proplist_layout = 1;

      struct eetf_opts
      {
         uint32_t format = EETF;
         uint32_t internal{};
         uint8_t layout = map_layout;
         bool error_on_unknown_keys = true;
         bool shrink_to_fit = false;
         bool prettify = false;
         bool quoted_num = false; // treat numbers as quoted or array-like types as having quoted numbers
         bool string_as_number = false; // treats all types like std::string as numbers: read/write these quoted numbers
         bool unquoted = false; // write out string like values without quotes
         bool raw_string =
            false; // do not decode/encode escaped characters for strings (improves read/write performance)
         bool binary_as_base64 = false; // write ERL_BINARY_EXT as base64 string instead of a raw string
      };

   } // namespace eetf

   consteval bool check_binary_as_base64(auto&& Opts)
   {
      if constexpr (requires { Opts.binary_as_base64; }) {
         return Opts.binary_as_base64;
      }
      else {
         return false;
      }
   }

} // namespace glz
