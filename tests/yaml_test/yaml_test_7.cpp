// Glaze Library
// For the license information refer to glaze.hpp

#include "yaml_test_common.hpp"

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

// A bracket or brace ends a plain scalar inside a flow collection, wherever it stands, so a string
// holding one is quoted there. In block style only a leading one needs quotes.
suite yaml_flow_indicator_quoting = [] {
   "flow sequence of strings with brackets and braces"_test = [] {
      constexpr glz::yaml::yaml_opts flow{.flow_style = true};
      const std::vector<std::string> original{"arr[0]", "a{b", "x}", "plain"};
      std::string buffer{};
      expect(!glz::write<flow>(original, buffer));
      expect(buffer == "['arr[0]', 'a{b', 'x}', plain]") << buffer;

      std::vector<std::string> parsed{};
      const auto ec = glz::read_yaml(parsed, buffer);
      expect(!ec) << glz::format_error(ec, buffer);
      expect(parsed == original);
   };

   "flow mapping keys and values with brackets and braces"_test = [] {
      constexpr glz::yaml::yaml_opts flow{.flow_style = true};
      const std::map<std::string, std::string> original{{"k[0]", "v}"}, {"path", "/users/{id}"}};
      std::string buffer{};
      expect(!glz::write<flow>(original, buffer));
      expect(buffer == "{'k[0]': 'v}', path: '/users/{id}'}") << buffer;

      std::map<std::string, std::string> parsed{};
      const auto ec = glz::read_yaml(parsed, buffer);
      expect(!ec) << glz::format_error(ec, buffer);
      expect(parsed == original);
   };

   "block style keeps the plain scalar"_test = [] {
      const std::map<std::string, std::string> original{{"path", "/users/{id}"}};
      expect(glz::write_yaml(original).value() == "path: /users/{id}\n");
   };
};
