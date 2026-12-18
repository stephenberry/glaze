// Glaze Library
// For the license information refer to glaze.hpp

#include "glaze/yaml.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <concepts>
#include <cstdio>
#include <deque>
#include <forward_list>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "glaze/json/generic.hpp"
#include "minimal_buffer.hpp"
#include "scratch_directory.hpp"
#include "ut/ut.hpp"

using namespace ut;

// Test structures
struct simple_struct
{
   int x{};
   double y{};
   std::string name{};
};

template <>
struct glz::meta<simple_struct>
{
   using T = simple_struct;
   static constexpr auto value = object("x", &T::x, "y", &T::y, "name", &T::name);
};

struct nested_struct
{
   std::string title{};
   simple_struct data{};
   std::vector<int> numbers{};
};

struct map_member_struct
{
   std::string title{};
   std::map<std::string, std::string> data{};
};

struct optional_string_inner
{
   std::optional<std::string> desc{};
   int count{};
};

struct optional_string_outer
{
   std::string title{};
   optional_string_inner nested{};
};

struct seq_string_struct
{
   std::string title{};
   std::vector<std::string> items{};
};

struct set_string_struct
{
   std::set<std::string> items{};
};

template <>
struct glz::meta<nested_struct>
{
   using T = nested_struct;
   static constexpr auto value = object("title", &T::title, "data", &T::data, "numbers", &T::numbers);
};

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

struct optional_struct
{
   std::string name{};
   std::optional<int> age{};
   std::optional<std::string> email{};
};

struct optional_vector_struct
{
   int x{};
   std::optional<std::vector<int>> items{};
   std::string name{};
};

template <>
struct glz::meta<optional_vector_struct>
{
   using T = optional_vector_struct;
   static constexpr auto value = object("x", &T::x, "items", &T::items, "name", &T::name);
};

template <>
struct glz::meta<optional_struct>
{
   using T = optional_struct;
   static constexpr auto value = object("name", &T::name, "age", &T::age, "email", &T::email);
};

struct bool_struct
{
   bool flag{};
};

template <>
struct glz::meta<bool_struct>
{
   using T = bool_struct;
   static constexpr auto value = object("flag", &T::flag);
};

enum class Color { red, green, blue };

template <>
struct glz::meta<Color>
{
   using enum Color;
   static constexpr auto value = enumerate("red", red, "green", green, "blue", blue);
};

struct enum_struct
{
   std::string name{};
   Color color{};
};

template <>
struct glz::meta<enum_struct>
{
   using T = enum_struct;
   static constexpr auto value = object("name", &T::name, "color", &T::color);
};

struct reflectable_config
{
   std::vector<int> servers{};
};

struct yaml_custom_read_struct
{
   int value{};

   void read_value(const std::string& input) { value = std::stoi(input); }
};

template <>
struct glz::meta<yaml_custom_read_struct>
{
   using T = yaml_custom_read_struct;
   static constexpr auto value = object("value", custom<&T::read_value, &T::value>);
};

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

// A type that opts into custom_write (supplying its own to<Format,T>) while its glz::meta value is
// also a glz::custom getter returning an object. Writing it must honor the user's to<Format,T>,
// not the getter's object shape.
struct yaml_custom_write_sequence_layout
{
   double x{};
   double y{};
};

struct yaml_custom_write_sequence
{
   double x{};
   double y{};
};

template <>
struct glz::meta<yaml_custom_write_sequence>
{
   static constexpr auto value =
      glz::custom<[](yaml_custom_write_sequence& v, const yaml_custom_write_sequence_layout& o) {
         v.x = o.x;
         v.y = o.y;
      },
                  [](const yaml_custom_write_sequence& v) { return yaml_custom_write_sequence_layout{v.x, v.y}; }>;
   static constexpr bool custom_write = true;
};

namespace glz
{
   template <uint32_t Format>
   struct to<Format, yaml_custom_write_sequence>
   {
      template <auto Opts, class B>
      static void op(auto&&, is_context auto&& ctx, B&& b, auto& ix)
      {
         serialize<Format>::template op<Opts>(std::string_view{"USER_TO"}, ctx, b, ix);
      }
   };
}

struct yaml_custom_write_sequence_doc
{
   std::vector<yaml_custom_write_sequence> items{};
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

// Struct with compile-time skip for YAML
struct yaml_skip_struct
{
   std::string id{};
   std::string secret{};
   int count{};
};

template <>
struct glz::meta<yaml_skip_struct>
{
   static constexpr bool skip(const std::string_view key, const glz::meta_context&) { return key == "secret"; }
};

// Struct whose skip fires only while parsing, so writing is left untouched
struct yaml_skip_on_parse_struct
{
   std::string name{};
   std::string computed{};
   int version{};
};

template <>
struct glz::meta<yaml_skip_on_parse_struct>
{
   static constexpr bool skip(const std::string_view key, const glz::meta_context& ctx)
   {
      return key == "computed" && ctx.op == glz::operation::parse;
   }
};

// Struct with runtime skip_if for YAML
struct yaml_skip_if_struct
{
   std::string name{};
   int age{};
   std::string city{};
};

template <>
struct glz::meta<yaml_skip_if_struct>
{
   template <class V>
   static constexpr bool skip_if(V&& value, std::string_view key, const glz::meta_context&)
   {
      using D = std::decay_t<V>;
      if constexpr (std::same_as<D, int>) {
         return key == "age" && value == 0;
      }
      else {
         return false;
      }
   }
};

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

// Relative scratch paths in this file resolve inside a private directory rather than
// wherever the binary was launched from. This must precede the first suite: ut runs a
// suite from its constructor, during static initialization.
const glz_test::scratch_directory scratch{"yaml_test"};

suite yaml_write_tests = [] {
   "write to a C array"_test = [] {
      simple_struct obj{42, 3.14, "test"};
      char large[512]{};
      const auto ec = glz::write_yaml(obj, large);
      expect(not ec);
      expect(std::string_view(large, ec.count) == glz::write_yaml(obj).value());

      char small[4]{};
      expect(glz::write_yaml(obj, small).ec == glz::error_code::buffer_overflow);
   };

   "write_simple_struct"_test = [] {
      simple_struct obj{42, 3.14, "test"};
      std::string buffer;
      auto ec = glz::write_yaml(obj, buffer);
      expect(!ec);
      expect(buffer.find("x: 42") != std::string::npos);
      expect(buffer.find("y: 3.14") != std::string::npos);
      expect(buffer.find("name: test") != std::string::npos);
   };

   "write_nested_struct"_test = [] {
      nested_struct obj{"Hello", {1, 2.5, "inner"}, {1, 2, 3}};
      std::string buffer;
      auto ec = glz::write_yaml(obj, buffer);
      expect(!ec);
      expect(buffer.find("title: Hello") != std::string::npos);
   };

   "write_vector"_test = [] {
      std::vector<int> vec{1, 2, 3, 4, 5};
      std::string buffer;
      auto ec = glz::write_yaml(vec, buffer);
      expect(!ec);
      expect(buffer.find("- 1") != std::string::npos);
      expect(buffer.find("- 5") != std::string::npos);
   };

   "write_map"_test = [] {
      std::map<std::string, int> m{{"one", 1}, {"two", 2}, {"three", 3}};
      std::string buffer;
      auto ec = glz::write_yaml(m, buffer);
      expect(!ec);
      expect(buffer.find("one: 1") != std::string::npos);
      expect(buffer.find("two: 2") != std::string::npos);
   };

   "write_optional_with_value"_test = [] {
      optional_struct obj{"John", 30, "john@example.com"};
      std::string buffer;
      auto ec = glz::write_yaml(obj, buffer);
      expect(!ec);
      expect(buffer.find("name: John") != std::string::npos);
      expect(buffer.find("age: 30") != std::string::npos);
   };

   "write_optional_without_value"_test = [] {
      optional_struct obj{"Jane", std::nullopt, std::nullopt};
      std::string buffer;
      auto ec = glz::write_yaml(obj, buffer);
      expect(!ec);
      expect(buffer.find("name: Jane") != std::string::npos);
   };

   "write_boolean"_test = [] {
      bool_struct obj{true};
      std::string buffer;
      auto ec = glz::write<glz::opts{.format = glz::YAML}>(obj, buffer);
      expect(!ec);
      expect(buffer.find("true") != std::string::npos);
   };

   "write_enum"_test = [] {
      enum_struct obj{"item", Color::green};
      std::string buffer;
      auto ec = glz::write_yaml(obj, buffer);
      expect(!ec);
      expect(buffer.find("color: green") != std::string::npos);
   };

   "write_unenumerated_enum_value"_test = [] {
      const auto unenumerated = static_cast<Color>(7);
      std::string buffer;
      expect(glz::write_yaml(unenumerated, buffer) == glz::error_code::unexpected_enum);

      enum_struct obj{"item", unenumerated};
      expect(glz::write_yaml(obj, buffer) == glz::error_code::unexpected_enum);
   };

   "write_string_with_special_chars"_test = [] {
      simple_struct obj{1, 1.0, "hello: world"};
      std::string buffer;
      auto ec = glz::write_yaml(obj, buffer);
      expect(!ec);
      // Should be quoted because it contains colon
      expect(buffer.find("name:") != std::string::npos);
   };

   "write_flow_style"_test = [] {
      simple_struct obj{42, 3.14, "test"};
      std::string buffer;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto ec = glz::write<opts>(obj, buffer);
      expect(!ec);
      expect(buffer.find("{") != std::string::npos);
      expect(buffer.find("}") != std::string::npos);
   };
};

suite yaml_read_tests = [] {
   "read_simple_block_mapping"_test = [] {
      std::string yaml = R"(x: 42
y: 3.14
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
      expect(std::abs(obj.y - 3.14) < 0.001);
      expect(obj.name == "test");
   };

   "read_custom_meta_field"_test = [] {
      std::string yaml = "value: '42'";
      yaml_custom_read_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.value == 42);
   };

   "read_flow_mapping"_test = [] {
      std::string yaml = R"({x: 42, y: 3.14, name: test})";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
      expect(std::abs(obj.y - 3.14) < 0.001);
      expect(obj.name == "test");
   };

   "read_flow_sequence"_test = [] {
      std::string yaml = R"([1, 2, 3, 4, 5])";
      std::vector<int> vec{};
      auto ec = glz::read_yaml(vec, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(vec.size() == 5u);
      expect(vec[0] == 1);
      expect(vec[4] == 5);
   };

   "read_block_sequence"_test = [] {
      std::string yaml = R"(- 1
- 2
- 3)";
      std::vector<int> vec{};
      auto ec = glz::read_yaml(vec, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(vec.size() == 3u);
      expect(vec[0] == 1);
      expect(vec[2] == 3);
   };

   "read_double_quoted_string"_test = [] {
      std::string yaml = R"(x: 1
y: 2.0
name: "hello world")";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name == "hello world");
   };

   "read_single_quoted_string"_test = [] {
      std::string yaml = R"(x: 1
y: 2.0
name: 'hello world')";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name == "hello world");
   };

   "read_boolean_true"_test = [] {
      std::string yaml = "flag: true";
      bool_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.flag == true);
   };

   "read_boolean_false"_test = [] {
      std::string yaml = "flag: false";
      bool_struct obj{.flag = true};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.flag == false);
   };

   "read_null_optional"_test = [] {
      std::string yaml = R"(name: Test
age: null
email: ~)";
      optional_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name == "Test");
      expect(!obj.age.has_value());
      expect(!obj.email.has_value());
   };

   "read_optional_with_value"_test = [] {
      std::string yaml = R"(name: Test
age: 25
email: test@example.com)";
      optional_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name == "Test");
      expect(obj.age.value() == 25);
      expect(obj.email.value() == "test@example.com");
   };

   "read_enum"_test = [] {
      std::string yaml = R"(name: item
color: blue)";
      enum_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name == "item");
      expect(obj.color == Color::blue);
   };

   "read_map"_test = [] {
      std::string yaml = R"(one: 1
two: 2
three: 3)";
      std::map<std::string, int> m{};
      auto ec = glz::read_yaml(m, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(m["one"] == 1);
      expect(m["two"] == 2);
      expect(m["three"] == 3);
   };

   "read_flow_map"_test = [] {
      std::string yaml = R"({one: 1, two: 2, three: 3})";
      std::map<std::string, int> m{};
      auto ec = glz::read_yaml(m, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(m["one"] == 1);
      expect(m["two"] == 2);
   };

   "read_negative_number"_test = [] {
      std::string yaml = R"(x: -42
y: -3.14
name: neg)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == -42);
      expect(std::abs(obj.y - (-3.14)) < 0.001);
   };

   "read_hex_number"_test = [] {
      std::string yaml = "x: 0xFF\ny: 1.0\nname: hex";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 255);
   };

   "read_underscore_int"_test = [] {
      int value{};
      std::string yaml = "1_000_000";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec);
      expect(value == 1000000);
   };

   "read_underscore_float"_test = [] {
      double value{};
      std::string yaml = "1_234.567_89";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec);
      expect(std::abs(value - 1234.56789) < 0.00001);
   };

   "read_underscore_hex"_test = [] {
      int value{};
      std::string yaml = "0xFF_FF";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec);
      expect(value == 0xFFFF);
   };

   "read_underscore_octal"_test = [] {
      int value{};
      std::string yaml = "0o7_7_7";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec);
      expect(value == 0777);
   };

   "read_underscore_binary"_test = [] {
      int value{};
      std::string yaml = "0b1111_0000";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec);
      expect(value == 0b11110000);
   };

   "read_no_underscore_int"_test = [] {
      int value{};
      std::string yaml = "1000000";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec);
      expect(value == 1000000);
   };

   "read_with_comments"_test = [] {
      std::string yaml = R"(# This is a comment
x: 42 # inline comment
y: 3.14
# Another comment
name: test)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 42);
      expect(obj.name == "test");
   };

   // Per YAML spec, # only starts a comment when preceded by whitespace
   "hash_in_plain_scalar"_test = [] {
      std::string yaml = "name: foo#bar";
      simple_struct obj{};
      obj.x = 1;
      obj.y = 1.0;
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name == "foo#bar") << "Hash should be part of scalar, not start comment";
   };

   "hash_with_space_is_comment"_test = [] {
      std::string yaml = "name: foo #bar";
      simple_struct obj{};
      obj.x = 1;
      obj.y = 1.0;
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name == "foo") << "Space+hash should start a comment";
   };

   "multiple_hashes_in_scalar"_test = [] {
      std::string yaml = "name: a#b#c#d";
      simple_struct obj{};
      obj.x = 1;
      obj.y = 1.0;
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name == "a#b#c#d");
   };

   "url_with_fragment"_test = [] {
      std::string yaml = "name: http://example.com/page#section";
      simple_struct obj{};
      obj.x = 1;
      obj.y = 1.0;
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name == "http://example.com/page#section");
   };

   "hash_at_start_is_comment"_test = [] {
      std::string yaml = R"(x: 1
y: 1.0
#name: should_be_ignored
name: actual_value)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name == "actual_value");
   };
};

suite yaml_roundtrip_tests = [] {
   "roundtrip_simple_struct"_test = [] {
      simple_struct original{42, 3.14159, "hello"};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      simple_struct parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(parsed.x == original.x);
      expect(std::abs(parsed.y - original.y) < 0.0001);
      expect(parsed.name == original.name);
   };

   "roundtrip_vector"_test = [] {
      std::vector<int> original{1, 2, 3, 4, 5};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::vector<int> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(parsed == original);
   };

   "roundtrip_map"_test = [] {
      std::map<std::string, int> original{{"a", 1}, {"b", 2}, {"c", 3}};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::map<std::string, int> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(parsed == original);
   };

   "roundtrip_optional"_test = [] {
      optional_struct original{"Test", 25, std::nullopt};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      optional_struct parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(parsed.name == original.name);
      expect(parsed.age == original.age);
   };

   "roundtrip_enum"_test = [] {
      enum_struct original{"item", Color::green};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      enum_struct parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(parsed.name == original.name);
      expect(parsed.color == original.color);
   };
};

suite yaml_block_scalar_tests = [] {
   "write_multiline_string"_test = [] {
      simple_struct obj{1, 1.0, "line1\nline2\nline3"};
      std::string buffer;
      auto ec = glz::write_yaml(obj, buffer);
      expect(!ec);
      // Multiline strings should use block scalar or quoted string
   };

   "roundtrip_multiple_trailing_newlines"_test = [] {
      std::string original = "line1\nline2\n\n\n";
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "read_literal_block_scalar"_test = [] {
      std::string yaml = R"(x: 1
y: 1.0
name: |
  line1
  line2
  line3)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name.find("line1") != std::string::npos);
      expect(obj.name.find("line2") != std::string::npos);
   };

   "read_folded_block_scalar"_test = [] {
      std::string yaml = R"(x: 1
y: 1.0
name: >
  this is a
  folded string)";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      // Folded scalar replaces single newlines with spaces
      expect(obj.name.find("this is a") != std::string::npos);
   };
};

suite yaml_control_character_reader_tests = [] {
   // YAML's character stream excludes the C0 range apart from \t, \n and \r, plus DEL.
   // The reader is the conformance gate for these, so every scalar style must reject a
   // raw one rather than carry it into a value.
   "read_rejects_raw_control_in_every_scalar_style"_test = [] {
      const char c1 = char(0x01);
      const std::vector<std::pair<const char*, std::string>> cases{
         {"plain", std::string("key: abc") + c1 + "def\n"},
         {"single-quoted", std::string("key: 'abc") + c1 + "def'\n"},
         {"double-quoted", std::string("key: \"abc") + c1 + "def\"\n"},
         {"literal block", std::string("key: |\n  abc") + c1 + "def\n"},
         {"folded block", std::string("key: >\n  abc") + c1 + "def\n"},
         {"mapping key", std::string("k") + c1 + ": v\n"},
      };
      for (const auto& [style, yaml] : cases) {
         std::map<std::string, std::string> parsed{};
         auto ec = glz::read_yaml(parsed, yaml);
         expect(ec == glz::error_code::invalid_control_character) << style;
      }
   };

   "read_rejects_raw_control_in_comments"_test = [] {
      // A comment's bytes never reach a value, but they are still part of the character
      // stream, so the document must be rejected either way.
      const char c1 = char(0x01);
      for (const auto& yaml : {std::string("# c") + c1 + "\nkey: v\n", std::string("key: v # c") + c1 + "\n"}) {
         std::map<std::string, std::string> parsed{};
         auto ec = glz::read_yaml(parsed, yaml);
         expect(bool(ec)) << "comment control byte must be rejected";
      }

      // Clean comments are unaffected.
      std::map<std::string, std::string> ok{};
      const std::string good = "# fine\nkey: v # also fine\n";
      auto ec = glz::read_yaml(ok, good);
      expect(!ec) << glz::format_error(ec, good);
      expect(ok.at("key") == "v");
   };

   "read_rejects_raw_del"_test = [] {
      const std::string yaml = std::string("key: abc") + char(0x7f) + "def\n";
      std::map<std::string, std::string> parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(ec == glz::error_code::invalid_control_character);
   };

   "read_accepts_escaped_control_in_double_quoted"_test = [] {
      // The \xXX escape is how a control character is legitimately carried, and is what
      // the writer emits under escape_control_characters. It must still be accepted.
      const std::string yaml = "key: \"abc\\x01def\"\n";
      std::map<std::string, std::string> parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed.at("key") == std::string("abc") + char(0x01) + "def");
   };

   "read_still_accepts_tab_newline_carriage_return"_test = [] {
      // These three are control characters YAML permits; they must not be swept up.
      const std::string yaml = "key: \"a\\tb\"\nother: |\n  line1\n  line2\n";
      std::map<std::string, std::string> parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed.at("key") == "a\tb");
      expect(parsed.at("other") == "line1\nline2\n");
   };
};

// Opt in to control-character escaping, which is off by default so that the common
// write path pays nothing for it.
struct yaml_escape_opts : glz::opts
{
   bool escape_control_characters = true;
};

suite yaml_writer_edge_case_tests = [] {
   "write_string_chomping_strip_marker"_test = [] {
      const std::string original = "line1\nline2";
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == "|-\n  line1\n  line2\n");

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "write_string_chomping_clip_marker"_test = [] {
      const std::string original = "line1\nline2\n";
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == "|\n  line1\n  line2\n");

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "write_string_multiple_trailing_newlines_double_quoted"_test = [] {
      // Keep chomping (|+) would also keep the blank line a caller writes after a block scalar.
      const std::string original = "line1\nline2\n\n\n";
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == "\"line1\\nline2\\n\\n\\n\"");

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "write_scalar_prefers_single_quotes_for_colon"_test = [] {
      const std::string original = "hello: world";
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == "'hello: world'");

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "write_scalar_uses_double_quotes_when_single_quote_present"_test = [] {
      const std::string original = "it's: good";
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == "\"it's: good\"");

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "write_double_quoted_escapes_tabs_quotes_backslashes_and_control"_test = [] {
      const std::string original = std::string("it's\t\"ok\"\\path") + char(0x01);
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == "\"it's\\t\\\"ok\\\"\\\\path\\x01\"");

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "write_control_char_raw_by_default"_test = [] {
      // Escaping control characters is opt-in, so by default the byte is written through
      // untouched and the plain style is kept. The reader is the conformance gate and
      // rejects it, so the default write is deliberately not round-trippable here --
      // the same asymmetry glz::write_json / glz::read_json already have. Callers that
      // need the round trip enable escape_control_characters.
      const std::string original = std::string("abc") + char(0x01) + "def";
      std::string yaml{};
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == original) << "control byte should pass through unquoted";

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(rec == glz::error_code::invalid_control_character) << "reader must reject it";
   };

   "write_control_char_escaped_under_opt_in"_test = [] {
      // With escape_control_characters the byte forces a quoted style and is escaped.
      const std::string original = std::string("abc") + char(0x01) + "def";
      std::string yaml{};
      auto wec = glz::write<yaml_escape_opts{{.format = glz::YAML}}>(original, yaml);
      expect(!wec);
      expect(yaml == "\"abc\\x01def\"");

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "write_embedded_nul_raw_by_default_escaped_under_opt_in"_test = [] {
      const std::string original = std::string("a\0b", 3);

      std::string plain{};
      expect(!glz::write_yaml(original, plain));
      expect(plain == original) << "NUL should pass through by default";

      std::string escaped{};
      expect(!glz::write<yaml_escape_opts{{.format = glz::YAML}}>(original, escaped));
      expect(escaped == "\"a\\0b\"");

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, escaped);
      expect(!rec) << glz::format_error(rec, escaped);
      expect(parsed == original);
   };

   "write_map_key_with_control_char_follows_the_option"_test = [] {
      std::map<std::string, int> value{{std::string("k") + char(0x1b), 1}};

      std::string plain{};
      expect(!glz::write_yaml(value, plain));
      expect(plain == std::string("k") + char(0x1b) + ": 1\n");

      std::string escaped{};
      expect(!glz::write<yaml_escape_opts{{.format = glz::YAML}}>(value, escaped));
      expect(escaped == "\"k\\x1b\": 1\n");

      std::map<std::string, int> parsed{};
      auto rec = glz::read_yaml(parsed, escaped);
      expect(!rec) << glz::format_error(rec, escaped);
      expect(parsed == value);
   };

   "write_del_follows_the_option"_test = [] {
      // DEL (0x7f) is outside YAML's c-printable set just as the C0 range is, so the
      // opt-in path escapes it even though it is not < 0x20.
      const std::string original = std::string("a") + char(0x7f) + "b";

      std::string plain{};
      expect(!glz::write_yaml(original, plain));
      expect(plain == original) << "DEL should pass through by default";

      std::string escaped{};
      expect(!glz::write<yaml_escape_opts{{.format = glz::YAML}}>(original, escaped));
      expect(escaped == "\"a\\x7fb\"");

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, escaped);
      expect(!rec) << glz::format_error(rec, escaped);
      expect(parsed == original);
   };

   "write_multiline_with_del_avoids_block_under_opt_in"_test = [] {
      // A literal block has no escape mechanism, so opting in must abandon the block
      // style for this value rather than emit the byte raw.
      const std::string original = std::string("line1\n") + char(0x7f) + "\nline2";

      std::string plain{};
      expect(!glz::write_yaml(original, plain));
      expect(plain.find('|') != std::string::npos) << "default still uses a literal block";

      std::string escaped{};
      expect(!glz::write<yaml_escape_opts{{.format = glz::YAML}}>(original, escaped));
      expect(escaped == "\"line1\\n\\x7f\\nline2\"");
      expect(escaped.find('|') == std::string::npos);

      std::string parsed{};
      auto rec = glz::read_yaml(parsed, escaped);
      expect(!rec) << glz::format_error(rec, escaped);
      expect(parsed == original);
   };

   "write_bool_like_and_number_like_scalars_are_quoted"_test = [] {
      std::string bool_yaml{};
      auto bool_wec = glz::write_yaml(std::string{"true"}, bool_yaml);
      expect(!bool_wec);
      expect(bool_yaml == "'true'");

      std::string number_yaml{};
      auto num_wec = glz::write_yaml(std::string{"123"}, number_yaml);
      expect(!num_wec);
      expect(number_yaml == "'123'");
   };

   "write_map_keys_with_indicators_are_quoted"_test = [] {
      std::map<std::string, int> value{{"a:b", 1}, {"x#y", 2}};
      std::string yaml{};
      auto wec = glz::write_yaml(value, yaml);
      expect(!wec);
      expect(yaml == "'a:b': 1\n'x#y': 2\n");
   };

   "write_scalar_quotes_string_with_comma"_test = [] {
      const std::string original = "hello, world";
      std::string yaml;
      auto ec = glz::write_yaml(original, yaml);
      expect(!ec);
      expect(yaml == "'hello, world'");

      std::string parsed{};
      ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed == original);
   };

   "write_scalar_quotes_string_with_only_comma"_test = [] {
      const std::string original = "a,b,c";
      std::string yaml;
      auto ec = glz::write_yaml(original, yaml);
      expect(!ec);
      expect(yaml == "'a,b,c'");

      std::string parsed{};
      ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed == original);
   };

   "write_map_keys_with_comma_are_quoted"_test = [] {
      std::map<std::string, int> value{{"a,b", 1}};
      std::string yaml{};
      auto ec = glz::write_yaml(value, yaml);
      expect(!ec);
      expect(yaml == "'a,b': 1\n");
   };

   "write_struct_with_comma_in_string_roundtrip"_test = [] {
      simple_struct original{7, 2.5, "one, two, three"};
      std::string yaml;
      auto ec = glz::write_yaml(original, yaml);
      expect(!ec);

      simple_struct parsed{};
      ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed.x == original.x);
      expect(parsed.name == original.name);
   };

   "write_flow_map_with_multiline_scalar_roundtrip"_test = [] {
      const std::map<std::string, std::string> original{
         {"name", "svc"},
         {"script", "echo start\n./run"},
         {"notes", "line1\nline2\n"},
      };

      std::string yaml{};
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::map<std::string, std::string> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };
};

suite yaml_special_values_tests = [] {
   "read_infinity"_test = [] {
      std::string yaml = "x: 0\ny: .inf\nname: inf";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(std::isinf(obj.y));
      expect(obj.y > 0);
   };

   "read_negative_infinity"_test = [] {
      std::string yaml = "x: 0\ny: -.inf\nname: ninf";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(std::isinf(obj.y));
      expect(obj.y < 0);
   };

   "read_nan"_test = [] {
      std::string yaml = "x: 0\ny: .nan\nname: nan";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(std::isnan(obj.y));
   };
};

