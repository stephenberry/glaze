// Glaze Library
// For the license information refer to glaze.ixx

import std;

import glaze.eetf;

#include "custom_common.hpp"

// EETF has no std::optional or std::variant support for any field, custom or not.
static const auto registered = custom_formats::make_suite<glz::eetf::eetf_opts{}, false>("eetf");
