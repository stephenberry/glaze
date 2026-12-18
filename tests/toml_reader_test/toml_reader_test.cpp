// Reader-resolution tests for TOML: which members a document assigned, which array element a
// sub-table belongs to, and which variant alternative an inline table is.
//
// These live outside toml_test.cpp deliberately. That translation unit is already large enough
// that GCC compiles it near its memory ceiling, and the ambiguous-nest case below instantiates a
// reader per level of a 24-deep variant nest. Kept together they push cc1plus into an OOM.

#include <chrono>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "glaze/toml.hpp"
#include "glaze/util/dump.hpp"
#include "speculation_guard.hpp"
#include "ut/ut.hpp"

using namespace ut;

// A struct assembled from more than one place in the document -- see issue #2832
namespace missing_keys
{
   struct tls
   {
      bool enabled{};
      std::string cert{};
   };

   struct server
   {
      std::string host{};
      int port{};
      tls secure{};
   };

   struct other
   {
      int k{};
   };

   struct document
   {
      server srv{};
      other misc{};
   };

   struct item
   {
      std::string name{};
      int qty{};
   };

   struct inventory
   {
      std::vector<item> items{};
   };

   struct optionals
   {
      std::string a{};
      std::optional<std::string> b{};
   };

   struct with_pointer
   {
      std::string a{};
      std::unique_ptr<tls> t{};
   };
}

suite error_on_missing_keys_tests = [] {
   using namespace missing_keys;

   static constexpr glz::opts strict{.format = glz::TOML, .error_on_missing_keys = true};

   "top level missing key"_test = [] {
      const std::string toml = "host = \"localhost\"\nport = 1883\n";
      server value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "secure") << ec.custom_error_message;
   };

   "top level complete"_test = [] {
      const std::string toml = "host = \"localhost\"\nport = 1883\nsecure = { enabled = true, cert = \"c\" }\n";
      server value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
   };

   "option off leaves missing keys alone"_test = [] {
      const std::string toml = "host = \"localhost\"\nport = 1883\n";
      server value{};
      const auto ec = glz::read<glz::opts{.format = glz::TOML}>(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
   };

   "a table completed by a later section"_test = [] {
      // The key is only settled once the whole document has been read: [srv] is missing "secure"
      // where its body ends, and an unrelated table sits between it and the section that supplies it.
      const std::string toml = R"(
[srv]
host = "h"
port = 1

[misc]
k = 2

[srv.secure]
enabled = true
cert = "c"
)";
      document value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.srv.secure.cert == "c");
   };

   "a table left incomplete by a later section"_test = [] {
      const std::string toml = R"(
[srv]
host = "h"
port = 1

[misc]
k = 2

[srv.secure]
enabled = true
)";
      document value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "cert") << ec.custom_error_message;
   };

   "a table never named at all"_test = [] {
      const std::string toml = "[srv]\nhost = \"h\"\nport = 1\n\n[misc]\nk = 2\n";
      document value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "secure") << ec.custom_error_message;
   };

   "dotted keys reaching into a table"_test = [] {
      const std::string toml =
         "srv.host = \"h\"\nsrv.port = 1\nsrv.secure.enabled = true\nsrv.secure.cert = \"c\"\nmisc.k = 2\n";
      document value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
   };

   "dotted keys leaving a table incomplete"_test = [] {
      const std::string toml = "srv.host = \"h\"\nsrv.port = 1\nsrv.secure.enabled = true\nmisc.k = 2\n";
      document value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "cert") << ec.custom_error_message;
   };

   "incomplete inline table"_test = [] {
      const std::string toml = "host = \"h\"\nport = 1\nsecure = { enabled = true }\n";
      server value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "cert") << ec.custom_error_message;
   };

   "empty inline table"_test = [] {
      const std::string toml = "host = \"h\"\nport = 1\nsecure = {}\n";
      server value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "enabled") << ec.custom_error_message;
   };

   "every element of an array of tables is checked"_test = [] {
      const std::string toml = "[[items]]\nname = \"a\"\nqty = 1\n\n[[items]]\nname = \"b\"\nqty = 2\n";
      inventory value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.items.size() == 2);
   };

   "an incomplete element of an array of tables"_test = [] {
      const std::string toml = "[[items]]\nname = \"a\"\n\n[[items]]\nname = \"b\"\nqty = 2\n";
      inventory value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "qty") << ec.custom_error_message;
   };

   "nullable members are not required"_test = [] {
      const std::string toml = "a = \"x\"\n";
      optionals value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
   };

   "nullable members are required when null members are written"_test = [] {
      const std::string toml = "a = \"x\"\n";
      optionals value{};
      static constexpr glz::opts opts{.format = glz::TOML, .skip_null_members = false, .error_on_missing_keys = true};
      const auto ec = glz::read<opts>(value, toml);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "b") << ec.custom_error_message;
   };

   "a nullable member that the document does provide is still checked"_test = [] {
      const std::string toml = "a = \"x\"\n\n[t]\nenabled = true\n";
      with_pointer value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "cert") << ec.custom_error_message;
   };

   "unknown keys and missing keys together"_test = [] {
      const std::string toml = "host = \"h\"\nport = 1\nstray = 5\n";
      server value{};
      static constexpr glz::opts opts{
         .format = glz::TOML, .error_on_unknown_keys = false, .error_on_missing_keys = true};
      const auto ec = glz::read<opts>(value, toml);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "secure") << ec.custom_error_message;
   };
};