suite yaml_tuple_tests = [] {
   "write_tuple_flow"_test = [] {
      std::tuple<int, double, std::string> t{42, 3.14, "hello"};
      std::string buffer;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto ec = glz::write<opts>(t, buffer);
      expect(!ec);
      expect(buffer.find("[42") != std::string::npos);
      expect(buffer.find("3.14") != std::string::npos);
      expect(buffer.find("hello") != std::string::npos);
   };

   "write_tuple_block"_test = [] {
      std::tuple<int, double, std::string> t{42, 3.14, "hello"};
      std::string buffer;
      auto ec = glz::write_yaml(t, buffer);
      expect(!ec);
      expect(buffer.find("- 42") != std::string::npos);
      expect(buffer.find("- 3.14") != std::string::npos);
      expect(buffer.find("- hello") != std::string::npos);
   };

   "read_tuple_flow"_test = [] {
      std::string yaml = "[42, 3.14, hello]";
      std::tuple<int, double, std::string> t{};
      auto ec = glz::read_yaml(t, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(std::get<0>(t) == 42);
      expect(std::abs(std::get<1>(t) - 3.14) < 0.001);
      expect(std::get<2>(t) == "hello");
   };

   "read_tuple_block"_test = [] {
      std::string yaml = R"(- 42
- 3.14
- hello)";
      std::tuple<int, double, std::string> t{};
      auto ec = glz::read_yaml(t, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(std::get<0>(t) == 42);
      expect(std::abs(std::get<1>(t) - 3.14) < 0.001);
      expect(std::get<2>(t) == "hello");
   };

   "roundtrip_tuple"_test = [] {
      std::tuple<int, std::string, bool> original{123, "test", true};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::tuple<int, std::string, bool> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(std::get<0>(parsed) == std::get<0>(original));
      expect(std::get<1>(parsed) == std::get<1>(original));
      expect(std::get<2>(parsed) == std::get<2>(original));
   };
};

struct yaml_tuple_member_t
{
   std::tuple<int, std::string> t{1, "x"};
   std::vector<std::tuple<int, int>> v{{1, 2}, {3, 4}};
   std::map<std::string, std::tuple<int, int>> m{{"k", {5, 6}}};
};

struct yaml_meta_array_t
{
   int a{};
   std::string b{};
};

template <>
struct glz::meta<yaml_meta_array_t>
{
   using T = yaml_meta_array_t;
   static constexpr auto value = glz::array(&T::a, &T::b);
};

// Issue #3162: a tuple is a block sequence wherever it appears, laid out as a std::vector is.
suite yaml_tuple_layout_tests = [] {
   "a tuple member, a vector of tuples and a map of tuples"_test = [] {
      const auto yaml = glz::write_yaml(yaml_tuple_member_t{});
      expect(yaml.has_value());
      expect(yaml.value() == R"(t:
  - 1
  - x
v:
  -
    - 1
    - 2
  -
    - 3
    - 4
m:
  k:
    - 5
    - 6
)") << yaml.value();

      yaml_tuple_member_t parsed{};
      parsed.t = {};
      parsed.v.clear();
      parsed.m.clear();
      const auto ec = glz::read_yaml(parsed, yaml.value());
      expect(!ec) << glz::format_error(ec, yaml.value());
      expect(parsed.t == yaml_tuple_member_t{}.t);
      expect(parsed.v == yaml_tuple_member_t{}.v);
      expect(parsed.m == yaml_tuple_member_t{}.m);
   };

   "a tuple nested in a tuple"_test = [] {
      const std::tuple<std::tuple<int, int>, int, std::vector<int>> value{{1, 2}, 3, {4, 5}};
      const auto yaml = glz::write_yaml(value);
      expect(yaml.has_value());
      expect(yaml.value() == "-\n  - 1\n  - 2\n- 3\n-\n  - 4\n  - 5\n") << yaml.value();
      std::remove_const_t<decltype(value)> parsed{};
      const auto ec = glz::read_yaml(parsed, yaml.value());
      expect(!ec) << glz::format_error(ec, yaml.value());
      expect(parsed == value);
   };

   "a tuple holding an object"_test = [] {
      const std::tuple<std::map<std::string, int>, int> value{{{"a", 1}, {"b", 2}}, 3};
      const auto yaml = glz::write_yaml(value);
      expect(yaml.has_value());
      expect(yaml.value() == "-\n  a: 1\n  b: 2\n- 3\n") << yaml.value();
      std::remove_const_t<decltype(value)> parsed{};
      const auto ec = glz::read_yaml(parsed, yaml.value());
      expect(!ec) << glz::format_error(ec, yaml.value());
      expect(parsed == value);
   };

   "glz::tuple and a glz::meta array are laid out the same way"_test = [] {
      const std::map<std::string, yaml_meta_array_t> by_meta{{"k", {7, "y"}}};
      const auto meta_yaml = glz::write_yaml(by_meta);
      expect(meta_yaml.has_value());
      expect(meta_yaml.value() == "k:\n  - 7\n  - y\n") << meta_yaml.value();
      std::map<std::string, yaml_meta_array_t> parsed{};
      const auto ec = glz::read_yaml(parsed, meta_yaml.value());
      expect(!ec) << glz::format_error(ec, meta_yaml.value());
      expect(parsed["k"].a == 7 && parsed["k"].b == "y");

      const std::vector<glz::tuple<int, int>> by_glz{{1, 2}};
      const auto glz_yaml = glz::write_yaml(by_glz);
      expect(glz_yaml.has_value());
      expect(glz_yaml.value() == "-\n  - 1\n  - 2\n") << glz_yaml.value();
   };

   "a tuple holding a struct round trips in compact form"_test = [] {
      const auto yaml = glz::write_yaml(std::tuple<std::map<std::string, int>, int>{{{"a", 1}}, 2});
      expect(yaml.has_value() && yaml.value() == "-\n  a: 1\n- 2\n") << yaml.value_or("");

      struct item_t
      {
         int x{};
         std::string y{};
      };
      const std::tuple<item_t, int> with_struct{{3, "w"}, 4};
      const auto struct_yaml = glz::write_yaml(with_struct);
      expect(struct_yaml.has_value());
      expect(struct_yaml.value() == "- x: 3\n  y: w\n- 4\n") << struct_yaml.value();
      std::tuple<item_t, int> parsed{};
      const auto ec = glz::read_yaml(parsed, struct_yaml.value());
      expect(!ec) << glz::format_error(ec, struct_yaml.value());
      expect(std::get<0>(parsed).x == 3 && std::get<0>(parsed).y == "w" && std::get<1>(parsed) == 4);
   };

   "a block tuple reads comments between items and rejects extra items"_test = [] {
      std::tuple<int, std::string> t{};
      const std::string_view with_comments = "# lead\n- 1 # one\n\n# between\n- two\n";
      auto ec = glz::read_yaml(t, with_comments);
      expect(!ec) << glz::format_error(ec, with_comments);
      expect(t == std::tuple<int, std::string>{1, "two"});

      const std::string_view too_many = "- 1\n- two\n- 3\n";
      ec = glz::read_yaml(t, too_many);
      expect(ec == glz::error_code::exceeded_static_array_size) << glz::format_error(ec, too_many);
   };

   "a tuple respects indent_width"_test = [] {
      const std::map<std::string, std::tuple<int, std::tuple<int, int>>> value{{"k", {1, {2, 3}}}};
      std::string yaml;
      expect(!glz::write<glz::yaml::yaml_opts{.indent_width = 4}>(value, yaml));
      expect(yaml == "k:\n    -   1\n    -\n        -   2\n        -   3\n") << yaml;
   };

   "flow style is unchanged"_test = [] {
      const yaml_tuple_member_t value{};
      std::string yaml;
      expect(!glz::write<glz::yaml::yaml_opts{.flow_style = true}>(value, yaml));
      expect(yaml == R"({t: [1, x], v: [[1, 2], [3, 4]], m: {k: [5, 6]}})") << yaml;
   };
};

suite yaml_pair_tests = [] {
   "write_pair_flow"_test = [] {
      std::pair<std::string, int> p{"answer", 42};
      std::string buffer;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto ec = glz::write<opts>(p, buffer);
      expect(!ec);
      expect(buffer.find("{answer: 42}") != std::string::npos);
   };

   "write_pair_block"_test = [] {
      std::pair<std::string, int> p{"answer", 42};
      std::string buffer;
      auto ec = glz::write_yaml(p, buffer);
      expect(!ec);
      expect(buffer.find("answer: 42") != std::string::npos);
   };

   "read_pair_flow"_test = [] {
      std::string yaml = "{answer: 42}";
      std::pair<std::string, int> p{};
      auto ec = glz::read_yaml(p, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(p.first == "answer");
      expect(p.second == 42);
   };

   "read_pair_block"_test = [] {
      std::string yaml = "answer: 42";
      std::pair<std::string, int> p{};
      auto ec = glz::read_yaml(p, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(p.first == "answer");
      expect(p.second == 42);
   };

   "roundtrip_pair"_test = [] {
      std::pair<std::string, double> original{"pi", 3.14159};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::pair<std::string, double> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      expect(parsed.first == original.first);
      expect(std::abs(parsed.second - original.second) < 0.0001);
   };

   "read_pair_with_nested_value"_test = [] {
      std::string yaml = "{key: [1, 2, 3]}";
      std::pair<std::string, std::vector<int>> p{};
      auto ec = glz::read_yaml(p, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(p.first == "key");
      expect(p.second.size() == 3u);
      expect(p.second[0] == 1);
      expect(p.second[2] == 3);
   };

   "write_vector_of_pairs"_test = [] {
      std::vector<std::pair<std::string, int>> vec{{"one", 1}, {"two", 2}};
      std::string buffer;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto ec = glz::write<opts>(vec, buffer);
      expect(!ec);
      expect(buffer.find("one: 1") != std::string::npos);
      expect(buffer.find("two: 2") != std::string::npos);
   };
};

suite yaml_tag_tests = [] {
   "valid_str_tag"_test = [] {
      std::string yaml = "!!str hello";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello");
   };

   "valid_int_tag"_test = [] {
      std::string yaml = "!!int 42";
      int value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == 42);
   };

   "valid_float_tag"_test = [] {
      std::string yaml = "!!float 3.14";
      double value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(std::abs(value - 3.14) < 0.001);
   };

   "valid_bool_tag"_test = [] {
      std::string yaml = "!!bool true";
      bool value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == true);
   };

   "valid_null_tag"_test = [] {
      std::string yaml = "!!null null";
      std::optional<int> value{42};
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(!value.has_value());
   };

   "valid_seq_tag"_test = [] {
      std::string yaml = "!!seq [1, 2, 3]";
      std::vector<int> value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value.size() == 3u);
      expect(value[0] == 1);
   };

   "valid_map_tag"_test = [] {
      std::string yaml = "!!map {a: 1, b: 2}";
      std::map<std::string, int> value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value["a"] == 1);
      expect(value["b"] == 2);
   };

   "invalid_str_tag_for_int"_test = [] {
      std::string yaml = "!!str 42";
      int value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::syntax_error);
   };

   "invalid_int_tag_for_string"_test = [] {
      std::string yaml = "!!int hello";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::syntax_error);
   };

   "invalid_bool_tag_for_int"_test = [] {
      std::string yaml = "!!bool 42";
      int value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::syntax_error);
   };

   "invalid_seq_tag_for_map"_test = [] {
      std::string yaml = "!!seq {a: 1}";
      std::map<std::string, int> value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::syntax_error);
   };

   "invalid_map_tag_for_seq"_test = [] {
      std::string yaml = "!!map [1, 2, 3]";
      std::vector<int> value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::syntax_error);
   };

   "unknown_custom_tag_ignored"_test = [] {
      std::string yaml = "!mytag value";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "value");
   };

   "unknown_shorthand_tag_ignored"_test = [] {
      std::string yaml = "!!custom value";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "value");
   };

   "malformed_named_tag_error"_test = [] {
      std::string yaml = "!invalid{}tag value";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::syntax_error);
   };

   "malformed_verbatim_tag_error"_test = [] {
      std::string yaml = "!<tag:yaml.org,2002:str value";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::syntax_error);
   };

   "malformed_empty_shorthand_tag_error"_test = [] {
      std::string yaml = "!! value";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::syntax_error);
   };

   "verbatim_tag_str"_test = [] {
      std::string yaml = "!<tag:yaml.org,2002:str> hello";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello");
   };

   "int_tag_valid_for_float"_test = [] {
      // !!int is valid for float types (widening conversion)
      std::string yaml = "!!int 42";
      double value{};
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == 42.0);
   };

   "map_with_str_tagged_values"_test = [] {
      // Map of string to string - only !!str tags are valid for values
      std::string yaml = R"({name: !!str Alice, city: !!str Boston})";
      std::map<std::string, std::string> obj;
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj["name"] == "Alice");
      expect(obj["city"] == "Boston");
   };

   "map_with_int_tagged_values"_test = [] {
      // Map of string to int - !!int tags are valid for values
      std::string yaml = R"({count: !!int 100, size: !!int 50})";
      std::map<std::string, int> obj;
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj["count"] == 100);
      expect(obj["size"] == 50);
   };

   // ============================================================
   // Comprehensive String Parsing Tests
   // ============================================================

   // Double-quoted string escape tests
   "dq_escape_newline"_test = [] {
      std::string yaml = R"("hello\nworld")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\nworld");
   };

   "dq_escape_tab"_test = [] {
      std::string yaml = R"("hello\tworld")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\tworld");
   };

   "dq_escape_carriage_return"_test = [] {
      std::string yaml = R"("hello\rworld")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\rworld");
   };

   "dq_escape_backslash"_test = [] {
      std::string yaml = R"("hello\\world")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\\world");
   };

   "dq_escape_quote"_test = [] {
      std::string yaml = R"("hello\"world")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\"world");
   };

   "dq_escape_null"_test = [] {
      std::string yaml = R"("hello\0world")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == std::string("hello\0world", 11));
   };

   "dq_escape_bell"_test = [] {
      std::string yaml = R"("hello\aworld")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\aworld");
   };

   "dq_escape_backspace"_test = [] {
      std::string yaml = R"("hello\bworld")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\bworld");
   };

   "dq_escape_escape"_test = [] {
      std::string yaml = R"("hello\eworld")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\x1Bworld"); // ESC = 0x1B
   };

   "dq_escape_formfeed"_test = [] {
      std::string yaml = R"("hello\fworld")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\fworld");
   };

   "dq_escape_vtab"_test = [] {
      std::string yaml = R"("hello\vworld")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\vworld");
   };

   "dq_escape_slash"_test = [] {
      std::string yaml = R"("hello\/world")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello/world");
   };

   "dq_escape_space"_test = [] {
      std::string yaml = R"("hello\ world")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello world");
   };

   // Hex escape \xXX
   "dq_escape_hex_41"_test = [] {
      std::string yaml = R"("\x41")"; // 'A'
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "A");
   };

   "dq_escape_hex_00"_test = [] {
      std::string yaml = R"("a\x00z")"; // null in middle
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      // Build expected string carefully to avoid C++ hex escape ambiguity
      std::string expected = "a";
      expected.push_back('\0');
      expected.push_back('z');
      expect(value == expected);
   };

   "dq_escape_hex_ff"_test = [] {
      std::string yaml = R"("\xff")"; // 0xFF
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "\xc3\xbf");
   };

   "dq_escape_hex_lowercase"_test = [] {
      std::string yaml = R"("\x4a")"; // 'J'
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "J");
   };

   // Unicode escape \uXXXX
   "dq_escape_unicode_ascii"_test = [] {
      std::string yaml = R"("\u0041")"; // 'A'
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "A");
   };

   "dq_escape_unicode_2byte"_test = [] {
      std::string yaml = R"("\u00e9")"; // 'é' (U+00E9)
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "\xc3\xa9"); // UTF-8 encoding of é
   };

   "dq_escape_unicode_3byte"_test = [] {
      std::string yaml = R"("\u4e2d")"; // '中' (U+4E2D)
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "\xe4\xb8\xad"); // UTF-8 encoding
   };

   "dq_escape_unicode_euro"_test = [] {
      std::string yaml = R"("\u20ac")"; // '€' (U+20AC)
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "\xe2\x82\xac"); // UTF-8 encoding
   };

   // Unicode escape \UXXXXXXXX (8 hex digits)
   "dq_escape_unicode8_ascii"_test = [] {
      std::string yaml = R"("\U00000041")"; // 'A'
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "A");
   };

   "dq_escape_unicode8_emoji"_test = [] {
      std::string yaml = R"("\U0001F600")"; // 😀 (U+1F600)
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "\xf0\x9f\x98\x80"); // UTF-8 encoding
   };

   "dq_escape_unicode8_musical"_test = [] {
      std::string yaml = R"("\U0001D11E")"; // 𝄞 (U+1D11E) musical G clef
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "\xf0\x9d\x84\x9e"); // UTF-8 encoding
   };

   // YAML-specific escapes
   "dq_escape_next_line"_test = [] {
      std::string yaml = R"("hello\Nworld")"; // \N = U+0085 (Next Line)
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\xc2\x85world"); // UTF-8 encoding of U+0085
   };

   "dq_escape_nbsp"_test = [] {
      std::string yaml = R"("hello\_world")"; // \_ = U+00A0 (NBSP)
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\xc2\xa0world"); // UTF-8 encoding of U+00A0
   };

   "dq_escape_line_separator"_test = [] {
      std::string yaml = R"("hello\Lworld")"; // \L = U+2028 (Line Separator)
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\xe2\x80\xa8world"); // UTF-8 encoding of U+2028
   };

   "dq_escape_para_separator"_test = [] {
      std::string yaml = R"("hello\Pworld")"; // \P = U+2029 (Paragraph Separator)
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\xe2\x80\xa9world"); // UTF-8 encoding of U+2029
   };

   // Multiple escapes in one string
   "dq_multiple_escapes"_test = [] {
      std::string yaml = R"("line1\nline2\ttabbed\\backslash")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "line1\nline2\ttabbed\\backslash");
   };

   "dq_mixed_escapes"_test = [] {
      std::string yaml = R"("\x48\u0065llo\n\U00000057orld")"; // "Hello\nWorld"
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "Hello\nWorld");
   };

   // Edge cases
   "dq_empty_string"_test = [] {
      std::string yaml = R"("")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "");
   };

   "dq_only_escapes"_test = [] {
      std::string yaml = R"("\n\t\r")";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "\n\t\r");
   };

   "dq_consecutive_backslashes"_test = [] {
      std::string yaml = R"("\\\\")"; // four backslashes in YAML = two in result
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "\\\\");
   };

   "dq_long_string"_test = [] {
      std::string yaml = "\"" + std::string(1000, 'a') + "\"";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == std::string(1000, 'a'));
   };

   "dq_long_string_with_escapes"_test = [] {
      std::string input;
      for (int i = 0; i < 100; ++i) {
         input += "text\\n";
      }
      std::string yaml = "\"" + input + "\"";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      std::string expected;
      for (int i = 0; i < 100; ++i) {
         expected += "text\n";
      }
      expect(value == expected);
   };

   // Single-quoted string tests
   "sq_basic"_test = [] {
      std::string yaml = "'hello world'";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello world");
   };

   "sq_empty"_test = [] {
      std::string yaml = "''";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "");
   };

   "sq_escaped_quote"_test = [] {
      std::string yaml = "'it''s'"; // '' = single quote
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "it's");
   };

   "sq_multiple_escaped_quotes"_test = [] {
      std::string yaml = "'a''b''c'"; // a'b'c
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "a'b'c");
   };

   "sq_no_escape_processing"_test = [] {
      std::string yaml = R"('hello\nworld')"; // \n should NOT be escaped
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello\\nworld"); // literal backslash-n
   };

   "sq_backslash_preserved"_test = [] {
      std::string yaml = R"('C:\path\to\file')";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "C:\\path\\to\\file");
   };

   "sq_long_string"_test = [] {
      std::string yaml = "'" + std::string(1000, 'b') + "'";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == std::string(1000, 'b'));
   };

   // Plain scalar tests (unquoted)
   "plain_simple"_test = [] {
      std::string yaml = "hello";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello");
   };

   "plain_with_spaces"_test = [] {
      std::string yaml = "hello world";
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value == "hello world");
   };

   // Error cases
   "dq_invalid_hex_escape"_test = [] {
      std::string yaml = R"("\xGG")"; // invalid hex
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
   };

   "dq_incomplete_hex_escape"_test = [] {
      std::string yaml = R"("\x4")"; // only 1 hex digit
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
   };

   "dq_invalid_unicode_escape"_test = [] {
      std::string yaml = R"("\uGGGG")"; // invalid hex
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
   };

   "dq_incomplete_unicode_escape"_test = [] {
      std::string yaml = R"("\u004")"; // only 3 hex digits
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
   };

   "dq_incomplete_unicode8_escape"_test = [] {
      std::string yaml = R"("\U0001F60")"; // only 7 hex digits
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
   };

   "dq_reject_lone_high_surrogate_u"_test = [] {
      std::string yaml = R"("\uD800")"; // lone high surrogate, not a scalar value
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
   };

   "dq_reject_lone_low_surrogate_u"_test = [] {
      std::string yaml = R"("\uDC00")"; // lone low surrogate
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
   };

   "dq_reject_surrogate_unicode8"_test = [] {
      std::string yaml = R"("\U0000D800")"; // surrogate via 8-digit escape
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
   };

   "dq_unterminated"_test = [] {
      std::string yaml = R"("hello)"; // no closing quote
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
   };

   "sq_unterminated"_test = [] {
      std::string yaml = "'hello"; // no closing quote
      std::string value;
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
   };

   // Strings in object context
   "obj_dq_string_with_escapes"_test = [] {
      std::string yaml = R"(name: "hello\nworld")";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name == "hello\nworld");
   };

   "obj_sq_string_with_quote"_test = [] {
      std::string yaml = "name: 'it''s working'";
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.name == "it's working");
   };

   // Flow sequence with quoted strings
   "flow_seq_dq_strings"_test = [] {
      std::string yaml = R"(["a\nb", "c\td"])";
      std::vector<std::string> value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value.size() == 2);
      expect(value[0] == "a\nb");
      expect(value[1] == "c\td");
   };

   "flow_seq_sq_strings"_test = [] {
      std::string yaml = "['it''s', 'won''t']";
      std::vector<std::string> value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value.size() == 2);
      expect(value[0] == "it's");
      expect(value[1] == "won't");
   };

   // Flow map with quoted strings
   "flow_map_dq_strings"_test = [] {
      std::string yaml = R"({"key\n1": "val\t1"})";
      std::map<std::string, std::string> value;
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(value["key\n1"] == "val\t1");
   };
};

// ============================================================
// Container Type Tests
// ============================================================

