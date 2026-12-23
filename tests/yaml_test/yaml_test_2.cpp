// Glaze Library
// For the license information refer to glaze.hpp

#include "yaml_test_common.hpp"

struct nested_generic_member
{
   glz::generic c{};
};

template <>
struct glz::meta<nested_generic_member>
{
   using T = nested_generic_member;
   static constexpr auto value = object("c", &T::c);
};

struct struct_with_nested_generic
{
   nested_generic_member b{};
};

template <>
struct glz::meta<struct_with_nested_generic>
{
   using T = struct_with_nested_generic;
   static constexpr auto value = object("b", &T::b);
};

struct reflectable_config
{
   std::vector<int> servers{};
};

// ============================================================
// Boolean Variations Tests
// ============================================================

suite yaml_boolean_tests = [] {
   "bool_yes"_test = [] {
      bool value{};
      std::string yaml = "yes";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == true);
   };

   "bool_no"_test = [] {
      bool value{true};
      std::string yaml = "no";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == false);
   };

   "bool_on"_test = [] {
      bool value{};
      std::string yaml = "on";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == true);
   };

   "bool_off"_test = [] {
      bool value{true};
      std::string yaml = "off";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == false);
   };

   "bool_True"_test = [] {
      bool value{};
      std::string yaml = "True";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == true);
   };

   "bool_False"_test = [] {
      bool value{true};
      std::string yaml = "False";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == false);
   };

   "bool_TRUE"_test = [] {
      bool value{};
      std::string yaml = "TRUE";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == true);
   };

   "bool_FALSE"_test = [] {
      bool value{true};
      std::string yaml = "FALSE";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == false);
   };
};

// ============================================================
// Indentation and Whitespace Tests
// ============================================================

suite yaml_whitespace_tests = [] {
   "extra_whitespace_in_mapping"_test = [] {
      std::string yaml = R"(x:    42
y:   3.14
name:   test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
      expect(obj.name == "test");
   };

   "leading_whitespace"_test = [] {
      std::string yaml = R"(   x: 1
   y: 2.0
   name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 1);
   };

   "trailing_newlines"_test = [] {
      std::string yaml = "x: 1\ny: 2.0\nname: test\n\n\n";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 1);
   };

   "tabs_in_values"_test = [] {
      std::string yaml = "x:\t42\ny:\t3.14\nname:\ttest";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
   };
};

// ============================================================
// Document Markers Tests
// ============================================================

suite yaml_document_tests = [] {
   "document_start_marker"_test = [] {
      std::string yaml = R"(---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
   };

   "document_start_inline_first_key"_test = [] {
      std::string yaml = R"(--- key: value
next: item)";
      glz::generic parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(bool(ec));
   };

   "document_end_marker"_test = [] {
      std::string yaml = R"(x: 42
y: 3.14
name: test
...)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
   };

   "both_markers"_test = [] {
      std::string yaml = R"(---
x: 42
y: 3.14
name: test
...)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
   };

   // YAML directive tests
   "yaml_version_directive"_test = [] {
      std::string yaml = R"(%YAML 1.2
---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
      expect(obj.name == "test");
   };

   "yaml_tag_directive"_test = [] {
      std::string yaml = R"(%TAG ! tag:example.com,2000:
---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
   };

   "yaml_multiple_directives"_test = [] {
      std::string yaml = R"(%YAML 1.2
%TAG ! tag:example.com,2000:
%TAG !! tag:yaml.org,2002:
---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
   };

   "yaml_directive_with_generic"_test = [] {
      std::string yaml = R"(%YAML 1.2
---
name: Alice)";
      glz::generic parsed;
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 1u);
      expect(std::get<std::string>(obj.at("name").data) == "Alice");
   };

   "yaml_directive_with_blank_lines"_test = [] {
      std::string yaml = R"(%YAML 1.2

---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
   };

   // YAML 1.1 should be accepted (per spec)
   "yaml_directive_version_1_1"_test = [] {
      std::string yaml = R"(%YAML 1.1
---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
   };

   // Higher minor versions should be accepted (per spec: process with warning)
   "yaml_directive_version_1_3"_test = [] {
      std::string yaml = R"(%YAML 1.3
---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
   };

   // Duplicate %YAML directive is an error (per spec)
   "yaml_directive_duplicate_error"_test = [] {
      std::string yaml = R"(%YAML 1.2
%YAML 1.2
---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(bool(ec)) << "Duplicate %YAML directive should be an error";
   };

   // %YAML with major version > 1 should be rejected (per spec)
   "yaml_directive_major_version_2_error"_test = [] {
      std::string yaml = R"(%YAML 2.0
---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(bool(ec)) << "%YAML 2.0 should be rejected";
   };

   // %YAML with major version 3 should be rejected
   "yaml_directive_major_version_3_error"_test = [] {
      std::string yaml = R"(%YAML 3.0
---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(bool(ec)) << "%YAML 3.0 should be rejected";
   };

   // A long version number must not wrap past the major version check. The accumulator used to be
   // an unbounded int, so a value congruent to 0 or 1 mod 2^32 overflowed -- undefined behavior --
   // and came back inside the accepted range: "%YAML 4294967296.0" was read as major version 0.
   "yaml_directive_major_version_overflow_error"_test = [] {
      for (std::string_view version : {"4294967296", // 2^32, wrapped to 0
                                       "4294967297", // 2^32 + 1, wrapped to 1
                                       "8589934592", // 2^33, wrapped to 0
                                       "2147483648", // 2^31
                                       "18446744073709551616", // 2^64, 20 digits, wrapped to 0
                                       "18446744073709551617", // 2^64 + 1, wrapped to 1
                                       "99999999999999999999"}) {
         const std::string yaml = "%YAML " + std::string{version} + ".0\n---\nx: 42\ny: 3.14\nname: test";
         simple_struct obj{};
         auto ec = glz::read_yaml(obj, yaml);
         expect(bool(ec)) << "%YAML " << version << ".0 should be rejected";
      }
   };

   // Clamping the accumulator must not disturb versions that are in range, including the zero
   // padding the grammar allows (the version is digits '.' digits, with no leading-zero rule).
   "yaml_directive_major_version_padded"_test = [] {
      for (std::string_view version : {"01.2", "001.2", "00000000000000000001.2"}) {
         const std::string yaml = "%YAML " + std::string{version} + "\n---\nx: 42\ny: 3.14\nname: test";
         simple_struct obj{};
         auto ec = glz::read_yaml(obj, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(obj.x == 42);
      }

      // Padding far longer than the clamp bound: the two are unrelated, since leading zeros never
      // advance the accumulator. The matching out-of-range case must still be rejected.
      {
         const std::string yaml = "%YAML " + std::string(200, '0') + "1.2\n---\nx: 42\ny: 3.14\nname: test";
         simple_struct obj{};
         auto ec = glz::read_yaml(obj, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(obj.x == 42);
      }
      {
         const std::string yaml = "%YAML " + std::string(200, '0') + "2.0\n---\nx: 42\ny: 3.14\nname: test";
         simple_struct obj{};
         expect(bool(glz::read_yaml(obj, yaml))) << "padded major 2 should be rejected";
      }

      // Multi-digit majors are still out of range, on both sides of the clamp.
      for (std::string_view version : {"10.0", "11.0", "99.0", "100.0", "101.0"}) {
         const std::string yaml = "%YAML " + std::string{version} + "\n---\nx: 42\ny: 3.14\nname: test";
         simple_struct obj{};
         auto ec = glz::read_yaml(obj, yaml);
         expect(bool(ec)) << "%YAML " << version << " should be rejected";
      }
   };

   // Major version 0 is accepted: the spec only requires rejecting a version this parser is too
   // old to understand, and 0 is not that. Pinned here because the all-zeros digit run is the one
   // accepted input that reaches the clamped accumulator, so a change to the clamp would show up.
   "yaml_directive_major_version_zero"_test = [] {
      for (std::string_view version : {"0.1", "0.0", "00.1", "000.2"}) {
         const std::string yaml = "%YAML " + std::string{version} + "\n---\nx: 42\ny: 3.14\nname: test";
         simple_struct obj{};
         auto ec = glz::read_yaml(obj, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(obj.x == 42);
      }
   };

   // Unknown directives should be silently ignored (per spec)
   "yaml_directive_unknown_ignored"_test = [] {
      std::string yaml = R"(%FOOBAR some params here
---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
   };

   // Multiple unknown directives should be ignored
   "yaml_directive_multiple_unknown_ignored"_test = [] {
      std::string yaml = R"(%FOO bar
%BAZ qux
%YAML 1.2
%ANOTHER directive
---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
   };

   // %YAML 1.0 should be accepted (major version 1)
   "yaml_directive_version_1_0"_test = [] {
      std::string yaml = R"(%YAML 1.0
---
x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
   };
};

// ============================================================
// Mixed Flow and Block Style Tests
// ============================================================

suite yaml_mixed_style_tests = [] {
   "flow_in_block_mapping"_test = [] {
      std::string yaml = R"(title: Test
data: {x: 1, y: 2.0, name: inner}
numbers: [1, 2, 3])";
      nested_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.title == "Test");
      expect(obj.data.x == 1);
      expect(obj.numbers.size() == 3);
   };

   "vector_of_maps_write"_test = [] {
      std::vector<std::map<std::string, int>> original{{{"a", 1}, {"b", 2}}, {{"a", 3}, {"b", 4}}};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);
      // Verify write output
      expect(yaml.find("a:") != std::string::npos);
      expect(yaml.find("b:") != std::string::npos);
   };
};

// ============================================================
// Anchor and Alias Tests (if supported)
// ============================================================

// Anchor/Alias Tests (source span replay)

