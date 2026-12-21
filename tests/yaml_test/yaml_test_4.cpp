// Glaze Library
// For the license information refer to glaze.hpp

#include "yaml_test_common.hpp"

// Struct with custom lambda-based read/write for YAML custom_t testing
struct yaml_custom_lambda_struct
{
   std::string label{};
   int score{};

   bool operator==(const yaml_custom_lambda_struct&) const = default;
};

template <>
struct glz::meta<yaml_custom_lambda_struct>
{
   using T = yaml_custom_lambda_struct;

   static constexpr auto read_fn = [](T& t, const std::string& str) {
      auto pos = str.find('|');
      if (pos != std::string::npos) {
         t.label = str.substr(0, pos);
         t.score = std::stoi(str.substr(pos + 1));
      }
   };

   static constexpr auto write_fn = [](const T& t) -> std::string { return t.label + "|" + std::to_string(t.score); };

   static constexpr auto value = object("data", glz::custom<read_fn, write_fn>);
};

// Struct with custom field alongside regular fields
struct yaml_custom_mixed_struct
{
   std::string name{};
   yaml_custom_lambda_struct item{};
   int count{};

   bool operator==(const yaml_custom_mixed_struct&) const = default;
};

template <>
struct glz::meta<yaml_custom_mixed_struct>
{
   using T = yaml_custom_mixed_struct;
   static constexpr auto value = object("name", &T::name, "item", &T::item, "count", &T::count);
};

// Struct with top-level custom serialization (serializes as a single scalar string)
struct yaml_custom_scalar_struct
{
   std::string key{};
   int val{};

   bool operator==(const yaml_custom_scalar_struct&) const = default;
};

template <>
struct glz::meta<yaml_custom_scalar_struct>
{
   using T = yaml_custom_scalar_struct;

   static constexpr auto read_fn = [](T& t, const std::string& str) {
      auto pos = str.find(':');
      if (pos != std::string::npos) {
         t.key = str.substr(0, pos);
         t.val = std::stoi(str.substr(pos + 1));
      }
   };

   static constexpr auto write_fn = [](const T& t) -> std::string { return t.key + ":" + std::to_string(t.val); };

   static constexpr auto value = glz::custom<read_fn, write_fn>;
};

// glz::custom type whose getter returns a reflectable struct (issue #3057): the writer
// must lay the custom object out as a block mapping inside a sequence, not as an inline
// scalar, or the keys after the first lose their indentation.
struct yaml_custom_block_point
{
   double x{};
   double y{};

   bool operator==(const yaml_custom_block_point&) const = default;
};

struct yaml_custom_block_point_layout
{
   double x{};
   double y{};

   bool operator==(const yaml_custom_block_point_layout&) const = default;
};

template <>
struct glz::meta<yaml_custom_block_point>
{
   using T = yaml_custom_block_point;
   static constexpr auto value = glz::custom<[](T& p, const yaml_custom_block_point_layout& l) { p = {l.x, l.y}; },
                                             [](const T& p) { return yaml_custom_block_point_layout{p.x, p.y}; }>;
};

struct yaml_custom_block_doc
{
   std::vector<yaml_custom_block_point> points{};

   bool operator==(const yaml_custom_block_doc&) const = default;
};

// custom_write types that the block writers could otherwise lay out themselves: a reflectable struct
// (taken for an object) and a mimic glaze_value_t (looked through to its member).
struct yaml_custom_write_reflectable
{
   double x{};
   double y{};
};

template <>
struct glz::meta<yaml_custom_write_reflectable>
{
   static constexpr bool custom_write = true;
};

struct yaml_custom_write_mimic
{
   double x{};
};

template <>
struct glz::meta<yaml_custom_write_mimic>
{
   static constexpr auto value = &yaml_custom_write_mimic::x;
   static constexpr bool custom_write = true;
};

namespace glz
{
   template <uint32_t Format>
   struct to<Format, yaml_custom_write_reflectable>
   {
      template <auto Opts, class B>
      static void op(auto&&, is_context auto&& ctx, B&& b, auto& ix)
      {
         serialize<Format>::template op<Opts>(std::string_view{"USER_TO"}, ctx, b, ix);
      }
   };

   template <uint32_t Format>
   struct to<Format, yaml_custom_write_mimic>
   {
      template <auto Opts, class B>
      static void op(auto&&, is_context auto&& ctx, B&& b, auto& ix)
      {
         serialize<Format>::template op<Opts>(std::string_view{"USER_TO"}, ctx, b, ix);
      }
   };
}

// glz::custom types whose getters return a scalar, a container, and a nullable object. Like
// yaml_custom_block_point, each must be laid out exactly as the type its getter returns.
struct yaml_custom_scalar_getter
{
   int value{};