suite yaml_container_tests = [] {
   "deque_roundtrip"_test = [] {
      std::deque<int> original{1, 2, 3, 4, 5};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::deque<int> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "deque_double_roundtrip"_test = [] {
      std::deque<double> original{1.5, 2.7, 3.14, 4.0, 5.555};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::deque<double> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == original.size());
      for (size_t i = 0; i < original.size(); ++i) {
         expect(std::abs(parsed[i] - original[i]) < 0.0001);
      }
   };

   "list_roundtrip"_test = [] {
      std::list<int> original{10, 20, 30, 40, 50};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::list<int> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "forward_list_write"_test = [] {
      std::forward_list<int> original{5, 4, 3, 2, 1};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      // forward_list reading not supported, just verify write works
      expect(yaml.find("5") != std::string::npos);
   };

   "set_roundtrip"_test = [] {
      std::set<int> original{5, 3, 1, 4, 2};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::set<int> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "unordered_set_roundtrip"_test = [] {
      std::unordered_set<int> original{10, 20, 30, 40, 50};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::unordered_set<int> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "set_string_roundtrip"_test = [] {
      std::set<std::string> original{"apple", "banana", "cherry"};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::set<std::string> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "set_block_sequence"_test = [] {
      std::string yaml = R"(- 5
- 3
- 1
- 4
- 2
)";
      std::set<int> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == std::set<int>{1, 2, 3, 4, 5});
   };

   "set_string_block_sequence"_test = [] {
      std::string yaml = R"(- apple
- banana
- cherry
)";
      std::set<std::string> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == std::set<std::string>{"apple", "banana", "cherry"});
   };

   "set_block_sequence_in_struct"_test = [] {
      std::string yaml = R"(items:
  - s1
  - s2
  - s3
)";
      set_string_struct parsed{};
      auto rec = glz::read_yaml<glz::opts{.error_on_unknown_keys = false}>(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.items == std::set<std::string>{"s1", "s2", "s3"});
   };

   "vector_of_vectors_flow"_test = [] {
      std::vector<std::vector<int>> original{{1, 2, 3}, {4, 5}, {6, 7, 8, 9}};
      std::string yaml;
      // Use flow style for nested sequences to ensure parsability
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::vector<std::vector<int>> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "vector_of_strings"_test = [] {
      std::vector<std::string> original{"hello", "world", "test"};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::vector<std::string> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "empty_vector"_test = [] {
      std::vector<int> original{};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      // Empty sequence writes as [] in flow style
      expect(yaml == "[]" || yaml == "");
   };

   "empty_map"_test = [] {
      std::map<std::string, int> original{};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      // Empty map writes as {} in flow style
      expect(yaml == "{}" || yaml == "");
   };
};

// ============================================================
// Sequence overwrite semantics (GitHub issue #2694)
// Reading a YAML sequence into a pre-populated container must OVERWRITE the
// existing contents (matching the JSON parser), not append to them.
// ============================================================

struct overwrite_struct
{
   std::vector<int> a = std::vector{3, 2, 4};
   int b = 4;
};

struct yaml_append_arrays_opts : glz::opts
{
   bool append_arrays = true;
};

// Move-constructible but NOT move-assignable, with settable members. Used to
// guard against a regression where inserting into a map of such a type via
// insert_or_assign would fail to compile (it must fall back to emplace).
struct non_assignable_value
{
   int a{};
   int b{};
   non_assignable_value() = default;
   non_assignable_value(const non_assignable_value&) = default;
   non_assignable_value(non_assignable_value&&) = default;
   non_assignable_value& operator=(const non_assignable_value&) = delete;
   non_assignable_value& operator=(non_assignable_value&&) = delete;
};

template <>
struct glz::meta<non_assignable_value>
{
   using T = non_assignable_value;
   static constexpr auto value = object("a", &T::a, "b", &T::b);
};

suite yaml_overwrite_semantics_tests = [] {
   // Exact reproduction from issue #2694: block sequence into a defaulted member.
   "issue_2694_block_sequence_member"_test = [] {
      overwrite_struct data{};
      const std::string yaml = "a:\n  - 3\n  - 4\nb: 2";
      auto ec = glz::read_yaml(data, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(data.a == std::vector{3, 4}); // previously appended to {3,2,4}
      expect(data.b == 2);
   };

   "flow_sequence_grows"_test = [] {
      std::vector<int> v{7};
      const std::string yaml = "[1, 2, 3, 4]";
      auto ec = glz::read_yaml(v, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(v == std::vector{1, 2, 3, 4});
   };

   "flow_sequence_shrinks"_test = [] {
      std::vector<int> v{9, 9, 9, 9, 9};
      const std::string yaml = "[1, 2]";
      auto ec = glz::read_yaml(v, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(v == std::vector{1, 2});
   };

   "block_sequence_shrinks"_test = [] {
      std::vector<int> v{9, 9, 9, 9, 9};
      const std::string yaml = "- 1\n- 2\n";
      auto ec = glz::read_yaml(v, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(v == std::vector{1, 2});
   };

   "empty_flow_sequence_clears"_test = [] {
      std::vector<int> v{1, 2, 3};
      const std::string yaml = "[]";
      auto ec = glz::read_yaml(v, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(v.empty());
   };

   "same_size_replaces_not_merges"_test = [] {
      std::vector<int> v{5, 6, 7};
      const std::string yaml = "[1, 2, 3]";
      auto ec = glz::read_yaml(v, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(v == std::vector{1, 2, 3});
   };

   "consecutive_reads_into_same_variable"_test = [] {
      std::vector<int> v;
      auto ec1 = glz::read_yaml(v, std::string{"[1, 2, 3]"});
      expect(!ec1);
      expect(v == std::vector{1, 2, 3});
      auto ec2 = glz::read_yaml(v, std::string{"[4, 5]"});
      expect(!ec2);
      expect(v == std::vector{4, 5}); // not {1, 2, 3, 4, 5}
   };

   "deque_overwrites"_test = [] {
      std::deque<int> d{9, 9, 9};
      auto ec = glz::read_yaml(d, std::string{"[1, 2]"});
      expect(!ec);
      expect(d == std::deque<int>{1, 2});
   };

   "list_overwrites"_test = [] {
      std::list<int> l{9, 9, 9};
      auto ec = glz::read_yaml(l, std::string{"- 1\n- 2\n"});
      expect(!ec);
      expect(l == std::list<int>{1, 2});
   };

   "set_block_overwrites"_test = [] {
      std::set<int> s{100, 200};
      auto ec = glz::read_yaml(s, std::string{"- 1\n- 2\n- 3\n"});
      expect(!ec);
      expect(s == std::set<int>{1, 2, 3}); // old members gone
   };

   "set_flow_overwrites"_test = [] {
      std::set<int> s{100, 200};
      auto ec = glz::read_yaml(s, std::string{"[1, 2, 3]"});
      expect(!ec);
      expect(s == std::set<int>{1, 2, 3});
   };

   "unordered_set_overwrites"_test = [] {
      std::unordered_set<int> s{100, 200};
      auto ec = glz::read_yaml(s, std::string{"[1, 2, 3]"});
      expect(!ec);
      expect(s == std::unordered_set<int>{1, 2, 3});
   };

   "nested_vectors_overwrite"_test = [] {
      // Outer shrinks and each reused inner element is cleared, not appended into.
      std::vector<std::vector<int>> v{{9, 9, 9}, {8, 8}};
      auto ec = glz::read_yaml(v, std::string{"[[1, 2], [3]]"});
      expect(!ec);
      expect(v == std::vector<std::vector<int>>{{1, 2}, {3}});
   };

   "struct_member_reuse_across_reads"_test = [] {
      overwrite_struct data{};
      data.a = {9, 9, 9, 9};
      const std::string yaml = "a: [1, 2]\nb: 5";
      auto ec = glz::read_yaml(data, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(data.a == std::vector{1, 2});
      expect(data.b == 5);
   };

   // std::array is fixed-size: overwritten in place, never cleared/resized.
   "fixed_array_overwrites_in_place"_test = [] {
      std::array<int, 3> arr{9, 9, 9};
      auto ec = glz::read_yaml(arr, std::string{"[1, 2, 3]"});
      expect(!ec);
      expect(arr == std::array<int, 3>{1, 2, 3});
   };

   // Opting into append_arrays keeps the pre-existing contents (matches JSON).
   "append_arrays_option_still_appends"_test = [] {
      std::vector<int> v{1, 2, 3};
      constexpr yaml_append_arrays_opts opts{{.format = glz::YAML}};
      auto ec = glz::read<opts>(v, std::string{"[4, 5, 6]"});
      expect(!ec);
      expect(v == std::vector{1, 2, 3, 4, 5, 6});
   };

   // ---- Maps/objects: overwrite an existing key's value, keep other keys ----
   // (matches JSON's value[key] merge; a full clear would wrongly drop key "b")

   "map_block_overwrites_existing_key"_test = [] {
      std::map<std::string, std::vector<int>> m{{"a", {7, 8, 9}}};
      const std::string yaml = "a:\n  - 1\n  - 2\n";
      auto ec = glz::read_yaml(m, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(m["a"] == std::vector{1, 2}); // overwritten, not appended
      expect(m.size() == 1u);
   };

   "map_flow_overwrites_and_keeps_other_keys"_test = [] {
      std::map<std::string, int> m{{"a", 1}, {"b", 2}};
      const std::string yaml = "{a: 9}";
      auto ec = glz::read_yaml(m, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(m["a"] == 9); // overwritten
      expect(m["b"] == 2); // untouched
      expect(m.size() == 2u);
   };

   "map_block_overwrites_adds_and_keeps"_test = [] {
      std::map<std::string, int> m{{"a", 1}, {"b", 2}};
      const std::string yaml = "a: 100\nc: 3";
      auto ec = glz::read_yaml(m, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(m["a"] == 100); // overwritten
      expect(m["b"] == 2); // kept
      expect(m["c"] == 3); // added
      expect(m.size() == 3u);
   };

   "unordered_map_overwrites"_test = [] {
      std::unordered_map<std::string, int> m{{"a", 1}};
      auto ec = glz::read_yaml(m, std::string{"a: 42\nb: 7"});
      expect(!ec);
      expect(m["a"] == 42);
      expect(m["b"] == 7);
   };

   "map_consecutive_reads_merge_and_overwrite"_test = [] {
      std::map<std::string, int> m;
      expect(!glz::read_yaml(m, std::string{"a: 1\nb: 2"}));
      expect(!glz::read_yaml(m, std::string{"a: 9"}));
      expect(m["a"] == 9); // overwritten on second read
      expect(m["b"] == 2); // kept from first read
   };

   // A duplicate key within a single document keeps its FIRST value. YAML
   // mappings disallow duplicate keys; glaze resolves them first-wins (see the
   // conformance suite, e.g. X38W), which differs from JSON's last-wins.
   "map_duplicate_key_first_wins"_test = [] {
      std::map<std::string, int> m;
      auto ec = glz::read_yaml(m, std::string{"a: 1\na: 2"});
      expect(!ec);
      expect(m["a"] == 1);
   };

   // A pre-existing key (from before the read) is still overwritten even though
   // in-document duplicates are first-wins: the first document occurrence wins
   // over the prior value, later duplicates are ignored.
   "map_preexisting_overwritten_but_indoc_first_wins"_test = [] {
      std::map<std::string, int> m{{"a", 100}};
      auto ec = glz::read_yaml(m, std::string{"a: 1\na: 2"});
      expect(!ec);
      expect(m["a"] == 1); // 100 overwritten by first doc value, second ignored
   };

   // glz::generic object entries overwrite too (routes through the map handler).
   "generic_object_overwrites"_test = [] {
      glz::generic j;
      expect(!glz::read_yaml(j, std::string{"a:\n  - 1\n  - 2\n  - 3\nb: 5"}));
      expect(!glz::read_yaml(j, std::string{"a:\n  - 9\nb: 6"}));
      expect(j.is_object());
      if (j.is_object()) {
         auto& obj = j.get_object();
         expect(obj["a"].is_array());
         if (obj["a"].is_array()) expect(obj["a"].get_array().size() == 1u);
         expect(obj["b"].get<double>() == 6.0);
      }
   };

   // A move-constructible but non-assignable mapped_type must still compile and
   // read: the insert_or_assign path is guarded on assignability and falls back
   // to emplace for such types (which then keep the prior emplace behavior).
   "map_of_non_assignable_value_reads"_test = [] {
      std::map<std::string, non_assignable_value> m;
      const std::string yaml = "w1:\n  a: 1\n  b: 2\n";
      auto ec = glz::read_yaml(m, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(m.at("w1").a == 1);
      expect(m.at("w1").b == 2);
   };
};

// ============================================================
// Growable containers without resize() (GitHub issue #2991)
// A fixed-capacity vector grows through emplace_back but has no resize(), so it
// is emplace_backable but not resizable. Block sequences must append to it like
// flow sequences do, instead of treating it as a fixed-size std::array.
// ============================================================

template <class T, size_t N>
class emplace_only_vector
{
  public:
   using value_type = T;
   using reference = T&;
   using const_reference = const T&;
   using size_type = size_t;
   using iterator = T*;
   using const_iterator = const T*;

   T* begin() { return items.data(); }
   T* end() { return items.data() + count; }
   const T* begin() const { return items.data(); }
   const T* end() const { return items.data() + count; }
   size_t size() const { return count; }
   bool empty() const { return count == 0; }
   void clear() { count = 0; }

   template <class... Args>
   T& emplace_back(Args&&... args)
   {
      items[count] = T(std::forward<Args>(args)...);
      return items[count++];
   }

  private:
   std::array<T, N> items{};
   size_t count{};
};

template <class T, size_t N>
std::vector<T> to_vector(const emplace_only_vector<T, N>& c)
{
   return {c.begin(), c.end()};
}

struct emplace_only_holder
{
   emplace_only_vector<std::string, 4> sources{};
};

struct emplace_only_entry
{
   uint64_t id{};
   std::string name{};
   emplace_only_vector<std::string, 4> sources{};
};

struct emplace_only_document
{
   int version{};
   std::vector<emplace_only_entry> objects{};
};

suite yaml_emplace_only_container_tests = [] {
   using strings = std::vector<std::string>;

   "emplace_only_container_top_level_block_sequence"_test = [] {
      emplace_only_vector<std::string, 4> c{};
      const std::string yaml = "- ax\n- az\n";
      auto ec = glz::read_yaml(c, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(to_vector(c) == strings{"ax", "az"});
   };

   "emplace_only_container_block_sequence_member"_test = [] {
      emplace_only_holder h{};
      const std::string yaml = "sources:\n  - ax\n  - az\n";
      auto ec = glz::read_yaml(h, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(to_vector(h.sources) == strings{"ax", "az"});
   };

   "emplace_only_container_flow_sequence_member"_test = [] {
      emplace_only_holder h{};
      const std::string yaml = "sources: [ax, az]\n";
      auto ec = glz::read_yaml(h, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(to_vector(h.sources) == strings{"ax", "az"});
   };

   "emplace_only_container_block_sequence_overwrites"_test = [] {
      emplace_only_vector<std::string, 4> c{};
      c.emplace_back("old");
      const std::string yaml = "- ax\n- az\n";
      auto ec = glz::read_yaml(c, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(to_vector(c) == strings{"ax", "az"});
   };

   // Layout from issue #2991: the container is a member of a struct inside a block sequence.
   "emplace_only_container_in_sequence_of_structs"_test = [] {
      emplace_only_document doc{};
      const std::string yaml = R"(version: 1
objects:
  -
    id: 1
    name: "one"
    sources:
      - "ax"
      - "az"
  - id: 2
    name: "two"
    sources: ["bx"]
)";
      auto ec = glz::read_yaml(doc, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(doc.version == 1);
      expect(doc.objects.size() == 2u);
      if (doc.objects.size() == 2u) {
         expect(doc.objects[0].id == 1u);
         expect(doc.objects[0].name == "one");
         expect(to_vector(doc.objects[0].sources) == strings{"ax", "az"});
         expect(doc.objects[1].id == 2u);
         expect(to_vector(doc.objects[1].sources) == strings{"bx"});
      }
   };
};

// ============================================================
// Sequences longer than a fixed-size std::array (GitHub issue #2991)
// Extra items are an error (exceeded_static_array_size), as in JSON and TOML,
// for block and flow sequences alike. Previously flow sequences dropped them
// silently and block sequences stopped early, so the leftover items surfaced as
// an unrelated error in the enclosing value.
// ============================================================

struct fixed_array_holder
{
   std::array<std::string, 2> sources{};
   int after{};
};

struct fixed_array_entry
{
   uint64_t id{};
   std::array<std::string, 2> sources{};
};

struct fixed_array_document
{
   std::vector<fixed_array_entry> objects{};
   std::array<std::string, 2> names{};
};

suite yaml_fixed_array_overflow_tests = [] {
   using pair_t = std::array<std::string, 2>;

   "fixed_array_top_level_block_overflow"_test = [] {
      std::array<int, 2> arr{};
      const std::string yaml = "- 1\n- 2\n- 3\n";
      auto ec = glz::read_yaml(arr, yaml);
      expect(ec.ec == glz::error_code::exceeded_static_array_size) << glz::format_error(ec, yaml);
   };

   "fixed_array_top_level_flow_overflow"_test = [] {
      std::array<int, 2> arr{};
      const std::string yaml = "[1, 2, 3]";
      auto ec = glz::read_yaml(arr, yaml);
      expect(ec.ec == glz::error_code::exceeded_static_array_size) << glz::format_error(ec, yaml);
   };

   // A quoted "]" in the overflow must not be mistaken for the closing bracket.
   "fixed_array_flow_overflow_with_quoted_bracket"_test = [] {
      fixed_array_holder h{};
      const std::string yaml = "sources: [a, b, \"]\"]\nafter: 7\n";
      auto ec = glz::read_yaml(h, yaml);
      expect(ec.ec == glz::error_code::exceeded_static_array_size) << glz::format_error(ec, yaml);
   };

   "fixed_array_exactly_full_block"_test = [] {
      std::array<int, 2> arr{};
      const std::string yaml = "- 1\n- 2\n";
      auto ec = glz::read_yaml(arr, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(arr == std::array<int, 2>{1, 2});
   };

   "fixed_array_exactly_full_flow_trailing_comma"_test = [] {
      std::array<int, 2> arr{};
      const std::string yaml = "[1, 2,]";
      auto ec = glz::read_yaml(arr, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(arr == std::array<int, 2>{1, 2});
   };

   // Fewer items than slots is not an error; the remaining slots keep their values.
   "fixed_array_block_underfill_keeps_tail"_test = [] {
      std::array<int, 3> arr{9, 9, 9};
      const std::string yaml = "- 1\n";
      auto ec = glz::read_yaml(arr, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(arr == std::array<int, 3>{1, 9, 9});
   };

   // A full block sequence must still hand the following key back to the enclosing mapping.
   "fixed_array_full_block_member_then_sibling"_test = [] {
      fixed_array_holder h{};
      const std::string yaml = "sources:\n  - a\n  - b\n\n# trailing comment\nafter: 7\n";
      auto ec = glz::read_yaml(h, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(h.sources == pair_t{"a", "b"});
      expect(h.after == 7);
   };

   "fixed_array_block_member_overflow"_test = [] {
      fixed_array_holder h{};
      const std::string yaml = "sources:\n  - a\n  - b\n  - c\nafter: 7\n";
      auto ec = glz::read_yaml(h, yaml);
      expect(ec.ec == glz::error_code::exceeded_static_array_size) << glz::format_error(ec, yaml);
   };

   "fixed_array_flow_member_overflow"_test = [] {
      fixed_array_holder h{};
      const std::string yaml = "sources: [a, b, c]\nafter: 7\n";
      auto ec = glz::read_yaml(h, yaml);
      expect(ec.ec == glz::error_code::exceeded_static_array_size) << glz::format_error(ec, yaml);
   };

   // Layouts from the follow-up report on issue #2991.
   "fixed_array_overflow_in_sequence_of_structs"_test = [] {
      fixed_array_document doc{};
      const std::string yaml =
         "objects:\n  -\n    id: 1\n    sources:\n      - ax\n      - az\n      - ay\nnames: [x, y]\n";
      auto ec = glz::read_yaml(doc, yaml);
      expect(ec.ec == glz::error_code::exceeded_static_array_size) << glz::format_error(ec, yaml);
   };

   // Previously reported as missing_key for the key that follows the overflowing sequence.
   "fixed_array_block_overflow_reports_overflow_not_missing_key"_test = [] {
      fixed_array_document doc{};
      constexpr glz::yaml::yaml_opts opts{.error_on_missing_keys = true};
      const std::string yaml = "names:\n  - x\n  - y\n  - z\nobjects:\n  - id: 1\n    sources: [ax]\n";
      auto ec = glz::read_yaml<opts>(doc, yaml);
      expect(ec.ec == glz::error_code::exceeded_static_array_size) << glz::format_error(ec, yaml);
   };

   "fixed_array_full_in_sequence_of_structs"_test = [] {
      fixed_array_document doc{};
      const std::string yaml =
         "objects:\n  -\n    id: 1\n    sources:\n      - ax\n      - az\n  - id: 2\n    sources: [bx, by]\nnames:\n  "
         "- x\n  - y\n";
      auto ec = glz::read_yaml(doc, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(doc.objects.size() == 2u);
      if (doc.objects.size() == 2u) {
         expect(doc.objects[0].id == 1u);
         expect(doc.objects[0].sources == pair_t{"ax", "az"});
         expect(doc.objects[1].id == 2u);
         expect(doc.objects[1].sources == pair_t{"bx", "by"});
      }
      expect(doc.names == pair_t{"x", "y"});
   };
};

// ============================================================
// Map with Various Key Types
// ============================================================

suite yaml_map_key_tests = [] {
   "map_int_keys_roundtrip"_test = [] {
      std::map<int, std::string> original{{1, "one"}, {2, "two"}, {3, "three"}};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::map<int, std::string> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "map_int_int_roundtrip"_test = [] {
      std::map<int, int> original{{1, 100}, {2, 200}, {3, 300}};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::map<int, int> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "unordered_map_string_int"_test = [] {
      std::unordered_map<std::string, int> original{{"alpha", 1}, {"beta", 2}, {"gamma", 3}};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::unordered_map<std::string, int> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "unordered_map_int_double"_test = [] {
      std::unordered_map<int, double> original{{1, 1.1}, {2, 2.2}, {3, 3.3}};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::unordered_map<int, double> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == original.size());
      for (const auto& [k, v] : original) {
         expect(std::abs(parsed[k] - v) < 0.0001);
      }
   };

   "map_nested_value_flow"_test = [] {
      std::map<std::string, std::vector<int>> original{{"nums", {1, 2, 3}}, {"more", {4, 5}}};
      std::string yaml;
      // Use flow style for nested structures
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::map<std::string, std::vector<int>> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };
};

// ============================================================
// Nullable Type Tests
// ============================================================

suite yaml_nullable_tests = [] {
   "shared_ptr_write"_test = [] {
      auto original = std::make_shared<int>(42);
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml.find("42") != std::string::npos);
   };

   "shared_ptr_null_write"_test = [] {
      std::shared_ptr<int> original;
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml.find("null") != std::string::npos);
   };

   "unique_ptr_write"_test = [] {
      auto original = std::make_unique<double>(3.14);
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml.find("3.14") != std::string::npos);
   };

   "unique_ptr_null_write"_test = [] {
      std::unique_ptr<std::string> original;
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml.find("null") != std::string::npos);
   };

   "optional_nested_struct"_test = [] {
      std::optional<simple_struct> original{simple_struct{10, 2.5, "nested"}};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::optional<simple_struct> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.has_value());
      expect(parsed->x == 10);
      expect(std::abs(parsed->y - 2.5) < 0.001);
      expect(parsed->name == "nested");
   };

   "shared_ptr_struct_write"_test = [] {
      auto original = std::make_shared<simple_struct>(simple_struct{5, 1.5, "ptr"});
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml.find("x:") != std::string::npos);
      expect(yaml.find("5") != std::string::npos);
   };

   "shared_ptr_read_scalar"_test = [] {
      std::shared_ptr<int> value;
      const std::string yaml = "42";
      auto rec = glz::read_yaml(value, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(value != nullptr);
      expect(*value == 42);
   };

   "shared_ptr_read_null"_test = [] {
      std::shared_ptr<int> value = std::make_shared<int>(7);
      const std::string yaml = "null";
      auto rec = glz::read_yaml(value, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(value == nullptr);
   };

   "unique_ptr_read_scalar"_test = [] {
      std::unique_ptr<double> value;
      const std::string yaml = "3.14";
      auto rec = glz::read_yaml(value, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(value != nullptr);
      expect(std::abs(*value - 3.14) < 0.0001);
   };

   "unique_ptr_read_null"_test = [] {
      std::unique_ptr<std::string> value = std::make_unique<std::string>("seed");
      const std::string yaml = "null";
      auto rec = glz::read_yaml(value, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(value == nullptr);
   };

   "shared_ptr_struct_roundtrip"_test = [] {
      auto original = std::make_shared<simple_struct>(simple_struct{5, 1.5, "ptr"});
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::shared_ptr<simple_struct> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed != nullptr);
      expect(parsed->x == 5);
      expect(std::abs(parsed->y - 1.5) < 0.001);
      expect(parsed->name == "ptr");
   };

   "unique_ptr_struct_roundtrip"_test = [] {
      auto original = std::make_unique<simple_struct>(simple_struct{9, 4.5, "uniq"});
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::unique_ptr<simple_struct> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed != nullptr);
      expect(parsed->x == 9);
      expect(std::abs(parsed->y - 4.5) < 0.001);
      expect(parsed->name == "uniq");
   };

   "unique_ptr_read_overwrites_existing"_test = [] {
      std::unique_ptr<int> value = std::make_unique<int>(99);
      const std::string yaml = "7";
      auto rec = glz::read_yaml(value, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(value != nullptr);
      expect(*value == 7);
   };
};

// ============================================================
// Array Type Tests
// ============================================================

suite yaml_array_tests = [] {
   "std_array_int_roundtrip"_test = [] {
      std::array<int, 5> original{1, 2, 3, 4, 5};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::array<int, 5> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "std_array_double_roundtrip"_test = [] {
      std::array<double, 3> original{1.1, 2.2, 3.3};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::array<double, 3> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      for (size_t i = 0; i < 3; ++i) {
         expect(std::abs(parsed[i] - original[i]) < 0.001);
      }
   };

   "std_array_string_roundtrip"_test = [] {
      std::array<std::string, 3> original{"one", "two", "three"};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::array<std::string, 3> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "nested_array_roundtrip"_test = [] {
      std::array<std::array<int, 2>, 3> original{{{1, 2}, {3, 4}, {5, 6}}};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);

      std::array<std::array<int, 2>, 3> parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };
};

// ============================================================
// Number Edge Case Tests
// ============================================================

suite yaml_number_tests = [] {
   "large_integer"_test = [] {
      int64_t original = 9223372036854775807LL; // Max int64
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      int64_t parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "large_negative_integer"_test = [] {
      int64_t original = -9223372036854775807LL;
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      int64_t parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "uint64_max"_test = [] {
      uint64_t original = 18446744073709551615ULL; // Max uint64
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      uint64_t parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };

   "scientific_notation"_test = [] {
      std::string yaml = "1.5e10";
      double parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(std::abs(parsed - 1.5e10) < 1e5);
   };

   "negative_scientific"_test = [] {
      std::string yaml = "-2.5e-5";
      double parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(std::abs(parsed - (-2.5e-5)) < 1e-10);
   };

   "zero_values"_test = [] {
      int i{};
      std::string yaml_i = "0";
      expect(!glz::read_yaml(i, yaml_i));
      expect(i == 0);

      double d{};
      std::string yaml_d = "0.0";
      expect(!glz::read_yaml(d, yaml_d));
      expect(d == 0.0);
   };

   "float_precision"_test = [] {
      float original = 3.14159265f;
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      float parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::abs(parsed - original) < 0.0001f);
   };

   "octal_number"_test = [] {
      std::string yaml = "0o755";
      int parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed == 0755);
   };

   "binary_number"_test = [] {
      std::string yaml = "0b101010";
      int parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed == 42);
   };

   "write_infinity"_test = [] {
      double original = std::numeric_limits<double>::infinity();
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      // YAML might use .inf, .Inf, inf, Inf, or other representation
      expect(!yaml.empty());
   };

   "write_nan"_test = [] {
      double original = std::numeric_limits<double>::quiet_NaN();
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      // YAML might use .nan, .NaN, nan, NaN, or other representation
      expect(!yaml.empty());
   };
};

// ============================================================
// Variant Type Tests
// ============================================================

struct variant_a
{
   int value{};
};

struct variant_b
{
   std::string text{};
};

template <>
struct glz::meta<variant_a>
{
   using T = variant_a;
   static constexpr auto value = object("value", &T::value);
};

template <>
struct glz::meta<variant_b>
{
   using T = variant_b;
   static constexpr auto value = object("text", &T::text);
};

suite yaml_variant_tests = [] {
   "variant_int_double_string"_test = [] {
      std::variant<int, double, std::string> original = 42;
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::variant<int, double, std::string> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<int>(parsed));
      expect(std::get<int>(parsed) == 42);
   };

   "variant_double_value"_test = [] {
      std::variant<int, double, std::string> original = 3.14;
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::variant<int, double, std::string> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      // Note: May parse as int if no decimal point in output
   };

   "variant_string_value"_test = [] {
      std::variant<int, double, std::string> original = std::string("hello");
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::variant<int, double, std::string> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::string>(parsed));
      expect(std::get<std::string>(parsed) == "hello");
   };

   "generic_empty_object"_test = [] {
      std::string yaml = "{}";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
   };

   "generic_empty_array"_test = [] {
      std::string yaml = "[]";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));
   };

   "generic_string"_test = [] {
      std::string yaml = "\"hello world\"";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::string>(parsed.data));
      expect(std::get<std::string>(parsed.data) == "hello world");
   };

   "generic_number"_test = [] {
      std::string yaml = "42.5";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<double>(parsed.data));
      expect(std::get<double>(parsed.data) == 42.5);
   };

   "generic_boolean_true"_test = [] {
      std::string yaml = "true";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<bool>(parsed.data));
      expect(std::get<bool>(parsed.data) == true);
   };

   "generic_boolean_false"_test = [] {
      std::string yaml = "false";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<bool>(parsed.data));
      expect(std::get<bool>(parsed.data) == false);
   };

   "generic_null"_test = [] {
      std::string yaml = "null";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::nullptr_t>(parsed.data));
   };

   "generic_object_with_values"_test = [] {
      std::string yaml = "{name: \"test\", value: 123}";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
   };

   "generic_array_with_values"_test = [] {
      std::string yaml = "[1, 2, 3]";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));
      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 3);
   };

   // ============================================================
   // Extended glz::generic YAML Tests
   // ============================================================

   // Number format tests
   "generic_integer"_test = [] {
      std::string yaml = "42";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<double>(parsed.data));
      expect(std::get<double>(parsed.data) == 42.0);
   };

   "generic_negative_integer"_test = [] {
      std::string yaml = "-123";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<double>(parsed.data));
      expect(std::get<double>(parsed.data) == -123.0);
   };

   "generic_negative_float"_test = [] {
      std::string yaml = "-3.14159";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<double>(parsed.data));
      expect(std::abs(std::get<double>(parsed.data) - (-3.14159)) < 1e-10);
   };

   "generic_scientific_notation"_test = [] {
      std::string yaml = "1.5e10";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<double>(parsed.data));
      expect(std::get<double>(parsed.data) == 1.5e10);
   };

   "generic_negative_exponent"_test = [] {
      std::string yaml = "2.5e-3";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<double>(parsed.data));
      expect(std::abs(std::get<double>(parsed.data) - 0.0025) < 1e-10);
   };

   // Boolean format variations
   "generic_boolean_True"_test = [] {
      std::string yaml = "True";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<bool>(parsed.data));
      expect(std::get<bool>(parsed.data) == true);
   };

   "generic_boolean_FALSE"_test = [] {
      std::string yaml = "FALSE";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<bool>(parsed.data));
      expect(std::get<bool>(parsed.data) == false);
   };

   // Null format variations
   "generic_null_tilde"_test = [] {
      std::string yaml = "~";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::nullptr_t>(parsed.data));
   };

   "generic_null_Null"_test = [] {
      std::string yaml = "Null";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::nullptr_t>(parsed.data));
   };

   "generic_null_NULL"_test = [] {
      std::string yaml = "NULL";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::nullptr_t>(parsed.data));
   };

   // String format tests
   "generic_single_quoted_string"_test = [] {
      std::string yaml = "'hello world'";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::string>(parsed.data));
      expect(std::get<std::string>(parsed.data) == "hello world");
   };

   "generic_string_with_escapes"_test = [] {
      std::string yaml = "\"hello\\nworld\"";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::string>(parsed.data));
      expect(std::get<std::string>(parsed.data) == "hello\nworld");
   };

   // Nested object tests
   "generic_nested_object"_test = [] {
      std::string yaml = "{outer: {inner: {value: 42}}}";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& outer = std::get<glz::generic::object_t>(parsed.data);
      expect(outer.contains("outer"));
      expect(std::holds_alternative<glz::generic::object_t>(outer.at("outer").data));

      auto& inner_obj = std::get<glz::generic::object_t>(outer.at("outer").data);
      expect(inner_obj.contains("inner"));
   };

   "generic_object_with_array"_test = [] {
      std::string yaml = "{name: \"test\", values: [1, 2, 3]}";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.contains("name"));
      expect(obj.contains("values"));
      expect(std::holds_alternative<std::string>(obj.at("name").data));
      expect(std::holds_alternative<glz::generic::array_t>(obj.at("values").data));

      auto& arr = std::get<glz::generic::array_t>(obj.at("values").data);
      expect(arr.size() == 3);
   };

   // Nested array tests
   "generic_nested_array"_test = [] {
      std::string yaml = "[[1, 2], [3, 4], [5, 6]]";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 3);

      for (const auto& inner : arr) {
         expect(std::holds_alternative<glz::generic::array_t>(inner.data));
         expect(std::get<glz::generic::array_t>(inner.data).size() == 2);
      }
   };

   "generic_array_of_objects"_test = [] {
      std::string yaml = "[{a: 1}, {b: 2}, {c: 3}]";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 3);

      for (const auto& item : arr) {
         expect(std::holds_alternative<glz::generic::object_t>(item.data));
      }
   };

   // Mixed type array
   "generic_mixed_array"_test = [] {
      std::string yaml = "[42, \"hello\", true, null, 3.14]";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 5);
      expect(std::holds_alternative<double>(arr[0].data));
      expect(std::holds_alternative<std::string>(arr[1].data));
      expect(std::holds_alternative<bool>(arr[2].data));
      expect(std::holds_alternative<std::nullptr_t>(arr[3].data));
      expect(std::holds_alternative<double>(arr[4].data));
   };

   // Complex nested structure
   "generic_complex_structure"_test = [] {
      std::string yaml =
         "{users: [{name: \"Alice\", age: 30, active: true}, {name: \"Bob\", age: 25, active: false}], "
         "metadata: {version: 1.5, tags: [\"prod\", \"v2\"]}, nullable_field: null}";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("users"));
      expect(root.contains("metadata"));
      expect(root.contains("nullable_field"));

      // Check users array
      auto& users = std::get<glz::generic::array_t>(root.at("users").data);
      expect(users.size() == 2);

      auto& alice = std::get<glz::generic::object_t>(users[0].data);
      expect(std::get<std::string>(alice.at("name").data) == "Alice");
      expect(std::get<double>(alice.at("age").data) == 30.0);
      expect(std::get<bool>(alice.at("active").data) == true);

      // Check metadata
      auto& metadata = std::get<glz::generic::object_t>(root.at("metadata").data);
      expect(std::get<double>(metadata.at("version").data) == 1.5);

      auto& tags = std::get<glz::generic::array_t>(metadata.at("tags").data);
      expect(tags.size() == 2);

      // Check nullable field
      expect(std::holds_alternative<std::nullptr_t>(root.at("nullable_field").data));
   };

   // Deeply nested structure
   "generic_deeply_nested"_test = [] {
      std::string yaml = "{a: {b: {c: {d: {e: {f: 42}}}}}}";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      // Navigate through the nesting
      auto* current = &parsed;
      for (const char* key : {"a", "b", "c", "d", "e"}) {
         expect(std::holds_alternative<glz::generic::object_t>(current->data));
         auto& obj = std::get<glz::generic::object_t>(current->data);
         expect(obj.contains(key));
         current = &obj.at(key);
      }
      expect(std::holds_alternative<glz::generic::object_t>(current->data));
      auto& final_obj = std::get<glz::generic::object_t>(current->data);
      expect(std::get<double>(final_obj.at("f").data) == 42.0);
   };

   // Object with all value types
   "generic_object_all_types"_test = [] {
      std::string yaml =
         "{string_val: \"text\", int_val: 42, float_val: 3.14, bool_true: true, "
         "bool_false: false, null_val: null, array_val: [1, 2], object_val: {nested: true}}";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<std::string>(obj.at("string_val").data));
      expect(std::holds_alternative<double>(obj.at("int_val").data));
      expect(std::holds_alternative<double>(obj.at("float_val").data));
      expect(std::holds_alternative<bool>(obj.at("bool_true").data));
      expect(std::holds_alternative<bool>(obj.at("bool_false").data));
      expect(std::holds_alternative<std::nullptr_t>(obj.at("null_val").data));
      expect(std::holds_alternative<glz::generic::array_t>(obj.at("array_val").data));
      expect(std::holds_alternative<glz::generic::object_t>(obj.at("object_val").data));
   };

   // Flow style with whitespace variations
   "generic_flow_object_with_spaces"_test = [] {
      std::string yaml = "{ name: \"John\", age: 30, active: true }";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 3);
      expect(std::get<std::string>(obj.at("name").data) == "John");
      expect(std::get<double>(obj.at("age").data) == 30.0);
      expect(std::get<bool>(obj.at("active").data) == true);
   };

   "generic_flow_array_with_spaces"_test = [] {
      std::string yaml = "[ 1, 2, 3 ]";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 3);
      expect(std::get<double>(arr[0].data) == 1.0);
      expect(std::get<double>(arr[1].data) == 2.0);
      expect(std::get<double>(arr[2].data) == 3.0);
   };

   "generic_flow_nested"_test = [] {
      std::string yaml = "{person: {name: \"Alice\", age: 25, hobbies: [\"reading\", \"coding\"]}}";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("person"));

      auto& person = std::get<glz::generic::object_t>(root.at("person").data);
      expect(std::get<std::string>(person.at("name").data) == "Alice");
      expect(std::get<double>(person.at("age").data) == 25.0);

      auto& hobbies = std::get<glz::generic::array_t>(person.at("hobbies").data);
      expect(hobbies.size() == 2);
   };

   // Edge cases
   "generic_empty_string"_test = [] {
      std::string yaml = "\"\"";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::string>(parsed.data));
      expect(std::get<std::string>(parsed.data).empty());
   };

   "generic_zero"_test = [] {
      std::string yaml = "0";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<double>(parsed.data));
      expect(std::get<double>(parsed.data) == 0.0);
   };

   "generic_negative_zero"_test = [] {
      std::string yaml = "-0";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<double>(parsed.data));
   };

   "generic_object_single_key"_test = [] {
      std::string yaml = "{key: \"value\"}";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 1);
      expect(std::get<std::string>(obj.at("key").data) == "value");
   };

   "generic_array_single_element"_test = [] {
      std::string yaml = "[42]";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));
      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 1);
      expect(std::get<double>(arr[0].data) == 42.0);
   };

   "generic_object_numeric_string_key"_test = [] {
      std::string yaml = "{\"123\": \"numeric key\"}";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.contains("123"));
   };

   // Large numbers
   "generic_large_integer"_test = [] {
      std::string yaml = "9007199254740992";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<double>(parsed.data));
   };

   "generic_very_small_float"_test = [] {
      std::string yaml = "1e-308";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<double>(parsed.data));
   };
};