suite yaml_anchor_tests = [] {
   "scalar_anchor_alias_string"_test = [] {
      std::string yaml = R"(anchor: &a hello
alias: *a)";
      std::map<std::string, std::string> obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj["anchor"] == "hello");
      expect(obj["alias"] == "hello");
   };

   "scalar_anchor_alias_int"_test = [] {
      std::string yaml = R"(anchor: &a 42
alias: *a)";
      std::map<std::string, int> obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj["anchor"] == 42);
      expect(obj["alias"] == 42);
   };

   "scalar_anchor_alias_double"_test = [] {
      std::string yaml = R"(anchor: &a 3.14
alias: *a)";
      std::map<std::string, double> obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj["anchor"] == 3.14);
      expect(obj["alias"] == 3.14);
   };

   "scalar_anchor_alias_bool"_test = [] {
      std::string yaml = R"(anchor: &a true
alias: *a)";
      std::map<std::string, bool> obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj["anchor"] == true);
      expect(obj["alias"] == true);
   };

   "scalar_anchor_alias_generic"_test = [] {
      std::string yaml = R"(first: &anchor Value
second: *anchor)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("ERROR");
      expect(json == R"({"first":"Value","second":"Value"})") << json;
   };

   "anchor_on_flow_mapping"_test = [] {
      std::string yaml = R"(root: &m {key1: val1, key2: val2}
alias: *m)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("ERROR");
      expect(json == R"({"root":{"key1":"val1","key2":"val2"},"alias":{"key1":"val1","key2":"val2"}})") << json;
   };

   "anchor_on_flow_sequence"_test = [] {
      std::string yaml = R"(root: &s [1, 2, 3]
alias: *s)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("ERROR");
      expect(json == R"({"root":[1,2,3],"alias":[1,2,3]})") << json;
   };

   "multiple_anchors"_test = [] {
      std::string yaml = R"(a: &x hello
b: &y world
c: *x
d: *y)";
      std::map<std::string, std::string> obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj["a"] == "hello");
      expect(obj["b"] == "world");
      expect(obj["c"] == "hello");
      expect(obj["d"] == "world");
   };

   "anchor_override"_test = [] {
      std::string yaml = R"(a: &x first
b: *x
c: &x second
d: *x)";
      std::map<std::string, std::string> obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj["a"] == "first");
      expect(obj["b"] == "first");
      expect(obj["c"] == "second");
      expect(obj["d"] == "second");
   };

   "anchor_double_quoted"_test = [] {
      std::string yaml = "a: &q \"hello world\"\nb: *q";
      std::map<std::string, std::string> obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj["a"] == "hello world");
      expect(obj["b"] == "hello world");
   };

   "anchor_single_quoted"_test = [] {
      std::string yaml = "a: &q 'hello world'\nb: *q";
      std::map<std::string, std::string> obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj["a"] == "hello world");
      expect(obj["b"] == "hello world");
   };

   "undefined_alias_error"_test = [] {
      std::string yaml = "a: *nonexistent";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(bool(ec)) << "Expected error for undefined alias";
   };

   "anchor_on_alias_error"_test = [] {
      std::string yaml = "key1: &a value\nkey2: &b *a";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(bool(ec)) << "Expected error for anchor on alias";
   };

   "nested_anchor_reference"_test = [] {
      std::string yaml = R"(outer:
  inner: &val deep
ref: *val)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("ERROR");
      expect(json == R"({"outer":{"inner":"deep"},"ref":"deep"})") << json;
   };

   "aliases_in_block_sequence"_test = [] {
      std::string yaml = R"(- &a hello
- &b world
- *a
- *b)";
      std::vector<std::string> obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.size() == 4);
      expect(obj[0] == "hello");
      expect(obj[1] == "world");
      expect(obj[2] == "hello");
      expect(obj[3] == "world");
   };

   "anchor_on_sequence_value"_test = [] {
      std::string yaml = R"(&seq
- a)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("ERROR");
      expect(json == R"(["a"])") << json;
   };

   "document_start_anchor"_test = [] {
      std::string yaml = R"(--- &seq
- a)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("ERROR");
      expect(json == R"(["a"])") << json;
   };

   "spec_2_10_sammy_sosa"_test = [] {
      std::string yaml = R"(---
hr:
  - Mark McGwire
  - &SS Sammy Sosa
rbi:
  - *SS
  - Ken Griffey)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("ERROR");
      expect(json == R"({"hr":["Mark McGwire","Sammy Sosa"],"rbi":["Sammy Sosa","Ken Griffey"]})") << json;
   };

   "anchor_on_flow_map_typed"_test = [] {
      std::string yaml = R"(root: &m {x: 1, y: 2}
copy: *m)";
      std::map<std::string, std::map<std::string, int>> obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj["root"]["x"] == 1);
      expect(obj["root"]["y"] == 2);
      expect(obj["copy"]["x"] == 1);
      expect(obj["copy"]["y"] == 2);
   };

   "anchor_on_flow_seq_typed"_test = [] {
      std::string yaml = R"(root: &s [10, 20, 30]
copy: *s)";
      std::map<std::string, std::vector<int>> obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj["root"].size() == 3);
      expect(obj["root"][0] == 10);
      expect(obj["copy"].size() == 3);
      expect(obj["copy"][2] == 30);
   };

   "anchor_skip_unknown_key"_test = [] {
      // Test that skip_yaml_value handles anchors/aliases when skipping
      std::string yaml = R"(x: 1
y: 1.0
name: &a skipped
extra: *a)";
      simple_struct obj{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 1);
      expect(obj.y == 1.0);
      expect(obj.name == "skipped");
   };

   // https://github.com/stephenberry/glaze/issues/2352
   "skip_unknown_indentless_sequence"_test = [] {
      // Unindented sequence under unknown key
      {
         std::string yaml = R"(---
x: 1
y: 1.0
name: foo
c:
- baz
...)";
         simple_struct data{};
         auto ec = glz::read_yaml<glz::yaml::yaml_opts{.error_on_unknown_keys = false}>(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.x == 1);
         expect(data.y == 1.0);
         expect(data.name == "foo");
      }

      // Multiple items in unknown indentless sequence
      {
         std::string yaml = R"(x: 1
c:
- baz1
- baz2
y: 2.0
name: bar)";
         simple_struct data{};
         auto ec = glz::read_yaml<glz::yaml::yaml_opts{.error_on_unknown_keys = false}>(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.x == 1);
         expect(data.y == 2.0);
         expect(data.name == "bar");
      }

      // Unknown key with indented (normal) block sequence on next line
      {
         std::string yaml = R"(x: 1
c:
  - baz1
  - baz2
y: 2.0
name: bar)";
         simple_struct data{};
         auto ec = glz::read_yaml<glz::yaml::yaml_opts{.error_on_unknown_keys = false}>(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.x == 1);
         expect(data.y == 2.0);
         expect(data.name == "bar");
      }
   };

   // https://github.com/stephenberry/glaze/issues/2356
   "known_field_indentless_sequence"_test = [] {
      // Unindented sequence under a known key
      {
         std::string yaml = R"(---
title: foo
numbers:
- 1
- 2
- 3
...)";
         nested_struct data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.title == "foo");
         expect(data.numbers.size() == 3);
         expect(data.numbers[0] == 1);
         expect(data.numbers[1] == 2);
         expect(data.numbers[2] == 3);
      }

      // Known key indentless sequence followed by another key
      {
         std::string yaml = R"(title: hello
numbers:
- 10
- 20
- 30
title: world)";
         nested_struct data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.title == "world");
         expect(data.numbers.size() == 3);
         expect(data.numbers[0] == 10);
         expect(data.numbers[1] == 20);
         expect(data.numbers[2] == 30);
      }
   };

   "skip_unknown_nested_block_mapping"_test = [] {
      // When an unknown key has a block mapping value on subsequent lines,
      // all entries of that nested mapping must be skipped.
      // Bug: skip_yaml_value only skipped the first key-value pair,
      // causing remaining entries to leak into the parent struct parser.
      {
         std::string yaml = R"(x: 42
unknown_key:
  name: leaked
  y: 999.0
)";
         simple_struct data{};
         auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.x == 42);
         expect(data.y == 0.0) << "y should remain default, not be overwritten by nested mapping";
         expect(data.name == "") << "name should remain default, not be overwritten by nested mapping";
      }

      // Unknown key with deeper nesting
      {
         std::string yaml = R"(x: 1
unknown:
  sub1:
    deep: value
  sub2: val2
y: 3.14
name: hello)";
         simple_struct data{};
         auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.x == 1);
         expect(data.y == 3.14);
         expect(data.name == "hello");
      }

      // Multiple unknown keys with block mapping values
      {
         std::string yaml = R"(unknown1:
  a: 1
  b: 2
x: 10
unknown2:
  name: wrong
  y: 777.0
y: 2.5
name: correct)";
         simple_struct data{};
         auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.x == 10);
         expect(data.y == 2.5);
         expect(data.name == "correct");
      }

      // Comments within a nested block mapping must be skipped
      {
         std::string yaml = R"(x: 42
unknown:
  key1: val1
  # a comment
  key2: val2
y: 3.14
name: hello)";
         simple_struct data{};
         auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.x == 42);
         expect(data.y == 3.14);
         expect(data.name == "hello");
      }
   };

   "skip_unknown_multiline_plain_scalar"_test = [] {
      // When an unknown key has a multi-line plain scalar value,
      // continuation lines at deeper indentation must be skipped.
      // Bug: skip_plain_scalar only reads to the end of the first line,
      // so continuation lines are misinterpreted as struct keys, causing
      // a syntax error.
      {
         std::string yaml = R"(x: 42
unknown: this value
  continues here
y: 3.14
name: hello)";
         simple_struct data{};
         auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.x == 42);
         expect(data.y == 3.14);
         expect(data.name == "hello");
      }

      // Multi-line plain scalar with multiple continuation lines
      {
         std::string yaml = R"(unknown: line one
  line two
  line three
x: 99
y: 1.5
name: works)";
         simple_struct data{};
         auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.x == 99);
         expect(data.y == 1.5);
         expect(data.name == "works");
      }
   };

   // A continuation line of a plain scalar may begin with "- ": the node already started as
   // a scalar, so the line folds into it rather than opening a sequence.
   "plain_scalar_continuation_starting_with_dash"_test = [] {
      {
         std::string yaml = "name: foo\n  - bar\nx: 1";
         simple_struct data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.name == "foo - bar");
         expect(data.x == 1);
      }
      {
         std::string yaml = "name: foo\n    - bar\n  - baz\ny: 2.5";
         simple_struct data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.name == "foo - bar - baz");
         expect(data.y == 2.5);
      }
      {
         std::string yaml = "name:\n  foo\n  - bar\nx: 1";
         simple_struct data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.name == "foo - bar");
         expect(data.x == 1);
      }
      {
         std::string yaml = "title: t\ndata:\n  name: foo\n    - bar\n  x: 1\nnumbers: [2]";
         nested_struct data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.data.name == "foo - bar");
         expect(data.data.x == 1);
         expect(data.numbers == std::vector<int>{2});
      }
      {
         std::string yaml = "a: foo\n  - bar\nb: c";
         std::map<std::string, std::string> data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data == std::map<std::string, std::string>{{"a", "foo - bar"}, {"b", "c"}});
      }
      for (const std::string yaml : {"foo\n- bar", "foo\n  - bar"}) {
         std::string value{};
         auto ec = glz::read_yaml(value, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(value == "foo - bar") << yaml;
      }
      {
         std::string yaml = "unknown: foo\n  - bar\nx: 1";
         simple_struct data{};
         auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.x == 1);
      }
      // Inside a sequence, a dash at the entry's own column still starts the next entry.
      {
         std::string yaml = "- foo\n  - bar\n- baz";
         std::vector<std::string> data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data == std::vector<std::string>{"foo - bar", "baz"});
      }
      {
         std::string yaml = "- foo\n  - bar\n- baz\n- 3";
         std::tuple<std::string, std::string, int> data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data == std::tuple<std::string, std::string, int>{"foo - bar", "baz", 3});
      }
   };

   // A "- " line left over after a completed value has no node it can belong to. It must be
   // rejected rather than ending the read early and dropping the rest of the document.
   "orphaned_sequence_entry_rejected"_test = [] {
      for (const std::string yaml :
           {"name: 'foo'\n  - bar\nx: 1", "name: \"foo\"\n    - bar\nx: 1", "x: 1\n  - 2", "name: foo\n- bar\nx: 1"}) {
         simple_struct data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(ec.ec == glz::error_code::syntax_error) << yaml;
      }
      {
         std::string yaml = "title: t\ndata:\n  name: 'foo'\n    - bar\n  x: 1\nnumbers: [2]";
         nested_struct data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(ec.ec == glz::error_code::syntax_error);
      }
      {
         std::string yaml = "a: 'foo'\n  - bar\nb: c";
         std::map<std::string, std::string> data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(ec.ec == glz::error_code::syntax_error);
      }
      {
         std::string yaml = "- name: 'foo'\n    - bar\n  x: 1\n- name: b";
         std::vector<simple_struct> data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(ec.ec == glz::error_code::syntax_error);
      }
   };

   "flow_mapping_newline_before_comma"_test = [] {
      // In YAML flow context, newlines are treated as whitespace.
      // A newline between a value and the comma separator should be valid.
      // Bug: parse_flow_mapping used skip_inline_ws (spaces/tabs only) instead
      // of skip_flow_ws_and_newlines after values, rejecting valid YAML.
      {
         // Newline before comma
         std::string yaml = "{x: 1\n, y: 2.5\n, name: hello}";
         simple_struct data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.x == 1);
         expect(data.y == 2.5);
         expect(data.name == "hello");
      }

      // Newline after value, comma on next line (indented)
      {
         std::string yaml = "{x: 42\n  , y: 3.14}";
         simple_struct data{};
         auto ec = glz::read_yaml(data, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(data.x == 42);
         expect(data.y == 3.14);
      }
   };

   "anchor_empty_node"_test = [] {
      std::string yaml = R"(a: &anchor
b: *anchor)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("WRITE_ERR");
      expect(json == R"({"a":null,"b":null})") << json;
   };

   "alias_as_mapping_key"_test = [] {
      std::string yaml = R"(a: &ref hello
*ref : world)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("WRITE_ERR");
      expect(json == R"({"a":"hello","hello":"world"})") << json;
   };

   "anchor_on_key_with_alias"_test = [] {
      std::string yaml = R"(&a a: &b b
*b : *a)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("WRITE_ERR");
      expect(json == R"({"a":"b","b":"a"})") << json;
   };

   "anchor_on_tagged_key"_test = [] {
      std::string yaml = R"(&a5 !!str key5: value4
other: *a5)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("WRITE_ERR");
      expect(json == R"({"key5":"value4","other":"key5"})") << json;
   };

   "anchor_on_tagged_alias_key_is_rejected"_test = [] {
      // An anchor property on an alias node is malformed, and the check for it ran before the
      // key's tag was consumed -- so "&a !tag *a" slipped through and registered the anchor
      // over a key span that aliased itself. Replaying that span expanded it forever.
      // (The ']' terminates the anchor name; colons are legal inside one.)
      for (const std::string_view yaml : {"&a ! *a]:", "&a !!str *a]: 1", "&a ! *a]: 1\nother: *a\n"}) {
         glz::generic parsed{};
         const auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
         expect(ec == glz::error_code::syntax_error) << yaml;
      }
   };

   "alias_as_tagged_mapping_key_still_parses"_test = [] {
      // The rejection above must not swallow an alias used as a mapping key, which is valid:
      // the alias token ends at the space, so the ':' is the key/value separator.
      const std::string_view yaml = "a: &b x\n&c !!str *b : 1\nd: *c\n";
      glz::generic parsed{};
      const auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      const auto json = glz::write_json(parsed).value_or("WRITE_ERR");
      expect(json == R"({"a":"x","*b":1,"d":"x"})") << json;
   };

   "cyclic_anchor_span_is_rejected"_test = [] {
      // Anchors on mapping keys are registered over the key text before it is parsed, so a
      // span can alias the name it defines. Expanding one must report a malformed document
      // rather than recursing until the stack is gone. Covers a self-referential span, one
      // reached through a second tag, and a mutual cycle between two anchors.
      for (const std::string_view yaml :
           {"&a [*a]: 1\nother: *a\n", "&a ! ! *a]: 1\nother: *a\n", "&a [*b]: 1\n&b [*a]: 2\nother: *a\n"}) {
         glz::generic parsed{};
         const auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
         expect(bool(ec)) << yaml;
      }
   };

   "exponential_alias_expansion_is_bounded"_test = [] {
      // Each anchor references the previous one eight times, so the expansion multiplies by
      // eight per line while the document grows by 42 bytes. Nesting depth stays at two, so
      // only the replay budget sees anything wrong. Unbounded, twelve levels is hundreds of
      // gigabytes of nodes.
      std::string yaml = "l0: &a0 lol\n";
      for (int level = 1; level <= 12; ++level) {
         yaml += "l" + std::to_string(level) + ": &a" + std::to_string(level) + " [";
         for (int use = 0; use < 8; ++use) {
            if (use) yaml += ',';
            yaml += "*a" + std::to_string(level - 1);
         }
         yaml += "]\n";
      }
      glz::generic parsed{};
      const auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(ec == glz::error_code::exceeded_max_expansion) << glz::format_error(ec, yaml);
      expect(ec.custom_error_message == "alias expansion") << ec.custom_error_message;
   };

   "heavy_anchor_reuse_parses_with_a_raised_budget"_test = [] {
      // A generated config that pulls a ~900 byte template into 5000 entries replays 4.5 MB from
      // 61 KB of input. That is past the default budget (16 times the input, at least 2 MiB), but
      // a read that expects it can raise the factor; its cost still tracks its own size.
      std::string yaml = "tpl: &t\n";
      for (int field = 0; field < 30; ++field) {
         yaml += "  field" + std::to_string(field) + ": " + std::string(20, 'v') + "\n";
      }
      for (int job = 0; job < 5000; ++job) {
         yaml += "job" + std::to_string(job) + ": *t\n";
      }
      {
         glz::generic parsed{};
         const auto ec = glz::read_yaml(parsed, yaml);
         expect(ec == glz::error_code::exceeded_max_expansion) << glz::format_error(ec, yaml);
      }
      {
         glz::generic parsed{};
         const auto ec = glz::read<glz::yaml::yaml_opts{.max_alias_expansion_factor = 128}>(parsed, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(parsed.size() == 5001);
      }
      {
         // 0 lifts the limit, for trusted input.
         glz::generic parsed{};
         const auto ec = glz::read<glz::yaml::yaml_opts{.max_alias_expansion_factor = 0}>(parsed, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(parsed.size() == 5001);
      }
   };

   "moderate_anchor_reuse_parses_by_default"_test = [] {
      // The same template in 1000 entries replays under 1 MB, inside the 2 MiB floor.
      std::string yaml = "tpl: &t\n";
      for (int field = 0; field < 30; ++field) {
         yaml += "  field" + std::to_string(field) + ": " + std::string(20, 'v') + "\n";
      }
      for (int job = 0; job < 1000; ++job) {
         yaml += "job" + std::to_string(job) + ": *t\n";
      }
      glz::generic parsed{};
      const auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed.size() == 1001);
   };

   "a custom options struct can set the alias expansion factor"_test = [] {
      struct trusting_opts : glz::opts
      {
         size_t max_alias_expansion_factor = 128;
      };
      std::string yaml = "tpl: &t\n";
      for (int field = 0; field < 30; ++field) {
         yaml += "  field" + std::to_string(field) + ": " + std::string(20, 'v') + "\n";
      }
      for (int job = 0; job < 5000; ++job) {
         yaml += "job" + std::to_string(job) + ": *t\n";
      }
      glz::generic parsed{};
      const auto ec = glz::read<trusting_opts{{.format = glz::YAML}}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
   };

   "dense_alias_chains_are_charged_per_replay"_test = [] {
      // Nine one-letter anchors, each listing the previous one nine times, over a one-byte
      // scalar: 323 bytes whose replays are almost all one byte long. Charged by bytes alone this
      // filled 116 MB and took 0.7 s before the budget ran out; each replay now also pays for the
      // node it produces.
      const std::string letters = "abcdefghij";
      std::string yaml = "a: &a 0\n";
      for (size_t level = 1; level < letters.size(); ++level) {
         yaml += letters.substr(level, 1) + ": &" + letters[level] + " [";
         for (int use = 0; use < 9; ++use) {
            if (use) yaml += ',';
            yaml += "*" + letters.substr(level - 1, 1);
         }
         yaml += "]\n";
      }
      glz::yaml::yaml_context ctx{};
      glz::generic parsed{};
      const auto ec = glz::read<glz::yaml::yaml_opts{}>(parsed, yaml, ctx);
      expect(ec == glz::error_code::exceeded_max_expansion) << glz::format_error(ec, yaml);
      expect(ec.custom_error_message == "alias expansion") << ec.custom_error_message;
   };

   "exponential_complex_key_expansion_is_bounded"_test = [] {
      // A non-scalar mapping key is stored by its JSON form, and JSON escaping is multiplicative
      // under nesting: each "? " makes the level below into a key, doubling its backslashes, so
      // the key doubles for every two bytes of input. 52 bytes reached a 134 MB key and 141 bytes
      // reached 17 GB and three minutes. Nesting is linear in the input the whole way, so the
      // recursion guard never fires -- at its 84-level limit the key would be 2^84 bytes.
      // Found by OSS-Fuzz's yaml_generic target.
      //
      // The levels are kept just past the cutoff (which sits at 22) on purpose. Unbudgeted, 24
      // levels is a 33 MB key and 26 is 134 MB -- both large enough to prove the point, small
      // enough that a regression here fails this assert instead of taking the machine with it.
      // 30 levels would be ~8 GB and would OOM the runner before any assert could report.
      for (const int levels : {24, 26}) {
         std::string doc;
         for (int i = 0; i < levels; ++i) doc += "? ";
         glz::generic parsed{};
         const auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, doc);
         expect(ec == glz::error_code::exceeded_max_expansion) << levels << ' ' << glz::format_error(ec, doc);
         // The two budgets share a code, so the message is what tells them apart.
         expect(ec.custom_error_message == "complex key expansion") << ec.custom_error_message;
      }
   };

   "expansion_budgets_reseed_per_read"_test = [] {
      // The budgets are seeded on the outermost parse, marked by ctx.stream_begin. A context
      // reused across reads kept the spent (latched) budget of the previous one, so the next
      // document -- however small and valid -- was rejected. glz::read clears stream_begin so
      // the seeding runs again, the same way speculation_budget is reseeded per read.
      glz::yaml::yaml_context ctx{};
      std::string runaway;
      for (int i = 0; i < 40; ++i) runaway += "? ";
      glz::generic first{};
      const auto ec_first = glz::read<glz::yaml::yaml_opts{}>(first, runaway, ctx);
      expect(ec_first == glz::error_code::exceeded_max_expansion) << glz::format_error(ec_first, runaway);

      const std::string valid = "? {a: 1}\n: 2\n";
      glz::generic second{};
      const auto ec_second = glz::read<glz::yaml::yaml_opts{}>(second, valid, ctx);
      expect(!ec_second) << glz::format_error(ec_second, valid);
      expect(ctx.key_expansion_budget > (1 << 20)) << ctx.key_expansion_budget;
   };

   "budget_exhaustion_survives_variant_dispatch"_test = [] {
      // Variant alternatives are tried speculatively and only the last one's error escapes, so an
      // exhausted budget used to surface as no_matching_variant_type with no message at all.
      std::string runaway;
      for (int i = 0; i < 40; ++i) runaway += "? ";
      std::variant<std::map<std::string, std::string>, std::map<std::string, glz::generic>> value{};
      const auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(value, runaway);
      expect(ec == glz::error_code::exceeded_max_expansion) << glz::format_error(ec, runaway);
      expect(ec.custom_error_message == "complex key expansion") << ec.custom_error_message;

      // ...but a document that is genuinely the wrong shape must still say so.
      std::variant<double, bool> mismatch{};
      const auto ec_mismatch = glz::read_yaml(mismatch, std::string("[1,2]"));
      expect(ec_mismatch == glz::error_code::no_matching_variant_type) << glz::format_error(ec_mismatch, "[1,2]");
   };

   "nested_complex_keys_still_parse"_test = [] {
      // The budget must not reject complex keys at the depths documents actually use: the JSON
      // form of a key stays comparable to the YAML that produced it until nesting compounds it.
      const std::pair<std::string_view, std::string_view> cases[]{
         {"? {a: 1}\n: 2\n", R"({"{\"a\":1}":2})"},
         {"? ? a\n: 2\n", R"({"{\"a\":null}":2})"},
         {"? {a: {b: [1, 2]}}\n: 3\n", R"({"{\"a\":{\"b\":[1,2]}}":3})"},
      };
      for (const auto& [yaml, expected] : cases) {
         glz::generic parsed{};
         const auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         const auto json = glz::write_json(parsed).value_or("WRITE_ERR");
         expect(json == expected) << yaml << " -> " << json;
      }
   };

   "many_flow_complex_keys_still_parse"_test = [] {
      // Reuse of complex keys across a large document is ordinary and costs only what the
      // document itself costs, so the budget must scale with the input rather than cap a count.
      std::string yaml;
      for (int entry = 0; entry < 5000; ++entry) {
         yaml += "? {a: " + std::to_string(entry) + ", b: [1, 2, 3]}\n: " + std::to_string(entry) + "\n";
      }
      glz::generic parsed{};
      const auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed.size() == 5000);
   };

   "tag_then_anchor_on_key"_test = [] {
      std::string yaml = R"(!!str &a key: value
other: *a)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("WRITE_ERR");
      expect(json == R"({"key":"value","other":"key"})") << json;
   };

   "anchor_on_quoted_key_with_space_before_colon"_test = [] {
      std::string yaml = R"(&a 'key' : value
other: *a)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("WRITE_ERR");
      expect(json == R"({"key":"value","other":"key"})") << json;
   };

   "anchor_block_mapping_replay"_test = [] {
      std::string yaml = R"(bill-to: &id001
    given: Chris
    family: Dumars
ship-to: *id001)";
      glz::generic parsed{};
      auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("WRITE_ERR");
      std::string expected =
         R"({"bill-to":{"given":"Chris","family":"Dumars"},"ship-to":{"given":"Chris","family":"Dumars"}})";
      expect(json == expected) << json;
   };

   "anchor_trailing_blank_line_stays_in_bounds"_test = [] {
      static constexpr glz::opts options{.format = glz::YAML, .null_terminated = false};
      // An anchor whose value is on the next line, where that line holds only whitespace the
      // indent scan does not measure (a tab), leaves the cursor at the end of the buffer.
      // A non-null-terminated buffer has no sentinel there, so the anchor scan must stop
      // rather than read the byte past the end.
      for (const std::string_view s : {"&a\n\t", "&a\n\t\t", "&a\n \t", "&a\n\t \t"}) {
         std::vector<char> buf{s.begin(), s.end()};
         const std::string_view view{buf.data(), buf.data() + buf.size()};
         glz::generic parsed{};
         const auto ec = glz::read<options>(parsed, view);
         expect(ec.ec == glz::error_code::unexpected_end) << s;
         expect(ec.count <= view.size()) << s;
      }

      // An anchor with real content on the next line still parses.
      const std::string_view valid = "&a\n  x";
      std::vector<char> buf{valid.begin(), valid.end()};
      const std::string_view view{buf.data(), buf.data() + buf.size()};
      glz::generic parsed{};
      const auto ec = glz::read<options>(parsed, view);
      expect(!ec) << glz::format_error(ec, view);
      expect(glz::write_json(parsed).value_or("WRITE_ERR") == R"("x")");
   };

   "pair_flow_mapping_truncated_stays_in_bounds"_test = [] {
      static constexpr glz::opts options{.format = glz::YAML, .null_terminated = false};
      // A flow-mapping pair whose input ends right after the opening '{' (once any inline
      // whitespace is consumed) leaves the cursor at the end of the buffer. The key peek must
      // stop there rather than read the byte past a non-null-terminated buffer.
      for (const std::string_view s : {"{", "{ ", "{\t", "{  "}) {
         std::vector<char> buf{s.begin(), s.end()};
         const std::string_view view{buf.data(), buf.data() + buf.size()};
         std::pair<std::string, int> p{};
         const auto ec = glz::read<options>(p, view);
         expect(ec.ec == glz::error_code::unexpected_end) << s;
         expect(ec.count <= view.size()) << s;
      }

      // A complete flow-mapping pair still parses.
      const std::string_view valid = "{answer: 42}";
      std::vector<char> buf{valid.begin(), valid.end()};
      const std::string_view view{buf.data(), buf.data() + buf.size()};
      std::pair<std::string, int> p{};
      const auto ec = glz::read<options>(p, view);
      expect(!ec) << glz::format_error(ec, view);
      expect(p.first == "answer");
      expect(p.second == 42);
   };

   "content_left_over_on_a_line_is_rejected"_test = [] {
      // A node can stop part way along its line: a plain scalar ends at a ':' it is not allowed
      // to take as a separator, a flow collection ends at its bracket. Both the root tail scan
      // and the block mapping loop then read the rest of that line as though it were the start of
      // a new one, which let a leftover ':' pass as an explicit-key continuation and dropped
      // everything after it -- silently, with no error. `"'q' zz"` read as "q" and `"a: 1 b: 2"`
      // as its first pair. Whatever the reader could not use has to be an error instead.
      for (const std::string_view doc :
           {"'q' zz", "'q' zz\n", "[1, 2] zz\n", "- 'q' zz\n", "outer:\n  'q' zz\n", "a: 1 b: 2\n"}) {
         glz::generic parsed{};
         expect(bool(glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, doc))) << doc;
      }

      // Only what the line may legitimately end with still passes: nothing, whitespace, or a
      // comment -- and a following line is still a following line.
      for (const std::string_view doc :
           {"'q'", "'q'   \n", "'q' # c\n", "[1, 2] # c\n", "a: 1 # c\n", "a: 1\nb: 2\n", "? a : b\n",
            "- a: 1\n  b: 2\n", "a: 1\n...\n", "a: 1\n---\nb: 2\n", "url: http://x.y/z\n"}) {
         glz::generic parsed{};
         expect(!glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, doc)) << doc;
      }
   };

   "implicit_key_lookahead_is_bounded"_test = [] {
      // What bounds those probes is the spec's own bound on how far a ':' may sit from the key it
      // terminates: at most 1024 characters (7.4.2, 8.2.2). The widest conforming key is 1024
      // four-byte characters, which puts its ':' at byte offset 4096, and it must still parse.
      const auto is_mapping = [](size_t characters) {
         std::string doc;
         for (size_t i = 0; i < characters; ++i) doc += "\xF0\x9F\x98\x80"; // U+1F600, four bytes
         doc += ": v";
         glz::generic parsed{};
         const auto ec = glz::read_yaml(parsed, doc);
         expect(!ec) << characters << ' ' << glz::format_error(ec, doc);
         return parsed.is_object();
      };
      expect(is_mapping(1024));

      // One character further and that ':' is past the bound, so it no longer separates a key
      // from a value. Nothing else on the line can, either, which leaves the line with content
      // the document has no reading for -- so it is rejected rather than quietly reinterpreted.
      // The spec does not allow a key this long in the first place.
      std::string over(glz::yaml::max_implicit_key_lookahead, 'k');
      over += ": v";
      for (const std::string& doc : {over, over + "\nsecond: 2\n", "outer:\n  " + over + "\n", "- " + over + "\n"}) {
         glz::generic parsed{};
         expect(bool(glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, doc))) << doc.size();
      }
   };

   "long_line_columns_are_measured_correctly"_test = [] {
      // The column of a position is memoized across queries rather than recomputed by walking
      // back to the line start. Long lines are where that memo does the work, so they are where
      // a stale one would show: an indent misread by one changes the shape of the result.
      const std::string key(2000, 'k');
      const std::string value(20000, 'v');

      glz::generic nested{};
      const std::string doc = "outer:\n  " + key + ": " + value + "\n  second: 2\n";
      const auto ec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(nested, doc);
      expect(!ec) << glz::format_error(ec, doc);
      expect(nested["outer"][key].as<std::string>() == value);
      expect(nested["outer"]["second"].as<int>() == 2);

      // A tab in the indentation of a long line is still rejected.
      glz::generic tabbed{};
      const std::string tab_doc = "outer:\n\t" + key + ": " + value + "\n";
      expect(bool(glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(tabbed, tab_doc)));
   };
};