   bool operator==(const yaml_custom_scalar_getter&) const = default;
};

template <>
struct glz::meta<yaml_custom_scalar_getter>
{
   using T = yaml_custom_scalar_getter;
   static constexpr auto value = glz::custom<[](T& s, int v) { s.value = v; }, [](const T& s) { return s.value; }>;
};

struct yaml_custom_int_list
{
   std::vector<int> values{};

   bool operator==(const yaml_custom_int_list&) const = default;
};

template <>
struct glz::meta<yaml_custom_int_list>
{
   using T = yaml_custom_int_list;
   static constexpr auto value =
      glz::custom<[](T& s, const std::vector<int>& v) { s.values = v; }, [](const T& s) { return s.values; }>;
};

struct yaml_custom_maybe_point
{
   std::optional<yaml_custom_block_point_layout> value{};

   bool operator==(const yaml_custom_maybe_point&) const = default;
};

template <>
struct glz::meta<yaml_custom_maybe_point>
{
   using T = yaml_custom_maybe_point;
   static constexpr auto value =
      glz::custom<[](T& s, const std::optional<yaml_custom_block_point_layout>& v) { s.value = v; },
                  [](const T& s) { return s.value; }>;
};

// One value of T in every block position: as a member, a map value, and a sequence element, each
// directly and behind std::optional.
template <class T>
struct yaml_block_positions
{
   T member{};
   std::optional<T> optional_member{};
   std::map<std::string, T> map_value{};
   std::map<std::string, std::optional<T>> optional_map_value{};
   std::vector<T> sequence{};
   std::vector<std::optional<T>> optional_sequence{};

   // Constrained because T may have no operator== (the write-only custom_write types). Unconstrained,
   // the defaulted body is instantiated under P2996 reflection even though nothing compares them.
   bool operator==(const yaml_block_positions&) const
      requires std::equality_comparable<T>
   = default;
};

template <class T>
yaml_block_positions<T> yaml_at_every_block_position(const T& v)
{
   return {v, v, {{"k", v}}, {{"k", v}}, {v, v}, {v, std::nullopt, v}};
}

// Writes `custom` and `plain` -- the same data with each glz::custom type replaced by what its getter
// returns -- expecting identical YAML, then expects `custom` to read back unchanged.
template <auto Opts = glz::yaml::yaml_opts{}, class Custom, class Plain>
void expect_custom_writes_as_resolved(const Custom& custom, const Plain& plain)
{
   std::string custom_yaml{};
   expect(!glz::write<Opts>(custom, custom_yaml));
   std::string plain_yaml{};
   expect(!glz::write<Opts>(plain, plain_yaml));
   expect(custom_yaml == plain_yaml) << "custom:\n" << custom_yaml << "plain:\n" << plain_yaml;

   Custom parsed{};
   const auto ec = glz::read<Opts>(parsed, custom_yaml);
   expect(!ec) << glz::format_error(ec, custom_yaml);
   expect(parsed == custom) << custom_yaml;
}

// Struct for empty array tests
struct yaml_empty_array_struct
{
   std::string name{"hello"};
   std::vector<int> items{};
   bool operator==(const yaml_empty_array_struct&) const = default;
};

struct yaml_multi_empty_arrays_struct
{
   std::vector<int> a{};
   std::vector<std::string> b{};
   int x{42};
   bool operator==(const yaml_multi_empty_arrays_struct&) const = default;
};

// A glz::custom getter yielding a nullable, to check that skip_null_members drops a null result the
// same way it drops a plain null member.
struct yaml_nullable_custom
{
   std::optional<int> opt{};
   int plain{7};
   const std::optional<int>& get_opt() const { return opt; }
   void set_opt(std::optional<int> in) { opt = in; }
};

template <>
struct glz::meta<yaml_nullable_custom>
{
   using T = yaml_nullable_custom;
   static constexpr auto value = object("opt", custom<&T::set_opt, &T::get_opt>, "plain", &T::plain);
};

