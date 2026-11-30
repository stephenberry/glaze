// EXPECT: one of this object's members has no reader for this format
// TRACE: unsupported_reader<Inner, 3, 1
// TRACE: {"o"}
//
// A tagged variant's object alternative is read through `read_object_body`, not through
// `from<JSONB, Inner>::op`, so only the check in the variant reader covers this route. Both
// alternatives are reflected on purpose: with a scalar alternative present, `read_deduced`'s
// `std::visit` also instantiates `from<JSONB, Inner>::op`, whose own member check produces the same
// message and would hide a missing check in the variant reader.
#include "shapes.hpp"

#include <array>
#include <glaze/jsonb.hpp>
#include <string>
#include <string_view>
#include <variant>

struct TaggedGood
{
   int a{};
   std::string s{};
};

using tagged = std::variant<Inner, TaggedGood>;

template <>
struct glz::meta<tagged>
{
   static constexpr std::string_view tag = "kind";
   static constexpr std::array<std::string_view, 2> ids{"inner", "good"};
};

int main()
{
   tagged v{Inner{}};
   std::vector<std::byte> b;
   (void)glz::read_jsonb(v, b);
}