// ============================================================
// Tab Handling Tests
// ============================================================

suite yaml_tab_tests = [] {
   "tab_in_literal_block_scalar"_test = [] {
      std::string yaml = "|\n literal\n \ttext\n";
      glz::generic parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("ERR");
      expect(json == R"("literal\n\ttext\n")") << json;
   };

   "tab_in_block_scalar_mapping"_test = [] {
      std::string yaml = "block:\t|\n  void main() {\n  \tprintf(\"hello\");\n  }\n";
      glz::generic parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
   };

   "tab_as_indentation_error"_test = [] {
      std::string yaml = "a:\n\tb: value\n";
      glz::generic parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(bool(ec)) << "Tab as indentation should error";
   };

   "tab_after_spaces_in_mapping_error"_test = [] {
      std::string yaml = "a:\n  \tb: value\n";
      glz::generic parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(bool(ec)) << "Tab after spaces in mapping indentation should error";
   };
};

// ============================================================
// Multiline String Continuation Tests
// ============================================================

suite yaml_multiline_tests = [] {
   "literal_block_strip"_test = [] {
      std::string yaml = R"(x: 1
y: 1.0
name: |-
  line1
  line2
  line3)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      // Strip indicator removes trailing newlines
   };

   "literal_block_keep"_test = [] {
      std::string yaml = R"(x: 1
y: 1.0
name: |+
  line1
  line2
  line3

)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      // Keep indicator preserves trailing newlines
   };

   "folded_block_basic"_test = [] {
      std::string yaml = R"(x: 1
y: 1.0
name: >
  this is a long
  string that should
  be folded)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      // Folded replaces single newlines with spaces
   };
};