// Sub-tables of an array of tables: [array.sub] names the last element [[array]] defined
namespace array_subtables
{
   struct tls
   {
      bool enabled{};
      std::string cert{};
   };

   struct limits
   {
      int max{};
   };

   struct entry
   {
      std::string name{};
      tls secure{};
   };

   struct entry_with_two
   {
      std::string name{};
      tls secure{};
      limits caps{};
   };

   struct nested_entry
   {
      std::string name{};
      std::vector<limits> caps{};
   };

   struct inventory
   {
      std::vector<entry> items{};
   };

   struct inventory_two
   {
      std::vector<entry_with_two> items{};
   };

   struct inventory_nested
   {
      std::vector<nested_entry> items{};
   };

   struct optional_inventory
   {
      std::optional<std::vector<entry>> items{};
   };
}

suite array_of_tables_subtable_tests = [] {
   using namespace array_subtables;

   "a sub-table fills the element it follows"_test = [] {
      const std::string toml = R"(
[[items]]
name = "a"

[items.secure]
enabled = true
cert = "c"
)";
      inventory value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.items.size() == 1);
      expect(value.items[0].name == "a");
      expect(value.items[0].secure.enabled);
      expect(value.items[0].secure.cert == "c");
   };

   "a sub-table always names the latest element"_test = [] {
      const std::string toml = R"(
[[items]]
name = "a"

[items.secure]
cert = "first"

[[items]]
name = "b"

[items.secure]
cert = "second"
)";
      inventory value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.items.size() == 2);
      expect(value.items[0].secure.cert == "first");
      expect(value.items[1].secure.cert == "second");
   };

   "two sub-tables on one element"_test = [] {
      const std::string toml = R"(
[[items]]
name = "a"

[items.secure]
cert = "c"

[items.caps]
max = 7
)";
      inventory_two value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.items.size() == 1);
      expect(value.items[0].secure.cert == "c");
      expect(value.items[0].caps.max == 7);
   };

   "an array of tables inside an element"_test = [] {
      const std::string toml = R"(
[[items]]
name = "a"

[[items.caps]]
max = 1

[[items.caps]]
max = 2
)";
      inventory_nested value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.items.size() == 1);
      expect(value.items[0].caps.size() == 2);
      expect(value.items[0].caps[0].max == 1);
      expect(value.items[0].caps[1].max == 2);
   };

   "a sub-table through a nullable array"_test = [] {
      const std::string toml = "[[items]]\nname = \"a\"\n\n[items.secure]\ncert = \"c\"\n";
      optional_inventory value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.items.has_value());
      expect(value.items->size() == 1);
      expect((*value.items)[0].secure.cert == "c");
   };

   "a nullable array is tracked the same as a plain one"_test = [] {
      // resolve_array_of_tables unwraps the member before classifying it and resolve_nested does
      // not, so "[[items]]" and "[items.secure]" once disagreed about whether the same
      // optional<vector<T>> was being tracked: a complete document was rejected, and one missing
      // "name" was accepted.
      static constexpr glz::opts strict{.format = glz::TOML, .error_on_missing_keys = true};
      const std::string complete = "[[items]]\nname = \"a\"\n\n[items.secure]\nenabled = true\ncert = \"c\"\n";
      const std::string no_name = "[[items]]\n\n[items.secure]\nenabled = true\ncert = \"c\"\n";

      optional_inventory value{};
      expect(!glz::read<strict>(value, complete)) << complete;
      expect(value.items.has_value());
      expect((*value.items)[0].secure.cert == "c");

      optional_inventory partial{};
      const auto ec = glz::read<strict>(partial, no_name);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "name") << ec.custom_error_message;

      inventory plain{};
      const auto plain_ec = glz::read<strict>(plain, no_name);
      expect(plain_ec.ec == ec.ec);
      expect(plain_ec.custom_error_message == ec.custom_error_message);
   };

   "a sub-table with no element to belong to is rejected"_test = [] {
      // "[items.secure]" without a preceding "[[items]]" is not a document TOML can produce.
      // Opening an element for it would accept the malformed input and hide a missing "name".
      const std::string toml = "[items.secure]\nenabled = true\ncert = \"c\"\n";
      inventory value{};
      expect(glz::read_toml(value, toml).ec == glz::error_code::syntax_error);
      expect(value.items.empty());
   };

   "a dotted key cannot address an array of tables"_test = [] {
      const std::string toml = "items.name = \"a\"\n";
      inventory value{};
      expect(glz::read_toml(value, toml).ec == glz::error_code::syntax_error);
      expect(value.items.empty());
   };

   "a sub-table counts toward required keys"_test = [] {
      static constexpr glz::opts strict{.format = glz::TOML, .error_on_missing_keys = true};
      const std::string complete = "[[items]]\nname = \"a\"\n\n[items.secure]\nenabled = true\ncert = \"c\"\n";
      inventory value{};
      expect(!glz::read<strict>(value, complete)) << complete;

      const std::string incomplete = "[[items]]\nname = \"a\"\n\n[items.secure]\nenabled = true\n";
      inventory partial{};
      const auto ec = glz::read<strict>(partial, incomplete);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "cert") << ec.custom_error_message;
   };
};