// ============================================================
// Complex Nested Structure Tests
// ============================================================

struct address
{
   std::string street{};
   std::string city{};
   int zip{};
};

template <>
struct glz::meta<address>
{
   using T = address;
   static constexpr auto value = object("street", &T::street, "city", &T::city, "zip", &T::zip);
};

struct person
{
   std::string name{};
   int age{};
   address addr{};
   std::vector<std::string> hobbies{};
};

template <>
struct glz::meta<person>
{
   using T = person;
   static constexpr auto value = object("name", &T::name, "age", &T::age, "addr", &T::addr, "hobbies", &T::hobbies);
};

struct company
{
   std::string name{};
   std::vector<person> employees{};
   std::map<std::string, int> departments{};
};

template <>
struct glz::meta<company>
{
   using T = company;
   static constexpr auto value = object("name", &T::name, "employees", &T::employees, "departments", &T::departments);
};

suite yaml_complex_struct_tests = [] {
   "person_roundtrip"_test = [] {
      person original{"John Doe", 30, {"123 Main St", "Springfield", 12345}, {"reading", "coding"}};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      person parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.name == original.name);
      expect(parsed.age == original.age);
      expect(parsed.addr.street == original.addr.street);
      expect(parsed.addr.city == original.addr.city);
      expect(parsed.addr.zip == original.addr.zip);
      expect(parsed.hobbies == original.hobbies);
   };

   "company_write"_test = [] {
      company original{"TechCorp",
                       {{"Alice", 25, {"456 Oak Ave", "Techville", 54321}, {"gaming"}},
                        {"Bob", 35, {"789 Pine Rd", "Codeburg", 98765}, {"hiking", "photography"}}},
                       {{"Engineering", 50}, {"Sales", 30}}};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      // Verify the structure is written
      expect(yaml.find("TechCorp") != std::string::npos);
      expect(yaml.find("Alice") != std::string::npos);
      expect(yaml.find("Engineering") != std::string::npos);
   };

   "deeply_nested_write"_test = [] {
      std::map<std::string, std::vector<std::map<std::string, int>>> original{
         {"group1", {{{"a", 1}, {"b", 2}}, {{"c", 3}}}}, {"group2", {{{"d", 4}}}}};
      std::string yaml;
      constexpr glz::yaml::yaml_opts opts{.flow_style = true};
      auto wec = glz::write<opts>(original, yaml);
      expect(!wec);
      // Just verify the write works
      expect(yaml.find("group1") != std::string::npos);
      expect(yaml.find("group2") != std::string::npos);
   };
};

// ============================================================
// Error Handling Tests
// ============================================================

suite yaml_error_tests = [] {
   "invalid_int"_test = [] {
      int value{};
      std::string yaml = "not_a_number";
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
   };

   "invalid_bool"_test = [] {
      bool value{};
      std::string yaml = "maybe";
      auto ec = glz::read_yaml(value, yaml);
      expect(bool(ec));
   };

   "missing_key_in_struct"_test = [] {
      std::string yaml = R"(x: 1
y: 2.0)";
      // name is missing but has default
      simple_struct obj{};
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.x == 1);
      expect(obj.name.empty()); // default value
   };

   "type_mismatch_array_to_object"_test = [] {
      simple_struct obj{};
      std::string yaml = "[1, 2, 3]";
      auto ec = glz::read_yaml(obj, yaml);
      expect(bool(ec));
   };

   "type_mismatch_object_to_array"_test = [] {
      std::vector<int> vec{};
      std::string yaml = "key: value";
      auto ec = glz::read_yaml(vec, yaml);
      expect(bool(ec));
   };

   "type_mismatch_error_at_end_of_input_has_location"_test = [] {
      // These mismatches are detected at the end of the input. The formatted error should
      // still give the line, column and context, not only an index (issue #3067).
      for (const std::string yaml : {"data: 42", "data: \"test\"", "data: [1, 2, 3]", "data: 42\n"}) {
         nested_struct obj{};
         auto ec = glz::read_yaml(obj, yaml);
         expect(bool(ec)) << yaml;
         const auto message = glz::format_error(ec, yaml);
         expect(message.starts_with("1:")) << message;
         expect(message.find("data: ") != std::string::npos) << message;
      }
   };

   "type_mismatch_flow_collection_to_string"_test = [] {
      for (const std::string yaml : {"name: [1, 2, 3]", "name: []", "name: {}", "name: {a: 5}"}) {
         simple_struct obj{};
         auto ec = glz::read_yaml(obj, yaml);
         expect(bool(ec)) << yaml;
      }
   };

   "type_mismatch_block_sequence_to_string"_test = [] {
      for (const std::string yaml : {"name:\n  - 1\n  - 2", "name: - 1", "name: -"}) {
         simple_struct obj{};
         auto ec = glz::read_yaml(obj, yaml);
         expect(bool(ec)) << yaml;
      }
   };

   "type_mismatch_explicit_key_to_string"_test = [] {
      simple_struct obj{};
      std::string yaml = "name: ? a";
      auto ec = glz::read_yaml(obj, yaml);
      expect(bool(ec));
   };

   "type_mismatch_collection_to_top_level_string"_test = [] {
      for (const std::string yaml : {"[1, 2]", "- a\n- b", "--- [1]"}) {
         std::string value{};
         auto ec = glz::read_yaml(value, yaml);
         expect(bool(ec)) << yaml;
      }
   };

   "type_mismatch_collection_to_string_element"_test = [] {
      for (const std::string yaml : {"- [1, 2]\n- x", "- - 1\n- x", "-\n  - 1"}) {
         std::vector<std::string> vec{};
         auto ec = glz::read_yaml(vec, yaml);
         expect(bool(ec)) << yaml;
      }

      for (const std::string yaml : {"a: [1]", "a:\n  - 1"}) {
         std::map<std::string, std::string> m{};
         auto ec = glz::read_yaml(m, yaml);
         expect(bool(ec)) << yaml;
      }
   };

   // "-" and "?" only introduce a collection when whitespace follows, and a bracket or
   // brace only at the start of the scalar.
   "plain_string_resembling_collection"_test = [] {
      for (const std::string text : {"-1", "-x", "?x", "---", "a[1]", "a{b}", "a - b"}) {
         simple_struct obj{};
         const std::string yaml = "name: " + text;
         auto ec = glz::read_yaml(obj, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(obj.name == text) << yaml;
      }
   };

   "quoted_string_resembling_collection"_test = [] {
      for (const std::string text : {"[1, 2, 3]", "{a: 5}", "- 1", "? a", "-"}) {
         for (const char quote : {'"', '\''}) {
            simple_struct obj{};
            const std::string yaml = "name: " + (quote + text + quote);
            auto ec = glz::read_yaml(obj, yaml);
            expect(!ec) << glz::format_error(ec, yaml);
            expect(obj.name == text) << yaml;
         }
      }
   };

   "string_resembling_collection_roundtrip"_test = [] {
      for (const std::string text : {"[1, 2, 3]", "{}", "- 1", "-", "? a", "- 1\n- 2"}) {
         std::vector<std::string> original{text, text};
         std::string yaml{};
         expect(not glz::write_yaml(original, yaml));

         std::vector<std::string> parsed{};
         auto ec = glz::read_yaml(parsed, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(parsed == original) << yaml;
      }
   };

   "collection_still_selects_variant_alternative"_test = [] {
      std::variant<std::string, std::vector<int>> value{};

      std::string yaml = "[1, 2, 3]";
      auto ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(std::holds_alternative<std::vector<int>>(value));

      yaml = "- 1\n- 2";
      ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(std::holds_alternative<std::vector<int>>(value));

      yaml = "-1";
      ec = glz::read_yaml(value, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(std::holds_alternative<std::string>(value));
   };

   "unclosed_bracket"_test = [] {
      std::vector<int> vec{};
      std::string yaml = "[1, 2, 3";
      auto ec = glz::read_yaml(vec, yaml);
      expect(bool(ec));
   };

   "unclosed_brace"_test = [] {
      std::map<std::string, int> m{};
      std::string yaml = "{a: 1, b: 2";
      auto ec = glz::read_yaml(m, yaml);
      expect(bool(ec));
   };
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

// ============================================================
// Additional YAML Map Parsing Tests
// ============================================================

suite yaml_map_parsing_tests = [] {
   "map_multiline_flow_parsing"_test = [] {
      std::string yaml = R"({"key1": "value1",
"key2": "value2",
"key3": "value3"})";
      std::map<std::string, std::string> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 3u);
      expect(parsed["key1"] == "value1");
      expect(parsed["key2"] == "value2");
      expect(parsed["key3"] == "value3");
   };

   "map_multiline_flow_with_spaces"_test = [] {
      std::string yaml = R"({
   "a": 1,
   "b": 2
})";
      std::map<std::string, int> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 2u);
      expect(parsed["a"] == 1);
      expect(parsed["b"] == 2);
   };

   "map_flow_with_trailing_comma_newline"_test = [] {
      std::string yaml = R"({"x": 10,
"y": 20})";
      std::map<std::string, int> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 2u);
   };

   "unordered_map_multiline_flow"_test = [] {
      std::string yaml = R"({"first": 100,
"second": 200})";
      std::unordered_map<std::string, int> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 2u);
      expect(parsed["first"] == 100);
      expect(parsed["second"] == 200);
   };

   "map_inline_plain_mapping_value_rejected"_test = [] {
      std::string yaml = "outer: inner: value";
      std::map<std::string, std::string> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(bool(rec)) << "Expected error for inline plain mapping indicator in block value";
   };

   "map_inline_plain_mapping_value_quoted_allowed"_test = [] {
      std::string yaml = R"(outer: "inner: value")";
      std::map<std::string, std::string> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 1u);
      expect(parsed["outer"] == "inner: value");
   };

   "map_inline_plain_mapping_value_flow_allowed"_test = [] {
      std::string yaml = R"(outer: {inner: value})";
      std::map<std::string, std::map<std::string, std::string>> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 1u);
      expect(parsed["outer"].size() == 1u);
      expect(parsed["outer"]["inner"] == "value");
   };
};

// ============================================================
// YAML Variant Edge Cases
// ============================================================

suite yaml_variant_edge_cases = [] {
   using test_variant =
      std::variant<std::nullptr_t, bool, double, std::string, std::vector<int>, std::map<std::string, int>>;

   "variant_block_map_key_t"_test = [] {
      // Key starting with 't' but not "true"
      std::string yaml = "test: 42";
      test_variant parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::map<std::string, int>>(parsed));
      auto& m = std::get<std::map<std::string, int>>(parsed);
      expect(m["test"] == 42);
   };

   "variant_block_map_key_f"_test = [] {
      // Key starting with 'f' but not "false"
      std::string yaml = "foo: 123";
      test_variant parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::map<std::string, int>>(parsed));
      auto& m = std::get<std::map<std::string, int>>(parsed);
      expect(m["foo"] == 123);
   };

   "variant_block_map_key_n"_test = [] {
      // Key starting with 'n' but not "null"
      std::string yaml = "name: 99";
      test_variant parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::map<std::string, int>>(parsed));
      auto& m = std::get<std::map<std::string, int>>(parsed);
      expect(m["name"] == 99);
   };

   "variant_actual_true"_test = [] {
      std::string yaml = "true";
      test_variant parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<bool>(parsed));
      expect(std::get<bool>(parsed) == true);
   };

   "variant_actual_false"_test = [] {
      std::string yaml = "false";
      test_variant parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<bool>(parsed));
      expect(std::get<bool>(parsed) == false);
   };

   "variant_actual_null"_test = [] {
      std::string yaml = "null";
      test_variant parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::nullptr_t>(parsed));
   };

   "variant_flow_map"_test = [] {
      std::string yaml = R"({"a": 1, "b": 2})";
      test_variant parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::map<std::string, int>>(parsed));
   };

   "variant_flow_array"_test = [] {
      std::string yaml = "[1, 2, 3]";
      test_variant parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::vector<int>>(parsed));
      auto& v = std::get<std::vector<int>>(parsed);
      expect(v.size() == 3u);
   };

   "variant_number"_test = [] {
      std::string yaml = "42.5";
      test_variant parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<double>(parsed));
      expect(std::get<double>(parsed) == 42.5);
   };

   "variant_quoted_string"_test = [] {
      std::string yaml = R"("hello world")";
      test_variant parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::string>(parsed));
      expect(std::get<std::string>(parsed) == "hello world");
   };
};

suite yaml_variant_block_style = [] {
   // Tests for issue #2447: complex variants in sequences should use block style

   "variant_map_in_sequence_block_style"_test = [] {
      using var_t = std::variant<int, std::map<std::string, int>>;
      std::vector<var_t> original;
      original.emplace_back(std::map<std::string, int>{{"a", 1}, {"b", 2}});

      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == R"(-
  a: 1
  b: 2
)") << yaml;

      std::vector<var_t> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 1u);
      auto& m = std::get<std::map<std::string, int>>(parsed[0]);
      expect(m["a"] == 1);
      expect(m["b"] == 2);
   };

   "variant_array_in_sequence_block_style"_test = [] {
      using var_t = std::variant<int, std::vector<int>>;
      std::vector<var_t> original;
      original.emplace_back(std::vector<int>{10, 20, 30});

      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == R"(-
  - 10
  - 20
  - 30
)") << yaml;

      std::vector<var_t> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& v = std::get<std::vector<int>>(parsed[0]);
      expect(v == std::vector<int>{10, 20, 30});
   };

   "variant_object_in_sequence_block_style"_test = [] {
      using var_t = std::variant<int, simple_struct>;
      std::vector<var_t> original;
      original.emplace_back(simple_struct{.x = 5, .y = 3.14, .name = "test"});

      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == R"(- x: 5
  y: 3.14
  name: test
)") << yaml;

      std::vector<var_t> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& s = std::get<simple_struct>(parsed[0]);
      expect(s.x == 5);
      expect(s.y == 3.14);
      expect(s.name == "test");
   };

   "variant_empty_map_in_sequence"_test = [] {
      using var_t = std::variant<int, std::map<std::string, int>>;
      std::vector<var_t> original;
      original.emplace_back(std::map<std::string, int>{});

      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == "- {}\n") << yaml;
   };

   "variant_empty_array_in_sequence"_test = [] {
      using var_t = std::variant<int, std::vector<int>>;
      std::vector<var_t> original;
      original.emplace_back(std::vector<int>{});

      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == "- []\n") << yaml;
   };

   "variant_mixed_simple_and_complex_in_sequence"_test = [] {
      using var_t = std::variant<int, std::string, std::map<std::string, int>>;
      std::vector<var_t> original;
      original.emplace_back(42);
      original.emplace_back(std::map<std::string, int>{{"key", 99}});
      original.emplace_back(std::string("hello"));

      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == R"(- 42
-
  key: 99
- hello
)") << yaml;

      std::vector<var_t> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 3u);
      expect(std::get<int>(parsed[0]) == 42);
      expect(std::get<std::map<std::string, int>>(parsed[1])["key"] == 99);
      expect(std::get<std::string>(parsed[2]) == "hello");
   };

   "generic_complex_in_sequence_block_style"_test = [] {
      // glz::generic wrapping a variant - tests the glaze_value_t path
      std::vector<glz::generic> original;
      glz::generic obj;
      obj["name"] = "test";
      obj["value"] = 42.0;
      original.emplace_back(std::move(obj));

      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);
      expect(yaml == R"(-
  name: test
  value: 42
)") << yaml;

      std::vector<glz::generic> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj2 = std::get<glz::generic::object_t>(parsed[0].data);
      expect(std::get<std::string>(obj2.at("name").data) == "test");
      expect(std::get<double>(obj2.at("value").data) == 42.0);
   };

   "variant_multiline_string_in_mapping"_test = [] {
      // Tests write_variant_value indent_level fix for variant values in mappings
      glz::generic doc;
      doc["script"] = "echo hello\n./run --port=8080";
      doc["name"] = "service-1";

      std::string yaml;
      auto wec = glz::write_yaml(doc, yaml);
      expect(!wec);
      expect(yaml == R"(script: |-
  echo hello
  ./run --port=8080

name: service-1
)") << yaml;

      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::get<std::string>(obj.at("script").data) == "echo hello\n./run --port=8080");
      expect(std::get<std::string>(obj.at("name").data) == "service-1");
   };

   "variant_multiline_string_in_nested_mapping"_test = [] {
      // Tests indent_level propagation through nested variant mappings
      glz::generic doc;
      doc["outer"]["script"] = "line one\nline two\nline three";
      doc["outer"]["count"] = 42.0;

      std::string yaml;
      auto wec = glz::write_yaml(doc, yaml);
      expect(!wec);
      expect(yaml == R"(outer:
  script: |-
    line one
    line two
    line three

  count: 42
)") << yaml;

      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& root = std::get<glz::generic::object_t>(parsed.data);
      auto& outer = std::get<glz::generic::object_t>(root.at("outer").data);
      expect(std::get<std::string>(outer.at("script").data) == "line one\nline two\nline three");
      expect(std::get<double>(outer.at("count").data) == 42.0);
   };
};

suite generic_colon_in_value_tests = [] {
   "generic_time_format_hhmm"_test = [] {
      // Time format HH:MM should parse as string, not fail as number
      std::string yaml = "time: 12:30";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 1u);
      expect(std::holds_alternative<std::string>(obj["time"].data));
      expect(std::get<std::string>(obj["time"].data) == "12:30");
   };

   "generic_time_format_hhmmss"_test = [] {
      // Time format HH:MM:SS should parse as string
      std::string yaml = "time: 12:30:45";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<std::string>(obj["time"].data));
      expect(std::get<std::string>(obj["time"].data) == "12:30:45");
   };

   "generic_ip_with_port"_test = [] {
      // IP:port should parse as string
      std::string yaml = "addr: 192.168.1.1:8080";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<std::string>(obj["addr"].data));
      expect(std::get<std::string>(obj["addr"].data) == "192.168.1.1:8080");
   };

   "generic_url_http"_test = [] {
      // URLs should parse as strings
      std::string yaml = "url: http://example.com";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<std::string>(obj["url"].data));
      expect(std::get<std::string>(obj["url"].data) == "http://example.com");
   };

   "generic_colon_no_space"_test = [] {
      // Colon without following space should be part of string
      std::string yaml = "msg: hello:world";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<std::string>(obj["msg"].data));
      expect(std::get<std::string>(obj["msg"].data) == "hello:world");
   };
};

