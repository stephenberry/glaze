// Glaze Library
// For the license information refer to glaze.hpp

// This program must NOT compile: glz::meta with two identical keys used to produce
// {"same":1,"same":2}. The duplicate is rejected with a static_assert naming the problem.

#include "glaze/glaze.hpp"

struct duplicate_keys
{
   int a{};
   int b{};
};

template <>
struct glz::meta<duplicate_keys>
{
   using T = duplicate_keys;
   static constexpr auto value = glz::object("same", &T::a, "same", &T::b);
};

int main()
{
   // Reading instantiates the key hash table, which is where the duplicate is checked.
   duplicate_keys value{};
   (void)glz::read_json(value, R"({"same":1})");
}