// ============================================================
// Char Type Tests (write only - char reading not supported)
// ============================================================

suite yaml_char_tests = [] {
   "char_write"_test = [] {
      char original = 'A';
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      // char reading not supported, just verify write works
      expect(yaml.find("A") != std::string::npos);
   };

   "unsigned_char_roundtrip"_test = [] {
      unsigned char original = 255;
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      // unsigned char is a num_t, should be readable
      unsigned char parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };
};

// ============================================================
// File I/O Tests
// ============================================================

struct file_struct
{
   int x{};
   double y{};
   std::string name{};
};

template <>
struct glz::meta<file_struct>
{
   using T = file_struct;
   static constexpr auto value = object("x", &T::x, "y", &T::y, "name", &T::name);
};

struct k8s_metadata
{
   std::string name{};
   std::map<std::string, std::string> labels{};
};

struct k8s_label_selector
{
   std::map<std::string, std::string> matchLabels{};
};

struct k8s_container_port
{
   int containerPort{};
};

struct k8s_container
{
   std::string name{};
   std::string image{};
   std::vector<k8s_container_port> ports{};
};

struct k8s_pod_spec
{
   std::vector<k8s_container> containers{};
};

struct k8s_pod_template_metadata
{
   std::map<std::string, std::string> labels{};
};

struct k8s_pod_template
{
   k8s_pod_template_metadata metadata{};
   k8s_pod_spec spec{};
};

struct k8s_deployment_spec
{
   int replicas{};
   k8s_label_selector selector{};
   k8s_pod_template template_{};
};

template <>
struct glz::meta<k8s_deployment_spec>
{
   static constexpr std::string_view rename_key(const std::string_view key)
   {
      if (key == "template_") {
         return "template";
      }
      return key;
   }
};

struct k8s_deployment
{
   std::string apiVersion{};
   std::string kind{};
   k8s_metadata metadata{};
   k8s_deployment_spec spec{};
};

struct k8s_service_port
{
   std::string name{};
   std::string protocol{};
   int port{};
   int targetPort{};
};

struct k8s_service_spec
{
   std::map<std::string, std::string> selector{};
   std::vector<k8s_service_port> ports{};
};

struct k8s_service
{
   std::string apiVersion{};
   std::string kind{};
   k8s_metadata metadata{};
   k8s_service_spec spec{};
};

template <class T, class Check>
static void roundtrip_yaml(const std::string& yaml, Check&& check)
{
   T parsed{};
   auto rec = glz::read_yaml(parsed, yaml);
   expect(!rec) << glz::format_error(rec, yaml);
   check(parsed);

   std::string output;
   auto wec = glz::write_yaml(parsed, output);
   expect(!wec);

   T reparsed{};
   auto rec2 = glz::read_yaml(reparsed, output);
   expect(!rec2) << glz::format_error(rec2, output);
   check(reparsed);
}

struct advanced_flags
{
   bool enabled{};
   bool archived{};
};

struct advanced_counts
{
   int retries{};
   int timeout_ms{};
   double ratio{};
};

struct advanced_flow
{
   std::vector<int> values{};
   std::map<std::string, std::string> mapping{};
};

struct advanced_nested
{
   std::string name{};
   std::vector<int> ids{};
   std::map<std::string, std::string> labels{};
};

struct advanced_doc
{
   std::string title{};
   std::string description{};
   std::string literal{};
   std::string multiline_plain{};
   std::string quoted{};
   advanced_flags flags{};
   advanced_counts counts{};
   std::vector<std::string> list{};
   advanced_flow flow{};
   advanced_nested nested{};
   std::optional<std::string> note{};
};

suite yaml_file_io_tests = [] {
   "write_file_yaml"_test = [] {
      file_struct obj{42, 3.14, "test_file"};
      std::string filename = "./test_output.yaml";

      auto ec = glz::write_file_yaml(obj, filename);
      expect(!ec);

      // Read it back
      file_struct parsed{};
      auto rec = glz::read_file_yaml(parsed, filename);
      expect(!rec);
      expect(parsed.x == obj.x);
      expect(std::abs(parsed.y - obj.y) < 0.001);
      expect(parsed.name == obj.name);

      // Clean up
      std::remove(filename.c_str());
   };

   "read_file_yaml_not_found"_test = [] {
      file_struct obj{};
      auto ec = glz::read_file_yaml(obj, "./nonexistent_file.yaml");
      expect(bool(ec)); // Should error
   };
};

// ============================================================
// External YAML String Tests
// ============================================================

