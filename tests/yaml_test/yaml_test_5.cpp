// Glaze Library
// For the license information refer to glaze.hpp

#include "yaml_test_common.hpp"

// Stress tests for tagged variants: nesting, containers, irregular indentation, comments, quoting,
// block scalars, sparse/auto ids, and round-trips through less common parent contexts.
namespace yaml_tagged_variant_stress_tests
{
   using namespace yaml_tagged_variant_tests;

   // Structurally identical multi-field alternatives: only the discriminator can distinguish them
   // (not field-based deduction), and the multiple fields let the tag sit before/between/after them.
   struct rec_a
   {
      int x{};
      int y{};
      bool operator==(const rec_a&) const = default;
   };
   struct rec_b
   {
      int x{};
      int y{};
      bool operator==(const rec_b&) const = default;
   };
   using multi_tagged = std::variant<rec_a, rec_b>;

   // An alternative that itself holds a tagged variant - exercises the indent-column recovery and
   // push recursively (outer variant -> envelope object -> inner variant).
   struct envelope
   {
      tagged_variant payload{};
      int seq{};
      bool operator==(const envelope&) const = default;
   };
   using nested_tagged = std::variant<envelope, delete_action>;

   // Sparse, negative integral discriminator ids.
   struct sa
   {
      int v{};
      bool operator==(const sa&) const = default;
   };
   struct sb
   {
      int w{};
      bool operator==(const sb&) const = default;
   };
   using sparse_tagged = std::variant<sa, sb>;

   // A tag with no explicit ids: ids default to glz::name_v of each alternative. The alternatives are
   // structurally identical, so only the name-derived discriminator can select the right one.
   struct auto_x
   {
      int a{};
      bool operator==(const auto_x&) const = default;
   };
   struct auto_y
   {
      int a{};
      bool operator==(const auto_y&) const = default;
   };
   using auto_tagged = std::variant<auto_x, auto_y>;
}

template <>
struct glz::meta<yaml_tagged_variant_stress_tests::rec_a>
{
   using T = yaml_tagged_variant_stress_tests::rec_a;
   static constexpr auto value = object("x", &T::x, "y", &T::y);
};
template <>
struct glz::meta<yaml_tagged_variant_stress_tests::rec_b>
{
   using T = yaml_tagged_variant_stress_tests::rec_b;
   static constexpr auto value = object("x", &T::x, "y", &T::y);
};
template <>
struct glz::meta<yaml_tagged_variant_stress_tests::multi_tagged>
{
   static constexpr std::string_view tag = "kind";
   static constexpr auto ids = std::array{"A", "B"};
};
template <>
struct glz::meta<yaml_tagged_variant_stress_tests::envelope>
{
   using T = yaml_tagged_variant_stress_tests::envelope;
   static constexpr auto value = object("payload", &T::payload, "seq", &T::seq);
};
template <>
struct glz::meta<yaml_tagged_variant_stress_tests::nested_tagged>
{
   static constexpr std::string_view tag = "otype";
   static constexpr auto ids = std::array{"ENV", "DEL"};
};
template <>
struct glz::meta<yaml_tagged_variant_stress_tests::sa>
{
   using T = yaml_tagged_variant_stress_tests::sa;
   static constexpr auto value = object("v", &T::v);
};
template <>
struct glz::meta<yaml_tagged_variant_stress_tests::sb>
{
   using T = yaml_tagged_variant_stress_tests::sb;
   static constexpr auto value = object("w", &T::w);
};
template <>
struct glz::meta<yaml_tagged_variant_stress_tests::sparse_tagged>
{
   static constexpr std::string_view tag = "id";
   static constexpr auto ids = std::array{-5, 1000};
};
template <>
struct glz::meta<yaml_tagged_variant_stress_tests::auto_x>
{
   using T = yaml_tagged_variant_stress_tests::auto_x;
   static constexpr auto value = object("a", &T::a);
};
template <>
struct glz::meta<yaml_tagged_variant_stress_tests::auto_y>
{
   using T = yaml_tagged_variant_stress_tests::auto_y;
   static constexpr auto value = object("a", &T::a);
};
template <>
struct glz::meta<yaml_tagged_variant_stress_tests::auto_tagged>
{
   static constexpr std::string_view tag = "t";
};