suite yaml_custom_write_tests = [] {
   "yaml_custom_null_getter_is_skipped"_test = [] {
      yaml_nullable_custom obj{};
      std::string yaml;
      expect(!glz::write_yaml(obj, yaml));
      expect(yaml == "plain: 7\n") << yaml;

      constexpr glz::yaml::yaml_opts flow{.flow_style = true};
      expect(!glz::write<flow>(obj, yaml));
      expect(yaml == "{plain: 7}") << yaml;

      constexpr glz::yaml::yaml_opts keep_nulls{.skip_null_members = false};
      expect(!glz::write<keep_nulls>(obj, yaml));
      expect(yaml.find("opt: null") != std::string::npos) << yaml;
   };

   "yaml_custom_lambda_write_inline"_test = [] {
      yaml_custom_lambda_struct obj{"hello", 99};
      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec);
      // Custom type should be written inline (key: value), not on next line
      expect(yaml.find("data: hello|99") != std::string::npos) << yaml;
   };

   "yaml_custom_lambda_roundtrip"_test = [] {
      yaml_custom_lambda_struct original{"test", 42};
      std::string yaml;
      auto ec = glz::write_yaml(original, yaml);
      expect(!ec);

      yaml_custom_lambda_struct parsed{};
      ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed == original);
   };

   "yaml_custom_mixed_struct_roundtrip"_test = [] {
      yaml_custom_mixed_struct original{"widget", {"fast", 10}, 3};
      std::string yaml;
      auto ec = glz::write_yaml(original, yaml);
      expect(!ec);
      // The custom field inside nested struct should be inline
      expect(yaml.find("data: fast|10") != std::string::npos) << yaml;

      yaml_custom_mixed_struct parsed{};
      ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed.name == original.name);
      expect(parsed.item == original.item);
      expect(parsed.count == original.count);
   };

   "yaml_custom_read_struct_roundtrip"_test = [] {
      // Existing custom read struct: write outputs int, read parses string to int
      yaml_custom_read_struct original{};
      original.value = 77;
      std::string yaml;
      auto ec = glz::write_yaml(original, yaml);
      expect(!ec);

      yaml_custom_read_struct parsed{};
      ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed.value == 77);
   };

   "yaml_custom_scalar_sequence_inline"_test = [] {
      std::vector<yaml_custom_scalar_struct> vec{{"a", 1}, {"b", 2}, {"c", 3}};
      std::string yaml;
      auto ec = glz::write_yaml(vec, yaml);
      expect(!ec);
      // Values should be inline after dash, not at column 0
      expect(yaml.find("- 'a:1'") != std::string::npos) << yaml;
      expect(yaml.find("- 'b:2'") != std::string::npos) << yaml;
      // Should NOT have value at column 0 after newline
      expect(yaml.find("\n'") == std::string::npos) << "value should not be at column 0";
   };

   "yaml_custom_scalar_sequence_roundtrip"_test = [] {
      std::vector<yaml_custom_scalar_struct> original{{"x", 10}, {"y", 20}};
      std::string yaml;
      auto ec = glz::write_yaml(original, yaml);
      expect(!ec);

      std::vector<yaml_custom_scalar_struct> parsed;
      ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed.size() == 2u);
      expect(parsed[0] == original[0]);
      expect(parsed[1] == original[1]);
   };

   "yaml_custom_scalar_sequence_in_struct_roundtrip"_test = [] {
      yaml_custom_mixed_struct outer{"container", {"fast", 10}, 5};
      std::string yaml;
      auto ec = glz::write_yaml(outer, yaml);
      expect(!ec);

      yaml_custom_mixed_struct parsed{};
      ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed == outer);
   };

   // Issue #3057: every block position lays a glz::custom type out by the type its getter returns.
   using point = yaml_custom_block_point;
   using layout = yaml_custom_block_point_layout;

   "yaml_custom_object_sequence"_test = [] {
      // Each custom object is a compact block mapping: the first key inline after the dash and the
      // following keys indented to the element's own column. The literal guards against the custom
      // and plain layouts being broken the same way.
      const yaml_custom_block_doc doc{{{1, 2}, {3, 4}}};
      std::string yaml;
      expect(!glz::write_yaml(doc, yaml));
      expect(yaml == "points:\n  - x: 1\n    y: 2\n  - x: 3\n    y: 4\n") << yaml;
      expect_custom_writes_as_resolved(doc, std::map<std::string, std::vector<layout>>{{"points", {{1, 2}, {3, 4}}}});
   };

   "yaml_custom_write_uses_user_to"_test = [] {
      // A custom_write type is written by its user to<Format,T> in every block position, never laid
      // out by its glz::custom getter, its reflected members, or the member its mimic wraps.
      constexpr std::string_view expected =
         "member: USER_TO\n"
         "optional_member: USER_TO\n"
         "map_value:\n  k: USER_TO\n"
         "optional_map_value:\n  k: USER_TO\n"
         "sequence:\n  - USER_TO\n  - USER_TO\n"
         "optional_sequence:\n  - USER_TO\n  - null\n  - USER_TO\n";
      const auto expect_user_to = [&](const auto& value) {
         std::string yaml;
         expect(!glz::write_yaml(yaml_at_every_block_position(value), yaml));
         expect(yaml == expected) << yaml;
      };
      expect_user_to(yaml_custom_write_sequence{1, 2});
      expect_user_to(yaml_custom_write_reflectable{1, 2});
      expect_user_to(yaml_custom_write_mimic{1});
   };

   "yaml_custom_getter_every_block_position"_test = [] {
      expect_custom_writes_as_resolved(yaml_at_every_block_position(point{1, 2}),
                                       yaml_at_every_block_position(layout{1, 2}));
      expect_custom_writes_as_resolved(yaml_at_every_block_position(yaml_custom_scalar_getter{5}),
                                       yaml_at_every_block_position(5));
      expect_custom_writes_as_resolved(yaml_at_every_block_position(yaml_custom_int_list{{1, 2}}),
                                       yaml_at_every_block_position(std::vector<int>{1, 2}));
      expect_custom_writes_as_resolved(yaml_at_every_block_position(yaml_custom_int_list{}),
                                       yaml_at_every_block_position(std::vector<int>{}));
   };

   "yaml_custom_object_nested_sequence"_test = [] {
      expect_custom_writes_as_resolved(std::vector<std::vector<point>>{{{1, 2}, {3, 4}}, {{5, 6}}},
                                       std::vector<std::vector<layout>>{{{1, 2}, {3, 4}}, {{5, 6}}});
   };

   "yaml_custom_object_map_in_sequence"_test = [] {
      expect_custom_writes_as_resolved(std::vector<std::map<std::string, point>>{{{"a", {1, 2}}, {"b", {3, 4}}}},
                                       std::vector<std::map<std::string, layout>>{{{"a", {1, 2}}, {"b", {3, 4}}}});
   };

   "yaml_custom_nullable_getter_in_sequence"_test = [] {
      expect_custom_writes_as_resolved(std::vector<yaml_custom_maybe_point>{{layout{1, 2}}, {}},
                                       std::vector<std::optional<layout>>{layout{1, 2}, std::nullopt});
   };

   "yaml_custom_object_sequence_indent_width"_test = [] {
      constexpr glz::yaml::yaml_opts opts{.indent_width = 4};
      expect_custom_writes_as_resolved<opts>(yaml_custom_block_doc{{{1, 2}, {3, 4}}},
                                             std::map<std::string, std::vector<layout>>{{"points", {{1, 2}, {3, 4}}}});
   };
};