// A variant with more than one object alternative is resolved by trying them
namespace variant_alternatives
{
   struct point
   {
      int x{};
      int y{};
   };

   struct pair
   {
      std::string a{};
      int b{};
   };

   struct trio
   {
      int p{};
      int q{};
      int r{};
   };

   struct holder
   {
      std::string name{};
      std::variant<point, pair, trio> v{};
   };

   struct inner
   {
      int k{};
   };

   struct outer
   {
      inner in{};
      int z{};
   };

   struct alt_outer
   {
      std::string s{};
   };

   struct nested_holder
   {
      std::variant<outer, alt_outer> v{};
   };

   // Shares outer's nested "in" table so that the deduced alternative descends into it, and back
   // out of it, before reaching the key that does not fit.
   struct alt_nested
   {
      inner in{};
      std::string w{};
   };

   struct rewind_holder
   {
      std::variant<outer, alt_nested> v{};
   };
}

suite variant_object_alternative_tests = [] {
   using namespace variant_alternatives;

   "the structurally deduced alternative is kept when it parses"_test = [] {
      const std::string toml = "name = \"n\"\nv = { x = 1, y = 2 }\n";
      holder value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.v.index() == 0);
      expect(std::get<0>(value.v).x == 1);
      expect(std::get<0>(value.v).y == 2);
   };

   "a later alternative is tried when the first does not fit"_test = [] {
      const std::string toml = "name = \"n\"\nv = { a = \"s\", b = 2 }\n";
      holder value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.v.index() == 1);
      expect(std::get<1>(value.v).a == "s");
      expect(std::get<1>(value.v).b == 2);
   };

   "every remaining alternative is tried"_test = [] {
      const std::string toml = "name = \"n\"\nv = { p = 1, q = 2, r = 3 }\n";
      holder value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.v.index() == 2);
      expect(std::get<2>(value.v).r == 3);
   };

   "an alternative whose members are objects"_test = [] {
      const std::string toml = "v = { in = { k = 5 }, z = 9 }\n";
      nested_holder value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.v.index() == 0);
      expect(std::get<0>(value.v).in.k == 5);
      expect(std::get<0>(value.v).z == 9);
   };

   "retrying past an alternative whose members are objects"_test = [] {
      const std::string toml = "v = { s = \"str\" }\n";
      nested_holder value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.v.index() == 1);
      expect(std::get<1>(value.v).s == "str");
   };

   "a failed alternative that descended into a nested table rewinds cleanly"_test = [] {
      // "outer" is deduced and consumes "in = { k = 5 }" -- entering a nesting level and leaving it
      // again -- before failing on "w". Only ctx.error, the message and the iterator are reset
      // between attempts, so the retry is correct only because every level of the abandoned parse
      // was entered through an RAII depth_guard that restored ctx.depth on the way out. Were any
      // level to leak, the retry would start deeper than the first attempt did and the leak would
      // accumulate over the read.
      const std::string toml = "v = { in = { k = 5 }, w = \"s\" }\n";
      rewind_holder value{};
      glz::context ctx{};
      const auto ec = glz::read<glz::opts{.format = glz::TOML}>(value, toml, ctx);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.v.index() == 1);
      expect(std::get<1>(value.v).in.k == 5);
      expect(std::get<1>(value.v).w == "s");
      expect(ctx.depth == 0) << ctx.depth;
   };

   "when nothing fits, the deduced alternative's error is reported"_test = [] {
      const std::string toml = "name = \"n\"\nv = { zz = 1 }\n";
      holder value{};
      const auto ec = glz::read_toml(value, toml);
      expect(ec.ec == glz::error_code::unknown_key);
   };

   "required keys are not retried past"_test = [] {
      // missing_key is the caller's own strictness, not a sign that the alternative is wrong;
      // "pair" must not be substituted for a "point" that is merely incomplete.
      static constexpr glz::opts strict{.format = glz::TOML, .error_on_missing_keys = true};
      const std::string toml = "name = \"n\"\nv = { x = 1 }\n";
      holder value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "y") << ec.custom_error_message;
   };

   "retrying survives unknown keys being skipped"_test = [] {
      // With error_on_unknown_keys off, a wrong alternative fails with missing_key rather than
      // unknown_key, so treating missing_key as final would stop the retry before it started and
      // leave "pair" unreachable. JSON accepts this same input.
      static constexpr glz::opts opts{
         .format = glz::TOML, .error_on_unknown_keys = false, .error_on_missing_keys = true};
      const std::string toml = "name = \"n\"\nv = { a = \"s\", b = 2 }\n";
      holder value{};
      const auto ec = glz::read<opts>(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.v.index() == 1);
      expect(std::get<1>(value.v).b == 2);
   };

   "an incomplete alternative still reports its own strictness"_test = [] {
      // The retry above must not turn a merely incomplete "point" into a "pair": when nothing
      // fits, the deduced alternative's error is what comes back.
      static constexpr glz::opts opts{
         .format = glz::TOML, .error_on_unknown_keys = false, .error_on_missing_keys = true};
      const std::string toml = "name = \"n\"\nv = { x = 1 }\n";
      holder value{};
      const auto ec = glz::read<opts>(value, toml);
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "y") << ec.custom_error_message;
   };

   "retrying still happens under strict options"_test = [] {
      static constexpr glz::opts strict{.format = glz::TOML, .error_on_missing_keys = true};
      const std::string toml = "name = \"n\"\nv = { a = \"s\", b = 2 }\n";
      holder value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.v.index() == 1);
   };
};