suite yaml_tagged_variant_stress_suite = [] {
   using namespace yaml_tagged_variant_stress_tests;

   "stress: variant as map value"_test = [] {
      const std::string yaml =
         "first:\n"
         "  action: PUT\n"
         "  data:\n"
         "    x: 1\n"
         "second:\n"
         "  action: DELETE\n"
         "  data: bye\n";
      std::map<std::string, tagged_variant> m;
      const auto ec = glz::read_yaml(m, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      const std::map<std::string, tagged_variant> expected{{"first", put_action{{{"x", 1}}}},
                                                           {"second", delete_action{{"bye"}}}};
      expect(m == expected);
   };

   "stress: optional<variant> read and round-trip"_test = [] {
      std::optional<tagged_variant> o;
      const auto ec = glz::read_yaml(o, std::string("action: DELETE\ndata: x\n"));
      expect(!ec);
      expect(o == std::optional<tagged_variant>{delete_action{{"x"}}});

      std::string s;
      expect(!glz::write_yaml(o, s));
      std::optional<tagged_variant> back;
      expect(!glz::read_yaml(back, s)) << s;
      expect(back == o);
   };

   "stress: variant alternative holding a tagged variant"_test = [] {
      const std::string yaml =
         "otype: ENV\n"
         "seq: 5\n"
         "payload:\n"
         "  action: DELETE\n"
         "  data: inner\n";
      nested_tagged v;
      const auto ec = glz::read_yaml(v, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(v == nested_tagged{envelope{tagged_variant{delete_action{{"inner"}}}, 5}});

      std::string s;
      expect(!glz::write_yaml(v, s));
      nested_tagged back;
      expect(!glz::read_yaml(back, s)) << s;
      expect(back == v);
   };

   "stress: discriminator before, between, and after members"_test = [] {
      // rec_a and rec_b are identical, so resolution is purely by the tag, at any position.
      const multi_tagged expected{rec_a{1, 2}};
      for (const std::string yaml : {"kind: A\nx: 1\ny: 2\n", "x: 1\nkind: A\ny: 2\n", "x: 1\ny: 2\nkind: A\n"}) {
         multi_tagged v;
         const auto ec = glz::read_yaml(v, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(v == expected) << yaml;
      }
      // The other id selects the other (identical-shaped) alternative.
      multi_tagged b;
      expect(!glz::read_yaml(b, std::string("x: 3\nkind: B\ny: 4\n")));
      expect(b == multi_tagged{rec_b{3, 4}});
   };

   "stress: sparse and negative integral ids"_test = [] {
      sparse_tagged v;
      expect(!glz::read_yaml(v, std::string("id: -5\nv: 7\n")));
      expect(v == sparse_tagged{sa{7}});

      sparse_tagged v2;
      expect(!glz::read_yaml(v2, std::string("id: 1000\nw: 9\n")));
      expect(v2 == sparse_tagged{sb{9}});

      // Round-trip both.
      for (const sparse_tagged original : {sparse_tagged{sa{3}}, sparse_tagged{sb{4}}}) {
         std::string s;
         expect(!glz::write_yaml(original, s));
         sparse_tagged back;
         expect(!glz::read_yaml(back, s)) << s;
         expect(back == original);
      }
   };

   "stress: auto ids (no explicit ids array) round-trip"_test = [] {
      // Identical shapes and identical field values: the type survives the round-trip only because
      // the name-derived discriminator is written and read back.
      for (const auto_tagged original : {auto_tagged{auto_x{42}}, auto_tagged{auto_y{42}}}) {
         std::string s;
         expect(!glz::write_yaml(original, s));
         auto_tagged back;
         expect(!glz::read_yaml(back, s)) << s;
         expect(back.index() == original.index()) << s;
         expect(back == original);
      }
   };

   "stress: comments and blank lines within the mapping"_test = [] {
      const std::string yaml =
         "action: DELETE  # the discriminator\n"
         "\n"
         "data: kept  # value\n";
      tagged_variant v;
      const auto ec = glz::read_yaml(v, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(v == tagged_variant{delete_action{{"kept"}}});
   };

   "stress: quoted discriminator value"_test = [] {
      tagged_variant v;
      expect(!glz::read_yaml(v, std::string("action: \"DELETE\"\ndata: x\n")));
      expect(v == tagged_variant{delete_action{{"x"}}});

      tagged_variant v2;
      expect(!glz::read_yaml(v2, std::string("action: 'DELETE'\ndata: y\n")));
      expect(v2 == tagged_variant{delete_action{{"y"}}});
   };

   "stress: flow with nested flow value"_test = [] {
      tagged_variant v;
      const auto ec = glz::read_yaml(v, std::string("{action: PUT, data: {x: 1, y: 2}}"));
      expect(!ec);
      expect(v == tagged_variant{put_action{{{"x", 1}, {"y", 2}}}});
   };

   "stress: block scalar member value"_test = [] {
      const std::string yaml =
         "action: DELETE\n"
         "data: |\n"
         "  line one\n"
         "  line two\n";
      tagged_variant v;
      const auto ec = glz::read_yaml(v, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(v == tagged_variant{delete_action{{"line one\nline two\n"}}});
   };

   "stress: sequence of structs each holding a variant"_test = [] {
      const std::string yaml =
         "- v:\n"
         "    action: DELETE\n"
         "    data: a\n"
         "- v:\n"
         "    action: PUT\n"
         "    data:\n"
         "      x: 1\n";
      std::vector<holder> vec;
      const auto ec = glz::read_yaml(vec, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      const std::vector<holder> expected{holder{delete_action{{"a"}}}, holder{put_action{{{"x", 1}}}}};
      expect(vec == expected);
   };

   "stress: monostate round-trips through null"_test = [] {
      tagged_variant_auto original = std::monostate{};
      std::string s;
      expect(!glz::write_yaml(original, s));
      tagged_variant_auto back = put_action{};
      const auto ec = glz::read_yaml(back, s);
      expect(!ec) << s;
      expect(std::holds_alternative<std::monostate>(back)) << "wrote: " << s;
   };

   "stress: monostate via tag in flow"_test = [] {
      tagged_variant_auto v = put_action{};
      const auto ec = glz::read_yaml(v, std::string("{type: NONE}"));
      expect(!ec);
      expect(std::holds_alternative<std::monostate>(v));
   };

   "stress: unknown integral id is rejected"_test = [] {
      sparse_tagged v;
      const auto ec = glz::read_yaml(v, std::string("id: 7\n"));
      expect(ec == glz::error_code::no_matching_variant_type) << glz::format_error(ec, std::string("id: 7\n"));
   };

   "stress: unterminated flow mapping errors"_test = [] {
      tagged_variant v;
      const auto ec = glz::read_yaml(v, std::string("{action: PUT, data: {x: 1"));
      expect(bool(ec));
   };
};

// A std::variant whose own meta opts into custom_read/custom_write (with full from/to
// specializations) must not be ambiguous with the built-in YAML variant handler.
// Parity with the JSON fix in #2591.
struct yaml_fc_a
{};
struct yaml_fc_b
{};
using yaml_fc_variant = std::variant<yaml_fc_a, yaml_fc_b>;

template <>
struct glz::meta<yaml_fc_variant>
{
   static constexpr auto custom_read = true;
   static constexpr auto custom_write = true;
};

template <uint32_t Format>
struct glz::from<Format, yaml_fc_variant>
{
   template <auto Opts>
   static void op(yaml_fc_variant&, is_context auto&&, auto&&, auto&&)
   {}
};

template <uint32_t Format>
struct glz::to<Format, yaml_fc_variant>
{
   template <auto Opts>
   static void op(auto&&, is_context auto&& ctx, auto&&... args)
   {
      glz::serialize<Format>::template op<Opts>(42, ctx, args...);
   }
};

suite yaml_fully_custom_variant_tests = [] {
   "fully custom variant specialization is unambiguous"_test = [] {
      yaml_fc_variant v{};
      std::string s{};
      expect(not glz::write_yaml(v, s));
      expect(s == "42") << s;
   };
};

// A tagged-variant alternative that uses custom_read/custom_write and serializes an object body
// should merge the variant tag into that body and round-trip in block YAML, across root, sequence,
// struct-field and map-value contexts. Flow style is reported as unsupported.
namespace yaml_custom_alt_tests
{
   struct put_action
   {
      std::map<std::string, int>& data() { return m_data; }
      const std::map<std::string, int>& data() const { return m_data; }
      bool operator==(const put_action&) const = default;

     private:
      std::map<std::string, int> m_data{};
   };

   struct delete_action
   {
      std::string note{};
      bool operator==(const delete_action&) const = default;
   };

   using action_variant = std::variant<put_action, delete_action>;

   struct action_holder
   {
      int id{};
      action_variant act{};
      bool operator==(const action_holder&) const = default;
   };
}

template <>
struct glz::meta<yaml_custom_alt_tests::put_action>
{
   static constexpr auto custom_read = true;
   static constexpr auto custom_write = true;
};

template <uint32_t Format>
struct glz::from<Format, yaml_custom_alt_tests::put_action>
{
   template <auto Opts>
   static void op(yaml_custom_alt_tests::put_action& value, is_context auto&& ctx, auto&&... args)
   {
      glz::parse<Format>::template op<Opts>(value.data(), ctx, args...);
   }
};

template <uint32_t Format>
struct glz::to<Format, yaml_custom_alt_tests::put_action>
{
   template <auto Opts>
   static void op(auto&& value, is_context auto&& ctx, auto&&... args)
   {
      glz::serialize<Format>::template op<Opts>(value.data(), ctx, args...);
   }
};

template <>
struct glz::meta<yaml_custom_alt_tests::delete_action>
{
   using T = yaml_custom_alt_tests::delete_action;
   static constexpr auto value = object("note", &T::note);
};

template <>
struct glz::meta<yaml_custom_alt_tests::action_variant>
{
   static constexpr std::string_view tag = "action";
   static constexpr auto ids = std::array{"PUT", "DELETE"};
};

template <>
struct glz::meta<yaml_custom_alt_tests::action_holder>
{
   using T = yaml_custom_alt_tests::action_holder;
   static constexpr auto value = object("id", &T::id, "act", &T::act);
};

suite yaml_custom_alternative_variant_tests = [] {
   using namespace yaml_custom_alt_tests;
   auto put = [](std::map<std::string, int> m) {
      put_action p{};
      p.data() = std::move(m);
      return p;
   };

   "custom alternative block round-trips"_test = [&] {
      action_variant v = put({{"a", 1}, {"b", 2}});
      std::string s{};
      expect(not glz::write_yaml(v, s));
      expect(s == "action: PUT\na: 1\nb: 2\n") << s;
      action_variant r{};
      expect(not glz::read_yaml(r, s));
      expect(r == v);
   };

   "custom alternative empty body"_test = [&] {
      action_variant v = put({});
      std::string s{};
      expect(not glz::write_yaml(v, s));
      expect(s == "action: PUT\n") << s;
      action_variant r{};
      expect(not glz::read_yaml(r, s));
      expect(r == v);
   };

   "custom alternative in a sequence"_test = [&] {
      std::vector<action_variant> v{put({{"x", 9}}), delete_action{"bye"}, put({})};
      std::string s{};
      expect(not glz::write_yaml(v, s));
      std::vector<action_variant> r{};
      expect(not glz::read_yaml(r, s));
      expect(r == v);
   };

   "custom alternative as a struct field"_test = [&] {
      action_holder v{5, put({{"k", 7}})};
      std::string s{};
      expect(not glz::write_yaml(v, s));
      action_holder r{};
      expect(not glz::read_yaml(r, s));
      expect(r == v);
   };

   "custom alternative as a map value"_test = [&] {
      std::map<std::string, action_variant> v{{"first", put({{"a", 1}})}, {"second", delete_action{"hi"}}};
      std::string s{};
      expect(not glz::write_yaml(v, s));
      std::map<std::string, action_variant> r{};
      expect(not glz::read_yaml(r, s));
      expect(r == v);
   };

   "custom alternative requires the tag first"_test = [&] {
      action_variant r{};
      const auto ec = glz::read_yaml(r, std::string("a: 1\naction: PUT\n"));
      expect(ec == glz::error_code::feature_not_supported);
   };

   "custom alternative errors in flow style"_test = [&] {
      action_variant v = put({{"a", 1}});
      std::string s{};
      const auto ec = glz::write_yaml<glz::yaml::yaml_opts{.flow_style = true}>(v, s);
      expect(ec == glz::error_code::feature_not_supported);
   };
};

// Issue #2595: a field exposed through a transparent write wrapper - a mimic glaze_value_t
// (meta whose value is a single member pointer) or a glz::custom getter/setter - must be laid
// out by the shape it resolves to, identical to the equivalent plain field, rather than being
// mistaken for a scalar and emitted on the same line as its parent key.
namespace i2595
{
   struct leaf
   {
      std::string name{};
      int id{};
      bool operator==(const leaf&) const = default;
   };

   // mimic: meta value is a single member pointer, so this serializes exactly as `leaf`.
   struct mimic_leaf
   {
      leaf v{};
      bool operator==(const mimic_leaf&) const = default;
   };
   struct mimic_pair
   {
      mimic_leaf x{};
      mimic_leaf y{};
   };
   struct mimic_doc
   {
      mimic_pair mid{};
   };
   // Plain equivalents used to confirm the wrapped output matches a plain field exactly.
   struct plain_pair
   {
      leaf x{};
      leaf y{};
   };
   struct plain_doc
   {
      plain_pair mid{};
   };

   // glz::custom getter/setter exposing a nested object.
   struct custom_obj
   {
      leaf inner{};
      const leaf& get_inner() const { return inner; }
      void set_inner(leaf l) { inner = std::move(l); }
      bool operator==(const custom_obj&) const = default;
   };
   struct plain_obj
   {
      leaf inner{};
   };

   // glz::custom getter/setter exposing a sequence of objects.
   struct custom_seq
   {
      std::vector<leaf> items{};
      const std::vector<leaf>& get_items() const { return items; }
      void set_items(std::vector<leaf> v) { items = std::move(v); }
      bool operator==(const custom_seq&) const = default;
   };
   struct plain_seq
   {
      std::vector<leaf> items{};
   };
}

template <>
struct glz::meta<i2595::leaf>
{
   using T = i2595::leaf;
   static constexpr auto value = object("name", &T::name, "id", &T::id);
};
template <>
struct glz::meta<i2595::mimic_leaf>
{
   using mimic = i2595::leaf;
   static constexpr auto value = &i2595::mimic_leaf::v;
};
template <>
struct glz::meta<i2595::mimic_pair>
{
   using T = i2595::mimic_pair;
   static constexpr auto value = object("x", &T::x, "y", &T::y);
};
template <>
struct glz::meta<i2595::mimic_doc>
{
   using T = i2595::mimic_doc;
   static constexpr auto value = object("mid", &T::mid);
};
template <>
struct glz::meta<i2595::plain_pair>
{
   using T = i2595::plain_pair;
   static constexpr auto value = object("x", &T::x, "y", &T::y);
};
template <>
struct glz::meta<i2595::plain_doc>
{
   using T = i2595::plain_doc;
   static constexpr auto value = object("mid", &T::mid);
};
template <>
struct glz::meta<i2595::custom_obj>
{
   using T = i2595::custom_obj;
   static constexpr auto value = object("inner", glz::custom<&T::set_inner, &T::get_inner>);
};
template <>
struct glz::meta<i2595::plain_obj>
{
   using T = i2595::plain_obj;
   static constexpr auto value = object("inner", &T::inner);
};
template <>
struct glz::meta<i2595::custom_seq>
{
   using T = i2595::custom_seq;
   static constexpr auto value = object("items", glz::custom<&T::set_items, &T::get_items>);
};
template <>
struct glz::meta<i2595::plain_seq>
{
   using T = i2595::plain_seq;
   static constexpr auto value = object("items", &T::items);
};

suite issue_2595_transparent_wrappers = [] {
   using namespace i2595;

   "mimic nested objects match plain layout"_test = [] {
      mimic_doc w{};
      w.mid.x.v = {"asdf", 123};
      w.mid.y.v = {"qwer", 456};
      plain_doc p{};
      p.mid.x = {"asdf", 123};
      p.mid.y = {"qwer", 456};

      const auto ws = glz::write_yaml(w);
      const auto ps = glz::write_yaml(p);
      expect(ws.has_value());
      expect(ps.has_value());
      expect(ws.value() == ps.value()) << ws.value();

      mimic_doc r{};
      expect(not glz::read_yaml(r, ws.value()));
      expect(r.mid.x == w.mid.x);
      expect(r.mid.y == w.mid.y);
   };

   "custom getter object matches plain layout"_test = [] {
      custom_obj c{};
      c.inner = {"asdf", 123};
      plain_obj p{};
      p.inner = {"asdf", 123};

      const auto cs = glz::write_yaml(c);
      const auto ps = glz::write_yaml(p);
      expect(cs.has_value());
      expect(ps.has_value());
      expect(cs.value() == ps.value()) << cs.value();

      custom_obj r{};
      expect(not glz::read_yaml(r, cs.value()));
      expect(r == c);
   };

   "custom getter sequence matches plain layout"_test = [] {
      custom_seq c{};
      c.items = {{"a", 1}, {"b", 2}};
      plain_seq p{};
      p.items = {{"a", 1}, {"b", 2}};

      const auto cs = glz::write_yaml(c);
      const auto ps = glz::write_yaml(p);
      expect(cs.has_value());
      expect(ps.has_value());
      expect(cs.value() == ps.value()) << cs.value();

      custom_seq r{};
      expect(not glz::read_yaml(r, cs.value()));
      expect(r == c);
   };
};

struct skip_depth_probe
{
   int known{};
};

template <>
struct glz::meta<skip_depth_probe>
{
   using T = skip_depth_probe;
   static constexpr auto value = object("known", &T::known);
};

struct yaml_recursive_node
{
   std::vector<yaml_recursive_node> c{};
};

suite recursion_depth_tests = [] {
   "deeply nested flow sequence is bounded"_test = [] {
      const std::string yaml(100000, '[');
      glz::generic value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(ec.ec == glz::error_code::exceeded_max_recursive_depth);
   };

   "deeply nested flow mapping is bounded"_test = [] {
      const std::string yaml(100000, '{');
      glz::generic value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(ec.ec == glz::error_code::exceeded_max_recursive_depth);
   };

   "nesting within the limit still parses"_test = [] {
      const std::string yaml = "[1, 2, [3, [4, 5]]]";
      glz::generic value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      std::string json{};
      expect(!glz::write_json(value, json));
      expect(json == "[1,2,[3,[4,5]]]") << json;
   };

   "flow nesting at the depth limit boundary"_test = [] {
      // Pin the exact contract against the named constant: a generic value nested exactly to the
      // limit parses, one level deeper is rejected. The bracket-count-based deep tests above sit far
      // from the boundary and would not catch an off-by-one in the guard. YAML caps lower than the
      // shared limit because a YAML level costs several times the stack a JSON one does.
      // As in JSON, only collections count: a scalar at the bottom does not cost a level.
      constexpr size_t limit = glz::yaml::max_yaml_recursive_depth;
      const auto parses = [](const std::string& yaml) {
         glz::generic value{};
         auto ec = glz::read_yaml(value, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
      };
      const auto rejects = [](const std::string& yaml) {
         glz::generic value{};
         auto ec = glz::read_yaml(value, yaml);
         expect(ec.ec == glz::error_code::exceeded_max_recursive_depth);
      };
      parses(std::string(limit, '[') + std::string(limit, ']'));
      parses(std::string(limit, '[') + "1" + std::string(limit, ']'));
      rejects(std::string(limit + 1, '[') + std::string(limit + 1, ']'));
      rejects(std::string(limit + 1, '[') + "1" + std::string(limit + 1, ']'));
      std::string mappings{};
      for (size_t i = 0; i < limit; ++i) mappings += "{k: ";
      parses(mappings + "v" + std::string(limit, '}'));
      rejects("{k: " + mappings + "v" + std::string(limit + 1, '}'));
   };

   "block sequence nesting at the depth limit boundary"_test = [] {
      constexpr size_t limit = glz::yaml::max_yaml_recursive_depth;
      const auto nested = [](const size_t sequences) {
         std::string yaml{};
         for (size_t i = 0; i < sequences; ++i) {
            yaml += std::string(2 * i, ' ');
            yaml += "-\n";
         }
         yaml += std::string(2 * sequences, ' ');
         yaml += "1\n";
         return yaml;
      };
      {
         const std::string yaml = nested(limit);
         glz::generic value{};
         auto ec = glz::read_yaml(value, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
      }
      {
         const std::string yaml = nested(limit + 1);
         glz::generic value{};
         auto ec = glz::read_yaml(value, yaml);
         expect(ec.ec == glz::error_code::exceeded_max_recursive_depth);
      }
   };

   "block mapping nesting at the depth limit boundary"_test = [] {
      // Block mappings are the expensive shape: every level runs the variant reader's speculative
      // mapping probe, so one level is a chain of large frames rather than a single small one. This
      // is what exhausted the stack before the limit could report itself back when YAML shared the
      // JSON cap. The innermost scalar is not a level, so `limit` mappings is the deepest document
      // that fits.
      constexpr size_t limit = glz::yaml::max_yaml_recursive_depth;
      const auto nested = [](const size_t mappings) {
         std::string yaml{};
         for (size_t i = 0; i < mappings; ++i) {
            yaml += std::string(2 * i, ' ');
            yaml += "k:\n";
         }
         yaml += std::string(2 * mappings, ' ');
         yaml += "v\n";
         return yaml;
      };
      {
         const std::string yaml = nested(limit);
         glz::generic value{};
         auto ec = glz::read_yaml(value, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
      }
      {
         const std::string yaml = nested(limit + 1);
         glz::generic value{};
         auto ec = glz::read_yaml(value, yaml);
         expect(ec.ec == glz::error_code::exceeded_max_recursive_depth);
      }
   };

   "deeply nested value under a block mapping is bounded"_test = [] {
      // The deep flow tests above take the single-category direct branch and never touch the
      // speculative block-mapping probe (try_parse_block_mapping_into_variant -> make_speculative).
      // A block-mapping value routes through that probe; confirm the descent stays bounded there too.
      const std::string yaml = "k:\n  " + std::string(100000, '[');
      glz::generic value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(ec.ec == glz::error_code::exceeded_max_recursive_depth);
   };

   "block mapping value within the limit still parses"_test = [] {
      const std::string yaml = "k:\n  [1, [2, [3]]]";
      glz::generic value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      std::string json{};
      expect(!glz::write_json(value, json));
      expect(json == R"({"k":[1,[2,[3]]]})") << json;
   };

   "skipped alternating flow content is bounded"_test = [] {
      // Skipping an unknown key routes through skip_flow_content; alternating delimiters "[{[{..."
      // recurse one frame per delimiter (unlike same-delimiter nesting, which loops). The descent
      // must stay bounded rather than overflow the stack.
      std::string yaml = "unknown: ";
      for (int i = 0; i < 100000; ++i) yaml += "[{";
      yaml += "\nknown: 1";
      skip_depth_probe value{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(value, yaml);
      expect(ec.ec == glz::error_code::exceeded_max_recursive_depth);
   };

   "deeply nested typed recursion is bounded"_test = [] {
      // A self-recursive struct never passes through the variant reader, so the sequence and
      // mapping readers' own depth accounting is all that stops flow nesting from overflowing the
      // stack.
      std::string yaml{};
      for (int i = 0; i < 100000; ++i) yaml += "{c: [";
      yaml_recursive_node value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(ec.ec == glz::error_code::exceeded_max_recursive_depth);
   };

   "typed recursion at the depth limit boundary"_test = [] {
      // The struct and its vector are a level each, as in JSON.
      constexpr size_t levels = glz::yaml::max_yaml_recursive_depth / 2;
      const auto nested = [](const size_t n) {
         std::string yaml{};
         for (size_t i = 0; i < n; ++i) yaml += "{c: [";
         for (size_t i = 0; i < n; ++i) yaml += "]}";
         return yaml;
      };
      {
         const std::string yaml = nested(levels);
         yaml_recursive_node value{};
         auto ec = glz::read_yaml(value, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
      }
      {
         const std::string yaml = nested(levels + 1);
         yaml_recursive_node value{};
         auto ec = glz::read_yaml(value, yaml);
         expect(ec.ec == glz::error_code::exceeded_max_recursive_depth);
      }
   };

   "stacked node properties are bounded"_test = [] {
      // Each property the variant reader dispatches past re-enters it without opening a collection.
      std::string yaml{};
      for (int i = 0; i < 100000; ++i) yaml += "&a ";
      yaml += "1";
      glz::generic value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(ec.ec == glz::error_code::exceeded_max_recursive_depth);
   };
};

struct yaml_event
{
   std::string name{};
   std::chrono::sys_time<std::chrono::seconds> at{};
   std::chrono::sys_days day{};
   std::chrono::year_month_day ymd{};
   std::chrono::milliseconds took{};
   bool operator==(const yaml_event&) const = default;
};

struct yaml_tp_holder
{
   std::chrono::sys_time<std::chrono::seconds> at{};
};

struct yaml_ymd_holder
{
   std::chrono::year_month_day d{};
};

suite yaml_chrono_calendar_tests = [] {
   using namespace std::chrono;

   static constexpr auto expected = sys_days{2024y / 12 / 13} + 15h + 30min + 45s;

   // Glaze writes a plain (unquoted) ISO 8601 scalar, matching the TOML writer's native
   // datetime and the idiomatic YAML form.
   "time_point writes a plain ISO 8601 scalar"_test = [] {
      yaml_tp_holder v{time_point_cast<seconds>(expected)};
      std::string out{};
      expect(not glz::write_yaml(v, out));
      expect(out == "at: 2024-12-13T15:30:45Z\n") << out;
   };

   "struct round-trip with mixed chrono members"_test = [] {
      yaml_event e{"build", time_point_cast<seconds>(expected), sys_days{2024y / 12 / 13}, 2024y / 12 / 13,
                   milliseconds{1500}};
      std::string out{};
      expect(not glz::write_yaml(e, out));
      yaml_event decoded{};
      const auto ec = glz::read_yaml(decoded, out);
      expect(not ec) << glz::format_error(ec, out);
      expect(decoded == e);
   };

   // The writer emits plain scalars, but hand-written and third-party YAML routinely quotes
   // timestamps, so every scalar style must read back.
   "reads every scalar style"_test = [] {
      const auto check = [](const std::string& yaml) {
         yaml_tp_holder v{};
         const auto ec = glz::read_yaml(v, yaml);
         expect(not ec) << glz::format_error(ec, yaml);
         expect(v.at == time_point_cast<seconds>(expected));
      };
      check("at: 2024-12-13T15:30:45Z");
      check("at: '2024-12-13T15:30:45Z'");
      check("at: \"2024-12-13T15:30:45Z\"");
   };

   // A plain scalar must survive flow context, where ',' '}' ']' would terminate it. ISO 8601
   // contains none of them, and every ':' is followed by a digit so it cannot be mistaken for
   // a mapping separator.
   "plain scalar survives flow context"_test = [] {
      const std::string yaml = "{at: 2024-12-13T15:30:45Z}";
      yaml_tp_holder v{};
      const auto ec = glz::read_yaml(v, yaml);
      expect(not ec) << glz::format_error(ec, yaml);
      expect(v.at == time_point_cast<seconds>(expected));
   };

   "timezone offsets are applied"_test = [] {
      const auto check = [](const std::string& yaml) {
         yaml_tp_holder v{};
         const auto ec = glz::read_yaml(v, yaml);
         expect(not ec) << glz::format_error(ec, yaml);
         expect(v.at == time_point_cast<seconds>(expected));
      };
      check("at: 2024-12-13T15:30:45+00:00");
      check("at: 2024-12-13T10:30:45-05:00");
      check("at: 2024-12-13T21:00:45+05:30");
   };

   "fractional precision matches the time point"_test = [] {
      const auto written = [](auto tp) {
         std::string out{};
         expect(not glz::write_yaml(tp, out));
         return out;
      };
      expect(written(time_point_cast<seconds>(expected)) == "2024-12-13T15:30:45Z");
      expect(written(time_point_cast<milliseconds>(expected + 123ms)) == "2024-12-13T15:30:45.123Z");
      expect(written(time_point_cast<microseconds>(expected + 123456us)) == "2024-12-13T15:30:45.123456Z");
      expect(written(time_point_cast<nanoseconds>(expected + 123456789ns)) == "2024-12-13T15:30:45.123456789Z");
   };

   // `days` precision carries no time of day, so it is written (and accepted) date-only.
   "sys_days is date-only"_test = [] {
      std::string out{};
      expect(not glz::write_yaml(sys_days{2024y / 12 / 13}, out));
      expect(out == "2024-12-13") << out;

      sys_days decoded{};
      expect(not glz::read_yaml(decoded, out));
      expect(decoded == sys_days{2024y / 12 / 13});

      // A full datetime is still accepted at days precision and floored.
      sys_days floored{};
      const std::string full = "2024-12-13T15:30:45Z";
      expect(not glz::read_yaml(floored, full));
      expect(floored == sys_days{2024y / 12 / 13});
   };

   "year_month_day round-trip"_test = [] {
      yaml_ymd_holder v{2024y / 12 / 13};
      std::string out{};
      expect(not glz::write_yaml(v, out));
      expect(out == "d: 2024-12-13\n") << out;
      yaml_ymd_holder decoded{};
      expect(not glz::read_yaml(decoded, out));
      expect(decoded.d == v.d);
   };

   "sequences of time points"_test = [] {
      std::vector<sys_time<seconds>> v{time_point_cast<seconds>(expected), time_point_cast<seconds>(expected + 1h)};
      std::string out{};
      expect(not glz::write_yaml(v, out));
      std::vector<sys_time<seconds>> decoded{};
      const auto ec = glz::read_yaml(decoded, out);
      expect(not ec) << glz::format_error(ec, out);
      expect(decoded == v);
   };

   "malformed input is rejected"_test = [] {
      const auto rejects = [](const std::string& yaml) {
         yaml_tp_holder v{};
         return bool(glz::read_yaml(v, yaml));
      };
      expect(rejects("at: not-a-date"));
      expect(rejects("at: 2024-13-45T99:99:99Z"));
      expect(rejects("at: 2024-02-30T00:00:00Z")); // Feb 30 is not a real date
      expect(rejects("at: 2024-12-13")); // date-only is not valid at seconds precision
      expect(rejects("at: 2024-12-13T15:30:45Z trailing"));
   };

   // RFC 3339 has no representation for a year outside [0000, 9999], and the fixed-width
   // parsers cannot read one back, so writing must fail rather than emit wrapped digits.
   "years outside [0000, 9999] are rejected on write"_test = [] {
      std::string out{};
      expect(bool(glz::write_yaml(sys_days{year{10000} / 1 / 1}, out)));
      out.clear();
      expect(bool(glz::write_yaml(year_month_day{year{-1} / 1 / 1}, out)));
   };

   // Durations and steady_clock time points stay numeric; the calendar types above are the
   // only ones with a YAML-specific representation.
   "durations remain numeric"_test = [] {
      std::string out{};
      expect(not glz::write_yaml(milliseconds{1500}, out));
      expect(out == "1500") << out;
      milliseconds decoded{};
      expect(not glz::read_yaml(decoded, out));
      expect(decoded == milliseconds{1500});
   };
};

struct yaml_sv_writable
{
   std::string_view a{};
};

struct yaml_string_holder
{
   std::string a{};
};

// A YAML scalar is decoded into an owning buffer before it reaches the target, so a
// non-owning target cannot be supported: it would be left pointing at that buffer after it
// died. These pin the contract, because the failure mode this replaced was silent (a
// std::string_view target compiled and then read freed memory) rather than diagnosed.
static_assert(not glz::read_supported<std::string_view, glz::YAML>,
              "reading a YAML scalar into a non-owning view would dangle");
static_assert(not glz::read_supported<std::u8string_view, glz::YAML>);

// std::array<char, N> cannot take ownership of the buffer either. It previously reported as
// supported and then failed to compile inside the reader.
static_assert(not glz::read_supported<std::array<char, 16>, glz::YAML>);

// Writing is unaffected: a non-owning string is a perfectly good source.
static_assert(glz::write_supported<std::string_view, glz::YAML>);
static_assert(glz::write_supported<std::u8string_view, glz::YAML>);

// Owning targets are unaffected.
static_assert(glz::read_supported<std::string, glz::YAML>);
static_assert(glz::write_supported<std::string, glz::YAML>);

// The restriction is YAML-specific. JSON views into the input buffer directly, so it keeps
// zero-copy string_view reads.
static_assert(glz::read_supported<std::string_view, glz::JSON>);

suite yaml_string_target_tests = [] {
   // Regression guard for the owning path the constraint now scopes: every scalar style must
   // still decode correctly into a std::string.
   "owning string targets read every scalar style"_test = [] {
      const auto read_a = [](const std::string& yaml) {
         yaml_string_holder v{};
         const auto ec = glz::read_yaml(v, yaml);
         expect(not ec) << glz::format_error(ec, yaml);
         return v.a;
      };
      expect(read_a("a: hello") == "hello");
      expect(read_a("a: 'hello'") == "hello");
      expect(read_a("a: \"hello\"") == "hello");
      expect(read_a("a: \"tab\\there\"") == "tab\there"); // escapes are decoded
      expect(read_a("a: 'it''s'") == "it's"); // '' unescapes to '
      expect(read_a("a: |\n  line1\n  line2\n") == "line1\nline2\n"); // literal block
      expect(read_a("a: >\n  folded\n  onto one\n") == "folded onto one\n"); // folded block
   };

   // Writing a view remains supported, which is what makes the read-side restriction
   // asymmetric rather than a blanket ban on std::string_view.
   "string_view still writes"_test = [] {
      yaml_sv_writable v{"hello"};
      std::string out{};
      expect(not glz::write_yaml(v, out));
      expect(out == "a: hello\n") << out;
   };
};

// A variant whose `ids` array is shorter than its alternative list. That is a supported read-side
// feature -- the first unlabeled alternative is the default for an unrecognized id -- so it is
// reachable from a legal glz::meta. Writing the unlabeled alternative has no id to emit; indexing
// ids_v there read past the end of a static array and emitted the adjacent static data as the tag
// value (~4 GB read under ASan). The writer must report an error instead.
namespace short_ids_guard
{
   struct labeled
   {
      int a{};
   };
   struct unlabeled
   {
      int b{};
   };
   using v_t = std::variant<labeled, unlabeled>;
}

template <>
struct glz::meta<short_ids_guard::v_t>
{
   static constexpr std::string_view tag = "t";
   static constexpr std::array<std::string_view, 1> ids{"a"}; // 1 id, 2 alternatives
};

suite short_ids_write_guard = [] {
   "writing an alternative with no declared id errors instead of reading out of bounds"_test = [] {
      using namespace short_ids_guard;
      std::string buffer{};
      expect(bool(glz::write_yaml(v_t{unlabeled{7}}, buffer)));
      buffer.clear();
      expect(not glz::write_yaml(v_t{labeled{3}}, buffer)); // the labeled alternative is unaffected
   };
};

// ============================================================
// Nullable-wrapped block mappings as struct members
// ============================================================

// A block mapping discovers its own key column, so the parent must push the
// column just outside it. A nullable wrapper (optional/smart pointer) delegates
// the block parse to the mapping unchanged, so it must not change that column:
// pushing the column itself made the mapping dedent out after its first entry
// and the sibling entry surfaced as an unknown key on the enclosing struct.
namespace nullable_block_mapping
{
   struct leaf
   {
      int id{};
   };

   struct branch
   {
      int id{};
      std::optional<std::map<std::string, leaf>> leaves{};
   };

   struct root
   {
      std::optional<std::map<std::string, branch>> branches{};
   };

   struct optional_map_obj
   {
      std::optional<std::map<std::string, int>> m{};
      int after{};
   };

   struct unique_ptr_map_obj
   {
      std::unique_ptr<std::map<std::string, int>> m{};
      int after{};
   };

   struct optional_variant_map_obj
   {
      std::optional<std::variant<int, std::map<std::string, int>>> m{};
      int after{};
   };

   struct optional_variant_sequence_obj
   {
      std::optional<std::variant<int, std::vector<int>>> m{};
      int after{};
   };

   struct optional_generic_obj
   {
      std::optional<glz::generic> m{};
      int after{};
   };

   struct sequence_of_optional_map_obj
   {
      std::vector<optional_map_obj> items{};
   };

   struct lenient_opts_t : glz::opts
   {
      bool error_on_unknown_keys = true;
   };
}

suite yaml_nullable_block_mapping_tests = [] {
   "optional_map_member_reads_all_entries"_test = [] {
      using namespace nullable_block_mapping;
      optional_map_obj obj{};
      const std::string yaml = "m:\n  a: 1\n  b: 2\nafter: 7\n";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.m.has_value());
      if (obj.m) {
         expect(obj.m->size() == 2u);
         expect(obj.m->at("a") == 1);
         expect(obj.m->at("b") == 2);
      }
      expect(obj.after == 7);
   };

   "unique_ptr_map_member_reads_all_entries"_test = [] {
      using namespace nullable_block_mapping;
      unique_ptr_map_obj obj{};
      const std::string yaml = "m:\n  a: 1\n  b: 2\nafter: 7\n";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.m != nullptr);
      if (obj.m) {
         expect(obj.m->size() == 2u);
         expect(obj.m->at("a") == 1);
         expect(obj.m->at("b") == 2);
      }
      expect(obj.after == 7);
   };

   "optional_variant_map_member_reads_all_entries"_test = [] {
      using namespace nullable_block_mapping;
      optional_variant_map_obj obj{};
      const std::string yaml = "m:\n  a: 1\n  b: 2\nafter: 7\n";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.m.has_value());
      if (obj.m) {
         using map_t = std::map<std::string, int>;
         expect(std::holds_alternative<map_t>(*obj.m));
         if (std::holds_alternative<map_t>(*obj.m)) expect(std::get<map_t>(*obj.m).size() == 2u);
      }
      expect(obj.after == 7);
   };

   "optional_map_member_with_deeper_indent"_test = [] {
      using namespace nullable_block_mapping;
      optional_map_obj obj{};
      const std::string yaml = "m:\n      a: 1\n      b: 2\nafter: 7\n";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.m.has_value());
      if (obj.m) {
         expect(obj.m->size() == 2u);
         expect(obj.m->at("a") == 1);
         expect(obj.m->at("b") == 2);
      }
      expect(obj.after == 7);
   };

   // The pushed column is one *outside* the mapping, so a single-space child
   // indent is the boundary that proves it cannot swallow the parent's siblings.
   "optional_map_member_with_single_space_indent"_test = [] {
      using namespace nullable_block_mapping;
      optional_map_obj obj{};
      const std::string yaml = "m:\n a: 1\n b: 2\nafter: 7\n";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.m.has_value());
      if (obj.m) {
         expect(obj.m->size() == 2u);
         expect(obj.m->at("a") == 1);
         expect(obj.m->at("b") == 2);
      }
      expect(obj.after == 7);
   };

   // Without error_on_unknown_keys the truncation is silent: the dropped entry
   // is skipped as an unknown key of the enclosing struct instead of erroring.
   "optional_map_member_reads_all_entries_without_unknown_key_errors"_test = [] {
      using namespace nullable_block_mapping;
      optional_map_obj obj{};
      const std::string yaml = "m:\n  a: 1\n  b: 2\nafter: 7\n";
      constexpr lenient_opts_t opts{{.format = glz::YAML}, false};
      auto ec = glz::read<opts>(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.m.has_value());
      if (obj.m) {
         expect(obj.m->size() == 2u);
         expect(obj.m->at("b") == 2);
      }
      expect(obj.after == 7);
   };

   // Block sequences truncate silently too, so the wrapped type must forward
   // even when the value is not a mapping.
   "optional_variant_sequence_member_reads_all_elements"_test = [] {
      using namespace nullable_block_mapping;
      optional_variant_sequence_obj obj{};
      const std::string yaml = "m:\n  - 1\n  - 2\nafter: 7\n";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.m.has_value());
      if (obj.m) {
         using vec_t = std::vector<int>;
         expect(std::holds_alternative<vec_t>(*obj.m));
         if (std::holds_alternative<vec_t>(*obj.m)) expect(std::get<vec_t>(*obj.m) == vec_t{1, 2});
      }
      expect(obj.after == 7);
   };

   // glz::generic is a glaze_value_t wrapping a variant, so an optional one
   // exercises two levels of wrapper unwrapping.
   "optional_generic_member_reads_all_elements"_test = [] {
      using namespace nullable_block_mapping;
      optional_generic_obj obj{};
      const std::string yaml = "m:\n  - 1\n  - 2\nafter: 7\n";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.m.has_value());
      if (obj.m) {
         expect(obj.m->is_array());
         if (obj.m->is_array()) expect(obj.m->get_array().size() == 2u);
      }
      expect(obj.after == 7);
   };

   "optional_map_member_of_sequence_element"_test = [] {
      using namespace nullable_block_mapping;
      sequence_of_optional_map_obj obj{};
      const std::string yaml = "items:\n  - m:\n      a: 1\n      b: 2\n    after: 3\n";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.items.size() == 1u);
      if (obj.items.size() == 1u) {
         expect(obj.items[0].m.has_value());
         if (obj.items[0].m) {
            expect(obj.items[0].m->size() == 2u);
            expect(obj.items[0].m->at("b") == 2);
         }
         expect(obj.items[0].after == 3);
      }
   };

   "nested_optional_maps_roundtrip"_test = [] {
      using namespace nullable_block_mapping;
      const std::string yaml =
         "branches:\n"
         "  first:\n"
         "    id: 1\n"
         "    leaves:\n"
         "      a:\n"
         "        id: 10\n"
         "      b:\n"
         "        id: 20\n"
         "  second:\n"
         "    id: 2\n";

      root value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value.branches.has_value());
      if (!value.branches) return;
      expect(value.branches->size() == 2u);
      expect(value.branches->at("first").id == 1);
      expect(value.branches->at("second").id == 2);
      expect(value.branches->at("first").leaves.has_value());
      if (value.branches->at("first").leaves) {
         auto& leaves = *value.branches->at("first").leaves;
         expect(leaves.size() == 2u);
         expect(leaves.at("a").id == 10);
         expect(leaves.at("b").id == 20);
      }

      std::string buffer{};
      expect(!glz::write_yaml(value, buffer));
      root reread{};
      auto rec = glz::read_yaml(reread, buffer);
      expect(!rec) << glz::format_error(rec, buffer);
      expect(reread.branches.has_value());
      if (reread.branches && reread.branches->at("first").leaves) {
         expect(reread.branches->size() == 2u);
         expect(reread.branches->at("first").leaves->size() == 2u);
      }
   };

   "optional_map_member_null_and_flow_still_read"_test = [] {
      using namespace nullable_block_mapping;
      {
         optional_map_obj obj{};
         expect(!glz::read_yaml(obj, std::string{"m: null\nafter: 7\n"}));
         expect(!obj.m.has_value());
         expect(obj.after == 7);
      }
      {
         optional_map_obj obj{};
         expect(!glz::read_yaml(obj, std::string{"m: {a: 1, b: 2}\nafter: 7\n"}));
         expect(obj.m.has_value());
         if (obj.m) expect(obj.m->size() == 2u);
         expect(obj.after == 7);
      }
   };
};

// ============================================================
// The speculative null probe in the nullable reader
// ============================================================

// Reading a nullable first probes for a plain "null"/"~"/empty scalar. The probe only
// settles the node when the token it read really is this node's scalar -- a token
// followed by ": " is a mapping key, and an empty token in block context can mean the
// node's content simply starts on a later line. Getting either wrong silently nulls a
// node that has data in it, so these pin a nullable to the same result as its
// non-nullable counterpart.
namespace nullable_null_probe
{
   struct anchored_optional
   {
      std::optional<std::map<std::string, int>> src{};
      std::optional<std::map<std::string, int>> dst{};
   };

   struct anchored_plain
   {
      std::map<std::string, int> src{};
      std::map<std::string, int> dst{};
   };

   struct optional_map_holder
   {
      std::optional<std::map<std::string, int>> m{};
      int after{};
   };
}

suite yaml_nullable_null_probe_tests = [] {
   "null_looking_first_key_is_a_mapping_key_not_a_null_node"_test = [] {
      using namespace nullable_null_probe;
      for (const auto& key : {"null", "Null", "NULL", "~"}) {
         const std::string yaml = "m:\n  " + std::string{key} + ": 1\n  b: 2\nafter: 7\n";
         optional_map_holder obj{};
         auto ec = glz::read_yaml(obj, yaml);
         expect(!ec) << key << ": " << glz::format_error(ec, yaml);
         expect(obj.m.has_value()) << key;
         if (obj.m) {
            expect(obj.m->size() == 2u) << key;
            expect(obj.m->at(key) == 1) << key;
            expect(obj.m->at("b") == 2) << key;
         }
         expect(obj.after == 7) << key;
      }
   };

   "null_looking_key_at_document_root_reads_as_a_mapping"_test = [] {
      const std::string yaml = "null: 1\nb: 2\n";
      std::optional<std::map<std::string, int>> opt{};
      auto ec = glz::read_yaml(opt, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(opt.has_value());
      if (opt) {
         expect(opt->size() == 2u);
         expect(opt->at("null") == 1);
      }

      // The nullable must agree with the plain map on the same document.
      std::map<std::string, int> plain{};
      expect(!glz::read_yaml(plain, yaml));
      expect(opt.has_value() && *opt == plain);
   };

   // A null value keyed under a null-looking key is still null: the guard keys off
   // the ": " that follows the token, not off the token itself.
   "null_value_under_a_null_looking_key_stays_null"_test = [] {
      std::map<std::string, std::optional<int>> m{};
      const std::string yaml = "null: null\nb: 2\n";
      auto ec = glz::read_yaml(m, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(m.size() == 2u);
      expect(!m.at("null").has_value());
      expect(m.at("b").has_value());
      if (m.at("b")) expect(*m.at("b") == 2);
   };

   // An anchor on a block node records a span beginning at the line break after the
   // anchor name, so replaying it hands the nullable reader an empty leading scalar.
   "alias_to_a_block_node_fills_a_nullable"_test = [] {
      using namespace nullable_null_probe;
      const std::string yaml = "src: &a\n  a: 1\n  b: 2\ndst: *a\n";

      anchored_optional opt{};
      auto ec = glz::read_yaml(opt, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(opt.dst.has_value());
      if (opt.dst) {
         expect(opt.dst->size() == 2u);
         expect(opt.dst->at("a") == 1);
         expect(opt.dst->at("b") == 2);
      }

      anchored_plain plain{};
      expect(!glz::read_yaml(plain, yaml));
      expect(opt.src.has_value() && *opt.src == plain.src);
      expect(opt.dst.has_value() && *opt.dst == plain.dst);
   };

   "alias_to_a_flow_node_still_fills_a_nullable"_test = [] {
      using namespace nullable_null_probe;
      anchored_optional opt{};
      const std::string yaml = "src: &a {a: 1, b: 2}\ndst: *a\n";
      auto ec = glz::read_yaml(opt, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(opt.dst.has_value());
      if (opt.dst) expect(opt.dst->size() == 2u);
   };

   // The guards must not start claiming genuinely empty nodes are non-null.
   "genuinely_empty_nullable_nodes_are_still_null"_test = [] {
      using namespace nullable_null_probe;
      {
         optional_map_holder obj{};
         expect(!glz::read_yaml(obj, std::string{"m:\nafter: 7\n"}));
         expect(!obj.m.has_value());
         expect(obj.after == 7);
      }
      {
         optional_map_holder obj{};
         expect(!glz::read_yaml(obj, std::string{"m: ~\nafter: 7\n"}));
         expect(!obj.m.has_value());
         expect(obj.after == 7);
      }
      {
         // An empty node inside a flow mapping is null even though it reads as an
         // empty scalar -- the block-context guard must not reach it.
         std::map<std::string, std::optional<int>> m{};
         expect(!glz::read_yaml(m, std::string{"{a: , b: 2}"}));
         expect(m.size() == 2u);
         expect(!m.at("a").has_value());
      }
      {
         std::optional<int> opt{42};
         expect(!glz::read_yaml(opt, std::string{"null"}));
         expect(!opt.has_value());
      }
   };
};

// ============================================================
// Block values one column short of their siblings
// ============================================================

// A struct value reads the indent its parent pushed as its own key column, so the
// parent must push the column of the value itself. Pushing one less left the struct
// dedent check satisfied by a key one column short of its siblings, folding a
// malformed entry in instead of rejecting it. Map and sequence values already
// rejected the same shape, so this is what makes the three agree.
namespace under_indented_block_value
{
   struct point
   {
      int x{};
      int y{};
   };
}

suite yaml_under_indented_block_value_tests = [] {
   "under_indented_key_in_a_map_value_is_rejected"_test = [] {
      using namespace under_indented_block_value;
      std::map<std::string, point> m{};
      expect(bool(glz::read_yaml(m, std::string{"first:\n  x: 1\n y: 2\n"})));

      // A map value already rejected it; a struct value now agrees.
      std::map<std::string, std::map<std::string, int>> nested{};
      expect(bool(glz::read_yaml(nested, std::string{"first:\n  a: 1\n b: 2\n"})));
   };

   "under_indented_key_in_a_sequence_element_is_rejected"_test = [] {
      using namespace under_indented_block_value;
      std::vector<point> v{};
      expect(bool(glz::read_yaml(v, std::string{"-\n  x: 1\n y: 2\n"})));

      std::vector<std::map<std::string, int>> nested{};
      expect(bool(glz::read_yaml(nested, std::string{"-\n  a: 1\n b: 2\n"})));
   };

   "under_indented_key_in_a_nullable_value_is_rejected"_test = [] {
      using namespace under_indented_block_value;
      std::map<std::string, std::optional<point>> m{};
      expect(bool(glz::read_yaml(m, std::string{"first:\n  x: 1\n y: 2\n"})));
   };

   // Consistently indented block values must keep reading, at any column.
   "consistently_indented_block_values_still_read"_test = [] {
      using namespace under_indented_block_value;
      {
         std::map<std::string, point> m{};
         const std::string yaml = "k:\n  x: 1\n  y: 2\nz:\n  x: 3\n";
         auto ec = glz::read_yaml(m, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(m.size() == 2u);
         expect(m.at("k").y == 2);
         expect(m.at("z").x == 3);
      }
      {
         // One-space children are consistent, so they are valid.
         std::map<std::string, point> m{};
         const std::string yaml = "k:\n x: 1\n y: 2\n";
         auto ec = glz::read_yaml(m, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(m.at("k").x == 1);
         expect(m.at("k").y == 2);
      }
      {
         std::vector<point> v{};
         const std::string yaml = "-\n  x: 1\n  y: 2\n-\n  x: 3\n";
         auto ec = glz::read_yaml(v, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(v.size() == 2u);
         expect(v[0].y == 2);
         expect(v[1].x == 3);
      }
      {
         // Scalar and sequence values read the pushed indent as a baseline rather
         // than a key column, so they must be unaffected.
         std::map<std::string, std::string> m{};
         const std::string yaml = "k:\n  hello\n  world\nz: end\n";
         auto ec = glz::read_yaml(m, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(m.at("k") == "hello world");
         expect(m.at("z") == "end");
      }
      {
         std::map<std::string, std::vector<int>> m{};
         const std::string yaml = "k:\n  - 1\n  - 2\nz:\n- 3\n";
         auto ec = glz::read_yaml(m, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(m.at("k") == std::vector{1, 2});
         expect(m.at("z") == std::vector{3});
      }
   };
};

namespace i2829
{
   struct pair_wrapper
   {
      std::pair<double, double> value{};
      bool operator==(const pair_wrapper&) const = default;
   };

   struct inner
   {
      int a{};
      std::string b{};
      bool operator==(const inner&) const = default;
   };

   struct map_wrapper
   {
      std::map<std::string, int> value{};
      bool operator==(const map_wrapper&) const = default;
   };

   struct str_pair_wrapper
   {
      std::pair<std::string, int> value{};
      bool operator==(const str_pair_wrapper&) const = default;
   };

   // Struct members used to reach the pair reader through the struct dispatcher, which pushes a
   // different indent than the map dispatcher does.
   struct pair_of_string
   {
      std::pair<std::string, std::string> p{};
      bool operator==(const pair_of_string&) const = default;
   };

   struct pair_of_object
   {
      std::pair<std::string, inner> p{};
      bool operator==(const pair_of_object&) const = default;
   };

   struct pair_of_map
   {
      std::pair<std::string, std::map<std::string, int>> p{};
      bool operator==(const pair_of_map&) const = default;
   };

   struct pair_of_seq
   {
      std::pair<std::string, std::vector<int>> p{};
      bool operator==(const pair_of_seq&) const = default;
   };

   // Transparent write wrapper over a sequence; `mimic` makes it serialize exactly as its
   // single member, so the pair writer must lay it out by the resolved type.
   struct mimic_seq
   {
      std::vector<int> v{};
      bool operator==(const mimic_seq&) const = default;
   };

   struct nested_pairs
   {
      std::pair<std::string, std::vector<int>> seq{};
      std::pair<std::string, std::map<std::string, int>> mapping{};
      std::pair<std::string, inner> object{};
      std::pair<std::string, std::pair<std::string, int>> nested{};
      bool operator==(const nested_pairs&) const = default;
   };
}

template <>
struct glz::meta<i2829::mimic_seq>
{
   using mimic = std::vector<int>;
   static constexpr auto value = &i2829::mimic_seq::v;
};

struct yaml_separate_pairs_opts : glz::yaml::yaml_opts
{
   bool concatenate = false;
};

// A pair is a single-entry mapping, so in block style it nests under its key rather than
// running onto the key's line (which produced the invalid "value: 0.5: -3.25").
suite issue_2829_pair_block_layout = [] {
   using namespace i2829;

   "pair member nests under its key"_test = [] {
      const pair_wrapper w{{0.5, -3.25}};
      const auto written = glz::write_yaml(w);
      expect(written.has_value());
      expect(written.value() == "value:\n  0.5: -3.25\n") << written.value();

      pair_wrapper parsed{};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed == w);
   };

   "pair member matches a single-entry map member"_test = [] {
      const map_wrapper m{{{"answer", 42}}};
      const str_pair_wrapper p{{"answer", 42}};

      const auto ms = glz::write_yaml(m);
      const auto ps = glz::write_yaml(p);
      expect(ms.has_value());
      expect(ps.has_value());
      expect(ms.value() == ps.value()) << ps.value();
   };

   "pair values that are containers or objects nest one level deeper"_test = [] {
      nested_pairs original{};
      original.seq = {"nums", {1, 2, 3}};
      original.mapping = {"m", {{"x", 1}, {"y", 2}}};
      original.object = {"o", {7, "seven"}};
      original.nested = {"outer", {"inner", 3}};

      const auto written = glz::write_yaml(original);
      expect(written.has_value());
      expect(written.value() ==
             "seq:\n"
             "  nums:\n"
             "    - 1\n"
             "    - 2\n"
             "    - 3\n"
             "mapping:\n"
             "  m:\n"
             "    x: 1\n"
             "    y: 2\n"
             "object:\n"
             "  o:\n"
             "    a: 7\n"
             "    b: seven\n"
             "nested:\n"
             "  outer:\n"
             "    inner: 3\n")
         << written.value();

      nested_pairs parsed{};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed == original);
   };

   "block sequence of pairs uses the compact dash form"_test = [] {
      const std::vector<std::pair<std::string, int>> original{{"a", 1}, {"b", 2}};
      const auto written = glz::write_yaml<yaml_separate_pairs_opts{}>(original);
      expect(written.has_value());
      expect(written.value() == "- a: 1\n- b: 2\n") << written.value();

      std::vector<std::pair<std::string, int>> parsed{};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed == original);
   };

   "block sequence of pairs holding sequences"_test = [] {
      const std::vector<std::pair<std::string, std::vector<int>>> original{{"a", {1, 2}}, {"b", {3}}};
      const auto written = glz::write_yaml<yaml_separate_pairs_opts{}>(original);
      expect(written.has_value());
      expect(written.value() ==
             "- a:\n"
             "    - 1\n"
             "    - 2\n"
             "- b:\n"
             "    - 3\n")
         << written.value();

      std::vector<std::pair<std::string, std::vector<int>>> parsed{};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed == original);
   };

   "map value that is a pair nests under its key"_test = [] {
      const std::map<std::string, std::pair<std::string, int>> original{{"x", {"a", 1}}};
      const auto written = glz::write_yaml(original);
      expect(written.has_value());
      expect(written.value() == "x:\n  a: 1\n") << written.value();

      std::map<std::string, std::pair<std::string, int>> parsed{};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed == original);
   };

   "empty container pair value stays inline"_test = [] {
      const std::pair<std::string, std::vector<int>> original{"e", {}};
      const auto written = glz::write_yaml(original);
      expect(written.has_value());
      expect(written.value() == "e: []\n") << written.value();

      std::pair<std::string, std::vector<int>> parsed{"", {9}};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed == original);
   };

   // The struct, map, and sequence dispatchers each push an indent before handing off to the
   // pair reader; all three must agree that what they pushed is the pair's key column, or the
   // pair rejects layouts the equivalent map accepts.
   "reader accepts every child column the equivalent map accepts"_test = [] {
      {
         pair_of_string v{};
         const std::string yaml = "p:\n  k: foo\n   bar\n";
         const auto ec = glz::read_yaml(v, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(v.p.first == "k");
         expect(v.p.second == "foo bar");
      }
      {
         pair_of_string v{};
         const std::string yaml = "p:\n  k: |\n   a\n";
         const auto ec = glz::read_yaml(v, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(v.p.second == "a\n");
      }
      {
         pair_of_object v{};
         const std::string yaml = "p:\n  k:\n   a: 1\n   b: x\n";
         const auto ec = glz::read_yaml(v, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(v.p.second == inner{1, "x"});
      }
      {
         pair_of_map v{};
         const std::string yaml = "p:\n  k:\n   x: 1\n";
         const auto ec = glz::read_yaml(v, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(v.p.second.at("x") == 1);
      }
      {
         // An indentless sequence under a pair key. This used to "succeed" while silently
         // dropping every element.
         pair_of_seq v{};
         const std::string yaml = "p:\n  k:\n  - 1\n  - 2\n";
         const auto ec = glz::read_yaml(v, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(v.p.second == std::vector{1, 2});
      }
      {
         pair_of_seq v{};
         const std::string yaml = "p:\n  k:\n   - 1\n   - 2\n";
         const auto ec = glz::read_yaml(v, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(v.p.second == std::vector{1, 2});
      }
   };

   "pair value behind a transparent write wrapper nests by its resolved type"_test = [] {
      {
         // Resolves to an object.
         const std::pair<std::string, i2595::mimic_leaf> original{"k", {{"asdf", 7}}};
         const auto written = glz::write_yaml(original);
         expect(written.has_value());
         expect(written.value() == "k:\n  name: asdf\n  id: 7\n") << written.value();

         std::pair<std::string, i2595::mimic_leaf> parsed{};
         const auto ec = glz::read_yaml(parsed, written.value());
         expect(!ec) << glz::format_error(ec, written.value());
         expect(parsed == original);
      }
      {
         // Resolves to a sequence.
         const std::pair<std::string, mimic_seq> original{"k", {{1, 2}}};
         const auto written = glz::write_yaml(original);
         expect(written.has_value());
         expect(written.value() == "k:\n  - 1\n  - 2\n") << written.value();

         std::pair<std::string, mimic_seq> parsed{};
         const auto ec = glz::read_yaml(parsed, written.value());
         expect(!ec) << glz::format_error(ec, written.value());
         expect(parsed == original);
      }
   };

   // A pair's key is a runtime value, so unlike a struct's compile-time key the writer cannot
   // fold its length into the up-front reservation. A fixed buffer must report an error rather
   // than run past its end.
   "bounded buffer write reports an error instead of overflowing"_test = [] {
      constexpr glz::yaml::yaml_opts opts{};
      {
         const std::pair<bool, std::vector<int>> p{false, {}};
         std::array<char, 8> buffer{};
         const auto ec = glz::write<opts>(p, buffer);
         expect(ec.ec == glz::error_code::buffer_overflow);
      }
      {
         const std::pair<char, std::map<std::string, int>> p{'x', {}};
         std::array<char, 8> buffer{};
         const auto ec = glz::write<opts>(p, buffer);
         expect(ec.ec == glz::error_code::buffer_overflow);
      }
      {
         // Enough room for the whole document, so it must succeed.
         const std::pair<bool, std::vector<int>> p{false, {}};
         std::array<char, 32> buffer{};
         const auto ec = glz::write<opts>(p, buffer);
         expect(!ec);
         expect(std::string_view{buffer.data()} == "false: []\n");
      }
   };

   "glz::pair matches std::pair"_test = [] {
      const glz::pair<std::string, std::vector<int>> original{"k", {1, 2}};
      const auto written = glz::write_yaml(original);
      expect(written.has_value());
      expect(written.value() == glz::write_yaml(std::pair<std::string, std::vector<int>>{"k", {1, 2}}).value())
         << written.value();
      expect(written.value() == "k:\n  - 1\n  - 2\n") << written.value();
   };

   "non-string key with a nested value"_test = [] {
      const std::pair<int, std::vector<int>> original{7, {1, 2}};
      const auto written = glz::write_yaml(original);
      expect(written.has_value());
      expect(written.value() == "7:\n  - 1\n  - 2\n") << written.value();

      std::pair<int, std::vector<int>> parsed{};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed == original);
   };

   "flow style is unchanged"_test = [] {
      nested_pairs original{};
      original.seq = {"nums", {1, 2, 3}};
      original.mapping = {"m", {{"x", 1}}};
      original.object = {"o", {7, "seven"}};
      original.nested = {"outer", {"inner", 3}};

      std::string buffer{};
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      expect(!glz::write<opts>(original, buffer));
      expect(buffer ==
             "{seq: {nums: [1, 2, 3]}, mapping: {m: {x: 1}}, object: {o: {a: 7, b: seven}}, "
             "nested: {outer: {inner: 3}}}")
         << buffer;

      nested_pairs parsed{};
      const auto ec = glz::read_yaml(parsed, buffer);
      expect(!ec) << glz::format_error(ec, buffer);
      expect(parsed == original);
   };
};