suite yaml_empty_array_tests = [] {
   "empty_array_field_inline"_test = [] {
      yaml_empty_array_struct obj{};
      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec);
      expect(yaml == "name: hello\nitems: []\n") << yaml;
   };

   "empty_array_field_roundtrip"_test = [] {
      yaml_empty_array_struct original{};
      std::string yaml;
      auto ec = glz::write_yaml(original, yaml);
      expect(!ec);

      yaml_empty_array_struct parsed{};
      ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed == original);
   };

   "non_empty_array_field_unchanged"_test = [] {
      yaml_empty_array_struct obj{"hello", {1, 2, 3}};
      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec);
      expect(yaml == "name: hello\nitems:\n  - 1\n  - 2\n  - 3\n") << yaml;
   };

   "multiple_empty_arrays"_test = [] {
      yaml_multi_empty_arrays_struct obj{};
      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec);
      expect(yaml == "a: []\nb: []\nx: 42\n") << yaml;
   };
};

struct yaml_missing_keys_two
{
   int a{};
   std::string b{};
};

struct yaml_missing_keys_three
{
   int i{};
   double d{};
   std::string hello{};
};

struct yaml_nullable_keys
{
   double req{};
   std::optional<double> opt{};
   double req2{};
   std::optional<double> opt2{};
};

struct yaml_inner
{
   int x{};
   int y{};
};

struct yaml_outer
{
   std::string name{};
   yaml_inner inner{};
};

struct yaml_with_shared_ptr
{
   int a{};
   std::shared_ptr<int> b{};
};

suite yaml_error_on_missing_keys_block = [] {
   "block_missing_one_key"_test = [] {
      yaml_missing_keys_two data{};
      std::string yaml = R"(a: 101
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "b");
   };

   "block_all_keys_present"_test = [] {
      yaml_missing_keys_two data{};
      std::string yaml = R"(a: 42
b: hello
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.a == 42);
      expect(data.b == "hello");
   };

   "block_all_keys_present_reversed_order"_test = [] {
      yaml_missing_keys_two data{};
      std::string yaml = R"(b: world
a: 99
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.a == 99);
      expect(data.b == "world");
   };

   "block_three_fields_missing_first"_test = [] {
      yaml_missing_keys_three data{};
      std::string yaml = R"(d: 3.14
hello: world
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "i");
   };

   "block_three_fields_missing_middle"_test = [] {
      yaml_missing_keys_three data{};
      std::string yaml = R"(i: 42
hello: world
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "d");
   };

   "block_three_fields_missing_last"_test = [] {
      yaml_missing_keys_three data{};
      std::string yaml = R"(i: 42
d: 3.14
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "hello");
   };

   "block_three_fields_all_present"_test = [] {
      yaml_missing_keys_three data{};
      std::string yaml = R"(i: 287
d: 3.14
hello: Hello World
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.i == 287);
      expect(data.d == 3.14);
      expect(data.hello == "Hello World");
   };

   "block_disabled_does_not_error"_test = [] {
      yaml_missing_keys_two data{};
      std::string yaml = R"(a: 101
)";
      auto err = glz::read_yaml(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.a == 101);
   };
};