// An ambiguous nest: every level reads as either alternative and the mismatch only shows at the
// bottom, so each retry re-parses the whole subtree below it. Recursive through a vector rather
// than through a template parameter, so depth costs runtime nesting instead of one instantiated
// reader per level -- the templated form cost 185MB of compile memory here, and these jobs build
// several heavy translation units at once on runners with no room to spare.
namespace ambiguous_nest
{
   struct node;

   // `child` deliberately has no `{}` initializer: an NSDMI is parsed in the class definition, so
   // `std::vector<node> child{}` would resolve list-initialization while `node` is still
   // incomplete, which newer libstdc++ rejects. The recursion is mutual, so `node` cannot be
   // completed first. Default construction is identical either way -- do not add the braces back.
   struct left
   {
      std::vector<node> child;
      int l{};
   };

   struct right
   {
      std::vector<node> child; // no `{}` -- see the note on `left` above
      int r{};
   };

   struct node
   {
      std::variant<left, right> v{};
   };

   // The depth of the nest that resolves. Unbounded retrying costs ~4x per two levels, so the one
   // that does not resolve is checked at depths below and past where the budget binds instead.
   inline constexpr size_t depth = 22;

   inline std::string nest(const std::string_view bottom, const size_t levels = depth)
   {
      std::string toml = "v = ";
      for (size_t i = 0; i < levels; ++i) toml += "{ child = [ { v = ";
      toml += bottom;
      for (size_t i = 0; i < levels; ++i) toml += " } ] }";
      return toml;
   }
}