suite yaml_external_yaml_string_tests = [] {
   // Sources:
   // - https://k8s-examples.container-solutions.com/examples/Deployment/simple-deployment.yaml
   // - https://k8s-examples.container-solutions.com/examples/Service/simple.yaml
   "external_service_generic_roundtrip"_test = [] {
      const std::string yaml = R"(---
apiVersion: v1
kind: Service
metadata:
  name: simple-service
spec:
  selector:
    app: App1
  ports:
    - name: http
      protocol: TCP
      port: 80
      targetPort: 9376
)";
      auto check = [](const glz::generic& parsed) {
         auto& root = std::get<glz::generic::object_t>(parsed.data);
         expect(std::get<std::string>(root.at("kind").data) == "Service");

         auto& spec = std::get<glz::generic::object_t>(root.at("spec").data);
         auto& selector = std::get<glz::generic::object_t>(spec.at("selector").data);
         expect(std::get<std::string>(selector.at("app").data) == "App1");

         auto& ports = std::get<glz::generic::array_t>(spec.at("ports").data);
         expect(ports.size() == 1);
         auto& port0 = std::get<glz::generic::object_t>(ports[0].data);
         expect(std::get<std::string>(port0.at("name").data) == "http");
         expect(std::get<double>(port0.at("port").data) == 80.0);
      };

      roundtrip_yaml<glz::generic>(yaml, check);
   };

   "external_service_struct_roundtrip"_test = [] {
      const std::string yaml = R"(---
apiVersion: v1
kind: Service
metadata:
  name: simple-service
spec:
  selector:
    app: App1
  ports:
    - name: http
      protocol: TCP
      port: 80
      targetPort: 9376
)";
      auto check = [](const k8s_service& svc) {
         expect(svc.apiVersion == "v1");
         expect(svc.kind == "Service");
         expect(svc.metadata.name == "simple-service");
         expect(svc.spec.selector.at("app") == "App1");
         expect(svc.spec.ports.size() == 1);
         expect(svc.spec.ports[0].protocol == "TCP");
         expect(svc.spec.ports[0].port == 80);
         expect(svc.spec.ports[0].targetPort == 9376);
      };

      roundtrip_yaml<k8s_service>(yaml, check);
   };

   "external_deployment_generic_roundtrip"_test = [] {
      const std::string yaml = R"(---
apiVersion: apps/v1
kind: Deployment
metadata:
  name: nginx-deployment
  labels:
    app: nginx
spec:
  replicas: 3
  selector:
    matchLabels:
      app: nginx
  template:
    metadata:
      labels:
        app: nginx
    spec:
      containers:
        - name: nginx
          image: nginx:1.7.9
          ports:
            - containerPort: 80
)";
      auto check = [](const glz::generic& parsed) {
         auto& root = std::get<glz::generic::object_t>(parsed.data);
         expect(std::get<std::string>(root.at("kind").data) == "Deployment");

         auto& spec = std::get<glz::generic::object_t>(root.at("spec").data);
         expect(std::get<double>(spec.at("replicas").data) == 3.0);

         auto& template_obj = std::get<glz::generic::object_t>(spec.at("template").data);
         auto& pod_spec = std::get<glz::generic::object_t>(template_obj.at("spec").data);
         auto& containers = std::get<glz::generic::array_t>(pod_spec.at("containers").data);
         expect(containers.size() == 1);

         auto& container0 = std::get<glz::generic::object_t>(containers[0].data);
         expect(std::get<std::string>(container0.at("name").data) == "nginx");
         expect(std::get<std::string>(container0.at("image").data) == "nginx:1.7.9");
      };

      roundtrip_yaml<glz::generic>(yaml, check);
   };

   "external_deployment_struct_roundtrip"_test = [] {
      const std::string yaml = R"(---
apiVersion: apps/v1
kind: Deployment
metadata:
  name: nginx-deployment
  labels:
    app: nginx
spec:
  replicas: 3
  selector:
    matchLabels:
      app: nginx
  template:
    metadata:
      labels:
        app: nginx
    spec:
      containers:
        - name: nginx
          image: nginx:1.7.9
          ports:
            - containerPort: 80
)";
      auto check = [](const k8s_deployment& dep) {
         expect(dep.apiVersion == "apps/v1");
         expect(dep.kind == "Deployment");
         expect(dep.metadata.name == "nginx-deployment");
         expect(dep.spec.replicas == 3);
         expect(dep.spec.template_.spec.containers.size() == 1);
         expect(dep.spec.template_.spec.containers[0].image == "nginx:1.7.9");
         expect(dep.spec.template_.spec.containers[0].ports.size() == 1);
         expect(dep.spec.template_.spec.containers[0].ports[0].containerPort == 80);
      };

      roundtrip_yaml<k8s_deployment>(yaml, check);
   };

   "reflectable_flow_mapping_empty_sequence_roundtrip"_test = [] {
      const std::string yaml = R"({
  "servers":
  [

  ]
})";
      auto check = [](const reflectable_config& cfg) { expect(cfg.servers.empty()); };
      roundtrip_yaml<reflectable_config>(yaml, check);
   };

   "generic_flow_mapping_empty_sequence_output"_test = [] {
      const std::string yaml = R"({
  "servers":
  [

  ]
})";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      std::string output;
      auto wec = glz::write_yaml(parsed, output);
      expect(!wec);
      expect(output.find("servers") != std::string::npos);
      expect(output.find("[]") != std::string::npos);

      glz::generic reparsed;
      auto rec2 = glz::read_yaml(reparsed, output);
      expect(!rec2) << glz::format_error(rec2, output);
      auto& root = std::get<glz::generic::object_t>(reparsed.data);
      expect(root.contains("servers"));
      auto& servers = std::get<glz::generic::array_t>(root.at("servers").data);
      expect(servers.empty());
   };

   "external_advanced_generic_roundtrip"_test = [] {
      const std::string yaml = R"(---
title: "Advanced YAML"
description: >
  This is a folded
  description with a blank line.

  Second paragraph.
literal: |-
  line one
    line two
  line three
multiline_plain:
  meta.statement.conditional.case.python
  keyword.control.conditional.case.python
quoted: "beta: colon"
flags:
  enabled: true
  archived: false
counts:
  retries: 3
  timeout_ms: 1500
  ratio: 0.75
list:
  - alpha
  - "beta: colon"
  - 'gamma # not comment'
flow:
  values: [1, 2, 3]
  mapping: {a: one, b: two, c: three}
nested:
  name: sample
  ids: [10, 20, 30]
  labels:
    env: dev
    tier: backend
note: null
)";
      auto check = [](const glz::generic& parsed) {
         auto& root = std::get<glz::generic::object_t>(parsed.data);
         expect(std::get<std::string>(root.at("title").data) == "Advanced YAML");

         auto& description = std::get<std::string>(root.at("description").data);
         expect(description.find("This is a folded description") != std::string::npos);
         expect(description.find("Second paragraph.") != std::string::npos);

         expect(std::get<std::string>(root.at("literal").data) == "line one\n  line two\nline three");
         expect(std::get<std::string>(root.at("multiline_plain").data) ==
                "meta.statement.conditional.case.python keyword.control.conditional.case.python");
         expect(std::get<std::string>(root.at("quoted").data) == "beta: colon");

         auto& flags = std::get<glz::generic::object_t>(root.at("flags").data);
         expect(std::get<bool>(flags.at("enabled").data));
         expect(!std::get<bool>(flags.at("archived").data));

         auto& counts = std::get<glz::generic::object_t>(root.at("counts").data);
         expect(std::get<double>(counts.at("retries").data) == 3.0);
         expect(std::get<double>(counts.at("timeout_ms").data) == 1500.0);
         expect(std::abs(std::get<double>(counts.at("ratio").data) - 0.75) < 0.0001);

         auto& list = std::get<glz::generic::array_t>(root.at("list").data);
         expect(list.size() == 3);
         expect(std::get<std::string>(list[0].data) == "alpha");
         expect(std::get<std::string>(list[1].data) == "beta: colon");
         expect(std::get<std::string>(list[2].data) == "gamma # not comment");

         auto& flow = std::get<glz::generic::object_t>(root.at("flow").data);
         auto& values = std::get<glz::generic::array_t>(flow.at("values").data);
         expect(values.size() == 3);
         expect(std::get<double>(values[0].data) == 1.0);
         expect(std::get<double>(values[2].data) == 3.0);
         auto& mapping = std::get<glz::generic::object_t>(flow.at("mapping").data);
         expect(std::get<std::string>(mapping.at("b").data) == "two");

         auto& nested = std::get<glz::generic::object_t>(root.at("nested").data);
         expect(std::get<std::string>(nested.at("name").data) == "sample");
         auto& ids = std::get<glz::generic::array_t>(nested.at("ids").data);
         expect(ids.size() == 3);
         auto& labels = std::get<glz::generic::object_t>(nested.at("labels").data);
         expect(std::get<std::string>(labels.at("env").data) == "dev");
         expect(std::get<std::string>(labels.at("tier").data) == "backend");

         auto& note = root.at("note").data;
         expect(std::holds_alternative<std::nullptr_t>(note));
      };

      roundtrip_yaml<glz::generic>(yaml, check);
   };

   "external_advanced_struct_roundtrip"_test = [] {
      const std::string yaml = R"(---
title: "Advanced YAML"
description: >
  This is a folded
  description with a blank line.

  Second paragraph.
literal: |-
  line one
    line two
  line three
multiline_plain:
  meta.statement.conditional.case.python
  keyword.control.conditional.case.python
quoted: "beta: colon"
flags:
  enabled: true
  archived: false
counts:
  retries: 3
  timeout_ms: 1500
  ratio: 0.75
list:
  - alpha
  - "beta: colon"
  - 'gamma # not comment'
flow:
  values: [1, 2, 3]
  mapping: {a: one, b: two, c: three}
nested:
  name: sample
  ids: [10, 20, 30]
  labels:
    env: dev
    tier: backend
note: null
)";
      auto check = [](const advanced_doc& doc) {
         expect(doc.title == "Advanced YAML");
         expect(doc.description.find("This is a folded description") != std::string::npos);
         expect(doc.description.find("Second paragraph.") != std::string::npos);
         expect(doc.literal == "line one\n  line two\nline three");
         expect(doc.multiline_plain ==
                "meta.statement.conditional.case.python keyword.control.conditional.case.python");
         expect(doc.quoted == "beta: colon");

         expect(doc.flags.enabled);
         expect(!doc.flags.archived);
         expect(doc.counts.retries == 3);
         expect(doc.counts.timeout_ms == 1500);
         expect(std::abs(doc.counts.ratio - 0.75) < 0.0001);

         expect(doc.list.size() == 3);
         expect(doc.list[2] == "gamma # not comment");

         expect(doc.flow.values.size() == 3);
         expect(doc.flow.values[0] == 1);
         expect(doc.flow.mapping.at("b") == "two");

         expect(doc.nested.name == "sample");
         expect(doc.nested.ids.size() == 3);
         expect(doc.nested.labels.at("env") == "dev");
         expect(doc.nested.labels.at("tier") == "backend");

         expect(!doc.note.has_value());
      };

      roundtrip_yaml<advanced_doc>(yaml, check);
   };
};