// Test for issue #2826: quotes in plain scalars must not affect later quoted values
suite plain_scalar_quotes_preserve_later_quotes = [] {
   "plain quotes do not affect later mapping values"_test = [] {
      struct test_case
      {
         std::string_view yaml;
         std::string_view one;
      };

      const test_case cases[] = {
         {"one: a'b\ntwo: 'c: d'\n", "a'b"},
         {"one: a'b\r\ntwo: 'c: d'\r\n", "a'b"},
         {"one: a'b\rtwo: 'c: d'\r", "a'b"},
         {"one: a'b\ntwo: 'c: d'", "a'b"},
         {"one: a\"b\ntwo: \"c: d\"\n", "a\"b"},
         {"one: a 'b\ntwo: 'c: d'\n", "a 'b"},
         {"one: a \"b\ntwo: \"c: d\"\n", "a \"b"},
         {"one: a\"b\\\ntwo: \"c: d\"\n", "a\"b\\"},
         {"one: a\"b\\\r\ntwo: \"c: d\"\r\n", "a\"b\\"},
         {"one: a'b\n# comment ' with: a colon\ntwo: 'c: d'\n", "a'b"},
         {"one: 'a''b'\ntwo: 'c: d'\n", "a'b"},
         {"one: a'b\ntwo: \"c: d\"\n", "a'b"},
         {"two: 'c: d'\none: a'b\n", "a'b"},
         {"one: \"a\\\"b: c\"\ntwo: 'c: d'\n", "a\"b: c"},
         {"one: \"a\\\"\"\ntwo: 'c: d'\n", "a\""},
         {"one: \"a\\\\\"\ntwo: 'c: d'\n", "a\\"},
      };

      const auto check = [&]<class T>() {
         for (const auto& [yaml, one] : cases) {
            T parsed{};
            const auto ec = glz::read_yaml(parsed, yaml);
            expect(!ec) << glz::format_error(ec, yaml);
            if (ec) continue;

            expect(parsed.size() == 2u) << yaml;
            expect(glz::write_json(parsed["one"]).value_or("WRITE_ERROR") == glz::write_json(one).value()) << yaml;
            expect(glz::write_json(parsed["two"]).value_or("WRITE_ERROR") == R"("c: d")") << yaml;
         }
      };

      check.template operator()<glz::generic>();
      check.template operator()<glz::generic_u64>();
      check.template operator()<glz::generic_i64>();
      check.template operator()<std::map<std::string, std::string>>();
   };

   "plain quotes do not allow inconsistent sibling indentation"_test = [] {
      const std::string_view yaml = "one: a'b\n two: 'c: d'\n";
      glz::generic_u64 parsed{};
      const auto ec = glz::read_yaml(parsed, yaml);
      expect(ec == glz::error_code::syntax_error);
   };

   "multiline implicit block keys are rejected"_test = [] {
      for (const std::string_view yaml : {"key: \"line1\n  line2\": value\n", "key: 'line1\n  line2': value\n",
                                          "\"line1\n  line2\": value\n", "'line1\n  line2': value\n"}) {
         glz::generic parsed{};
         std::map<std::string, std::string> typed{};
         expect(bool(glz::read_yaml(parsed, yaml))) << yaml;
         expect(bool(glz::read_yaml(typed, yaml))) << yaml;
      }
   };

   "multiline explicit block and flow keys remain supported"_test = [] {
      for (const std::string_view yaml :
           {"key:\n  ? \"line1\n    line2\"\n  : value\n", "key:\n  ? 'line1\n    line2'\n  : value\n",
            "key: {? \"line1\n    line2\": value}\n", "key: {? 'line1\n    line2': value}\n",
            "key: {\"line1\n    line2\": value}\n"}) {
         glz::generic parsed{};
         std::map<std::string, std::map<std::string, std::string>> typed{};
         const auto ec = glz::read_yaml(parsed, yaml);
         const auto typed_ec = glz::read_yaml(typed, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(!typed_ec) << glz::format_error(typed_ec, yaml);
         expect(glz::write_json(parsed).value_or("WRITE_ERROR") == R"({"key":{"line1 line2":"value"}})");
         expect(glz::write_json(typed).value_or("WRITE_ERROR") == R"({"key":{"line1 line2":"value"}})");
      }
   };

   "quote lookahead preserves nested collections and multiline strings"_test = [] {
      for (const std::string_view yaml :
           {"outer:\n  one: a'b\n  two: 'c: d'\n", "outer: {\"one\":\"a'b\",\"two\":\"c: d\"}\n",
            "outer: {\"one\":\"} : payload\",\"two\":\"c: d\"}\n", "outer:\n  one: 'a\n    b'\n  two: 'c: d'\n",
            "outer:\n  one: \"a\\\n    b\"\n  two: 'c: d'\n"}) {
         glz::generic parsed{};
         std::map<std::string, std::map<std::string, std::string>> typed{};
         const auto ec = glz::read_yaml(parsed, yaml);
         const auto typed_ec = glz::read_yaml(typed, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(!typed_ec) << glz::format_error(typed_ec, yaml);
         if (ec || typed_ec) continue;

         expect(glz::write_json(parsed).value_or("GENERIC_WRITE_ERROR") ==
                glz::write_json(typed).value_or("TYPED_WRITE_ERROR"))
            << yaml;
         expect(parsed["outer"]["two"].as<std::string>() == "c: d");
      }
   };
};

// Test for issue #2889: the '' escape in a single-quoted scalar must not fool the implicit-key
// probes into reading a ':' that is scalar content as a mapping separator.
suite single_quoted_escape_probe_tests = [] {
   "'' escape hides a colon from every implicit-key probe"_test = [] {
      struct test_case
      {
         std::string_view yaml;
         std::string_view json;
      };

      const test_case cases[] = {
         // Block mapping value, block mapping key, and a bare document scalar.
         {"one: 'it''s: here'\n", R"({"one":"it's: here"})"},
         {"'it''s: here': v\n", R"({"it's: here":"v"})"},
         {"'it''s: here'\n", R"("it's: here")"},
         // Block sequence entry.
         {"- 'a''b: c'\n", R"(["a'b: c"])"},
         // Flow sequence, alone and beside a sibling.
         {"[ 'a''b: c' ]\n", R"(["a'b: c"])"},
         {"[ 'a''b: c', d ]\n", R"(["a'b: c","d"])"},
         {"one: [ 'x''y: z' ]\n", R"({"one":["x'y: z"]})"},
         // Flow mapping key.
         {"{ 'a''b: c': v }\n", R"({"a'b: c":"v"})"},
         {"one: { 'x''y: z': w }\n", R"({"one":{"x'y: z":"w"}})"},
         // A trailing '' pair, so the scalar ends on an escape.
         {"one: 'a: b'''\n", R"({"one":"a: b'"})"},
         // The double-quoted counterpart, whose escape the probes already handled.
         {"one: \"a\\\": b\"\n", R"({"one":"a\": b"})"},
      };

      for (const auto& [yaml, json] : cases) {
         glz::generic parsed{};
         const auto ec = glz::read_yaml(parsed, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         if (ec) continue;
         expect(glz::write_json(parsed).value_or("WRITE_ERROR") == json) << yaml;
      }
   };

   "the generic and typed readers agree on the '' escape"_test = [] {
      const std::string_view yaml = "one: 'it''s: here'\n";

      glz::generic parsed{};
      std::map<std::string, std::string> typed{};
      const auto ec = glz::read_yaml(parsed, yaml);
      const auto typed_ec = glz::read_yaml(typed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(!typed_ec) << glz::format_error(typed_ec, yaml);
      if (ec || typed_ec) return;
      expect(glz::write_json(parsed).value_or("GENERIC_WRITE_ERROR") ==
             glz::write_json(typed).value_or("TYPED_WRITE_ERROR"));
   };

   // A quote is an indicator only where a node can begin. Once a plain scalar is under way it runs
   // to the end of the line, so the spaces and quotes inside it are content and a probe must not
   // read one as opening a quoted scalar -- least of all as opening one whose '' it then escapes.
   "quotes inside a plain scalar stay content"_test = [] {
      struct test_case
      {
         std::string_view yaml;
         std::string_view json;
      };

      const test_case cases[] = {
         {"one: a 'b'\n", R"({"one":"a 'b'"})"},
         {"one: a '''\n", R"({"one":"a '''"})"},
         {"one: a \"b\"\n", R"({"one":"a \"b\""})"},
         // The plain key ends at the ": " the quote never protected.
         {"a 'b: c'\n", R"({"a 'b":"c'"})"},
         {"a ''': x\n", R"({"a '''":"x"})"},
         // ',' opens no node outside a flow collection: ns-plain-safe-out admits it as content.
         {"a,'b: c\n", R"({"a,'b":"c"})"},
      };

      for (const auto& [yaml, json] : cases) {
         glz::generic parsed{};
         const auto ec = glz::read_yaml(parsed, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         if (ec) continue;
         expect(glz::write_json(parsed).value_or("WRITE_ERROR") == json) << yaml;
      }
   };

   // A node begins at the start of the scan, after the indicators that end the node before it, and
   // after the properties that precede one. Anywhere else -- inside a plain scalar already under
   // way, or after a closing bracket -- a quote is content, and a probe that opens a scalar there
   // runs off the end of the line and loses the separator that follows.
   "brackets and node properties do not move the node start"_test = [] {
      struct test_case
      {
         std::string_view yaml;
         std::string_view json;
      };

      const test_case cases[] = {
         // In block context ns-plain-safe-out admits brackets, so these are plain keys, not flow
         // collections, and the apostrophes in them are content.
         {"list[0]'s value: x\n", R"({"list[0]'s value":"x"})"},
         {"a[b]'c: d\n", R"({"a[b]'c":"d"})"},
         {"a{b}'c: d\n", R"({"a{b}'c":"d"})"},
         {"a['][]: v\n", R"({"a['][]":"v"})"},
         {"- a[b]'c: d\n", R"([{"a[b]'c":"d"}])"},
         // An anchor or a tag precedes the node, so the scalar after one is still at a node start.
         {"[ &an 'c]d': v ]\n", R"([{"c]d":"v"}])"},
         {"[ !!str 'c]d': v ]\n", R"([{"c]d":"v"}])"},
         {"[ a, &an 'c]d': v ]\n", R"(["a",{"c]d":"v"}])"},
         // ',' separates flow entries, so a node begins after one.
         {"[a, 'c]d': e]\n", R"(["a",{"c]d":"e"}])"},
         // Both halves together: a property in front of a scalar carrying the '' escape.
         {"one: &an 'it''s: here'\n", R"({"one":"it's: here"})"},
         {"[ &an 'it''s: here' ]\n", R"(["it's: here"])"},
         {"k: !!str 'it''s: here'\n", R"({"k":"it's: here"})"},
      };

      for (const auto& [yaml, json] : cases) {
         glz::generic parsed{};
         const auto ec = glz::read_yaml(parsed, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         if (ec) continue;
         expect(glz::write_json(parsed).value_or("WRITE_ERROR") == json) << yaml;
      }
   };
};

suite generic_malformed_flow_tests = [] {
   "generic_malformed_flow_array_in_value"_test = [] {
      // Unclosed flow array in a block mapping value should produce an error
      std::string yaml = "note: [not closed";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(bool(rec)) << "Expected error for unclosed flow array";
   };

   "generic_malformed_flow_object_in_value"_test = [] {
      // Unclosed flow object in a block mapping value should produce an error
      std::string yaml = "note: {not closed";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(bool(rec)) << "Expected error for unclosed flow object";
   };

   "generic_partial_flow_array_in_value"_test = [] {
      // Partially closed flow array should produce an error
      std::string yaml = "note: [a, b";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(bool(rec)) << "Expected error for partial flow array";
   };

   "generic_wellformed_flow_array_in_value"_test = [] {
      // Well-formed flow array should parse correctly
      std::string yaml = "note: [a, b, c]";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<glz::generic::array_t>(obj["note"].data));
      auto& arr = std::get<glz::generic::array_t>(obj["note"].data);
      expect(arr.size() == 3u);
   };

   "generic_wellformed_flow_object_in_value"_test = [] {
      // Well-formed flow object should parse correctly
      std::string yaml = "note: {a: 1, b: 2}";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<glz::generic::object_t>(obj["note"].data));
   };
};

// Issue #2379: glz::generic_u64 (and generic_i64) should work with YAML
suite yaml_generic_u64_parsing_tests = [] {
   "generic_u64_block_mapping_multiple_entries"_test = [] {
      std::string yaml = R"(name: Alice
age: 30
city: NYC)";
      glz::generic_u64 parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.holds<glz::generic_u64::object_t>());

      auto& obj = parsed.get<glz::generic_u64::object_t>();
      expect(obj.size() == 3u);
      expect(obj.at("name").get<std::string>() == "Alice");
      expect(obj.at("age").get<uint64_t>() == 30u);
      expect(obj.at("city").get<std::string>() == "NYC");
   };

   "generic_u64_roundtrip"_test = [] {
      std::string yaml = R"(name: Alice
age: 30
active: true)";
      glz::generic_u64 parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      std::string output;
      auto wec = glz::write_yaml(parsed, output);
      expect(!wec);

      glz::generic_u64 reparsed;
      auto rec2 = glz::read_yaml(reparsed, output);
      expect(!rec2) << glz::format_error(rec2, output);
      expect(reparsed.holds<glz::generic_u64::object_t>());

      auto& obj = reparsed.get<glz::generic_u64::object_t>();
      expect(obj.size() == 3u);
   };

   "generic_u64_negative_numbers"_test = [] {
      std::string yaml = R"(positive: 42
negative: -5
decimal: 3.14)";
      glz::generic_u64 parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& obj = parsed.get<glz::generic_u64::object_t>();
      expect(obj.size() == 3u);
      expect(obj.at("positive").get<uint64_t>() == 42u);
      expect(obj.at("negative").get<int64_t>() == -5);
      expect(obj.at("decimal").get<double>() == 3.14);
   };

   "generic_i64_block_mapping"_test = [] {
      std::string yaml = R"(name: Alice
age: 30
score: -10)";
      glz::generic_i64 parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.holds<glz::generic_i64::object_t>());

      auto& obj = parsed.get<glz::generic_i64::object_t>();
      expect(obj.size() == 3u);
      expect(obj.at("name").get<std::string>() == "Alice");
      expect(obj.at("age").get<int64_t>() == 30);
      expect(obj.at("score").get<int64_t>() == -10);
   };
};

suite generic_boolean_null_key_tests = [] {
   "generic_true_as_key"_test = [] {
      // "true: value" should parse as object with key "true", not as boolean
      std::string yaml = "true: value";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.size() == 1u);
      expect(obj.contains("true"));
      expect(std::holds_alternative<std::string>(obj["true"].data));
      expect(std::get<std::string>(obj["true"].data) == "value");
   };

   "generic_true_colon_no_space"_test = [] {
      // "true:foo" should parse as a string, not a key or boolean
      std::string yaml = "true:foo";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<std::string>(parsed.data));
      expect(std::get<std::string>(parsed.data) == "true:foo");
   };

   "generic_false_as_key"_test = [] {
      // "false: value" should parse as object with key "false", not as boolean
      std::string yaml = "false: value";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.contains("false"));
      expect(std::get<std::string>(obj["false"].data) == "value");
   };

   "generic_null_as_key"_test = [] {
      // "null: value" should parse as object with key "null", not as null
      std::string yaml = "null: value";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.contains("null"));
      expect(std::get<std::string>(obj["null"].data) == "value");
   };

   "generic_true_as_value"_test = [] {
      // "key: true" should parse true as boolean
      std::string yaml = "key: true";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<bool>(obj["key"].data));
      expect(std::get<bool>(obj["key"].data) == true);
   };

   "generic_false_as_value"_test = [] {
      // "key: false" should parse false as boolean
      std::string yaml = "key: false";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<bool>(obj["key"].data));
      expect(std::get<bool>(obj["key"].data) == false);
   };

   "generic_null_as_value"_test = [] {
      // "key: null" should parse null correctly
      std::string yaml = "key: null";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<glz::generic::null_t>(obj["key"].data));
   };

   "generic_TRUE_as_key"_test = [] {
      // "TRUE: value" should parse as object with key "TRUE"
      std::string yaml = "TRUE: value";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.contains("TRUE"));
   };

   "generic_False_as_key"_test = [] {
      // "False: value" should parse as object with key "False"
      std::string yaml = "False: value";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(obj.contains("False"));
   };
};

suite multiline_flow_sequence_tests = [] {
   "multiline_flow_sequence_basic"_test = [] {
      std::string yaml = "[\n  1,\n  2,\n  3\n]";
      std::vector<int> result;
      auto rec = glz::read_yaml(result, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(result.size() == 3u);
      expect(result[0] == 1);
      expect(result[1] == 2);
      expect(result[2] == 3);
   };

   "multiline_flow_sequence_in_map"_test = [] {
      std::string yaml = "items: [\n  a,\n  b,\n  c\n]";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      auto& arr = std::get<glz::generic::array_t>(obj["items"].data);
      expect(arr.size() == 3u);
   };

   "multiline_flow_sequence_trailing_newline"_test = [] {
      std::string yaml = "[1, 2, 3\n]";
      std::vector<int> result;
      auto rec = glz::read_yaml(result, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(result.size() == 3u);
   };
};

suite infinity_nan_tests = [] {
   "read_positive_infinity"_test = [] {
      std::string yaml = "val: .inf";
      std::map<std::string, double> result;
      auto rec = glz::read_yaml(result, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::isinf(result["val"]));
      expect(result["val"] > 0);
   };

   "read_negative_infinity"_test = [] {
      std::string yaml = "val: -.inf";
      std::map<std::string, double> result;
      auto rec = glz::read_yaml(result, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::isinf(result["val"]));
      expect(result["val"] < 0);
   };

   "read_nan"_test = [] {
      std::string yaml = "val: .nan";
      std::map<std::string, double> result;
      auto rec = glz::read_yaml(result, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::isnan(result["val"]));
   };

   "write_positive_infinity"_test = [] {
      std::map<std::string, double> data{{"val", std::numeric_limits<double>::infinity()}};
      std::string yaml;
      auto rec = glz::write_yaml(data, yaml);
      expect(!rec);
      expect(yaml.find(".inf") != std::string::npos);
      expect(yaml.find("-.inf") == std::string::npos);
   };

   "write_negative_infinity"_test = [] {
      std::map<std::string, double> data{{"val", -std::numeric_limits<double>::infinity()}};
      std::string yaml;
      auto rec = glz::write_yaml(data, yaml);
      expect(!rec);
      expect(yaml.find("-.inf") != std::string::npos);
   };

   "write_nan"_test = [] {
      std::map<std::string, double> data{{"val", std::nan("")}};
      std::string yaml;
      auto rec = glz::write_yaml(data, yaml);
      expect(!rec);
      expect(yaml.find(".nan") != std::string::npos);
   };

   "roundtrip_infinity"_test = [] {
      std::map<std::string, double> original{{"val", std::numeric_limits<double>::infinity()}};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::map<std::string, double> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::isinf(parsed["val"]));
      expect(parsed["val"] > 0);
   };

   "roundtrip_nan"_test = [] {
      std::map<std::string, double> original{{"val", std::nan("")}};
      std::string yaml;
      auto wec = glz::write_yaml(original, yaml);
      expect(!wec);

      std::map<std::string, double> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::isnan(parsed["val"]));
   };

   // Narrowing a finite double beyond float's range must not produce an infinity, which would be written as null
   "write_float32_narrowing_beyond_float_range"_test = [] {
      struct float32_opts : glz::opts
      {
         glz::float_precision float_max_write_precision{glz::float_precision::float32};
      };
      std::map<std::string, double> original{{"big", 1e100}, {"small", -1e39}};
      std::string yaml;
      expect(!glz::write<glz::set_yaml<float32_opts{}>()>(original, yaml));
      expect(yaml == "big: 1E100\nsmall: -1E39\n") << yaml;

      std::map<std::string, double> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed == original);
   };
};

suite yaml_tag_variant_tests = [] {
   "generic_tag_int"_test = [] {
      std::string yaml = "val: !!int 123";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<double>(obj["val"].data));
      expect(std::get<double>(obj["val"].data) == 123.0);
   };

   "generic_tag_float"_test = [] {
      std::string yaml = "val: !!float 1.5";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<double>(obj["val"].data));
      expect(std::get<double>(obj["val"].data) == 1.5);
   };

   "generic_tag_bool"_test = [] {
      std::string yaml = "val: !!bool true";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<bool>(obj["val"].data));
      expect(std::get<bool>(obj["val"].data) == true);
   };

   "generic_tag_null"_test = [] {
      std::string yaml = "val: !!null ~";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<glz::generic::null_t>(obj["val"].data));
   };

   "generic_tag_str"_test = [] {
      std::string yaml = "val: !!str 123";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      auto& obj = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<std::string>(obj["val"].data));
      expect(std::get<std::string>(obj["val"].data) == "123");
   };

   "generic_tag_seq"_test = [] {
      std::string yaml = "!!seq [1, 2, 3]";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::array_t>(parsed.data));
      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 3u);
   };

   "generic_tag_map"_test = [] {
      std::string yaml = "!!map {a: 1}";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(std::holds_alternative<glz::generic::object_t>(parsed.data));
   };

   "typed_tag_int"_test = [] {
      std::string yaml = "!!int 456";
      int result = 0;
      auto rec = glz::read_yaml(result, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(result == 456);
   };

   "typed_tag_str_to_string"_test = [] {
      std::string yaml = "!!str 789";
      std::string result;
      auto rec = glz::read_yaml(result, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(result == "789");
   };
};

// ============================================================
// Empty Value Tests
// ============================================================

struct two_strings
{
   std::string a{};
   std::string b{};
};

suite yaml_empty_value_tests = [] {
   "empty_value_followed_by_key"_test = [] {
      // Empty value (just newline after colon) followed by another key
      // This is valid YAML where 'a' should get an empty/default value
      std::string yaml = R"(a:
b: hello)";
      two_strings result;
      result.a = "unchanged";
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      // 'a' should be empty (default value) and 'b' should be "hello"
      expect(result.a.empty() || result.a == "unchanged")
         << "a should be empty or unchanged, got: [" << result.a << "]";
      expect(result.b == "hello") << "b should be 'hello', got: [" << result.b << "]";
   };

   "empty_value_with_comment"_test = [] {
      // Empty value with trailing comment
      std::string yaml = R"(a: # this is a comment
b: world)";
      two_strings result;
      result.a = "unchanged";
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.a.empty() || result.a == "unchanged");
      expect(result.b == "world");
   };

   "multiple_empty_values"_test = [] {
      // Multiple consecutive empty values
      std::string yaml = R"(a:
b:
)";
      two_strings result;
      result.a = "x";
      result.b = "y";
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      // Both should be empty or unchanged (default behavior)
   };

   "empty_value_at_end"_test = [] {
      // Empty value at the end of document
      std::string yaml = R"(a: test
b:)";
      two_strings result;
      result.b = "unchanged";
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.a == "test");
      expect(result.b.empty() || result.b == "unchanged");
   };

   "nested_value_properly_indented"_test = [] {
      // When value IS properly indented, it should be parsed
      std::string yaml = R"(a:
  nested_value
b: other)";
      two_strings result;
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.a == "nested_value");
      expect(result.b == "other");
   };
};

// ============================================================
// glz::generic Write Indentation Tests
// ============================================================

suite yaml_generic_write_indentation_tests = [] {
   "generic_nested_write_indentation"_test = [] {
      // Parse nested YAML into generic
      std::string yaml = R"(level1:
  level2:
    level3: deep_value)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      // Write back and verify indentation
      std::string output;
      auto wec = glz::write_yaml(parsed, output);
      expect(!wec);

      // Output should have proper indentation
      expect(output.find("level1:") != std::string::npos);
      expect(output.find("  level2:") != std::string::npos) << "level2 should be indented under level1";
      expect(output.find("    level3:") != std::string::npos) << "level3 should be indented under level2";
   };

   "generic_complex_nested_write_indentation"_test = [] {
      std::string yaml = R"(contexts:
  prototype:
    - include: scope:source.shell.bash#prototype
  main:
    - include: scope:source.shell.bash)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      std::string output;
      auto wec = glz::write_yaml(parsed, output);
      expect(!wec);

      // Verify nested structure has proper indentation
      expect(output.find("contexts:") != std::string::npos);
      // The nested keys should be indented
      expect(output.find("  main:") != std::string::npos || output.find("  prototype:") != std::string::npos)
         << "Nested keys should be indented";
   };

   "generic_roundtrip_preserves_structure"_test = [] {
      std::string yaml = R"(root:
  child1:
    grandchild: value1
  child2: value2)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      std::string output;
      auto wec = glz::write_yaml(parsed, output);
      expect(!wec);

      // Parse the output again
      glz::generic reparsed;
      auto rec2 = glz::read_yaml(reparsed, output);
      expect(!rec2) << glz::format_error(rec2, output);

      // Verify structure is preserved
      auto& root = std::get<glz::generic::object_t>(reparsed.data);
      expect(root.contains("root"));
      auto& rootObj = std::get<glz::generic::object_t>(root.at("root").data);
      expect(rootObj.contains("child1"));
      expect(rootObj.contains("child2"));
   };
};

// ============================================================
// Issue #2291: Strings starting with . or + should not be treated as numbers
// ============================================================

suite yaml_dot_prefix_string_tests = [] {
   // Test for issue #2291: strings starting with '.' should not be treated as numbers
   "generic_dot_prefixed_strings"_test = [] {
      std::string yaml = R"(file_extensions:
  - .c
  - .cpp
  - .h)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("file_extensions"));
      auto& arr = std::get<glz::generic::array_t>(root.at("file_extensions").data);
      expect(arr.size() == 3);
      expect(std::holds_alternative<std::string>(arr[0].data));
      expect(std::get<std::string>(arr[0].data) == ".c");
      expect(std::get<std::string>(arr[1].data) == ".cpp");
      expect(std::get<std::string>(arr[2].data) == ".h");
   };

   // Test that .inf, .nan are still parsed as numbers in generic context
   "generic_special_floats_still_work"_test = [] {
      std::string yaml = R"(values:
  - .inf
  - -.inf
  - .nan)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      auto& arr = std::get<glz::generic::array_t>(root.at("values").data);
      expect(arr.size() == 3);
      // In glz::generic, numbers are stored as double
      expect(std::holds_alternative<double>(arr[0].data));
      expect(std::isinf(std::get<double>(arr[0].data)));
      expect(std::get<double>(arr[0].data) > 0);
      expect(std::holds_alternative<double>(arr[1].data));
      expect(std::isinf(std::get<double>(arr[1].data)));
      expect(std::get<double>(arr[1].data) < 0);
      expect(std::holds_alternative<double>(arr[2].data));
      expect(std::isnan(std::get<double>(arr[2].data)));
   };

   // Test for inline comments after values containing special characters
   "generic_inline_comment_after_value_simple"_test = [] {
      // Simple inline comment test without backslash
      std::string yaml = R"(match: hello|world  # This is a comment)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("match"));
      expect(std::holds_alternative<std::string>(root.at("match").data));
      expect(std::get<std::string>(root.at("match").data) == "hello|world");
   };

   "generic_inline_comment_with_regex"_test = [] {
      // Test with regex-like value containing backslash
      std::string yaml = R"(match: regex  # comment)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("match"));
      expect(std::get<std::string>(root.at("match").data) == "regex");
   };

   // Test + prefixed strings (similar to . issue)
   "generic_plus_prefixed_strings"_test = [] {
      std::string yaml = R"(items:
  - +foo
  - +bar)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      auto& arr = std::get<glz::generic::array_t>(root.at("items").data);
      expect(arr.size() == 2);
      expect(std::holds_alternative<std::string>(arr[0].data));
      expect(std::get<std::string>(arr[0].data) == "+foo");
      expect(std::get<std::string>(arr[1].data) == "+bar");
   };

   // Test that +5 and .5 are still parsed as numbers
   "generic_plus_and_dot_numbers"_test = [] {
      std::string yaml = R"(values:
  - +5
  - .5
  - +.5)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      auto& arr = std::get<glz::generic::array_t>(root.at("values").data);
      expect(arr.size() == 3);
      expect(std::holds_alternative<double>(arr[0].data));
      expect(std::get<double>(arr[0].data) == 5.0);
      expect(std::holds_alternative<double>(arr[1].data));
      expect(std::get<double>(arr[1].data) == 0.5);
      expect(std::holds_alternative<double>(arr[2].data));
      expect(std::get<double>(arr[2].data) == 0.5);
   };
};