suite variant_alternative_budget_tests = [] {
   "an ambiguous nest that resolves"_test = [] {
      const std::string toml = ambiguous_nest::nest("{ r = 1 }");
      ambiguous_nest::node value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
   };

   "an ambiguous nest that does not resolve is bounded"_test = [] {
      // Retrying every alternative at every level is 2^depth. The speculation budget stops it, and
      // a level that discovered the budget was spent only after running one more retry would still
      // parse its subtree twice per level -- so past the budget the cost must stop growing with
      // depth, not merely terminate. See speculation_guard.hpp for what is timed.
      glz_test::expect_bounded_by_speculation_budget(
         [](size_t levels) { return ambiguous_nest::nest("{ zzz = 1 }", levels); },
         [](const std::string& buffer, glz::context& ctx) {
            ambiguous_nest::node value{};
            return glz::read<glz::opts{.format = glz::TOML}>(value, buffer, ctx);
         },
         glz::error_code::unknown_key, 8, 20, 80);
   };
};

// An inline table's body is parsed by a loop that returns at '}'. Falling out of it any other way
// means the document ended mid-table, which used to be silently accepted.
namespace truncated_inline
{
   struct point
   {
      int x{};
      int y{};
   };

   struct holder
   {
      point v{};
   };
}

suite truncated_inline_table_tests = [] {
   using namespace truncated_inline;

   "an inline table with no closing brace is an error"_test = [] {
      for (const std::string toml : {"v = {", "v = {\n", "v = { x = 1", "v = { x = 1,", "v = { x = 1, y = 2"}) {
         holder value{};
         const auto ec = glz::read_toml(value, toml);
         expect(ec.ec == glz::error_code::unexpected_end) << toml;
      }
   };

   "truncation is reported as truncation, not as a missing key"_test = [] {
      // The required-key check belongs to the '}' path; reaching the end of the document instead
      // is a malformed document, and saying "missing key" of it would send the caller looking for
      // a key they did in fact write.
      static constexpr glz::opts strict{.format = glz::TOML, .error_on_missing_keys = true};
      const std::string toml = "v = { x = 1";
      holder value{};
      const auto ec = glz::read<strict>(value, toml);
      expect(ec.ec == glz::error_code::unexpected_end) << glz::format_error(ec, toml);
   };

   "a complete inline table still reads"_test = [] {
      const std::string toml = "v = { x = 1, y = 2 }\n";
      holder value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.v.x == 1);
      expect(value.v.y == 2);
   };

   "a trailing comma before the brace is still accepted"_test = [] {
      const std::string toml = "v = { x = 1, y = 2, }\n";
      holder value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.v.y == 2);
   };
};

