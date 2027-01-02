// Glaze Library
// For the license information refer to glaze.hpp

#include "yaml_test_common.hpp"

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

      constexpr glz::yaml::yaml_opts keep_nulls{.skip_null_members = false};
      std::string yaml;
      auto wec = glz::write<keep_nulls>(obj, yaml);
      expect(!wec);

      std::map<std::string, std::optional<std::string>> parsed;
      auto rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 3u);
      expect(parsed["a"].has_value() && *parsed["a"] == "line1\nline2");
      expect(!parsed["b"].has_value());
      expect(parsed["c"].has_value() && *parsed["c"] == "simple");

      // By default a null entry is left out
      wec = glz::write_yaml(obj, yaml);
      expect(!wec);
      parsed.clear();
      rec = glz::read_yaml(parsed, yaml);
      expect(!rec) << glz::format_error(rec, yaml);
      expect(parsed.size() == 2u);
      expect(!parsed.contains("b"));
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
