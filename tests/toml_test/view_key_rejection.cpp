// Glaze Library
// For the license information refer to glaze.hpp

// This file must FAIL to compile. The TOML reader decodes every key into a temporary string, so a map
// that stores a std::string_view of it would be left holding dangling keys after a successful read.

#include <map>
#include <string>
#include <string_view>

#include "glaze/toml.hpp"

int main()
{
   std::map<std::string_view, int> value{};
   return bool(glz::read_toml(value, std::string{"key = 1"}));
}