// Regressions for #3170. The accepted values and the rejected forms were checked against a
// reference TOML parser, so these pin the grammar rather than whatever the reader happened to do.
namespace issue_3170
{
   struct float_doc
   {
      double x{};
   };

   struct text_doc
   {
      std::string x{};
   };

   struct leaf
   {
      int b{};
   };

   struct leaf_holder
   {
      leaf a{};
   };

   struct leaf_doc
   {
      leaf_holder x{};
   };

   struct deep_leaf
   {
      int c{};
   };

   struct deep_middle
   {
      deep_leaf b{};
   };

   struct deep_holder
   {
      deep_middle a{};
   };

   struct deep_doc
   {
      deep_holder x{};
   };

   struct map_holder
   {
      std::map<std::string, int> a{};
   };

   struct map_doc
   {
      map_holder x{};
   };

   struct required_leaf
   {
      int b{};
      int c{};
   };

   struct required_holder
   {
      required_leaf a{};
   };

   struct required_doc
   {
      required_holder x{};
   };
}

suite issue_3170_float_sign_tests = [] {
   using namespace issue_3170;

   "a leading plus is accepted on a float"_test = [] {
      for (const std::string toml : {"x = +1.5\n", "x = +1e3\n"}) {
         float_doc value{};
         const auto ec = glz::read_toml(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x > 0);
      }
   };

   "a leading plus is kept out of the underscore float parser"_test = [] {
      // from_chars is handed the token after the '+', and so must be the retry that removes the
      // underscores; otherwise the retry parses "+1_0.5" itself and fails on the sign.
      {
         const std::string toml = "x = +1_0.5\n";
         float_doc value{};
         const auto ec = glz::read_toml(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x == 10.5);
      }
      {
         const std::string toml = "x = +6.626e-3_4\n";
         float_doc value{};
         const auto ec = glz::read_toml(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x == 6.626e-34);
      }
   };

   "a leading plus is accepted on an infinite float"_test = [] {
      const std::string toml = "x = +inf\n";
      float_doc value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.x == std::numeric_limits<double>::infinity());
   };

   "a repeated sign is still rejected"_test = [] {
      const std::string toml = "x = ++1.5\n";
      float_doc value{};
      expect(glz::read_toml(value, toml));
   };

   "an underscore outside two digits is still rejected"_test = [] {
      const std::string toml = "x = +1-_5.0\n";
      float_doc value{};
      expect(glz::read_toml(value, toml));
   };
};

suite issue_3170_multiline_continuation_tests = [] {
   using namespace issue_3170;

   "a line-ending backslash trims whitespace on every following line"_test = [] {
      // The continuation consumes the newline and the leading whitespace of all the lines up to
      // the next non-whitespace character, not just the first one.
      const std::string toml = "x = \"\"\"a \\\n  \n   b\"\"\"\n";
      text_doc value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.x == "a b");
   };

   "a continuation trims blank lines, tabs and spaces together"_test = [] {
      const std::string toml = "x = \"\"\"a \\\n\t \n \t\n    b\"\"\"\n";
      text_doc value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.x == "a b");
   };

   "CRLF continuations fold the same way"_test = [] {
      const std::string toml = "x = \"\"\"a \\\r\n  \r\n  b\"\"\"\n";
      text_doc value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.x == "a b");
   };

   "whitespace up to the closing delimiter is trimmed"_test = [] {
      const std::string toml = "x = \"\"\"a \\\n   \"\"\"\n";
      text_doc value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.x == "a ");
   };

   "a backslash in a multiline literal string is not a continuation"_test = [] {
      // Literal strings have no escapes, so the backslash and the newline it precedes stay.
      const std::string toml = "x = '''a \\\n  b'''\n";
      text_doc value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.x == "a \\\n  b");
   };
};