suite yaml_large_writer_document_tests = [] {
   "write_large_generic_document_with_many_features"_test = [] {
      glz::generic doc{};
      doc["apiVersion"] = "v2";
      doc["kind"] = "ApplicationBundle";
      doc["description"] = "Large generated writer test document\nWith nested maps and sequences";
      doc["runbook"] = "step one\nstep two\n";
      doc["audit_log"] = "entry-a\nentry-b\n\n\n";

      doc["metadata"]["name"] = "platform-core";
      doc["metadata"]["labels"]["app"] = "platform";
      doc["metadata"]["labels"]["tier"] = "backend";
      doc["metadata"]["annotations"]["owner"] = "platform-team";
      doc["metadata"]["annotations"]["source"] = "generated/test";

      doc["quoted_examples"]["bool_like"] = "true";
      doc["quoted_examples"]["num_like"] = "123";
      doc["quoted_examples"]["contains_colon"] = "alpha: beta";
      doc["quoted_examples"]["contains_hash"] = "value # literal";

      doc["limits"]["max_connections"] = 5000;
      doc["limits"]["burst"] = 250;
      doc["flags"]["enabled"] = true;
      doc["flags"]["maintenance_mode"] = false;
      doc["note"] = nullptr;

      doc["deployments"].data = glz::generic::array_t{};
      auto& deployments = std::get<glz::generic::array_t>(doc["deployments"].data);
      for (int i = 0; i < 16; ++i) {
         glz::generic service{};
         service["name"] = "svc-" + std::to_string(i);
         service["image"] = "registry.example.com/app:" + std::to_string(100 + i);
         service["replicas"] = (i % 4) + 1;
         service["enabled"] = (i % 2 == 0);
         service["startup_script"] = "echo start\n./run --port=8080";
         service["notes"] = "release\nnotes\n";
         service["ports"].data = glz::generic::array_t{};
         auto& ports = std::get<glz::generic::array_t>(service["ports"].data);
         for (int p = 0; p < 3; ++p) {
            glz::generic port{};
            port["name"] = "p" + std::to_string(p);
            port["port"] = 8000 + p;
            port["protocol"] = "TCP";
            ports.emplace_back(std::move(port));
         }
         deployments.emplace_back(std::move(service));
      }

      std::string yaml{};
      auto wec = glz::write_yaml(doc, yaml);
      expect(!wec);
      expect(yaml.size() > 4000);
      expect(yaml.find("description: |-") != std::string::npos);
      expect(yaml.find("runbook: |") != std::string::npos);
      expect(yaml.find("audit_log: \"entry-a\\nentry-b\\n\\n\\n\"") != std::string::npos);
      expect(yaml.find("'true'") != std::string::npos);
      expect(yaml.find("'123'") != std::string::npos);
      expect(yaml.find("'alpha: beta'") != std::string::npos);
      expect(yaml.find("'value # literal'") != std::string::npos);

      glz::generic parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(std::get<std::string>(root.at("kind").data) == "ApplicationBundle");
      expect(std::get<std::string>(root.at("description").data) ==
             "Large generated writer test document\nWith nested maps and sequences");
      expect(std::get<std::string>(root.at("runbook").data) == "step one\nstep two\n");
      expect(std::get<std::string>(root.at("audit_log").data) == "entry-a\nentry-b\n\n\n");
      expect(std::holds_alternative<std::nullptr_t>(root.at("note").data));

      auto& parsed_deployments = std::get<glz::generic::array_t>(root.at("deployments").data);
      expect(parsed_deployments.size() == 16);
      auto& d7 = std::get<glz::generic::object_t>(parsed_deployments[7].data);
      expect(std::get<std::string>(d7.at("name").data) == "svc-7");
      expect(std::get<double>(d7.at("replicas").data) == 4.0);
      expect(!std::get<bool>(d7.at("enabled").data));
      expect(std::get<std::string>(d7.at("startup_script").data) == "echo start\n./run --port=8080");
      expect(std::get<std::string>(d7.at("notes").data) == "release\nnotes\n");

      auto& q = std::get<glz::generic::object_t>(root.at("quoted_examples").data);
      expect(std::get<std::string>(q.at("bool_like").data) == "true");
      expect(std::get<std::string>(q.at("num_like").data) == "123");
   };

   "write_large_struct_document_with_many_features"_test = [] {
      advanced_doc original{};
      original.title = "Writer Stress Document";
      original.description = "Structured writer test document\nWith many nested features";
      original.literal = "line one\n  line two\nline three\n\n\n";
      original.multiline_plain = "alpha: beta # comment-like";
      original.quoted = "beta: colon # hash";
      original.flags = {true, false};
      original.counts = {7, 4500, 0.875};
      original.flow.values = {1, 2, 3, 4, 5, 6};
      original.flow.mapping = {{"a", "one"}, {"b", "two"}, {"c", "three"}, {"d", "four"}};
      original.nested.name = "writer-nested";
      original.nested.labels = {{"env", "prod"}, {"tier", "backend"}, {"owner", "platform"}};
      for (int i = 0; i < 64; ++i) {
         original.list.push_back("item-" + std::to_string(i));
         original.nested.ids.push_back(1000 + i);
      }
      original.list.push_back("true");
      original.list.push_back("123");
      original.list.push_back("contains: colon");
      original.list.push_back("contains # hash");
      original.note = "operator note line 1\noperator note line 2\n";

      std::string yaml{};
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml.size() > 1800);
      expect(yaml.find("description: |-") != std::string::npos);
      expect(yaml.find("literal: \"line one\\n  line two\\nline three\\n\\n\\n\"") != std::string::npos);
      expect(yaml.find("note: |") != std::string::npos);
      expect(yaml.find("'true'") != std::string::npos);
      expect(yaml.find("'123'") != std::string::npos);
      expect(yaml.find("'contains: colon'") != std::string::npos);
      expect(yaml.find("'contains # hash'") != std::string::npos);

      advanced_doc parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(parsed.title == original.title);
      expect(parsed.description == original.description);
      expect(parsed.literal == original.literal);
      expect(parsed.multiline_plain == original.multiline_plain);
      expect(parsed.quoted == original.quoted);
      expect(parsed.flags.enabled == original.flags.enabled);
      expect(parsed.flags.archived == original.flags.archived);
      expect(parsed.counts.retries == original.counts.retries);
      expect(parsed.counts.timeout_ms == original.counts.timeout_ms);
      expect(std::abs(parsed.counts.ratio - original.counts.ratio) < 0.0001);
      expect(parsed.list.size() == original.list.size());
      expect(parsed.list[65] == "123");
      expect(parsed.flow.mapping.at("d") == "four");
      expect(parsed.nested.ids.size() == original.nested.ids.size());
      expect(parsed.nested.labels.at("owner") == "platform");
      expect(parsed.note.has_value());
      expect(parsed.note.value() == original.note.value());
   };
};

// ============================================================
// Tuple and Pair Tests (Additional)
// ============================================================

suite yaml_tuple_pair_tests = [] {
   "tuple_mixed_types"_test = [] {
      auto original = std::make_tuple(42, 3.14, std::string("hello"));
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      decltype(original) parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::get<0>(parsed) == std::get<0>(original));
      expect(std::abs(std::get<1>(parsed) - std::get<1>(original)) < 0.001);
      expect(std::get<2>(parsed) == std::get<2>(original));
   };

   "tuple_nested"_test = [] {
      auto original = std::make_tuple(1, std::make_tuple(2, 3), 4);
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      decltype(original) parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::get<0>(parsed) == 1);
      expect(std::get<0>(std::get<1>(parsed)) == 2);
      expect(std::get<1>(std::get<1>(parsed)) == 3);
      expect(std::get<2>(parsed) == 4);
   };

   "pair_roundtrip"_test = [] {
      auto original = std::make_pair(std::string("key"), 123);
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      decltype(original) parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.first == original.first);
      expect(parsed.second == original.second);
   };

   "pair_int_int"_test = [] {
      auto original = std::make_pair(1, 2);
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      decltype(original) parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "vector_of_pairs"_test = [] {
      std::vector<std::pair<std::string, int>> original{{"a", 1}, {"b", 2}, {"c", 3}};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      decltype(original) parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };
};

// ============================================================
// Enum Tests (Additional)
// ============================================================

enum class Priority { Low, Medium, High };

template <>
struct glz::meta<Priority>
{
   using enum Priority;
   static constexpr auto value = enumerate(Low, Medium, High);
};

struct priority_container
{
   Priority priority{Priority::Low};
   std::vector<Priority> priorities{};
};

template <>
struct glz::meta<priority_container>
{
   using T = priority_container;
   static constexpr auto value = object("priority", &T::priority, "priorities", &T::priorities);
};

suite yaml_enum_additional_tests = [] {
   "enum_write_read"_test = [] {
      Priority original = Priority::Medium;
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml.find("Medium") != std::string::npos);

      Priority parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "enum_all_values"_test = [] {
      for (auto p : {Priority::Low, Priority::Medium, Priority::High}) {
         std::string yaml;
         auto wec = glz::write_yaml(p, yaml);
         expect(!wec);

         Priority parsed{};
         auto rec = glz::read_yaml(parsed, yaml);
         expect(!rec) << glz::format_error(rec, yaml);
         expect(parsed == p);
      }
   };

   "array_of_enums"_test = [] {
      std::array<Priority, 3> original{Priority::Medium, Priority::Low, Priority::High};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::array<Priority, 3> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "vector_of_enums"_test = [] {
      std::vector<Priority> original{Priority::Low, Priority::Medium, Priority::High, Priority::Low};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::vector<Priority> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "enum_in_struct"_test = [] {
      priority_container original{Priority::High, {Priority::Low, Priority::Medium}};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      priority_container parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.priority == original.priority);
      expect(parsed.priorities == original.priorities);
   };

   "invalid_enum"_test = [] {
      Priority parsed{Priority::Low};
      std::string yaml = "InvalidPriority";
      auto ec = glz::read_yaml(parsed, yaml);
      expect(bool(ec)); // Should error
      expect(parsed == Priority::Low); // Should remain unchanged
   };
};

// ============================================================
// Skip Null Members Tests
// ============================================================

struct nullable_struct
{
   std::optional<int> opt{};
   std::shared_ptr<std::string> ptr{};
   int value{42};
};

template <>
struct glz::meta<nullable_struct>
{
   using T = nullable_struct;
   static constexpr auto value = object("opt", &T::opt, "ptr", &T::ptr, "value", &T::value);
};

suite yaml_skip_null_tests = [] {
   "skip_null_members_true"_test = [] {
      nullable_struct obj{};
      std::string yaml;
      // Default is skip_null_members = true
      auto wec = glz::write_yaml(obj, yaml);
      expect(!wec);
      // Null members should be omitted
      expect(yaml.find("opt") == std::string::npos);
      expect(yaml.find("ptr") == std::string::npos);
      expect(yaml.find("value") != std::string::npos);
      expect(yaml.find("42") != std::string::npos);
   };

   "skip_null_members_false"_test = [] {
      nullable_struct obj{};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.skip_null_members = false};
      auto wec = glz::write<opts>(obj, yaml);
      expect(!wec);
      // Null members should be present
      expect(yaml.find("opt") != std::string::npos);
      expect(yaml.find("ptr") != std::string::npos);
      expect(yaml.find("null") != std::string::npos);
   };

   "skip_null_with_values"_test = [] {
      nullable_struct obj{};
      obj.opt = 99;
      obj.ptr = std::make_shared<std::string>("hello");

      std::string yaml;
      auto wec = glz::write_yaml(obj, yaml);
      expect(!wec);
      // All members should be present when they have values
      expect(yaml.find("opt") != std::string::npos);
      expect(yaml.find("99") != std::string::npos);
      expect(yaml.find("ptr") != std::string::npos);
      expect(yaml.find("hello") != std::string::npos);
   };
};

// ============================================================
// Reflection and glz::meta Tests
// ============================================================

struct custom_keys_struct
{
   int internal_x{};
   std::string internal_name{};
};

template <>
struct glz::meta<custom_keys_struct>
{
   using T = custom_keys_struct;
   static constexpr auto value = object("x", &T::internal_x, "name", &T::internal_name);
};

struct nested_meta_struct
{
   custom_keys_struct inner{};
   int outer_value{};
};

template <>
struct glz::meta<nested_meta_struct>
{
   using T = nested_meta_struct;
   static constexpr auto value = object("inner", &T::inner, "outer", &T::outer_value);
};

suite yaml_meta_tests = [] {
   "custom_keys"_test = [] {
      custom_keys_struct original{42, "test"};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      // Should use "x" not "internal_x"
      expect(yaml.find("x:") != std::string::npos);
      expect(yaml.find("name:") != std::string::npos);
      expect(yaml.find("internal_x") == std::string::npos);

      custom_keys_struct parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.internal_x == original.internal_x);
      expect(parsed.internal_name == original.internal_name);
   };

   "nested_meta"_test = [] {
      nested_meta_struct original{{10, "inner"}, 20};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      nested_meta_struct parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.inner.internal_x == original.inner.internal_x);
      expect(parsed.inner.internal_name == original.inner.internal_name);
      expect(parsed.outer_value == original.outer_value);
   };
};