suite yaml_error_on_missing_keys_flow = [] {
   "flow_missing_one_key"_test = [] {
      yaml_missing_keys_two data{};
      std::string yaml = R"({a: 101})";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "b");
   };

   "flow_all_keys_present"_test = [] {
      yaml_missing_keys_two data{};
      std::string yaml = R"({a: 42, b: hello})";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.a == 42);
      expect(data.b == "hello");
   };

   "flow_all_keys_present_reversed"_test = [] {
      yaml_missing_keys_two data{};
      std::string yaml = R"({b: world, a: 99})";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.a == 99);
      expect(data.b == "world");
   };

   "flow_empty_mapping"_test = [] {
      yaml_missing_keys_two data{};
      std::string yaml = R"({})";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "a");
   };

   "flow_three_fields_missing_middle"_test = [] {
      yaml_missing_keys_three data{};
      std::string yaml = R"({i: 42, hello: world})";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "d");
   };

   "flow_three_fields_all_present"_test = [] {
      yaml_missing_keys_three data{};
      std::string yaml = R"({i: 287, d: 3.14, hello: Hello World})";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.i == 287);
      expect(data.d == 3.14);
      expect(data.hello == "Hello World");
   };
};

suite yaml_error_on_missing_keys_nullable = [] {
   "optional_not_required_block"_test = [] {
      yaml_nullable_keys data{};
      std::string yaml = R"(req: 1
req2: 2
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.req == 1.0);
      expect(data.req2 == 2.0);
      expect(!data.opt.has_value());
      expect(!data.opt2.has_value());
   };

   "optional_not_required_flow"_test = [] {
      yaml_nullable_keys data{};
      std::string yaml = R"({req: 1, req2: 2})";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
   };

   "required_missing_with_optional_present"_test = [] {
      yaml_nullable_keys data{};
      std::string yaml = R"(opt: 1
req2: 2
opt2: 3
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "req");
   };

   "all_present_including_optional"_test = [] {
      yaml_nullable_keys data{};
      std::string yaml = R"(req: 10
opt: 20
req2: 30
opt2: 40
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.req == 10.0);
      expect(data.opt.value() == 20.0);
      expect(data.req2 == 30.0);
      expect(data.opt2.value() == 40.0);
   };

   "shared_ptr_not_required"_test = [] {
      yaml_with_shared_ptr data{};
      std::string yaml = R"(a: 42
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.a == 42);
      expect(data.b == nullptr);
   };
};

suite yaml_error_on_missing_keys_nested = [] {
   "nested_inner_key_missing"_test = [] {
      yaml_outer data{};
      std::string yaml = R"(name: test
inner:
  x: 1
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "y");
   };

   "nested_all_present"_test = [] {
      yaml_outer data{};
      std::string yaml = R"(name: test
inner:
  x: 1
  y: 2
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.name == "test");
      expect(data.inner.x == 1);
      expect(data.inner.y == 2);
   };

   "nested_outer_key_missing"_test = [] {
      yaml_outer data{};
      std::string yaml = R"(inner:
  x: 1
  y: 2
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "name");
   };

   "nested_flow_inner"_test = [] {
      yaml_outer data{};
      std::string yaml = R"(name: test
inner: {x: 1, y: 2}
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.inner.x == 1);
      expect(data.inner.y == 2);
   };

   "nested_flow_inner_missing"_test = [] {
      yaml_outer data{};
      std::string yaml = R"(name: test
inner: {x: 1}
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "y");
   };
};

suite yaml_error_on_missing_keys_unknown_keys = [] {
   "block_unknown_key_with_missing"_test = [] {
      yaml_inner data{};
      std::string yaml = R"(x: 1
z: 99
)";
      auto err = glz::read_yaml<glz::opts{.error_on_unknown_keys = false, .error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "y");
   };

   "block_unknown_key_all_present"_test = [] {
      yaml_inner data{};
      std::string yaml = R"(x: 1
y: 2
z: 99
)";
      auto err = glz::read_yaml<glz::opts{.error_on_unknown_keys = false, .error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.x == 1);
      expect(data.y == 2);
   };

   "flow_unknown_key_with_missing"_test = [] {
      yaml_inner data{};
      std::string yaml = R"({x: 1, z: 99})";
      auto err = glz::read_yaml<glz::opts{.error_on_unknown_keys = false, .error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "y");
   };

   "flow_unknown_key_all_present"_test = [] {
      yaml_inner data{};
      std::string yaml = R"({x: 1, y: 2, z: 99})";
      auto err = glz::read_yaml<glz::opts{.error_on_unknown_keys = false, .error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
   };
};