// ============================================================
// Issue #2291: Sublime Text syntax file parsing tests
// ============================================================

suite yaml_sublime_syntax_tests = [] {
   // Test for issue #2291: inline comment after regex-like value
   // From Python.sublime-syntax line 410
   // First, test a simple version without the sequence context
   "sublime_inline_comment_simple"_test = [] {
      // First verify parsing works without backslash
      std::string yaml1 = R"(match: hello|world  # comment)";
      glz::generic parsed1;
      auto rec1 = glz::read_yaml(parsed1, yaml1);
      expect(!rec1) << glz::format_error(rec1, yaml1);
      auto& root1 = std::get<glz::generic::object_t>(parsed1.data);
      expect(root1.contains("match"));
      expect(std::get<std::string>(root1.at("match").data) == "hello|world");

      // Now test with backslash (escaped regex)
      std::string yaml2 = R"(match: test\Svalue  # comment)";
      glz::generic parsed2;
      auto rec2 = glz::read_yaml(parsed2, yaml2);
      expect(!rec2) << glz::format_error(rec2, yaml2);
      auto& root2 = std::get<glz::generic::object_t>(parsed2.data);
      expect(root2.contains("match"));
      // In raw string, \S is backslash-S
      expect(std::get<std::string>(root2.at("match").data) == "test\\Svalue");
   };

   // Test a sequence item with mapping
   "sublime_sequence_mapping"_test = [] {
      std::string yaml = R"(- match: hello|world  # comment
  pop: 1)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 1);
      auto& item = std::get<glz::generic::object_t>(arr[0].data);
      expect(item.contains("match"));
      expect(std::get<std::string>(item.at("match").data) == "hello|world");
      expect(item.contains("pop"));
   };

   // Test simpler backslash in sequence
   "sublime_backslash_in_sequence"_test = [] {
      std::string yaml = R"(- match: test\Svalue
  pop: 1)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 1);
      auto& item = std::get<glz::generic::object_t>(arr[0].data);
      expect(item.contains("match"));
      expect(std::get<std::string>(item.at("match").data) == "test\\Svalue");
   };

   // Test backslash with comment in sequence
   "sublime_backslash_comment_sequence"_test = [] {
      std::string yaml = R"(- match: test\S  # comment
  pop: 1)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 1);
      auto& item = std::get<glz::generic::object_t>(arr[0].data);
      expect(item.contains("match"));
      expect(std::get<std::string>(item.at("match").data) == "test\\S");
   };

   // Test caret and pipe in sequence
   "sublime_caret_pipe"_test = [] {
      std::string yaml = R"(- match: ^|  # comment
  pop: 1)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      auto& item = std::get<glz::generic::object_t>(arr[0].data);
      expect(item.contains("match"));
      expect(std::get<std::string>(item.at("match").data) == "^|");
   };

   // Test parentheses in sequence
   "sublime_parens"_test = [] {
      std::string yaml = R"(- match: (?=test)  # comment
  pop: 1)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      auto& item = std::get<glz::generic::object_t>(arr[0].data);
      expect(item.contains("match"));
      expect(std::get<std::string>(item.at("match").data) == "(?=test)");
   };

   // Test caret-pipe-parens without backslash
   "sublime_caret_pipe_parens"_test = [] {
      std::string yaml = R"(- match: ^|(?=test)  # comment
  pop: 1)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      auto& item = std::get<glz::generic::object_t>(arr[0].data);
      expect(item.contains("match"));
      expect(std::get<std::string>(item.at("match").data) == "^|(?=test)");
   };

   // Test just parens with backslash
   "sublime_parens_backslash"_test = [] {
      std::string yaml = R"(- match: (?=\S)  # comment
  pop: 1)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      auto& item = std::get<glz::generic::object_t>(arr[0].data);
      expect(item.contains("match"));
      expect(std::get<std::string>(item.at("match").data) == "(?=\\S)");
   };

   // Test the full pattern without comment
   "sublime_full_pattern_no_comment"_test = [] {
      std::string yaml = R"(- match: ^|(?=\S)
  pop: 1)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      auto& item = std::get<glz::generic::object_t>(arr[0].data);
      expect(item.contains("match"));
      expect(std::get<std::string>(item.at("match").data) == "^|(?=\\S)");
   };

   // Test reverse order: backslash first, then caret-pipe
   "sublime_backslash_then_caretpipe"_test = [] {
      std::string yaml = R"(- match: (?=\S)|^ # comment
  pop: 1)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      auto& item = std::get<glz::generic::object_t>(arr[0].data);
      expect(item.contains("match"));
      expect(std::get<std::string>(item.at("match").data) == "(?=\\S)|^");
   };

   // Test separate: caret-pipe-parens plus backslash later
   "sublime_combo_no_backslash_in_parens"_test = [] {
      std::string yaml = R"(- match: ^|(?=X)\S # comment
  pop: 1)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      auto& item = std::get<glz::generic::object_t>(arr[0].data);
      expect(item.contains("match"));
      expect(std::get<std::string>(item.at("match").data) == "^|(?=X)\\S");
   };

   // Test as simple key-value (not in sequence)
   "sublime_pattern_simple_kv"_test = [] {
      std::string yaml = R"(match: ^|(?=\S)  # comment)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("match"));
      expect(std::get<std::string>(root.at("match").data) == "^|(?=\\S)");
   };

   // Test the full context with sequence and backslash
   "sublime_inline_comment_with_regex"_test = [] {
      std::string yaml = R"(- match: ^|(?=\S)  # Note: Ensure to highlight shebang
  pop: 1)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 1);
      auto& item = std::get<glz::generic::object_t>(arr[0].data);
      expect(item.contains("match"));
      // The value should be the regex pattern without the comment
      expect(std::get<std::string>(item.at("match").data) == "^|(?=\\S)");
      expect(item.contains("pop"));
   };

   // Test for issue #2291: file_extensions with dot-prefixed strings
   "sublime_file_extensions"_test = [] {
      std::string yaml = R"(file_extensions:
  - py
  - py3
  - pyw
  - pyi
  - .pyx
  - .pxd)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      auto& arr = std::get<glz::generic::array_t>(root.at("file_extensions").data);
      expect(arr.size() == 6);
      expect(std::get<std::string>(arr[0].data) == "py");
      expect(std::get<std::string>(arr[4].data) == ".pyx");
      expect(std::get<std::string>(arr[5].data) == ".pxd");
   };

   // Test for issue #2291: block scalar with chomping indicator
   "sublime_block_scalar_chomping"_test = [] {
      std::string yaml = R"(first_line_match: |-
  (?xi:
    ^ \#! .* \bpython\b
  ))";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("first_line_match"));
      auto& val = std::get<std::string>(root.at("first_line_match").data);
      // Block scalar with strip chomping - no trailing newline
      expect(val.find("(?xi:") != std::string::npos);
   };

   // Test for YAML directives
   "sublime_yaml_directive"_test = [] {
      std::string yaml = R"(%YAML 1.2
---
name: Python
scope: source.python)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("name"));
      expect(std::get<std::string>(root.at("name").data) == "Python");
   };

   // Test for nested structure similar to sublime-syntax contexts
   "sublime_contexts_structure"_test = [] {
      std::string yaml = R"(contexts:
  prototype:
    - include: scope:source.shell.bash#prototype
  main:
    - include: scope:source.shell.bash)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("contexts"));
      auto& contexts = std::get<glz::generic::object_t>(root.at("contexts").data);
      expect(contexts.contains("prototype"));
      expect(contexts.contains("main"));

      auto& prototype_entries = std::get<glz::generic::array_t>(contexts.at("prototype").data);
      expect(prototype_entries.size() == 1u);
      auto& prototype_entry = std::get<glz::generic::object_t>(prototype_entries[0].data);
      expect(std::get<std::string>(prototype_entry.at("include").data) == "scope:source.shell.bash#prototype");

      auto& main_entries = std::get<glz::generic::array_t>(contexts.at("main").data);
      expect(main_entries.size() == 1u);
      auto& main_entry = std::get<glz::generic::object_t>(main_entries[0].data);
      expect(std::get<std::string>(main_entry.at("include").data) == "scope:source.shell.bash");
   };

   "sublime_shell_unix_generic_roundtrip"_test = [] {
      std::string yaml = R"(---
name: Shell-Unix-Generic
hidden: true
scope: source.shell
contexts:
  prototype:
    - include: scope:source.shell.bash#prototype
  main:
    - include: scope:source.shell.bash)";

      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      std::string output;
      auto wec = glz::write_yaml(parsed, output);
      expect(!wec);

      glz::generic reparsed;
      auto rec2 = glz::read_yaml(reparsed, output);
      expect(!rec2) << glz::format_error(rec2, output);

      auto& root = std::get<glz::generic::object_t>(reparsed.data);
      expect(std::get<std::string>(root.at("name").data) == "Shell-Unix-Generic");
      expect(std::get<bool>(root.at("hidden").data) == true);
      expect(std::get<std::string>(root.at("scope").data) == "source.shell");

      auto& contexts = std::get<glz::generic::object_t>(root.at("contexts").data);
      auto& prototype_entries = std::get<glz::generic::array_t>(contexts.at("prototype").data);
      auto& prototype_entry = std::get<glz::generic::object_t>(prototype_entries[0].data);
      expect(std::get<std::string>(prototype_entry.at("include").data) == "scope:source.shell.bash#prototype");
   };

   "sublime_hash_separator_after_block_scalar"_test = [] {
      std::string yaml = R"(variables:
  magic_variables: |-
    (?x: __(?:
    | class
    )__\b )

##############################################################################

contexts:
  main:
    - match: '')";

      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("variables"));
      expect(root.contains("contexts"));
   };
};

// Tests for multiline plain scalar folding (issue #2291)
suite yaml_multiline_plain_scalar_tests = [] {
   // Test multiline value where content starts on next line after key
   "multiline_scope_value"_test = [] {
      std::string yaml = R"(- match: '(\.)'
  scope:
    meta.statement.conditional.case.python
    keyword.control.conditional.case.python)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 1);
      auto& item = std::get<glz::generic::object_t>(arr[0].data);
      expect(item.contains("scope"));
      // The two lines should be folded with a space
      expect(std::get<std::string>(item.at("scope").data) ==
             "meta.statement.conditional.case.python keyword.control.conditional.case.python");
   };

   // Test that sequence items at same indent don't get folded
   "sequence_items_not_folded"_test = [] {
      std::string yaml = R"(- hello
- world
- test)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 3);
      expect(std::get<std::string>(arr[0].data) == "hello");
      expect(std::get<std::string>(arr[1].data) == "world");
      expect(std::get<std::string>(arr[2].data) == "test");
   };

   // Continuation lines with "- " deeper than the sequence dash column are scalar content.
   // This should hold for all items, not just the first one.
   "sequence_dash_continuation_applies_to_all_items"_test = [] {
      std::string yaml = R"(- one
  - keep
- two
  - keep2
)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 2);
      expect(std::get<std::string>(arr[0].data) == "one - keep");
      expect(std::get<std::string>(arr[1].data) == "two - keep2");
   };

   "sequence_dash_continuation_in_mapping_value"_test = [] {
      std::string yaml = R"(k:
  - one
    - keep
  - two
    - keep2
)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      auto& arr = std::get<glz::generic::array_t>(root.at("k").data);
      expect(arr.size() == 2);
      expect(std::get<std::string>(arr[0].data) == "one - keep");
      expect(std::get<std::string>(arr[1].data) == "two - keep2");
   };

   // Test that mapping keys at same indent don't get folded
   "mapping_keys_not_folded"_test = [] {
      std::string yaml = R"(key1: value1
key2: value2)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.size() == 2);
      expect(std::get<std::string>(root.at("key1").data) == "value1");
      expect(std::get<std::string>(root.at("key2").data) == "value2");
   };

   // Test three-line multiline scalar
   "three_line_multiline_scalar"_test = [] {
      std::string yaml = R"(key:
  line one
  line two
  line three)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("key"));
      expect(std::get<std::string>(root.at("key").data) == "line one line two line three");
   };
};

suite yaml_explicit_key_indent_tests = [] {
   // Explicit-key value indicators must be at the key entry indentation.
   "explicit_key_value_indicator_cannot_be_deeper_indented"_test = [] {
      std::string yaml = R"(? key
  : value
)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(bool(rec));
   };

   // Same rule for anchor-only explicit keys ("? &a").
   "explicit_anchor_key_value_indicator_cannot_be_deeper_indented"_test = [] {
      std::string yaml = R"(? &a
  : value
)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(bool(rec));
   };

   // yaml-test-suite M2N8-00
   "explicit_key_inline_colon_is_mapping_key_node"_test = [] {
      std::string yaml = R"(- ? : x)";
      glz::generic parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("WRITE_ERR");
      expect(json == R"([{"{\"\":\"x\"}":null}])") << json;
   };

   // yaml-test-suite SM9W-00
   "single_dash_stream_is_sequence_with_null_item"_test = [] {
      std::string yaml = R"(-)";
      glz::generic parsed{};
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto json = glz::write_json(parsed).value_or("WRITE_ERR");
      expect(json == R"([null])") << json;
   };
};

// Tests for boolean-like string values (issue #2291)
suite yaml_boolean_like_string_tests = [] {
   // Test that "False\b" is treated as a string, not a boolean
   "false_with_backslash_b"_test = [] {
      std::string yaml = R"(match: False\b)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("match"));
      expect(std::holds_alternative<std::string>(root.at("match").data));
      expect(std::get<std::string>(root.at("match").data) == "False\\b");
   };

   // Test that "True\b" is treated as a string, not a boolean
   "true_with_backslash_b"_test = [] {
      std::string yaml = R"(match: True\b)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("match"));
      expect(std::holds_alternative<std::string>(root.at("match").data));
      expect(std::get<std::string>(root.at("match").data) == "True\\b");
   };

   // Test that "Null\b" is treated as a string, not null
   "null_with_backslash_b"_test = [] {
      std::string yaml = R"(match: Null\b)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("match"));
      expect(std::holds_alternative<std::string>(root.at("match").data));
      expect(std::get<std::string>(root.at("match").data) == "Null\\b");
   };

   // Test that "true#comment" is treated as a string (not a boolean)
   "true_hash_comment_is_string"_test = [] {
      std::string yaml = R"(match: true#comment)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("match"));
      expect(std::holds_alternative<std::string>(root.at("match").data));
      expect(std::get<std::string>(root.at("match").data) == "true#comment");
   };

   // Test that "false#comment" is treated as a string (not a boolean)
   "false_hash_comment_is_string"_test = [] {
      std::string yaml = R"(match: false#comment)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("match"));
      expect(std::holds_alternative<std::string>(root.at("match").data));
      expect(std::get<std::string>(root.at("match").data) == "false#comment");
   };

   // Test that "null#comment" is treated as a string (not null)
   "null_hash_comment_is_string"_test = [] {
      std::string yaml = R"(match: null#comment)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("match"));
      expect(std::holds_alternative<std::string>(root.at("match").data));
      expect(std::get<std::string>(root.at("match").data) == "null#comment");
   };

   // Test that plain "False" is still treated as a boolean
   "plain_false_is_boolean"_test = [] {
      std::string yaml = R"(value: False)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("value"));
      expect(std::holds_alternative<bool>(root.at("value").data));
      expect(std::get<bool>(root.at("value").data) == false);
   };

   // Test that plain "True" is still treated as a boolean
   "plain_true_is_boolean"_test = [] {
      std::string yaml = R"(value: True)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(root.contains("value"));
      expect(std::holds_alternative<bool>(root.at("value").data));
      expect(std::get<bool>(root.at("value").data) == true);
   };

   // Test "False" followed by comment is still boolean
   "false_with_comment_is_boolean"_test = [] {
      std::string yaml = R"(value: False # comment)";
      glz::generic parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);

      auto& root = std::get<glz::generic::object_t>(parsed.data);
      expect(std::holds_alternative<bool>(root.at("value").data));
      expect(std::get<bool>(root.at("value").data) == false);
   };
};

// Tests for block scalar followed by another key in same mapping
struct block_scalar_sibling_struct
{
   std::string k1{};
   std::string k2{};
};

suite yaml_block_scalar_sibling_tests = [] {
   // Issue: Block scalar followed by another key at same indent level loses k2
   "block_scalar_sibling_key_in_sequence"_test = [] {
      std::string yaml = R"(- k1: |
    a
    b
  k2: c)";
      std::vector<block_scalar_sibling_struct> result;
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.size() == 1u);
      expect(result[0].k1 == "a\nb\n") << "k1 was: " << result[0].k1;
      expect(result[0].k2 == "c") << "k2 was: " << result[0].k2;
   };

   "block_scalar_sibling_key_in_sequence_generic"_test = [] {
      std::string yaml = R"(- k1: |
    a
    b
  k2: c)";
      glz::generic parsed;
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      auto& arr = std::get<glz::generic::array_t>(parsed.data);
      expect(arr.size() == 1u);
      auto& obj = std::get<glz::generic::object_t>(arr[0].data);
      expect(obj.count("k1") == 1u);
      expect(obj.count("k2") == 1u);
      expect(std::get<std::string>(obj.at("k1").data) == "a\nb\n")
         << "k1 was: " << std::get<std::string>(obj.at("k1").data);
      expect(std::get<std::string>(obj.at("k2").data) == "c") << "k2 was: " << std::get<std::string>(obj.at("k2").data);
   };

   // yaml-test-suite 4WA9: explicit block-scalar indentation in a sequence mapping.
   "block_scalar_explicit_indent_sibling_key_4WA9"_test = [] {
      std::string yaml = R"(- aaa: |2
    xxx
  bbb: |
    xxx
)";
      glz::generic parsed;
      auto ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);

      std::string json;
      (void)glz::write_json(parsed, json);
      expect(json == R"([{"aaa":"xxx\n","bbb":"xxx\n"}])") << "json was: " << json;
   };

   "block_scalar_sibling_key_simple"_test = [] {
      std::string yaml = R"(k1: |
  a
  b
k2: c)";
      block_scalar_sibling_struct result;
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.k1 == "a\nb\n") << "k1 was: " << result.k1;
      expect(result.k2 == "c") << "k2 was: " << result.k2;
   };
};

suite yaml_quoted_string_folding_tests = [] {
   // Issue: Quoted strings should fold line breaks
   // Single newline -> space, double newline -> single newline
   // Backslash at end of line (double-quoted only) -> no space
   "double_quoted_line_folding"_test = [] {
      // Note: trailing spaces on some lines are significant
      std::string yaml = R"(- "very \"long\"
  'string' with

  paragraph gap, \n and
  s\
  p\
  a\
  c\
  e\
  s.")";
      std::vector<std::string> result;
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.size() == 1u);
      // Expected: line breaks fold to spaces, blank line becomes \n, \n is literal newline, \ at end of line means no
      // space
      expect(result[0] == "very \"long\" 'string' with\nparagraph gap, \n and spaces.") << "got: " << result[0];
   };

   "single_quoted_line_folding"_test = [] {
      std::string yaml = R"(- 'very "long"
  ''string'' with

  paragraph gap, \n and
  spaces.')";
      std::vector<std::string> result;
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.size() == 1u);
      // Expected: line breaks fold to spaces, blank line becomes \n, \n is literal (two chars), trailing spaces trimmed
      expect(result[0] == "very \"long\" 'string' with\nparagraph gap, \\n and spaces.") << "got: " << result[0];
   };

   "double_quoted_simple_folding"_test = [] {
      std::string yaml = R"("hello
  world")";
      std::string result;
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result == "hello world") << "got: " << result;
   };

   "single_quoted_simple_folding"_test = [] {
      std::string yaml = R"('hello
  world')";
      std::string result;
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result == "hello world") << "got: " << result;
   };

   "double_quoted_blank_line_becomes_newline"_test = [] {
      std::string yaml = R"("line1

  line2")";
      std::string result;
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result == "line1\nline2") << "got: " << result;
   };

   "double_quoted_backslash_continuation"_test = [] {
      std::string yaml = R"("no\
  space")";
      std::string result;
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result == "nospace") << "got: " << result;
   };

   // Test from StackOverflow answer with trailing whitespace on lines
   // Trailing whitespace before a line break is trimmed in YAML quoted strings
   "stackoverflow_example_double_quoted"_test = [] {
      // Note: there are trailing spaces after "and" on line 5 - these get trimmed
      std::string yaml =
         "- \"very \\\"long\\\"\n"
         "  'string' with\n"
         "\n"
         "  paragraph gap, \\n and        \n"
         "  s\\\n"
         "  p\\\n"
         "  a\\\n"
         "  c\\\n"
         "  e\\\n"
         "  s.\"";
      std::vector<std::string> result;
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.size() == 1u);
      // Trailing spaces are trimmed, backslash continuations should work
      expect(result[0] == "very \"long\" 'string' with\nparagraph gap, \n and spaces.") << "got: " << result[0];
   };

   "yaml_map_multiline_string_indent"_test = [] {
      // Multiline string values in nested maps must be indented deeper than the
      // map key, otherwise the block scalar content merges with sibling entries.
      map_member_struct obj;
      obj.title = "test";
      obj.data["alpha"] = "line1\nline2";
      obj.data["beta"] = "hello";

      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);

      const std::string expected = R"(title: test
data:
  alpha: |-
    line1
    line2

  beta: hello
)";
      expect(yaml == expected);

      map_member_struct result{};
      ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.data["alpha"] == "line1\nline2");
      expect(result.data["beta"] == "hello");
   };

   "yaml_optional_multiline_string_indent"_test = [] {
      // std::optional<std::string> with multiline content in a nested struct
      // must pass the correct indent_level so the block scalar content lines
      // are indented deeper than the key.
      optional_string_outer obj;
      obj.title = "test";
      obj.nested.desc = "line1\nline2";
      obj.nested.count = 42;

      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);

      const std::string expected = R"(title: test
nested:
  desc: |-
    line1
    line2

  count: 42
)";
      expect(yaml == expected);

      optional_string_outer result{};
      ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.nested.desc.has_value());
      expect(result.nested.desc.value() == "line1\nline2");
      expect(result.nested.count == 42);
   };

   "yaml_carriage_return_string_roundtrip"_test = [] {
      // Strings containing \r must use double-quoted style so the \r is escaped.
      // Single-quoted style treats \r as a line break and folds it to a space.
      simple_struct obj;
      obj.name = "hello\rworld";
      obj.x = 1;
      obj.y = 2.0;

      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);

      const std::string expected = "x: 1\ny: 2\nname: \"hello\\rworld\"\n";
      expect(yaml == expected);

      simple_struct result{};
      ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.name == "hello\rworld");
   };

   "yaml_trailing_whitespace_roundtrip"_test = [] {
      // Strings with trailing whitespace must be quoted when written,
      // because the YAML reader trims trailing whitespace from plain scalars.
      simple_struct obj;
      obj.name = "hello ";
      obj.x = 1;
      obj.y = 2.0;

      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);

      const std::string expected = R"(x: 1
y: 2
name: 'hello '
)";
      expect(yaml == expected);

      simple_struct result{};
      ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.name == "hello ");
   };

   "yaml_sequence_multiline_string_indent"_test = [] {
      // Multiline strings inside a vector<string> in a nested struct must
      // use the correct indent_level for block scalar content.
      // write_block_sequence dispatches strings through serialize<YAML>::op
      // which defaults indent_level=0, producing wrong indentation.
      seq_string_struct obj;
      obj.title = "test";
      obj.items = {"line1\nline2", "simple"};

      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);

      // Items are at indent_level=1, so block scalar content should be at 4 spaces
      const std::string expected = R"(title: test
items:
  - |-
    line1
    line2

  - simple
)";
      expect(yaml == expected) << "got:\n" << yaml;

      // Round-trip
      seq_string_struct result{};
      ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.title == "test");
      expect(result.items.size() == 2u);
      expect(result.items[0] == "line1\nline2");
      expect(result.items[1] == "simple");
   };

   "yaml_multiline_with_carriage_return"_test = [] {
      // A string containing both \n and \r must NOT use block scalar style,
      // because block scalars have no escape mechanism and \r would be
      // treated as a line break by the parser. Must use double-quoted style.
      simple_struct obj;
      obj.x = 1;
      obj.y = 2.0;
      obj.name = "line1\nline2\rline3";

      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);

      const std::string expected = "x: 1\ny: 2\nname: \"line1\\nline2\\rline3\"\n";
      expect(yaml == expected) << "got:\n" << yaml;

      // Round-trip
      simple_struct result{};
      ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.name == "line1\nline2\rline3");
   };

   "yaml_empty_map_roundtrip"_test = [] {
      // An empty map field in a struct must serialize as {} (flow style),
      // not as a bare "key:" with no value, which YAML treats as null.
      map_member_struct obj;
      obj.title = "test";
      // obj.data is default-constructed (empty map)

      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);

      const std::string expected = R"(title: test
data: {}
)";
      expect(yaml == expected) << "got:\n" << yaml;

      // Round-trip
      map_member_struct result{};
      ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.title == "test");
      expect(result.data.empty());
   };

   "stackoverflow_example_single_quoted"_test = [] {
      // Note: there are trailing spaces after "and" on line 5 - these get trimmed
      std::string yaml =
         "- 'very \"long\"\n"
         "  ''string'' with\n"
         "\n"
         "  paragraph gap, \\n and        \n"
         "  spaces.'";
      std::vector<std::string> result;
      auto ec = glz::read_yaml(result, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(result.size() == 1u);
      // In single-quoted, \n is literal two chars, trailing spaces trimmed
      expect(result[0] == "very \"long\" 'string' with\nparagraph gap, \\n and spaces.") << "got: " << result[0];
   };
};

suite optional_vector_round_trip_tests = [] {
   "optional vector round trip"_test = [] {
      optional_vector_struct obj{};
      obj.x = 42;
      obj.items = std::vector<int>{1, 2, 3};
      obj.name = "hello";

      std::string yaml;
      auto wec = glz::write_yaml(obj, yaml);
      expect(!wec);

      optional_vector_struct parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.x == 42);
      expect(parsed.items.has_value());
      expect(parsed.items->size() == 3u);
      if (parsed.items && parsed.items->size() == 3) {
         expect((*parsed.items)[0] == 1);
         expect((*parsed.items)[1] == 2);
         expect((*parsed.items)[2] == 3);
      }
      expect(parsed.name == "hello");
   };
};

struct optional_map_struct
{
   int x{};
   std::optional<std::map<std::string, int>> m{};
};

template <>
struct glz::meta<optional_map_struct>
{
   using T = optional_map_struct;
   static constexpr auto value = object("x", &T::x, "m", &T::m);
};

