// Glaze Library
// For the license information refer to glaze.hpp

#include "yaml_test_common.hpp"

struct set_string_struct
{
   std::set<std::string> items{};
};

struct optional_struct
{
   std::string name{};
   std::optional<int> age{};
   std::optional<std::string> email{};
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

struct yaml_custom_write_sequence_doc
{
   std::vector<yaml_custom_write_sequence> items{};
};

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

int main() { return 0; }