// ============================================================
// Edge Cases and Special Values
// ============================================================

suite yaml_edge_cases = [] {
   "empty_string"_test = [] {
      std::string original = "";
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::string parsed = "not_empty";
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.empty());
   };

   "string_with_special_chars"_test = [] {
      std::string original = "line1\nline2\ttab\"quote";
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "unicode_string"_test = [] {
      std::string original = "Hello \xe4\xb8\x96\xe7\x95\x8c \xf0\x9f\x8c\x8d"; // "Hello 世界 🌍" in UTF-8
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "very_long_string"_test = [] {
      std::string original(10000, 'x');
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "deeply_nested_struct"_test = [] {
      nested_struct level1{};
      level1.title = "level1";
      level1.data.x = 1;
      level1.numbers = {1, 2, 3};

      std::string yaml;
      auto wec = glz::write_yaml(level1, yaml);
      expect(!wec);

      nested_struct parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.title == level1.title);
      expect(parsed.data.x == level1.data.x);
      expect(parsed.numbers == level1.numbers);
   };

   "map_with_empty_values"_test = [] {
      std::map<std::string, std::string> original{{"a", ""}, {"b", "value"}, {"c", ""}};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::map<std::string, std::string> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "single_element_vector"_test = [] {
      std::vector<int> original{42};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::vector<int> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };
};

// ============================================================
// glz::generic YAML Parsing Tests
// ============================================================

suite yaml_generic_parsing_tests = [] {
   // Output formatting - verify proper newlines between entries
   "generic_flow_mapping_output_formatting"_test = [] {
      std::string yaml = R"({"name": "Alice", "age": 30})";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      // Write back and verify proper formatting
      std::string output;
      auto wec = glz::write_yaml(parsed, output);
      expect(!wec);

      // Output should have proper newlines - each key:value on separate lines
      // Should NOT have entries running together like "30name:"
      expect(output.find("30name") == std::string::npos) << "Values should be separated by newlines";
      expect(output.find("Aliceage") == std::string::npos) << "Values should be separated by newlines";

      // Verify it can be parsed back
      glz::generic reparsed;
      auto rec2 = glz::read_yaml(reparsed, output);
      expect(!rec2) << glz::format_error(rec2, output);
   };

   "generic_nested_map_output_formatting"_test = [] {
      std::string yaml = R"({"outer": {"inner": 42}, "other": "value"})";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      std::string output;
      auto wec = glz::write_yaml(parsed, output);
      expect(!wec);

      // Verify roundtrip
      glz::generic reparsed;
      auto rec2 = glz::read_yaml(reparsed, output);
      expect(!rec2) << glz::format_error(rec2, output);
      expect(std::holds_alternative<glz::generic::object_t>(reparsed.data));
   };

   // Multi-line flow-style parsing
   "generic_multiline_flow_mapping"_test = [] {
      std::string yaml = R"({"name": "Alice",
"age": 30})";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 2u);
      expect(std::holds_alternative<std::string>(obj.at("name").data));
      expect(std::get<std::string>(obj.at("name").data) == "Alice");
      expect(std::holds_alternative<double>(obj.at("age").data));
      expect(std::get<double>(obj.at("age").data) == 30.0);
   };

   "generic_multiline_flow_mapping_multiple_lines"_test = [] {
      std::string yaml = R"({
"name": "Bob",
"age": 25,
"city": "NYC"
})";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 3u);
      expect(std::get<std::string>(obj.at("name").data) == "Bob");
      expect(std::get<double>(obj.at("age").data) == 25.0);
      expect(std::get<std::string>(obj.at("city").data) == "NYC");
   };

   "generic_multiline_flow_with_nested"_test = [] {
      std::string yaml = R"({"person": {"name": "Charlie",
"age": 35},
"active": true})";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 2u);
      expect(std::holds_alternative<glz::generic::object_t>(obj.at("person").data));
      expect(std::holds_alternative<bool>(obj.at("active").data));
   };

   // Block-style YAML parsing into glz::generic
   "generic_block_mapping_simple"_test = [] {
      std::string yaml = "name: Alice";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 1u);
      expect(std::holds_alternative<std::string>(obj.at("name").data));
      expect(std::get<std::string>(obj.at("name").data) == "Alice");
   };

   "generic_block_mapping_with_document_marker"_test = [] {
      std::string yaml = "---\nname: Alice";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 1u);
      expect(std::get<std::string>(obj.at("name").data) == "Alice");
   };

   "generic_block_mapping_multiple_entries"_test = [] {
      std::string yaml = R"(name: Alice
age: 30
city: NYC)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 3u);
      expect(std::get<std::string>(obj.at("name").data) == "Alice");
      expect(std::get<double>(obj.at("age").data) == 30.0);
      expect(std::get<std::string>(obj.at("city").data) == "NYC");
   };

   // Nested block-style mappings into glz::generic
   "generic_nested_block_style_mapping"_test = [] {
      std::string yaml = R"(person:
  name: Bob
  age: 25)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.count("person") == 1u);
      expect(std::holds_alternative<glz::generic::object_t>(obj.at("person").data));

      auto& person = std::get<glz::generic::object_t>(obj.at("person").data);
      expect(std::get<std::string>(person.at("name").data) == "Bob");
      expect(std::get<double>(person.at("age").data) == 25.0);
   };

   // Nested glz::generic member should preserve sibling keys in a nested block mapping.
   "nested_generic_struct_member_keeps_all_nested_mapping_keys"_test = [] {
      std::string yaml = R"(---
b:
  c:
    d: 1
    e: 2
)";

      struct_with_nested_generic parsed{};
      auto rec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      std::string out;
      auto wec = glz::write_yaml(parsed, out);
      expect(!wec);

      auto* obj = parsed.b.c.get_if<glz::generic::object_t>();
      expect(obj != nullptr);
      if (obj != nullptr) {
         expect(obj->size() == 2u) << out;
         expect(obj->count("d") == 1u);
         expect(obj->count("e") == 1u) << out;
         expect(std::get<double>(obj->at("d").data) == 1.0);
         expect(std::get<double>(obj->at("e").data) == 2.0);
      }
   };

   // Deep block mappings inside nested glz::generic members should preserve sibling keys at each depth.
   "nested_generic_struct_member_keeps_deep_nested_mapping_keys"_test = [] {
      std::string yaml = R"(---
b:
  c:
    level1:
      level2:
        d: 1
        e: 2
      sibling2: keep2
    sibling1: keep1
)";

      struct_with_nested_generic parsed{};
      auto rec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      std::string out;
      auto wec = glz::write_yaml(parsed, out);
      expect(!wec);

      auto* root = parsed.b.c.get_if<glz::generic::object_t>();
      expect(root != nullptr);
      if (root != nullptr) {
         expect(root->size() == 2u) << out;
         expect(root->count("level1") == 1u);
         expect(root->count("sibling1") == 1u) << out;
         expect(std::get<std::string>(root->at("sibling1").data) == "keep1");

         auto* level1 = root->at("level1").get_if<glz::generic::object_t>();
         expect(level1 != nullptr);
         if (level1 != nullptr) {
            expect(level1->size() == 2u) << out;
            expect(level1->count("level2") == 1u);
            expect(level1->count("sibling2") == 1u) << out;
            expect(std::get<std::string>(level1->at("sibling2").data) == "keep2");

            auto* level2 = level1->at("level2").get_if<glz::generic::object_t>();
            expect(level2 != nullptr);
            if (level2 != nullptr) {
               expect(level2->size() == 2u) << out;
               expect(level2->count("d") == 1u);
               expect(level2->count("e") == 1u) << out;
               expect(std::get<double>(level2->at("d").data) == 1.0);
               expect(std::get<double>(level2->at("e").data) == 2.0);
            }
         }
      }
   };

   // First verify simple two-key block mapping works
   "generic_two_key_simple"_test = [] {
      std::string yaml = R"(first: 1
second: 2)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.count("first") == 1u);
      expect(root.count("second") == 1u);
   };

   // Multiple top-level keys, first with nested content
   "generic_nested_then_simple"_test = [] {
      std::string yaml = R"(person:
  name: Bob
other: simple)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.count("person") == 1u);
      expect(root.count("other") == 1u);
   };

   // Three levels of nesting
   "generic_deeply_nested_block"_test = [] {
      std::string yaml = R"(level1:
  level2:
    level3: deep_value
    another: 42
  sibling2: test
top_sibling: done)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.count("level1") == 1u);
      expect(root.count("top_sibling") == 1u);

      auto& level1 = std::get<glz::generic::object_t>(root.at("level1").data);
      expect(level1.count("level2") == 1u);
      expect(level1.count("sibling2") == 1u);

      auto& level2 = std::get<glz::generic::object_t>(level1.at("level2").data);
      expect(std::get<std::string>(level2.at("level3").data) == "deep_value");
      expect(std::get<double>(level2.at("another").data) == 42.0);
   };

   // Multiple nested objects at same level
   "generic_multiple_nested_siblings"_test = [] {
      std::string yaml = R"(first:
  a: 1
  b: 2
second:
  c: 3
  d: 4
third:
  e: 5)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.count("first") == 1u);
      expect(root.count("second") == 1u);
      expect(root.count("third") == 1u);

      auto& first = std::get<glz::generic::object_t>(root.at("first").data);
      expect(std::get<double>(first.at("a").data) == 1.0);
      expect(std::get<double>(first.at("b").data) == 2.0);

      auto& second = std::get<glz::generic::object_t>(root.at("second").data);
      expect(std::get<double>(second.at("c").data) == 3.0);
      expect(std::get<double>(second.at("d").data) == 4.0);
   };

   // Mixed pattern: simple, nested, simple
   "generic_simple_nested_simple"_test = [] {
      std::string yaml = R"(before: start
nested:
  inner: value
after: end)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.count("before") == 1u);
      expect(root.count("nested") == 1u);
      expect(root.count("after") == 1u);

      expect(std::get<std::string>(root.at("before").data) == "start");
      expect(std::get<std::string>(root.at("after").data) == "end");

      auto& nested = std::get<glz::generic::object_t>(root.at("nested").data);
      expect(std::get<std::string>(nested.at("inner").data) == "value");
   };

   // Nested with various value types
   "generic_nested_mixed_types"_test = [] {
      std::string yaml = R"(config:
  name: test
  count: 100
  enabled: true
  ratio: 3.14
status: ok)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.count("config") == 1u);
      expect(root.count("status") == 1u);

      auto& config = std::get<glz::generic::object_t>(root.at("config").data);
      expect(std::get<std::string>(config.at("name").data) == "test");
      expect(std::get<double>(config.at("count").data) == 100.0);
      expect(std::get<bool>(config.at("enabled").data) == true);
      expect(std::get<double>(config.at("ratio").data) == 3.14);
   };

   // Nested followed by multiple siblings
   "generic_nested_then_multiple_siblings"_test = [] {
      std::string yaml = R"(nested:
  key: value
sibling1: one
sibling2: two
sibling3: three)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.count("nested") == 1u);
      expect(root.count("sibling1") == 1u);
      expect(root.count("sibling2") == 1u);
      expect(root.count("sibling3") == 1u);
   };

   // Block array as value in block mapping (was a bug: parsed as string)
   "generic_block_array_as_value"_test = [] {
      std::string yaml = R"(items:
  - first
  - second
other: done)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.count("items") == 1u);
      expect(root.count("other") == 1u);

      expect(std::holds_alternative<glz::generic::array_t>(root.at("items").data));
      auto& items = std::get<glz::generic::array_t>(root.at("items").data);
      expect(items.size() == 2u);
      expect(std::get<std::string>(items[0].data) == "first");
      expect(std::get<std::string>(items[1].data) == "second");
   };

   // Block array with single item
   "generic_block_array_single_item"_test = [] {
      std::string yaml = R"(items:
  - only)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<glz::generic::array_t>(root.at("items").data));
      auto& items = std::get<glz::generic::array_t>(root.at("items").data);
      expect(items.size() == 1u);
   };

   // Multiple block arrays as values
   "generic_multiple_block_arrays"_test = [] {
      std::string yaml = R"(first:
  - a
  - b
second:
  - c
  - d)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.count("first") == 1u);
      expect(root.count("second") == 1u);

      auto& first = std::get<glz::generic::array_t>(root.at("first").data);
      auto& second = std::get<glz::generic::array_t>(root.at("second").data);
      expect(first.size() == 2u);
      expect(second.size() == 2u);
   };

   // Block array of objects - each item should retain all keys
   "generic_block_array_of_objects"_test = [] {
      std::string yaml = R"(- name: Alice
  age: 30
- name: Bob
  age: 25)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));
      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 2u);

      // First item should have both keys
      expect(std::holds_alternative<glz::generic::object_t>(arr[0].data));
      auto& first = std::get<glz::generic::object_t>(arr[0].data);
      expect(first.size() == 2u);
      expect(first.count("name") == 1u);
      expect(first.count("age") == 1u);
      expect(std::get<std::string>(first.at("name").data) == "Alice");

      // Second item should also have both keys
      expect(std::holds_alternative<glz::generic::object_t>(arr[1].data));
      auto& second = std::get<glz::generic::object_t>(arr[1].data);
      expect(second.size() == 2u);
      expect(second.count("name") == 1u);
      expect(second.count("age") == 1u);
      expect(std::get<std::string>(second.at("name").data) == "Bob");
   };

   // Nested arrays with dash on separate line (value on next line)
   "generic_nested_array_dash_newline"_test = [] {
      std::string yaml = R"(-
  - a
  - b
-
  - c
  - d)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));
      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 2u);

      // First item should be an array with 2 elements
      expect(std::holds_alternative<glz::generic::array_t>(arr[0].data));
      auto& first = std::get<glz::generic::array_t>(arr[0].data);
      expect(first.size() == 2u);
      expect(std::get<std::string>(first[0].data) == "a");
      expect(std::get<std::string>(first[1].data) == "b");

      // Second item should be an array with 2 elements
      expect(std::holds_alternative<glz::generic::array_t>(arr[1].data));
      auto& second = std::get<glz::generic::array_t>(arr[1].data);
      expect(second.size() == 2u);
      expect(std::get<std::string>(second[0].data) == "c");
      expect(std::get<std::string>(second[1].data) == "d");
   };

   // Comment before nested content should not break parsing
   "generic_comment_before_nested_content"_test = [] {
      std::string yaml = R"(data:
  # This is a comment
  key: value
end: done)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.count("data") == 1u);
      expect(root.count("end") == 1u);

      // data should be an object, not an empty string
      expect(std::holds_alternative<glz::generic::object_t>(root.at("data").data));
      auto& data = std::get<glz::generic::object_t>(root.at("data").data);
      expect(data.count("key") == 1u);
      expect(std::get<std::string>(data.at("key").data) == "value");
   };

   // Multiple comments before nested content
   "generic_multiple_comments_before_nested"_test = [] {
      std::string yaml = R"(config:
  # First comment
  # Second comment
  setting: enabled
status: ok)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<glz::generic::object_t>(root.at("config").data));
      auto& config = std::get<glz::generic::object_t>(root.at("config").data);
      expect(std::get<std::string>(config.at("setting").data) == "enabled");
   };

   // Indented comment between mapping entries
   "generic_indented_comment_between_entries"_test = [] {
      std::string yaml = R"(name: Alice
  # indented comment
age: 30)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 2u);
      expect(std::get<std::string>(obj.at("name").data) == "Alice");
      expect(std::get<double>(obj.at("age").data) == 30.0);
   };

   // Leading comment before any content
   "generic_leading_comment"_test = [] {
      std::string yaml = R"(# This is a header comment
name: Alice)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.count("name") == 1u);
      expect(std::get<std::string>(obj.at("name").data) == "Alice");
   };

   // Leading comment with blank line
   "generic_leading_comment_blank_line"_test = [] {
      std::string yaml = R"(# comment

name: Alice)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::get<std::string>(obj.at("name").data) == "Alice");
   };

   // Leading whitespace then comment
   "generic_leading_whitespace_comment"_test = [] {
      std::string yaml = "  # comment\nname: Alice";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::get<std::string>(obj.at("name").data) == "Alice");
   };

   // Blank lines with whitespace between entries
   "generic_blank_lines_with_whitespace"_test = [] {
      std::string yaml = "name: Alice\n   \nage: 30";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 2u);
   };

   // Indented comment between array items
   "generic_indented_comment_in_array"_test = [] {
      std::string yaml = "- first\n  # comment\n- second";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));
      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 2u);
      expect(std::get<std::string>(arr[0].data) == "first");
      expect(std::get<std::string>(arr[1].data) == "second");
   };

   // Comment in nested array
   "generic_comment_in_nested_array"_test = [] {
      std::string yaml = R"(items:
  - first
  # comment
  - second)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<glz::generic::array_t>(obj.at("items").data));
      auto& arr = std::get<glz::generic::array_t>(obj.at("items").data);
      expect(arr.size() == 2u);
   };

   // Quoted keys in block mapping
   "generic_quoted_key_double"_test = [] {
      std::string yaml = R"("name": Alice)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.count("name") == 1u);
      expect(std::get<std::string>(obj.at("name").data) == "Alice");
   };

   // Quoted key with spaces
   "generic_quoted_key_with_spaces"_test = [] {
      std::string yaml = R"("full name": Alice Smith)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.count("full name") == 1u);
      expect(std::get<std::string>(obj.at("full name").data) == "Alice Smith");
   };

   // Quoted key containing colon
   "generic_quoted_key_with_colon"_test = [] {
      std::string yaml = R"("key:value": test)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.count("key:value") == 1u);
      expect(std::get<std::string>(obj.at("key:value").data) == "test");
   };

   // Empty quoted key
   "generic_empty_quoted_key"_test = [] {
      std::string yaml = R"("": value)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.count("") == 1u);
      expect(std::get<std::string>(obj.at("").data) == "value");
   };

   // Empty array item (dash followed by newline should be null)
   "generic_empty_array_item_first"_test = [] {
      std::string yaml = "- \n- second";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));
      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 2u);
      expect(std::holds_alternative<glz::generic::null_t>(arr[0].data));
      expect(std::get<std::string>(arr[1].data) == "second");
   };

   // Multiple empty array items
   "generic_empty_array_items_multiple"_test = [] {
      std::string yaml = "- \n- \n- value";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));
      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 3u);
      expect(std::holds_alternative<glz::generic::null_t>(arr[0].data));
      expect(std::holds_alternative<glz::generic::null_t>(arr[1].data));
      expect(std::get<std::string>(arr[2].data) == "value");
   };

   // Flow-style nested objects also work
   "generic_block_mapping_with_flow_nested_object"_test = [] {
      std::string yaml = R"(person: {name: Bob, age: 25})";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.count("person") == 1u);
      expect(std::holds_alternative<glz::generic::object_t>(obj.at("person").data));

      auto& person = std::get<glz::generic::object_t>(obj.at("person").data);
      expect(std::get<std::string>(person.at("name").data) == "Bob");
      expect(std::get<double>(person.at("age").data) == 25.0);
   };

   // Keys starting with special characters that could be mistaken for other types
   "generic_block_mapping_key_starts_with_t"_test = [] {
      std::string yaml = "title: My Document";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::get<std::string>(obj.at("title").data) == "My Document");
   };

   "generic_block_mapping_key_starts_with_f"_test = [] {
      std::string yaml = "filename: test.txt";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::get<std::string>(obj.at("filename").data) == "test.txt");
   };

   "generic_block_mapping_key_starts_with_n"_test = [] {
      std::string yaml = "number: 42";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::get<double>(obj.at("number").data) == 42.0);
   };

   "generic_block_mapping_key_starts_with_digit"_test = [] {
      std::string yaml = "123key: value";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::get<std::string>(obj.at("123key").data) == "value");
   };

   // Actual boolean/null values vs keys that start with same letters
   "generic_block_mapping_true_vs_key"_test = [] {
      // "true" as a value should be boolean
      std::string yaml1 = "flag: true";
      glz::generic parsed1;
      auto rec1 = glz::read_yaml(parsed1, yaml1);
      expect(!rec1) << glz::format_error(rec1, yaml1);
      auto& obj1 = std::get<glz::generic::object_t>(parsed1.data);
      expect(std::holds_alternative<bool>(obj1.at("flag").data));
      expect(std::get<bool>(obj1.at("flag").data) == true);

      // "truthy" as a key should be detected as block mapping
      std::string yaml2 = "truthy: yes";
      glz::generic parsed2;
      auto rec2 = glz::read_yaml(parsed2, yaml2);
      expect(!rec2) << glz::format_error(rec2, yaml2);
      expect(std::holds_alternative<glz::generic::object_t>(parsed2.data));
      auto& obj2 = std::get<glz::generic::object_t>(parsed2.data);
      expect(obj2.count("truthy") == 1u);
   };

   "generic_block_mapping_false_vs_key"_test = [] {
      // "false" as a value should be boolean
      std::string yaml1 = "flag: false";
      glz::generic parsed1;
      auto rec1 = glz::read_yaml(parsed1, yaml1);
      expect(!rec1) << glz::format_error(rec1, yaml1);
      auto& obj1 = std::get<glz::generic::object_t>(parsed1.data);
      expect(std::holds_alternative<bool>(obj1.at("flag").data));
      expect(std::get<bool>(obj1.at("flag").data) == false);

      // "falsy" as a key should be detected as block mapping
      std::string yaml2 = "falsy: no";
      glz::generic parsed2;
      auto rec2 = glz::read_yaml(parsed2, yaml2);
      expect(!rec2) << glz::format_error(rec2, yaml2);
      expect(std::holds_alternative<glz::generic::object_t>(parsed2.data));
      auto& obj2 = std::get<glz::generic::object_t>(parsed2.data);
      expect(obj2.count("falsy") == 1u);
   };

   "generic_block_mapping_null_value"_test = [] {
      // "null" as a value should be null
      std::string yaml1 = "value: null";
      glz::generic parsed1;
      auto rec1 = glz::read_yaml(parsed1, yaml1);
      expect(!rec1) << glz::format_error(rec1, yaml1);
      auto& obj1 = std::get<glz::generic::object_t>(parsed1.data);
      expect(std::holds_alternative<std::nullptr_t>(obj1.at("value").data));
   };

   // For keys that might conflict with reserved words, use flow style
   "generic_flow_mapping_null_like_key"_test = [] {
      std::string yaml = R"({"nullable": "something"})";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.count("nullable") == 1u);
   };

   // Mixed flow and block styles
   "generic_block_mapping_with_flow_value"_test = [] {
      std::string yaml = R"(data: {"inner": "value"})";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<glz::generic::object_t>(obj.at("data").data));
   };

   "generic_block_mapping_with_flow_array_value"_test = [] {
      std::string yaml = "items: [1, 2, 3]";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<glz::generic::array_t>(obj.at("items").data));

      auto& arr = std::get<glz::generic::array_t>(obj.at("items").data);
      expect(arr.size() == 3u);
   };

   // Roundtrip tests
   "generic_block_roundtrip"_test = [] {
      std::string yaml = R"(name: Test
value: 123
active: true)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      std::string output;
      auto wec = glz::write_yaml(parsed, output);
      expect(!wec);

      glz::generic reparsed;
      auto rec2 = glz::read_yaml(reparsed, output);
      expect(!rec2) << glz::format_error(rec2, output);

      // Verify the data matches
      auto& obj1 = std::get<glz::generic::object_t>(parsed.data);
      auto& obj2 = std::get<glz::generic::object_t>(reparsed.data);
      expect(obj1.size() == obj2.size());
   };

   // Use flow style for complex nested structures with glz::generic
   "generic_complex_roundtrip"_test = [] {
      std::string yaml =
         R"({"users": [{"name": "Alice", "age": 30}, {"name": "Bob", "age": 25}], "metadata": {"version": 1, "enabled": true}})";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      std::string output;
      auto wec = glz::write_yaml(parsed, output);
      expect(!wec);

      glz::generic reparsed;
      auto rec2 = glz::read_yaml(reparsed, output);
      expect(!rec2) << glz::format_error(rec2, output);
      expect(std::holds_alternative<glz::generic::object_t>(reparsed.data));
   };
};