suite nullable_in_collections_tests = [] {
   "vector of optional string round trip"_test = [] {
      std::vector<std::optional<std::string>> obj{"hello", "line1\nline2", std::nullopt, "world"};

      std::string yaml;
      auto wec = glz::write_yaml(obj, yaml);
      expect(!wec);

      std::vector<std::optional<std::string>> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 4u);
      if (parsed.size() == 4) {
         expect(parsed[0].has_value() && *parsed[0] == "hello");
         expect(parsed[1].has_value() && *parsed[1] == "line1\nline2");
         expect(!parsed[2].has_value());
         expect(parsed[3].has_value() && *parsed[3] == "world");
      }
   };

   "map of optional string round trip"_test = [] {
      std::map<std::string, std::optional<std::string>> obj{
         {"a", "line1\nline2"}, {"b", std::nullopt}, {"c", "simple"}};

      std::string yaml;
      auto wec = glz::write_yaml(obj, yaml);
      expect(!wec);

      std::map<std::string, std::optional<std::string>> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 3u);
      expect(parsed["a"].has_value() && *parsed["a"] == "line1\nline2");
      expect(!parsed["b"].has_value());
      expect(parsed["c"].has_value() && *parsed["c"] == "simple");
   };

   "optional empty map in struct round trip"_test = [] {
      optional_map_struct obj{};
      obj.x = 42;
      obj.m = std::map<std::string, int>{}; // engaged but empty

      std::string yaml;
      auto wec = glz::write_yaml(obj, yaml);
      expect(!wec);

      optional_map_struct parsed{};
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.x == 42);
      expect(parsed.m.has_value()) << "engaged empty map should round-trip as engaged";
   };
};

suite nullable_empty_container_in_collections_tests = [] {
   "map of optional empty map round trip"_test = [] {
      std::map<std::string, std::optional<std::map<std::string, int>>> obj{{"a", std::map<std::string, int>{}}};

      std::string yaml;
      auto wec = glz::write_yaml(obj, yaml);
      expect(!wec);

      std::map<std::string, std::optional<std::map<std::string, int>>> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.count("a") == 1u);
      expect(parsed["a"].has_value()) << "engaged empty map inside map should round-trip as engaged";
   };

   "vector of optional empty map round trip"_test = [] {
      std::vector<std::optional<std::map<std::string, int>>> obj{std::map<std::string, int>{}};

      std::string yaml;
      auto wec = glz::write_yaml(obj, yaml);
      expect(!wec);

      std::vector<std::optional<std::map<std::string, int>>> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 1u);
      if (parsed.size() == 1u) {
         expect(parsed[0].has_value()) << "engaged empty map inside vector should round-trip as engaged";
      }
   };
};

// Test that glz::read with opts{.format = YAML} works (issue #2380)
suite generic_read_yaml_format = [] {
   "glz::read with format YAML"_test = [] {
      constexpr auto options = glz::opts{.format = glz::YAML};

      std::string yaml = R"(name: John
age: 30)";

      std::map<std::string, glz::generic> obj;
      auto ec = glz::read<options>(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.size() == 2u);
   };

   "glz::read generic with format YAML"_test = [] {
      constexpr auto options = glz::opts{.format = glz::YAML};

      std::string yaml = "hello";

      glz::generic obj;
      auto ec = glz::read<options>(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
   };

   "glz::read with format YAML vector"_test = [] {
      constexpr auto options = glz::opts{.format = glz::YAML};

      std::string yaml = R"(- 1
- 2
- 3)";

      std::vector<int> obj;
      auto ec = glz::read<options>(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.size() == 3u);
      expect(obj == std::vector<int>{1, 2, 3});
   };
};

suite yaml_compact_sequence_tests = [] {
   "write_compact_sequence_of_objects"_test = [] {
      std::vector<simple_struct> vec{{1, 2.0, "a"}, {3, 4.0, "b"}};
      std::string yaml;
      auto ec = glz::write_yaml(vec, yaml);
      expect(!ec);
      // First key should be inline after dash: "- x:" not "-\n  x:"
      expect(yaml.find("- x:") != std::string::npos) << yaml;
      expect(yaml.find("-\n") == std::string::npos) << "should not have expanded dash";
   };

   "write_compact_sequence_roundtrip"_test = [] {
      std::vector<simple_struct> original{{1, 2.0, "a"}, {3, 4.0, "b"}};
      std::string yaml;
      auto ec = glz::write_yaml(original, yaml);
      expect(!ec);

      std::vector<simple_struct> parsed;
      ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed.size() == 2u);
      expect(parsed[0].x == 1);
      expect(parsed[0].name == "a");
      expect(parsed[1].x == 3);
      expect(parsed[1].name == "b");
   };

   "write_compact_nested_sequence_of_objects"_test = [] {
      nested_struct obj{"hello", {1, 2.0, "inner"}, {10, 20}};
      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec);
      // numbers sequence should have simple scalars (no compaction needed)
      expect(yaml.find("- 10") != std::string::npos);
   };

   "write_compact_sequence_in_struct_roundtrip"_test = [] {
      // nested_struct has a vector<int> (simple sequence) and nested object
      nested_struct original{"eng", {1, 2.0, "Alice"}, {10, 20, 30}};
      std::string yaml;
      auto ec = glz::write_yaml(original, yaml);
      expect(!ec);

      nested_struct parsed{};
      ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed.title == "eng");
      expect(parsed.data.x == 1);
      expect(parsed.data.name == "Alice");
      expect(parsed.numbers == std::vector<int>{10, 20, 30});
   };

   "write_compact_optional_objects_in_sequence"_test = [] {
      std::vector<std::optional<simple_struct>> vec{simple_struct{1, 2.0, "a"}, std::nullopt};
      std::string yaml;
      auto ec = glz::write_yaml(vec, yaml);
      expect(!ec);
      expect(yaml.find("- x:") != std::string::npos) << yaml;
      expect(yaml.find("- null") != std::string::npos) << yaml;

      std::vector<std::optional<simple_struct>> parsed;
      ec = glz::read_yaml(parsed, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(parsed.size() == 2u);
      expect(parsed[0].has_value());
      expect(parsed[0]->x == 1);
      expect(!parsed[1].has_value());
   };
};

suite yaml_skip_tests = [] {
   "yaml_write_skip_excludes_field"_test = [] {
      yaml_skip_struct obj{"abc", "top_secret", 42};
      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec);
      expect(yaml.find("id: abc") != std::string::npos);
      expect(yaml.find("count: 42") != std::string::npos);
      expect(yaml.find("secret") == std::string::npos) << "secret field should be skipped";
   };

   // Flow style writes the same fields as block style, so a field meta::skip excludes is excluded
   // from both -- and the excluded field's writer is never instantiated in either.
   "yaml_write_skip_excludes_field_in_flow_style"_test = [] {
      yaml_skip_struct obj{"abc", "top_secret", 42};
      std::string yaml;
      expect(!glz::write<glz::yaml::yaml_opts{.flow_style = true}>(obj, yaml));
      expect(yaml == R"({id: abc, count: 42})") << yaml;
   };

   "yaml_write_skip_if_excludes_default_value"_test = [] {
      yaml_skip_if_struct obj{"Alice", 0, "NYC"};
      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec);
      expect(yaml.find("name: Alice") != std::string::npos);
      expect(yaml.find("city: NYC") != std::string::npos);
      expect(yaml.find("age") == std::string::npos) << "age should be skipped when 0";
   };

   "yaml_write_skip_if_includes_nondefault_value"_test = [] {
      yaml_skip_if_struct obj{"Bob", 30, "LA"};
      std::string yaml;
      auto ec = glz::write_yaml(obj, yaml);
      expect(!ec);
      expect(yaml.find("name: Bob") != std::string::npos);
      expect(yaml.find("age: 30") != std::string::npos);
      expect(yaml.find("city: LA") != std::string::npos);
   };

   // A field meta::skip excludes from parsing still owns its key: its entry is consumed and
   // discarded, leaving the member at whatever value it already held.
   "yaml_read_skip_ignores_field"_test = [] {
      yaml_skip_struct obj{"", "untouched", 0};
      const std::string yaml = "id: abc\nsecret: leaked\ncount: 42\n";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.id == "abc");
      expect(obj.secret == "untouched") << obj.secret;
      expect(obj.count == 42);
   };

   "yaml_read_skip_ignores_field_in_flow_style"_test = [] {
      yaml_skip_struct obj{"", "untouched", 0};
      const std::string yaml = "{id: abc, secret: leaked, count: 42}";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.id == "abc");
      expect(obj.secret == "untouched") << obj.secret;
      expect(obj.count == 42);
   };

   // The skipped entry's value may be a block that spans following lines. All of it belongs to the
   // skipped key, and the sibling entry after it must still be parsed.
   "yaml_read_skip_ignores_nested_block_value"_test = [] {
      yaml_skip_struct obj{"", "untouched", 0};
      const std::string yaml = R"(id: abc
secret:
  nested: value
  items:
    - 1
    - 2
count: 42
)";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.id == "abc");
      expect(obj.secret == "untouched") << obj.secret;
      expect(obj.count == 42);
   };

   // A skipped key is a known key, so it is accepted rather than rejected as unknown
   "yaml_read_skip_with_error_on_unknown_keys"_test = [] {
      yaml_skip_struct obj{"", "untouched", 0};
      const std::string yaml = "id: abc\nsecret: leaked\ncount: 42\n";
      expect(!glz::read<glz::yaml::yaml_opts{.error_on_unknown_keys = true}>(obj, yaml));
      expect(obj.id == "abc");
      expect(obj.secret == "untouched") << obj.secret;
      expect(obj.count == 42);
   };

   // error_on_missing_keys must not require a field that parsing skips
   "yaml_read_skip_not_required_by_error_on_missing_keys"_test = [] {
      yaml_skip_struct obj{"", "untouched", 0};
      const std::string yaml = "id: abc\ncount: 42\n";
      expect(!glz::read<glz::yaml::yaml_opts{.error_on_missing_keys = true}>(obj, yaml));
      expect(obj.id == "abc");
      expect(obj.secret == "untouched") << obj.secret;
      expect(obj.count == 42);
   };

   // An implicit "key: value" pair inside a flow collection is read by the block-mapping parser in
   // flow context, where the value ends at ',' or ']' rather than at a column. A skipped value must
   // stop at those delimiters too, or the rest of the collection goes with it.
   "yaml_read_skip_in_implicit_flow_pair"_test = [] {
      std::vector<yaml_skip_struct> v;
      const std::string yaml = "[secret: leaked, id: abc]";
      auto ec = glz::read_yaml(v, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(v.size() == 2u) << v.size();
      if (v.size() == 2u) {
         expect(v[0].secret == "") << v[0].secret;
         expect(v[1].id == "abc") << v[1].id;
      }
   };

   // A skipped key that begins mid-line ("- key: value") is measured against the enclosing
   // mapping's column, not its own, so its value must not swallow the siblings that follow it.
   "yaml_read_skip_first_key_of_sequence_entry"_test = [] {
      std::vector<yaml_skip_struct> v;
      const std::string yaml = R"(- secret: leaked
  id: abc
  count: 42
- secret: also_leaked
  id: def
  count: 7
)";
      auto ec = glz::read_yaml(v, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(v.size() == 2u) << v.size();
      if (v.size() == 2u) {
         expect(v[0].id == "abc") << v[0].id;
         expect(v[0].count == 42);
         expect(v[0].secret == "") << v[0].secret;
         expect(v[1].id == "def") << v[1].id;
         expect(v[1].count == 7);
      }
   };

   // Same shape, but the skipped value is a block that begins on the following lines
   "yaml_read_skip_nested_value_in_sequence_entry"_test = [] {
      std::vector<yaml_skip_struct> v;
      const std::string yaml = R"(- secret:
    nested: value
  id: abc
  count: 42
)";
      auto ec = glz::read_yaml(v, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(v.size() == 1u) << v.size();
      if (v.size() == 1u) {
         expect(v[0].id == "abc") << v[0].id;
         expect(v[0].count == 42);
      }
   };

   // A multi-line plain scalar under a skipped key folds its deeper continuation lines, then ends
   // at the first line that reads as a sibling entry
   "yaml_read_skip_multiline_plain_scalar"_test = [] {
      yaml_skip_struct obj{};
      const std::string yaml = R"(secret: first
  continued
id: abc
count: 42
)";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.id == "abc") << obj.id;
      expect(obj.count == 42);
   };

   // The skipped value's own deeper entries belong to it, including a nested block that returns to
   // the value's column. Under error_on_unknown_keys a value cut short would surface as a spurious
   // unknown key, so this pins the skip to consume exactly the value and no more.
   "yaml_read_skip_nested_value_returning_to_its_column"_test = [] {
      yaml_skip_struct obj{};
      const std::string yaml = R"(secret:
  first:
    deep: 1
  second: 2
id: abc
count: 42
)";
      expect(!glz::read<glz::yaml::yaml_opts{.error_on_unknown_keys = true}>(obj, yaml))
         << "the skipped value's own entries must not be reported as unknown keys";
      expect(obj.id == "abc") << obj.id;
      expect(obj.count == 42);
   };

   // An indentless sequence sits at its key's column, where only the dash separates it from the
   // skipped key's siblings
   "yaml_read_skip_indentless_sequence_value"_test = [] {
      yaml_skip_struct obj{};
      const std::string yaml = R"(secret:
- 1
- 2
id: abc
count: 42
)";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.id == "abc") << obj.id;
      expect(obj.count == 42);
   };

   // A plain scalar in flow context folds across lines, so a skipped one must consume its
   // continuation rather than leave it to be read as the mapping's next entry
   "yaml_read_skip_multiline_flow_scalar"_test = [] {
      yaml_skip_struct obj{};
      const std::string yaml = "{id: abc, secret: foo\n  bar, count: 42}";
      auto ec = glz::read_yaml(obj, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(obj.id == "abc") << obj.id;
      expect(obj.count == 42);
      expect(obj.secret == "") << obj.secret;
   };

   // A skip() that fires only on parse excludes nothing from serialization
   "yaml_skip_on_parse_leaves_serialization_untouched"_test = [] {
      yaml_skip_on_parse_struct obj{"data", "computed_value", 1};
      std::string yaml;
      expect(!glz::write_yaml(obj, yaml));
      expect(yaml.find("name: data") != std::string::npos) << yaml;
      expect(yaml.find("computed: computed_value") != std::string::npos) << yaml;
      expect(yaml.find("version: 1") != std::string::npos) << yaml;

      const std::string input = "name: new\ncomputed: ignored\nversion: 2\n";
      auto ec = glz::read_yaml(obj, input);
      expect(!ec) << glz::format_error(ec, input);
      expect(obj.name == "new");
      expect(obj.computed == "computed_value") << obj.computed;
      expect(obj.version == 2);
   };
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

// Tagged variants: a meta::tag discriminator key selects the alternative (meta::ids names each
// type). Mirrors the JSON behavior so the same definitions round-trip across both formats.
namespace yaml_tagged_variant_tests
{
   struct put_action
   {
      std::map<std::string, int> data{};
      bool operator==(const put_action&) const = default;
   };
   struct delete_action
   {
      std::string data{};
      bool operator==(const delete_action&) const = default;
   };

   using tagged_variant = std::variant<put_action, delete_action>;

   // Automatic ids (default to glz::name_v) plus a monostate "none" alternative.
   using tagged_variant_auto = std::variant<put_action, delete_action, std::monostate>;

   // The discriminator name is also a member of each alternative.
   struct option_a
   {
      std::string tag{};
      int a{};
      bool operator==(const option_a&) const = default;
   };
   struct option_b
   {
      std::string tag{};
      int a{};
      bool operator==(const option_b&) const = default;
   };
   using tagged_object = std::variant<option_a, option_b>;

   // Integral discriminator ids.
   struct event_open
   {
      int fd{};
      bool operator==(const event_open&) const = default;
   };
   struct event_close
   {
      std::string reason{};
      bool operator==(const event_close&) const = default;
   };
   using int_tagged = std::variant<event_open, event_close>;

   struct holder
   {
      tagged_variant v{};
      bool operator==(const holder&) const = default;
   };
}

template <>
struct glz::meta<yaml_tagged_variant_tests::put_action>
{
   using T = yaml_tagged_variant_tests::put_action;
   static constexpr auto value = object("data", &T::data);
};
template <>
struct glz::meta<yaml_tagged_variant_tests::delete_action>
{
   using T = yaml_tagged_variant_tests::delete_action;
   static constexpr auto value = object("data", &T::data);
};
template <>
struct glz::meta<yaml_tagged_variant_tests::tagged_variant>
{
   static constexpr std::string_view tag = "action";
   static constexpr auto ids = std::array{"PUT", "DELETE"};
};
template <>
struct glz::meta<yaml_tagged_variant_tests::tagged_variant_auto>
{
   static constexpr std::string_view tag = "type";
   static constexpr auto ids = std::array{"PUT", "DELETE", "NONE"};
};
template <>
struct glz::meta<yaml_tagged_variant_tests::option_a>
{
   using T = yaml_tagged_variant_tests::option_a;
   static constexpr auto value = object("tag", &T::tag, "a", &T::a);
};
template <>
struct glz::meta<yaml_tagged_variant_tests::option_b>
{
   using T = yaml_tagged_variant_tests::option_b;
   static constexpr auto value = object("tag", &T::tag, "a", &T::a);
};
template <>
struct glz::meta<yaml_tagged_variant_tests::tagged_object>
{
   static constexpr std::string_view tag = "tag";
   static constexpr auto ids = std::array{"A", "B"};
};
template <>
struct glz::meta<yaml_tagged_variant_tests::event_open>
{
   using T = yaml_tagged_variant_tests::event_open;
   static constexpr auto value = object("fd", &T::fd);
};
template <>
struct glz::meta<yaml_tagged_variant_tests::event_close>
{
   using T = yaml_tagged_variant_tests::event_close;
   static constexpr auto value = object("reason", &T::reason);
};
template <>
struct glz::meta<yaml_tagged_variant_tests::int_tagged>
{
   static constexpr std::string_view tag = "code";
   static constexpr auto ids = std::array{10, 20};
};
template <>
struct glz::meta<yaml_tagged_variant_tests::holder>
{
   using T = yaml_tagged_variant_tests::holder;
   static constexpr auto value = object("v", &T::v);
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
      const auto written = glz::write_yaml(original);
      expect(written.has_value());
      expect(written.value() == "- a: 1\n- b: 2\n") << written.value();

      std::vector<std::pair<std::string, int>> parsed{};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed == original);
   };

   "block sequence of pairs holding sequences"_test = [] {
      const std::vector<std::pair<std::string, std::vector<int>>> original{{"a", {1, 2}}, {"b", {3}}};
      const auto written = glz::write_yaml(original);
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

namespace i2827
{
   struct member_t
   {
      std::optional<int> chance{};
      bool operator==(const member_t&) const = default;
   };

   struct slot_t
   {
      std::map<std::string, member_t> members{};
      bool operator==(const slot_t&) const = default;
   };

   struct slots_t
   {
      std::optional<std::vector<slot_t>> slots{};
      bool operator==(const slots_t&) const = default;
   };

   struct containers_t
   {
      std::map<std::string, int> mapping{};
      std::vector<int> sequence{};
      std::optional<std::map<std::string, int>> optional_mapping{};
      bool operator==(const containers_t&) const = default;
   };

   struct all_optional_t
   {
      std::optional<int> a{};
      bool operator==(const all_optional_t&) const = default;
   };

   struct holds_all_optional_t
   {
      all_optional_t inner{};
      int after{};
      bool operator==(const holds_all_optional_t&) const = default;
   };

   // The collapsed mapping is the LAST thing written, so nothing overwrites what the rewind
   // abandoned -- the shape that exposes stale bytes in a buffer that is never truncated.
   struct trailing_all_optional_t
   {
      int before{};
      all_optional_t inner{};
      bool operator==(const trailing_all_optional_t&) const = default;
   };

   // A tagged variant alternative whose members are all skipped: the discriminator entry is the
   // whole mapping, so the writer must NOT also emit `{}` under it.
   struct empty_alt_t
   {
      std::optional<int> unset{};
      bool operator==(const empty_alt_t&) const = default;
   };
   struct filled_alt_t
   {
      int a{};
      bool operator==(const filled_alt_t&) const = default;
   };
   using tagged_t = std::variant<empty_alt_t, filled_alt_t>;

   // Both glaze_value_t and custom_write (the float_format_t pattern): the custom writer owns the
   // representation, including when the wrapped container is empty.
   struct custom_joined_t
   {
      std::vector<int> data{};
   };

   struct holds_custom_t
   {
      custom_joined_t joined{};
      int after{};
   };
}

template <>
struct glz::meta<i2827::empty_alt_t>
{
   using T = i2827::empty_alt_t;
   static constexpr auto value = object("unset", &T::unset);
};
template <>
struct glz::meta<i2827::filled_alt_t>
{
   using T = i2827::filled_alt_t;
   static constexpr auto value = object("a", &T::a);
};
template <>
struct glz::meta<i2827::tagged_t>
{
   static constexpr std::string_view tag = "kind";
   static constexpr auto ids = std::array{"EMPTY", "FILLED"};
};
template <>
struct glz::meta<i2827::custom_joined_t>
{
   static constexpr auto value = &i2827::custom_joined_t::data;
   static constexpr bool custom_write = true;
};

namespace glz
{
   template <uint32_t Format>
   struct to<Format, i2827::custom_joined_t>
   {
      template <auto Opts, class B>
      static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix)
      {
         std::string joined{};
         for (size_t i = 0; i < value.data.size(); ++i) {
            if (i) joined += ',';
            joined += std::to_string(value.data[i]);
         }
         serialize<Format>::template op<Opts>(joined, ctx, b, ix);
      }
   };
}