suite yaml_error_on_missing_keys_vector = [] {
   "vector_all_elements_complete"_test = [] {
      std::vector<yaml_inner> data{};
      std::string yaml = R"(- x: 1
  y: 2
- x: 3
  y: 4
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.size() == 2);
      expect(data[0].x == 1);
      expect(data[0].y == 2);
      expect(data[1].x == 3);
      expect(data[1].y == 4);
   };

   "vector_second_element_missing_key"_test = [] {
      std::vector<yaml_inner> data{};
      std::string yaml = R"(- x: 1
  y: 2
- x: 3
)";
      auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "y");
   };
};

suite yaml_error_on_missing_keys_yaml_opts = [] {
   "yaml_opts_block"_test = [] {
      yaml_missing_keys_two data{};
      std::string yaml = R"(a: 101
)";
      auto err = glz::read_yaml<glz::yaml::yaml_opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "b");
   };

   "yaml_opts_flow"_test = [] {
      yaml_missing_keys_two data{};
      std::string yaml = R"({a: 101})";
      auto err = glz::read_yaml<glz::yaml::yaml_opts{.error_on_missing_keys = true}>(data, yaml);
      expect(err.ec == glz::error_code::missing_key);
      expect(std::string_view{err.custom_error_message} == "b");
   };

   "yaml_opts_success"_test = [] {
      yaml_missing_keys_two data{};
      std::string yaml = R"(a: 42
b: hello
)";
      auto err = glz::read_yaml<glz::yaml::yaml_opts{.error_on_missing_keys = true}>(data, yaml);
      expect(!err) << glz::format_error(err, yaml);
      expect(data.a == 42);
      expect(data.b == "hello");
   };
};

suite yaml_error_on_missing_keys_format_error =
   [] {
      "format_error_block_missing_b"_test =
         [] {
            yaml_missing_keys_two data{};
            std::string yaml = R"(a: 101
)";
            auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
            expect(err.ec == glz::error_code::missing_key);
            auto msg = glz::format_error(err, yaml);
            expect(msg == R"(1:7: missing_key
   a: 101
         ^ b)") << msg;
         };

      "format_error_block_missing_hello"_test = [] {
         yaml_missing_keys_three data{};
         std::string yaml = R"(i: 1
d: 2.0
)";
         auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
         expect(err.ec == glz::error_code::missing_key);
         auto msg = glz::format_error(err, yaml);
         expect(msg == R"(2:7: missing_key
   d: 2.0
         ^ hello)")
            << msg;
      };

      "format_error_flow_missing_b"_test = [] {
         yaml_missing_keys_two data{};
         std::string yaml = R"({a: 101})";
         auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
         expect(err.ec == glz::error_code::missing_key);
         auto msg = glz::format_error(err, yaml);
         expect(msg == R"(1:9: missing_key
   {a: 101}
           ^ b)")
            << msg;
      };

      "format_error_flow_empty"_test = [] {
         yaml_missing_keys_two data{};
         std::string yaml = R"({})";
         auto err = glz::read_yaml<glz::opts{.error_on_missing_keys = true}>(data, yaml);
         expect(err.ec == glz::error_code::missing_key);
         auto msg = glz::format_error(err, yaml);
         expect(msg == R"(1:3: missing_key
   {}
     ^ a)") << msg;
      };
   };

// merge-in-meta YAML roundtrip

namespace merge_meta_yaml_test
{
   struct Species
   {
      std::string name{};
      int legs{};
   };

   struct Appearance
   {
      double weight{};
      std::string color{};
   };

   struct BearRecord
   {
      Species species{};
      Appearance appearance{};
   };
}

template <>
struct glz::meta<merge_meta_yaml_test::BearRecord>
{
   using T = merge_meta_yaml_test::BearRecord;
   static constexpr auto value = glz::merge{&T::species, &T::appearance};
};

suite merge_meta_yaml_tests = [] {
   using namespace merge_meta_yaml_test;

   "merge_meta_yaml_roundtrip"_test = [] {
      BearRecord original{};
      original.species.name = "Sloth";
      original.species.legs = 4;
      original.appearance.weight = 120.0;
      original.appearance.color = "tan";

      std::string yaml{};
      expect(not glz::write_yaml(original, yaml));

      BearRecord restored{};
      expect(not glz::read_yaml(restored, yaml));
      expect(restored.species.name == original.species.name);
      expect(restored.species.legs == original.species.legs);
      expect(restored.appearance.weight == original.appearance.weight);
      expect(restored.appearance.color == original.appearance.color);
   };
};