suite issue_3170_closing_quote_run_tests = [] {
   using namespace issue_3170;

   "one or two quotes may sit against the closing delimiter"_test = [] {
      struct case_
      {
         const char* toml;
         const char* expected;
      };
      const case_ cases[] = {
         {"x = \"\"\"abc\"\"\"\"\n", "abc\""},
         {"x = \"\"\"abc\"\"\"\"\"\n", "abc\"\""},
         {"x = '''abc''''\n", "abc'"},
         {"x = '''abc'''''\n", "abc''"},
      };
      for (const auto& c : cases) {
         text_doc value{};
         const std::string toml = c.toml;
         const auto ec = glz::read_toml(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x == c.expected) << toml;
      }
   };

   "quotes elsewhere in the body are unchanged"_test = [] {
      {
         const std::string toml = "x = \"\"\"a\"b\"\"\"\n";
         text_doc value{};
         const auto ec = glz::read_toml(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x == "a\"b");
      }
      {
         const std::string toml = "x = \"\"\"a\"\"b\"\"\"\n";
         text_doc value{};
         const auto ec = glz::read_toml(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x == "a\"\"b");
      }
      {
         // Two quotes inside the body and two more against the closing delimiter.
         const std::string toml = "x = \"\"\"a\"\"b\"\"\"\"\"\n";
         text_doc value{};
         const auto ec = glz::read_toml(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x == "a\"\"b\"\"");
      }
   };

   "an empty body may be one or two quotes"_test = [] {
      {
         const std::string toml = "x = \"\"\"\"\"\"\"\n"; // seven quotes
         text_doc value{};
         const auto ec = glz::read_toml(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x == "\"");
      }
      {
         const std::string toml = "x = \"\"\"\"\"\"\"\"\n"; // eight quotes
         text_doc value{};
         const auto ec = glz::read_toml(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x == "\"\"");
      }
   };

   "three or more quotes in the body are rejected"_test = [] {
      for (const std::string toml :
           {"x = \"\"\"abc\"\"\"\"\"\"\n", "x = '''abc''''''\n", "x = \"\"\"\"\"\"\"\"\"\n"}) {
         text_doc value{};
         expect(glz::read_toml(value, toml)) << toml;
      }
   };
};

suite issue_3170_inline_table_dotted_key_tests = [] {
   using namespace issue_3170;

   "a dotted key fills a nested struct member"_test = [] {
      const std::string toml = "x = {a.b = 1}\n";
      leaf_doc value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.x.a.b == 1);
   };

   "a dotted key may reach several levels"_test = [] {
      const std::string toml = "x = {a.b.c = 1}\n";
      deep_doc value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.x.a.b.c == 1);
   };

   "dotted keys build a map member"_test = [] {
      const std::string toml = "x = {a.b = 1, a.c = 2}\n";
      map_doc value{};
      const auto ec = glz::read_toml(value, toml);
      expect(!ec) << glz::format_error(ec, toml);
      expect(value.x.a.size() == 2);
      expect(value.x.a["b"] == 1);
      expect(value.x.a["c"] == 2);
   };

   "a dotted key naming the same member twice is rejected"_test = [] {
      const std::string toml = "x = {a.b = 1, a.b = 2}\n";
      leaf_doc value{};
      expect(glz::read_toml(value, toml));
   };

   "a dotted key and a whole table for the same member conflict"_test = [] {
      for (const std::string toml : {"x = {a.b = 1, a = {b = 2}}\n", "x = {a = {b = 2}, a.b = 1}\n"}) {
         leaf_doc value{};
         expect(glz::read_toml(value, toml)) << toml;
      }
   };

   "an unknown dotted key is still rejected, and still skipped when unknown keys are allowed"_test = [] {
      {
         const std::string toml = "x = {a.z = 1}\n";
         leaf_doc value{};
         const auto ec = glz::read_toml(value, toml);
         expect(ec.ec == glz::error_code::unknown_key) << glz::format_error(ec, toml);
      }
      {
         static constexpr glz::opts lax{.format = glz::TOML, .error_on_unknown_keys = false};
         const std::string toml = "x = {a.z = 9, a.b = 1}\n";
         leaf_doc value{};
         const auto ec = glz::read<lax>(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x.a.b == 1);
      }
   };

   "required keys of a dotted inline member are checked"_test = [] {
      static constexpr glz::opts strict{.format = glz::TOML, .error_on_missing_keys = true};
      {
         const std::string toml = "x = {a.b = 1}\n"; // a.c is required
         required_doc value{};
         const auto ec = glz::read<strict>(value, toml);
         expect(ec.ec == glz::error_code::missing_key) << glz::format_error(ec, toml);
      }
      {
         const std::string toml = "x = {a.b = 1, a.c = 2}\n";
         required_doc value{};
         const auto ec = glz::read<strict>(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x.a.b == 1);
         expect(value.x.a.c == 2);
      }
   };
};