// An empty mapping has no block form: a bare `key:` reads back as null, not as an empty
// mapping, so the writer emits the flow token `{}` (as it already did for `[]`).
suite issue_2827_empty_mapping_round_trip = [] {
   using namespace i2827;

   "generic empty mapping round trips"_test = [] {
      glz::generic_u64 document{};
      expect(!glz::read_yaml(document, std::string{"a: {}\n"}));
      expect(document["a"].is_object());

      const auto written = glz::write_yaml(document);
      expect(written.has_value());
      expect(written.value() == "a: {}\n") << written.value();

      glz::generic_u64 reread{};
      expect(!glz::read_yaml(reread, written.value()));
      expect(reread["a"].is_object());
      expect(!reread["a"].is_null());
   };

   "generic empty sequence round trips"_test = [] {
      glz::generic_u64 document{};
      expect(!glz::read_yaml(document, std::string{"a: []\n"}));

      const auto written = glz::write_yaml(document);
      expect(written.has_value());
      expect(written.value() == "a: []\n") << written.value();

      glz::generic_u64 reread{};
      expect(!glz::read_yaml(reread, written.value()));
      expect(reread["a"].is_array());
   };

   "empty containers as map values"_test = [] {
      const std::map<std::string, std::map<std::string, int>> nested{{"a", {}}, {"z", {{"k", 1}}}};
      const auto written = glz::write_yaml(nested);
      expect(written.has_value());
      expect(written.value() == "a: {}\nz:\n  k: 1\n") << written.value();

      std::map<std::string, std::map<std::string, int>> parsed{};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed == nested);
   };

   "empty containers as object members"_test = [] {
      const containers_t original{};
      const auto written = glz::write_yaml(original);
      expect(written.has_value());
      expect(written.value() == "mapping: {}\nsequence: []\n") << written.value();

      // Reading a mapping MERGES (like JSON and BEVE), so a pre-existing key the document does
      // not mention survives; a sequence is replaced outright.
      containers_t parsed{.mapping = {{"stale", 1}}, .sequence = {9}};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed.mapping.size() == 1);
      expect(parsed.mapping.contains("stale"));
      expect(parsed.sequence.empty());
   };

   "empty container behind an optional"_test = [] {
      const containers_t original{.optional_mapping = std::map<std::string, int>{}};
      const auto written = glz::write_yaml(original);
      expect(written.has_value());
      expect(written.value() == "mapping: {}\nsequence: []\noptional_mapping: {}\n") << written.value();

      containers_t parsed{};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed.optional_mapping.has_value());
      expect(parsed.optional_mapping->empty());
   };

   "empty mapping as a sequence element"_test = [] {
      const std::vector<std::map<std::string, int>> sequence{{}, {{"k", 1}}};
      const auto written = glz::write_yaml(sequence);
      expect(written.has_value());
      expect(written.value() == "- {}\n-\n  k: 1\n") << written.value();

      std::vector<std::map<std::string, int>> parsed{};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed == sequence);
   };

   "an object whose members are all skipped is an empty mapping"_test = [] {
      const holds_all_optional_t original{.inner = {}, .after = 5};
      const auto written = glz::write_yaml(original);
      expect(written.has_value());
      expect(written.value() == "inner: {}\nafter: 5\n") << written.value();

      holds_all_optional_t parsed{};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed == original);
   };

   "empty documents"_test = [] {
      expect(glz::write_yaml(std::map<std::string, int>{}).value() == "{}");
      expect(glz::write_yaml(all_optional_t{}).value() == "{}");
      expect(glz::write_yaml(std::vector<int>{}).value() == "[]");
   };

   "nested struct target round trips"_test = [] {
      const std::string source{"slots:\n  - members:\n      '17186822': {}\n      '17186837': {}\n"};

      glz::generic_u64 document{};
      expect(!glz::read_yaml(document, source));

      const auto written = glz::write_yaml(document);
      expect(written.has_value());

      slots_t parsed{};
      const auto ec = glz::read_yaml(parsed, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(parsed.slots.has_value());
      if (parsed.slots.has_value() && parsed.slots->size() == 1) {
         expect(parsed.slots->front().members.size() == 2);
      }
      else {
         expect(false) << written.value();
      }
   };

   // The first key of a nested mapping has no indentation left to measure (the enclosing reader
   // consumed it), so its column has to be recovered; otherwise an entry with an empty value
   // swallows the sibling line that follows it.
   "an empty value does not consume the next sibling"_test = [] {
      const std::string source{"members:\n  '1':\n  '2':\n"};

      slot_t parsed{};
      const auto ec = glz::read_yaml(parsed, source);
      expect(!ec) << glz::format_error(ec, source);
      expect(parsed.members.size() == 2);
      expect(parsed.members.contains("1"));
      expect(parsed.members.contains("2"));
   };

   "an empty value does not consume the next sibling in a nested map"_test = [] {
      const std::string source{"outer:\n  a:\n  b:\n"};

      std::map<std::string, std::map<std::string, int>> parsed{};
      const auto ec = glz::read_yaml(parsed, source);
      expect(!ec) << glz::format_error(ec, source);
      expect(parsed.size() == 1);
      expect(parsed["outer"].size() == 2) << glz::write_json(parsed).value_or("");
   };

   // The empty-mapping collapse rewinds the write buffer, so it must leave nothing behind in a
   // buffer that is never truncated to the written length (finalize is a no-op for std::array).
   "the collapse leaves no stale bytes in a fixed buffer"_test = [] {
      std::array<char, 512> buffer{};
      const auto ec = glz::write<glz::yaml::yaml_opts{}>(trailing_all_optional_t{.before = 5}, buffer);
      expect(!ec);
      expect(std::string_view{buffer.data(), ec.count} == "before: 5\ninner: {}\n");
      // The repo reads fixed buffers through data(); stale bytes past the length show up here.
      expect(std::string_view{buffer.data()} == "before: 5\ninner: {}\n") << std::string_view{buffer.data()};
   };

   "an all-skipped object nests in every position"_test = [] {
      const std::map<std::string, all_optional_t> as_map_value{{"k", {}}};
      expect(glz::write_yaml(as_map_value).value() == "k: {}\n") << glz::write_yaml(as_map_value).value();

      const std::vector<all_optional_t> as_sequence_element{{}, {}};
      expect(glz::write_yaml(as_sequence_element).value() == "- {}\n- {}\n")
         << glz::write_yaml(as_sequence_element).value();

      const std::optional<all_optional_t> behind_optional{all_optional_t{}};
      const std::map<std::string, std::optional<all_optional_t>> optional_value{{"k", behind_optional}};
      expect(glz::write_yaml(optional_value).value() == "k: {}\n") << glz::write_yaml(optional_value).value();

      // Each form must read back as the same (default) object.
      std::map<std::string, all_optional_t> parsed{};
      const auto ec = glz::read_yaml(parsed, std::string{"k: {}\n"});
      expect(!ec);
      expect(parsed.size() == 1);
   };

   // A discriminator entry IS the mapping's content, so an alternative with nothing left to write
   // must not get a `{}` appended under it -- that document does not read back.
   "a tagged alternative with no members written keeps just its discriminator"_test = [] {
      const tagged_t root{empty_alt_t{}};
      const auto written = glz::write_yaml(root);
      expect(written.has_value());
      expect(written.value() == "kind: EMPTY\n") << written.value();

      tagged_t reread{filled_alt_t{}};
      const auto ec = glz::read_yaml(reread, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(std::holds_alternative<empty_alt_t>(reread));

      const std::map<std::string, tagged_t> as_value{{"entry", empty_alt_t{}}};
      const auto nested = glz::write_yaml(as_value);
      expect(nested.has_value());
      expect(nested.value() == "entry:\n  kind: EMPTY\n") << nested.value();

      std::map<std::string, tagged_t> nested_reread{};
      const auto nested_ec = glz::read_yaml(nested_reread, nested.value());
      expect(!nested_ec) << glz::format_error(nested_ec, nested.value());
      expect(std::holds_alternative<empty_alt_t>(nested_reread.at("entry")));
   };

   // A type that is both glaze_value_t and custom_write writes itself, empty payload included:
   // classifying it by the container it wraps would bypass its writer.
   "a custom writer keeps its representation when empty"_test = [] {
      const auto written = glz::write_yaml(holds_custom_t{});
      expect(written.has_value());
      expect(written.value() == "joined: ''\nafter: 0\n") << written.value();

      const auto filled = glz::write_yaml(holds_custom_t{{{1, 2, 3}}, 7});
      expect(filled.has_value());
      expect(filled.value() == "joined: '1,2,3'\nafter: 7\n") << filled.value();
   };

   "an indented document keeps its top-level keys as siblings"_test = [] {
      const std::string source{"  a:\n  b: 1\n"};

      glz::generic_u64 document{};
      const auto ec = glz::read_yaml(document, source);
      expect(!ec) << glz::format_error(ec, source);
      expect(document["a"].is_null());
      expect(document["b"].as<int>() == 1);
   };
};

namespace indent_width_tests
{
   struct leaf_t
   {
      int x{1};
      std::vector<int> list{7, 8};
      bool operator==(const leaf_t&) const = default;
   };

   struct doc_t
   {
      leaf_t nested{};
      std::map<std::string, int> mapping{{"a", 1}};
      std::map<std::string, int> empty_mapping{};
      std::vector<int> empty_sequence{};
      std::string block{"l1\nl2"};
      bool operator==(const doc_t&) const = default;
   };

   struct item_t
   {
      int a{};
      int b{};
      bool operator==(const item_t&) const = default;
   };

   struct seq_doc_t
   {
      std::vector<item_t> items{{1, 2}, {3, 4}};
      bool operator==(const seq_doc_t&) const = default;
   };

   // Round trips `value` at the given width, both under the writing options and under the default
   // ones -- YAML indentation is self describing, so a reader needs no matching width.
   template <uint8_t Width, class T>
   void expect_round_trip(const T& value)
   {
      constexpr glz::yaml::yaml_opts opts{.indent_width = Width};

      std::string buffer{};
      expect(!glz::write<opts>(value, buffer)) << "width " << int(Width);

      T same_width{};
      const auto ec = glz::read<opts>(same_width, buffer);
      expect(!ec) << "width " << int(Width) << ": " << glz::format_error(ec, buffer);
      expect(same_width == value) << buffer;

      T default_width{};
      const auto default_ec = glz::read_yaml(default_width, buffer);
      expect(!default_ec) << "width " << int(Width) << ": " << glz::format_error(default_ec, buffer);
      expect(default_width == value) << buffer;
   }
}

// yaml_opts::indent_width reached every writer as a default-constructed yaml_opts, so it was always
// 2 no matter what the caller asked for.
suite yaml_indent_width_tests = [] {
   using namespace indent_width_tests;

   "the default width is unchanged"_test = [] {
      const auto written = glz::write_yaml(doc_t{});
      expect(written.has_value());
      expect(written.value() ==
             "nested:\n  x: 1\n  list:\n    - 7\n    - 8\nmapping:\n  a: 1\nempty_mapping: {}\n"
             "empty_sequence: []\nblock: |-\n  l1\n  l2\n\n")
         << written.value();
   };

   "block indentation follows the requested width"_test = [] {
      constexpr glz::yaml::yaml_opts opts{.indent_width = 4};
      std::string buffer{};
      expect(!glz::write<opts>(doc_t{}, buffer));
      expect(buffer ==
             "nested:\n    x: 1\n    list:\n        -   7\n        -   8\nmapping:\n    a: 1\n"
             "empty_mapping: {}\nempty_sequence: []\nblock: |-\n    l1\n    l2\n\n")
         << buffer;
   };

   // The dash takes the first column of the element's indent, so a mapping continued on following
   // lines has to line up with its own first key -- `- a: 1` only happens to do that at width 2.
   "a sequence dash is padded to the width"_test = [] {
      constexpr glz::yaml::yaml_opts four{.indent_width = 4};
      std::string buffer{};
      expect(!glz::write<four>(seq_doc_t{}, buffer));
      expect(buffer == "items:\n    -   a: 1\n        b: 2\n    -   a: 3\n        b: 4\n") << buffer;

      constexpr glz::yaml::yaml_opts three{.indent_width = 3};
      std::string odd{};
      expect(!glz::write<three>(seq_doc_t{}, odd));
      expect(odd == "items:\n   -  a: 1\n      b: 2\n   -  a: 3\n      b: 4\n") << odd;

      // Unchanged at the default width.
      expect(glz::write_yaml(seq_doc_t{}).value() == "items:\n  - a: 1\n    b: 2\n  - a: 3\n    b: 4\n");
   };

   "documents round trip at every width"_test = [] {
      expect_round_trip<2>(doc_t{});
      expect_round_trip<3>(doc_t{});
      expect_round_trip<4>(doc_t{});
      expect_round_trip<8>(doc_t{});

      expect_round_trip<2>(seq_doc_t{});
      expect_round_trip<3>(seq_doc_t{});
      expect_round_trip<4>(seq_doc_t{});
      expect_round_trip<8>(seq_doc_t{});
   };

   "flow style ignores the width"_test = [] {
      constexpr glz::yaml::yaml_opts opts{.indent_width = 8, .flow_style = true};
      std::string buffer{};
      expect(!glz::write<opts>(seq_doc_t{}, buffer));
      expect(buffer == "{items: [{a: 1, b: 2}, {a: 3, b: 4}]}") << buffer;
   };
};

// Regression coverage for GitHub issue #2854: read_yaml has its own emptiness check, separate from
// the shared one in core/read.hpp.
suite contiguous_buffer_without_empty = [] {
   "read_yaml round trip"_test = [] {
      test_buffers::qt_style_buffer buffer{};
      expect(not glz::write_yaml(std::map<std::string, int>{{"a", 1}}, buffer));

      std::map<std::string, int> value{};
      expect(not glz::read_yaml(value, buffer));
      expect(value == std::map<std::string, int>{{"a", 1}});
   };

   "read_yaml on an empty buffer"_test = [] {
      test_buffers::qt_style_buffer buffer{};
      std::optional<int> value{42};
      expect(not glz::read_yaml(value, buffer));
      expect(not value.has_value());
   };

   "read through a buffer that is only contiguous"_test = [] {
      const test_buffers::read_only_buffer buffer{"a: 2"};
      std::map<std::string, int> value{};
      expect(not glz::read_yaml(value, buffer));
      expect(value == std::map<std::string, int>{{"a", 2}});
   };
};

// GitHub issue #2878: a string must round trip exactly whatever its line breaks and whitespace.
// A literal block scalar cannot hold every multi-line string (leading spaces on its first content
// line, only line breaks, several trailing line breaks), so those are written double-quoted.
namespace i2878
{
   struct holder_t
   {
      std::string s{};
      bool operator==(const holder_t&) const = default;
   };

   struct outer_t
   {
      holder_t inner{};
      std::optional<std::string> opt{};
      int after{};
      bool operator==(const outer_t&) const = default;
   };

   std::string escaped(std::string_view str)
   {
      std::string out{};
      for (const char c : str) {
         switch (c) {
         case '\n':
            out += "\\n";
            break;
         case '\t':
            out += "\\t";
            break;
         default:
            out += c;
         }
      }
      return out;
   }

   // Every string of length 0 through `max_length` over `alphabet`.
   std::vector<std::string> strings_over(std::string_view alphabet, size_t max_length)
   {
      std::vector<std::string> result{std::string{}};
      size_t level_begin = 0;
      for (size_t length = 1; length <= max_length; ++length) {
         const size_t level_end = result.size();
         for (size_t i = level_begin; i < level_end; ++i) {
            for (const char c : alphabet) {
               result.push_back(result[i] + c);
            }
         }
         level_begin = level_end;
      }
      return result;
   }

   // Round trips `str` through every position a string can take: the document root, an object
   // member at two depths, an optional, a sequence element, a map value, a map key, both halves of
   // a pair, and a member of a mapping nested in a sequence. Returns a description of the first
   // failure, or an empty string.
   template <auto Opts>
   std::string round_trip_failure(const std::string& str)
   {
      std::string yaml{};
      std::string failure{};
      auto check = [&](const auto& value, std::string_view position) {
         if (!failure.empty()) {
            return;
         }
         using T = std::remove_cvref_t<decltype(value)>;
         yaml.clear();
         if (const auto ec = glz::write<Opts>(value, yaml); ec) {
            failure = std::string{position} + ": write failed for \"" + escaped(str) + "\"";
            return;
         }
         T parsed{};
         if (const auto ec = glz::read<Opts>(parsed, yaml); ec) {
            failure =
               std::string{position} + ": read failed for \"" + escaped(str) + "\"\n" + glz::format_error(ec, yaml);
         }
         else if (!(parsed == value)) {
            failure = std::string{position} + ": \"" + escaped(str) + "\" did not round trip\n" + yaml;
         }
      };

      check(str, "root");
      check(holder_t{str}, "member");
      check(outer_t{{str}, str, 1}, "nested member");
      check(std::vector<std::string>{str, str}, "sequence element");
      check(std::map<std::string, std::string>{{"a", str}, {"b", "tail"}}, "map value");
      check(std::map<std::string, int>{{str, 1}}, "map key");
      check(std::pair<std::string, std::string>{str, str}, "pair");
      check(std::vector<holder_t>{{str}, {str}}, "mapping in sequence");
      return failure;
   }

   template <auto Opts>
   void expect_all_round_trip(const std::vector<std::string>& strings)
   {
      for (const auto& str : strings) {
         const auto failure = round_trip_failure<Opts>(str);
         if (!failure.empty()) {
            expect(false) << failure;
            return; // one counterexample is enough; the rest would repeat it
         }
      }
   }

   constexpr glz::opts yaml_default{.format = glz::YAML};
   constexpr glz::yaml::yaml_opts width_four{.indent_width = 4};
   constexpr glz::yaml::yaml_opts flow{.flow_style = true};
   constexpr yaml_escape_opts escaping{{.format = glz::YAML}};
}

suite issue_2878_string_round_trip = [] {
   using namespace i2878;

   "the reported strings round trip"_test = [] {
      for (const std::string str : {"\n", "\n newline", "\n\n", "\n\n\nx", "\n\t tab"}) {
         const auto failure = round_trip_failure<yaml_default>(str);
         expect(failure.empty()) << failure;
      }
   };

   "a literal block is kept where it round trips"_test = [] {
      expect(glz::write_yaml(holder_t{"a\n  b\n"}).value() == "s: |\n  a\n    b\n\n");
      expect(glz::write_yaml(holder_t{"\n\tx"}).value() == "s: |-\n  \n  \tx\n\n");
   };

   "strings a literal block cannot hold are double-quoted"_test = [] {
      expect(glz::write_yaml(holder_t{"\n"}).value() == "s: \"\\n\"\n");
      expect(glz::write_yaml(holder_t{"\n newline"}).value() == "s: \"\\n newline\"\n");
      expect(glz::write_yaml(holder_t{" a\nb"}).value() == "s: \" a\\nb\"\n");
      expect(glz::write_yaml(holder_t{"a\n\n"}).value() == "s: \"a\\n\\n\"\n");
   };

   "a key with a line break is double-quoted"_test = [] {
      expect(glz::write_yaml(std::map<std::string, int>{{"a\nb", 1}}).value() == "\"a\\nb\": 1\n");
   };

   "every short string over whitespace and line breaks round trips"_test = [] {
      const auto strings = strings_over("\n \tx", 5);
      expect_all_round_trip<yaml_default>(strings);
      expect_all_round_trip<width_four>(strings);
   };

   "every short string over YAML indicators round trips"_test = [] {
      const auto strings = strings_over("\n \tx#:-'\"\\", 3);
      expect_all_round_trip<yaml_default>(strings);
      expect_all_round_trip<width_four>(strings);
      expect_all_round_trip<flow>(strings);
      expect_all_round_trip<escaping>(strings);
   };
};

suite yaml_context_reuse = [] {
   using map_t = std::map<std::string, std::map<std::string, std::vector<int>>>;

   "a context reused after a failed read still reads"_test = [] {
      const std::string bad = "a:\n  b: [1, 2\n";
      const std::string good = "a:\n  b: [1, 2]\nc:\n  d: [3]\n";

      glz::yaml::yaml_context ctx{};
      map_t first{};
      expect(bool(glz::read<glz::yaml::yaml_opts{}>(first, bad, ctx)));
      expect(ctx.depth == 0u) << ctx.depth;

      map_t second{};
      const auto ec = glz::read<glz::yaml::yaml_opts{}>(second, good, ctx);
      expect(ec == glz::error_code::none) << glz::format_error(ec, good);
      expect(second == map_t{{"a", {{"b", {1, 2}}}}, {"c", {{"d", {3}}}}});
   };

   "anchors do not outlive the document that defines them"_test = [] {
      // An anchor records a span of the buffer it was read from, so one carried into the next read
      // resolves an alias the new document never defined, by replaying bytes of a buffer that may
      // no longer exist.
      // The first buffer is kept alive here so that a leak shows as a wrong answer, not as UB.
      glz::yaml::yaml_context ctx{};
      const std::string defines = "a: &k 5\n";
      glz::generic first{};
      expect(not glz::read<glz::yaml::yaml_opts{}>(first, defines, ctx));

      const std::string refers = "b: *k\n";
      glz::generic second{};
      expect(bool(glz::read<glz::yaml::yaml_opts{}>(second, refers, ctx)));

      glz::generic fresh{};
      expect(bool(glz::read_yaml(fresh, refers)));
   };
};

// An implicit null in a flow mapping (`{a}` or `{a:}`) is read into a value type that cannot be null
// by parsing the literal "null", a buffer separate from the document. Run under the document's
// stream, the nested parse walked back from the literal towards the document's start and read out
// of bounds (#3008). Whether that lands on unmapped bytes depends on where the two buffers sit, and
// a document held in a string literal places them close enough for ASan to catch it.
namespace flow_implicit_null
{
   struct nested_map_holder
   {
      std::map<std::string, std::map<std::string, std::string>> m{};
   };

   struct flow_then_block
   {
      std::map<std::string, std::string> x{};
      std::map<std::string, std::string> y{};
   };
}

suite yaml_flow_implicit_null_tests = [] {
   using nested_map = std::map<std::string, std::map<std::string, std::string>>;

   // The reads below only fault when the buffers happen to sit where ASan sees the walk, so the
   // mechanism that keeps them apart is pinned directly.
   "scoped_stream isolates a nested buffer and restores the document"_test = [] {
      const std::string_view document = "a: b\nc: d\n";
      const std::string_view literal = "null";
      glz::yaml::yaml_context ctx{};
      ctx.stream_begin = document.data();
      const auto memoized = ctx.line_prefix_before(document.data() + 7);
      expect(memoized.column == 2);
      const char* const memo_line_begin = ctx.memo_line_begin;
      const char* const memo_verified_end = ctx.memo_verified_end;
      const char* const memo_first_content = ctx.memo_first_content;
      {
         const glz::yaml::yaml_context::scoped_stream scope{ctx, literal.data()};
         expect(ctx.stream_begin == literal.data());
         expect(ctx.memo_line_begin == nullptr);
         expect(ctx.memo_verified_end == nullptr);
         expect(ctx.line_prefix_before(literal.data() + 2).column == 2);
      }
      expect(ctx.stream_begin == document.data());
      expect(ctx.memo_line_begin == memo_line_begin);
      expect(ctx.memo_verified_end == memo_verified_end);
      expect(ctx.memo_first_content == memo_first_content);
   };

   "implicit null into a non-nullable map is a syntax error"_test = [] {
      for (const std::string_view yaml : {"{a}", "{b: {c: d}, a}", "{a:}", "{b: {c: d}, a: }"}) {
         nested_map m{};
         const auto ec = glz::read_yaml(m, yaml);
         expect(ec == glz::error_code::syntax_error) << yaml;
      }
   };

   "implicit null in a nested flow mapping on the heap is a syntax error"_test = [] {
      using namespace flow_implicit_null;
      nested_map_holder s{};
      const std::string yaml = "m: {a}\n# ..................................................\n";
      expect(glz::read_yaml(s, yaml) == glz::error_code::syntax_error);
   };

   "block parsing after an implicit null still sees the document"_test = [] {
      using namespace flow_implicit_null;
      flow_then_block s{};
      const std::string yaml = "x: {a, b: c}\ny:\n  k: v\n  l: w\n";
      const auto ec = glz::read_yaml(s, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(s.x.size() == 2u);
      expect(s.x.contains("a"));
      expect(s.x["b"] == "c");
      expect(s.y == std::map<std::string, std::string>{{"k", "v"}, {"l", "w"}});
   };
};

struct self_constrained_login
{
   std::string username{};
   std::string password{};
   std::string confirm_password{};
};

template <>
struct glz::meta<self_constrained_login>
{
   using T = self_constrained_login;
   static constexpr auto matching = [](const T& v) {
      return v.password.size() >= 12 && v.password == v.confirm_password;
   };
   static constexpr auto value = object(&T::username, &T::password, &T::confirm_password);
   static constexpr auto self_constraint = glz::self_constraint<matching, "Passwords must match and be 12+ characters">;
};

struct self_constrained_signup
{
   int id{};
   self_constrained_login login{};
};

suite yaml_self_constraint_tests = [] {
   "self_constraint rejects an object that violates it"_test = [] {
      const self_constrained_login weak{"eve", "short", "other"};
      std::string buffer{};
      expect(not glz::write_yaml(weak, buffer));
      self_constrained_login out{};
      const auto ec = glz::read_yaml(out, buffer);
      expect(ec == glz::error_code::constraint_violated);
      expect(ec.custom_error_message == "Passwords must match and be 12+ characters");
   };

   "self_constraint is checked on a nested object"_test = [] {
      const self_constrained_signup weak{7, {"eve", "short", "other"}};
      std::string buffer{};
      expect(not glz::write_yaml(weak, buffer));
      self_constrained_signup out{};
      expect(glz::read_yaml(out, buffer) == glz::error_code::constraint_violated);
   };

   "self_constraint accepts an object that satisfies it"_test = [] {
      const self_constrained_signup ok{7, {"alice", "correct horse battery", "correct horse battery"}};
      std::string buffer{};
      expect(not glz::write_yaml(ok, buffer));
      self_constrained_signup out{};
      expect(not glz::read_yaml(out, buffer));
      expect(out.id == 7);
      expect(out.login.password == ok.login.password);
   };
};

struct yaml_control_string_t
{
   std::string s{};
};

// Issue #3160: double-quoted output sizing, signed and malformed base-prefixed integers, and
// comments after a comma in a flow mapping.
suite issue_3160_tests = [] {
   // A control byte is written as the four byte escape \xXX, so the escaped form of 200 of them
   // is 802 bytes. A fixed buffer too small for it must report buffer_overflow, not overrun.
   "a fixed buffer too small for escaped control bytes reports buffer_overflow"_test = [] {
      const yaml_control_string_t value{std::string(200, '\x01')};
      std::array<char, 700> small{};
      expect(glz::write<yaml_escape_opts{{.format = glz::YAML}}>(value, small).ec == glz::error_code::buffer_overflow);
      std::array<char, 805> exact{}; // passed the old size check, one byte short of the output
      expect(glz::write<yaml_escape_opts{{.format = glz::YAML}}>(value, exact).ec == glz::error_code::buffer_overflow);
   };

   "a fixed buffer with room receives the whole escaped string"_test = [] {
      const auto escaped = [](std::string_view s) {
         std::string out = "s: \"";
         for (const char c : s) {
            if (c == '\x01')
               out += "\\x01";
            else
               out += c;
         }
         return out + "\"\n";
      };

      // All control bytes: the four byte per input byte ceiling is the exact size.
      const yaml_control_string_t controls{std::string(200, '\x01')};
      std::array<char, 2048> large{};
      auto ec = glz::write<yaml_escape_opts{{.format = glz::YAML}}>(controls, large);
      expect(!ec) << glz::format_error(ec);
      expect(std::string_view{large.data(), ec.count} == escaped(controls.s));

      // Mostly ordinary bytes: the ceiling does not fit this buffer but the escaped string does,
      // so the writer measures it instead of rejecting it.
      const yaml_control_string_t mixed{std::string(100, '\x01') + std::string(300, 'a')};
      std::array<char, 1024> buffer{};
      ec = glz::write<yaml_escape_opts{{.format = glz::YAML}}>(mixed, buffer);
      expect(!ec) << glz::format_error(ec);
      expect(std::string_view{buffer.data(), ec.count} == escaped(mixed.s));

      std::string resizable;
      expect(!glz::write<yaml_escape_opts{{.format = glz::YAML}}>(controls, resizable));
      expect(resizable == escaped(controls.s));
   };

   // Without escape_control_characters a carriage return still forces the double-quoted style, and
   // any other control byte in that string is escaped as well.
   "control bytes in a double-quoted string are sized without the option"_test = [] {
      const yaml_control_string_t value{"\r" + std::string(200, '\x02')};
      std::array<char, 700> small{};
      expect(glz::write<glz::yaml::yaml_opts{}>(value, small).ec == glz::error_code::buffer_overflow);
      std::array<char, 2048> buffer{};
      const auto ec = glz::write<glz::yaml::yaml_opts{}>(value, buffer);
      expect(!ec);
      yaml_control_string_t round_trip{};
      expect(!glz::read_yaml(round_trip, std::string_view{buffer.data(), ec.count}));
      expect(round_trip.s == value.s);
   };

   "signed base-prefixed integers parse"_test = [] {
      const auto read_int = [](std::string_view yaml) {
         int64_t v{};
         const auto ec = glz::read_yaml(v, yaml);
         return ec ? std::optional<int64_t>{} : std::optional<int64_t>{v};
      };
      expect(read_int("0x1A") == 26);
      expect(read_int("-0x1A") == -26);
      expect(read_int("+0x1A") == 26);
      expect(read_int("-0o17") == -15);
      expect(read_int("-0b101") == -5);
      expect(read_int("-0xFF_FF") == -65535);
   };

   "base-prefixed integers at the limits of the type"_test = [] {
      int8_t i8{};
      expect(!glz::read_yaml(i8, std::string_view{"-0x80"}) && i8 == -128);
      expect(!glz::read_yaml(i8, std::string_view{"0x7F"}) && i8 == 127);
      expect(glz::read_yaml(i8, std::string_view{"0x80"}) == glz::error_code::parse_number_failure);
      expect(glz::read_yaml(i8, std::string_view{"-0x81"}) == glz::error_code::parse_number_failure);

      uint8_t u8{};
      expect(!glz::read_yaml(u8, std::string_view{"0xFF"}) && u8 == 255);
      expect(glz::read_yaml(u8, std::string_view{"0x100"}) == glz::error_code::parse_number_failure);
      expect(glz::read_yaml(u8, std::string_view{"-0x1"}) == glz::error_code::parse_number_failure);

      int64_t i64{};
      expect(!glz::read_yaml(i64, std::string_view{"-0x8000000000000000"}) &&
             i64 == (std::numeric_limits<int64_t>::min)());
      expect(glz::read_yaml(i64, std::string_view{"0x8000000000000000"}) == glz::error_code::parse_number_failure);
   };

   "trailing junk after a base-prefixed integer is rejected"_test = [] {
      for (const std::string_view yaml : {"0x1G", "0b1012", "0o18", "0xFFZ", "0x-5", "0x+5", "-0x", "0x_"}) {
         int64_t v{};
         expect(glz::read_yaml(v, yaml) == glz::error_code::parse_number_failure) << yaml;
         double d{};
         expect(glz::read_yaml(d, yaml) == glz::error_code::parse_number_failure) << yaml;
      }
   };

   "a signed base-prefixed integer reads into a double"_test = [] {
      double d{};
      expect(!glz::read_yaml(d, std::string_view{"-0x1A"}) && d == -26.0);
      expect(!glz::read_yaml(d, std::string_view{"+0b11"}) && d == 3.0);
   };

   "a comment after a comma in a flow mapping"_test = [] {
      std::map<std::string, int> m{};
      const std::string_view yaml = "{a: 1, # c\n b: 2}";
      const auto ec = glz::read_yaml(m, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(m == std::map<std::string, int>{{"a", 1}, {"b", 2}});
   };

   "a comment after a value in a flow mapping"_test = [] {
      std::map<std::string, int> m{};
      const std::string_view yaml = "{a: 1 # c\n , b: 2 # d\n}";
      const auto ec = glz::read_yaml(m, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(m == std::map<std::string, int>{{"a", 1}, {"b", 2}});
   };

   "comments after the opening brace and an implicit null in a flow mapping"_test = [] {
      std::map<std::string, std::optional<int>> m{};
      const std::string_view yaml = "{ # first\n a, # null\n b: , # also null\n c: 3}";
      const auto ec = glz::read_yaml(m, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(m.size() == 3);
      expect(!m["a"].has_value() && !m["b"].has_value() && m["c"] == 3);
   };

   "comments between the elements of a flow sequence read into a tuple"_test = [] {
      std::tuple<int, std::string, int> t{};
      const std::string_view yaml = "[1, # one\n two # two\n , 3]";
      const auto ec = glz::read_yaml(t, yaml);
      expect(!ec) << glz::format_error(ec, yaml);
      expect(t == std::tuple<int, std::string, int>{1, "two", 3});
   };

   // A comment must be separated from the token before it.
   "a comment touching a comma in a flow mapping is rejected"_test = [] {
      std::map<std::string, int> m{};
      expect(bool(glz::read_yaml(m, std::string_view{"{a: 1,# c\n b: 2}"})));
   };
};

int main() { return 0; }