namespace yaml_skip_marker_tests
{
   struct marker
   {
      struct glaze
      {
         static constexpr auto value = glz::skip{};
      };
   };

   struct settings
   {
      marker m{};
      bool active{true};
      int count{42};
      std::string name{"hello"};
   };
}

// Issue #2539: types opted out of serialization via meta::value = glz::skip{}
// must round-trip correctly in YAML.
suite yaml_skip_marker_suite = [] {
   using namespace yaml_skip_marker_tests;
   "yaml skip-marker roundtrip"_test = [] {
      settings original{.active = false, .count = 7, .name = "world"};
      std::string yaml{};
      expect(not glz::write_yaml(original, yaml));
      // Marker key must not appear in the output.
      expect(yaml.find("m:") == std::string::npos) << yaml;

      settings decoded{};
      expect(not glz::read_yaml(decoded, yaml));
      expect(decoded.active == false);
      expect(decoded.count == 7);
      expect(decoded.name == "world");
   };
};

suite yaml_tagged_variant_suite = [] {
   using namespace yaml_tagged_variant_tests;

   "tagged read: tag first"_test = [] {
      tagged_variant v{};
      const std::string yaml = "action: DELETE\ndata: the_internet\n";
      expect(!glz::read_yaml(v, yaml));
      expect(std::holds_alternative<delete_action>(v));
      expect(std::get<delete_action>(v).data == "the_internet");
   };

   "tagged read: tag at end"_test = [] {
      tagged_variant v{};
      const std::string yaml = "data: the_internet\naction: DELETE\n";
      expect(!glz::read_yaml(v, yaml));
      expect(std::holds_alternative<delete_action>(v));
      expect(std::get<delete_action>(v).data == "the_internet");
   };

   "tagged read: nested mapping value"_test = [] {
      tagged_variant v{};
      const std::string yaml = "action: PUT\ndata:\n  x: 100\n  y: 200\n";
      expect(!glz::read_yaml(v, yaml));
      expect(std::holds_alternative<put_action>(v));
      expect(std::get<put_action>(v).data.at("x") == 100);
      expect(std::get<put_action>(v).data.at("y") == 200);
   };

   "tagged read: flow style"_test = [] {
      tagged_variant v{};
      expect(!glz::read_yaml(v, std::string("{action: DELETE, data: the_internet}")));
      expect(std::holds_alternative<delete_action>(v));
      expect(std::get<delete_action>(v).data == "the_internet");

      tagged_variant v2{};
      expect(!glz::read_yaml(v2, std::string("{data: the_internet, action: DELETE}")));
      expect(std::holds_alternative<delete_action>(v2));
   };

   "tagged read: automatic ids with monostate"_test = [] {
      tagged_variant_auto v = put_action{};
      expect(!glz::read_yaml(v, std::string("type: NONE\n")));
      expect(std::holds_alternative<std::monostate>(v));

      tagged_variant_auto v2{};
      expect(!glz::read_yaml(v2, std::string("type: PUT\ndata:\n  x: 1\n")));
      expect(std::holds_alternative<put_action>(v2));
      expect(std::get<put_action>(v2).data.at("x") == 1);
   };

   "tagged read: tag is also a member"_test = [] {
      tagged_object v{};
      expect(!glz::read_yaml(v, std::string("tag: A\na: 2\n")));
      expect(std::holds_alternative<option_a>(v));
      expect(std::get<option_a>(v).a == 2);
      // The discriminator value is also stored in the matching member.
      expect(std::get<option_a>(v).tag == "A");
   };

   "tagged read: integral ids"_test = [] {
      int_tagged v{};
      expect(!glz::read_yaml(v, std::string("code: 20\nreason: bye\n")));
      expect(std::holds_alternative<event_close>(v));
      expect(std::get<event_close>(v).reason == "bye");

      int_tagged v2{};
      expect(!glz::read_yaml(v2, std::string("code: 10\nfd: 7\n")));
      expect(std::holds_alternative<event_open>(v2));
      expect(std::get<event_open>(v2).fd == 7);
   };

   "tagged read: unknown id errors"_test = [] {
      tagged_variant v{};
      const auto ec = glz::read_yaml(v, std::string("action: NOPE\ndata: x\n"));
      expect(ec == glz::error_code::no_matching_variant_type);
   };

   "tagged write: block emits discriminator"_test = [] {
      tagged_variant v = delete_action{{"the_internet"}};
      std::string yaml;
      expect(!glz::write_yaml(v, yaml));
      expect(yaml == "action: DELETE\ndata: the_internet\n") << yaml;
   };

   "tagged write: flow emits discriminator"_test = [] {
      tagged_variant v = delete_action{{"the_internet"}};
      std::string yaml;
      expect(!glz::write<glz::yaml::yaml_opts{.flow_style = true}>(v, yaml));
      expect(yaml == "{action: DELETE, data: the_internet}") << yaml;
   };

   "tagged write: integral id"_test = [] {
      int_tagged v = event_close{{"bye"}};
      std::string yaml;
      expect(!glz::write_yaml(v, yaml));
      expect(yaml == "code: 20\nreason: bye\n") << yaml;
   };

   "tagged roundtrip: block and flow"_test = [] {
      const std::vector<tagged_variant> values{put_action{{{"x", 1}, {"y", 2}}}, delete_action{{"net"}}};
      for (const auto& original : values) {
         std::string block;
         expect(!glz::write_yaml(original, block));
         tagged_variant from_block{};
         expect(!glz::read_yaml(from_block, block)) << block;
         expect(from_block == original);

         std::string flow;
         expect(!glz::write<glz::yaml::yaml_opts{.flow_style = true}>(original, flow));
         tagged_variant from_flow{};
         expect(!glz::read_yaml(from_flow, flow)) << flow;
         expect(from_flow == original);
      }
   };

   "tagged roundtrip: nested as struct member"_test = [] {
      const holder original{delete_action{{"member"}}};
      std::string yaml;
      expect(!glz::write_yaml(original, yaml));
      holder decoded{};
      expect(!glz::read_yaml(decoded, yaml)) << yaml;
      expect(decoded == original);
   };

   "tagged roundtrip: sequence of variants"_test = [] {
      const std::vector<tagged_variant> original{put_action{{{"a", 1}}}, delete_action{{"x"}}};
      std::string yaml;
      expect(!glz::write_yaml(original, yaml));
      std::vector<tagged_variant> decoded;
      expect(!glz::read_yaml(decoded, yaml)) << yaml;
      expect(decoded == original);
   };

   "tagged read: discriminator after other members"_test = [] {
      // The discriminator may appear after other members, including within sequence items.
      const std::string yaml = "- data: alpha\n  action: DELETE\n- data: beta\n  action: DELETE\n";
      std::vector<tagged_variant> decoded;
      const auto ec = glz::read_yaml(decoded, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(decoded.size() == 2);
      expect(std::holds_alternative<delete_action>(decoded.at(0)));
      expect(std::holds_alternative<delete_action>(decoded.at(1)));
      expect(std::get<delete_action>(decoded.at(0)).data == "alpha");
      expect(std::get<delete_action>(decoded.at(1)).data == "beta");
   };

   "tagged read: tag first with extra dash spacing"_test = [] {
      // Extra spaces after the dash put the first key (the discriminator) at a column that is not
      // dash_indent + 1. The variant op recovers that column from the buffer and parses the
      // alternative at it, so the tag's inline value does not fold the following sibling entry, and
      // the next sequence item is still recognized as a dedent.
      const std::string yaml =
         "-   action: PUT\n"
         "    data:\n"
         "      x: 7\n"
         "-   action: DELETE\n"
         "    data: gone\n";
      std::vector<tagged_variant> decoded;
      const auto ec = glz::read_yaml(decoded, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(decoded.size() == 2);
      expect(std::holds_alternative<put_action>(decoded.at(0)));
      // A regression here over-folds `data` into the tag's value, leaving the map empty; check the
      // key is present first so the failure reports cleanly instead of throwing from at().
      const auto& put_data = std::get<put_action>(decoded.at(0)).data;
      expect(put_data.contains("x")) << "data folded into the discriminator value";
      if (put_data.contains("x")) {
         expect(put_data.at("x") == 7);
      }
      expect(std::holds_alternative<delete_action>(decoded.at(1)));
      expect(std::get<delete_action>(decoded.at(1)).data == "gone");
   };

   "tagged read: tag skipped but other unknown keys still error"_test = [] {
      // error_on_unknown_keys is true by default. The discriminator key is skipped (not a field of
      // delete_action), but a genuinely unknown key must still be rejected.
      tagged_variant ok{};
      expect(!glz::read_yaml(ok, std::string("action: DELETE\ndata: kept\n")));
      expect(std::holds_alternative<delete_action>(ok));

      tagged_variant bad{};
      const auto ec = glz::read_yaml(bad, std::string("action: DELETE\ndata: kept\nbogus: 1\n"));
      expect(ec == glz::error_code::unknown_key);
   };
};