suite issue_3170_unicode_scalar_tests = [] {
   using namespace issue_3170;

   "valid scalar escapes decode"_test = [] {
      {
         const std::string toml = "x = \"\\u00e9\"\n";
         text_doc value{};
         const auto ec = glz::read_toml(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x == "\xC3\xA9");
      }
      {
         const std::string toml = "x = \"\\U0001F600\"\n";
         text_doc value{};
         const auto ec = glz::read_toml(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x == "\xF0\x9F\x98\x80");
      }
      {
         const std::string toml = "x = \"\\U0010FFFF\"\n"; // the last scalar value
         text_doc value{};
         const auto ec = glz::read_toml(value, toml);
         expect(!ec) << glz::format_error(ec, toml);
         expect(value.x == "\xF4\x8F\xBF\xBF");
      }
   };

   "a surrogate pair escape is rejected in every string position"_test = [] {
      {
         const std::string toml = "x = \"\\uD83D\\uDE00\"\n";
         text_doc value{};
         expect(glz::read_toml(value, toml));
      }
      {
         const std::string toml = "x = \"\"\"\\uD83D\\uDE00\"\"\"\n";
         text_doc value{};
         expect(glz::read_toml(value, toml));
      }
      {
         const std::string toml = "\"\\uD83D\\uDE00\" = 1\n";
         std::map<std::string, int> value{};
         expect(glz::read_toml(value, toml));
      }
   };

   "lone surrogates and values past the scalar limit are rejected"_test = [] {
      for (const std::string toml : {"x = \"\\uD83D\"\n", "x = \"\\uDE00\"\n", "x = \"\\U0000D800\"\n",
                                     "x = \"\\U00110000\"\n"}) {
         text_doc value{};
         expect(glz::read_toml(value, toml)) << toml;
      }
   };
};

suite issue_3170_dump_tests = [] {
   "dumping an empty string_view into an empty string touches nothing"_test = [] {
      std::string buffer{};
      size_t ix = 0;
      glz::dump(std::string_view{}, buffer, ix);
      expect(buffer.empty());
      expect(ix == 0);
   };

   "an empty string_view does not grow the buffer even at a nonzero index"_test = [] {
      // Nothing is written, so the dead write position must not be turned into a resize. The
      // reader used to index b[ix] before this, which _GLIBCXX_ASSERTIONS aborts on.
      std::string buffer{};
      size_t ix = 100;
      glz::dump(std::string_view{}, buffer, ix);
      expect(buffer.empty());
      expect(ix == 100);
   };

   "an empty string_view leaves an existing buffer alone"_test = [] {
      std::string buffer = "keep";
      size_t ix = buffer.size();
      glz::dump(std::string_view{}, buffer, ix);
      expect(buffer == "keep");
      expect(ix == 4);
   };

   "dumping one byte into an empty string grows and writes it"_test = [] {
      std::string buffer{};
      size_t ix = 0;
      glz::dump(std::string_view{"z", 1}, buffer, ix);
      expect(buffer.size() >= 1);
      expect(ix == 1);
      expect(buffer[0] == 'z');
   };
};

int main() { return 0; }
