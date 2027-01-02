// Glaze Library
// For the license information refer to glaze.hpp

#include "glaze/containers/inplace_vector.hpp"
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

namespace yaml_pair_ranges
{
   using entry = std::pair<std::string, int>;
   using nullable_entry = std::pair<std::string, std::optional<int>>;
   using entries = std::vector<entry>;

   struct separate_pairs_opts : glz::yaml::yaml_opts
   {
      bool concatenate = false;
   };

   constexpr glz::yaml::yaml_opts block{};
   constexpr glz::yaml::yaml_opts flow{.flow_style = true};
   constexpr separate_pairs_opts separate{};
   constexpr separate_pairs_opts separate_flow{{.flow_style = true}};

   struct inner
   {
      entries m{};
      int x{};
      bool operator==(const inner&) const = default;
   };

   // A range of pairs in every position, each followed by something that it must not swallow
   struct outer
   {
      entries empty{};
      entries m{};
      inner in{};
      std::vector<inner> list{};
      std::map<std::string, entries> map{};
      std::optional<entries> opt{};
      std::array<entry, 2> fixed{};
      std::vector<entries> nested{};
      std::vector<std::pair<std::string, entries>> pairs{};
      int last{};
      bool operator==(const outer&) const = default;
   };

   template <auto WriteOpts, auto ReadOpts>
   void round_trip(const auto& original)
   {
      const auto written = glz::write_yaml<WriteOpts>(original);
      expect(written.has_value());
      std::remove_cvref_t<decltype(original)> decoded{};
      const auto ec = glz::read_yaml<ReadOpts>(decoded, written.value());
      expect(!ec) << glz::format_error(ec, written.value());
      expect(decoded == original) << written.value();
   }

   // In both styles, and from the list of one-entry mappings that earlier versions wrote
   void round_trip_all(const auto& original)
   {
      round_trip<block, block>(original);
      round_trip<flow, block>(original);
      round_trip<separate, block>(original);
      round_trip<separate_flow, block>(original);
      round_trip<separate, separate>(original);
      round_trip<separate_flow, separate>(original);
   }
}

// As in JSON, a range of pairs is one mapping unless `concatenate` is off
suite yaml_pair_range_tests = [] {
   using namespace yaml_pair_ranges;

   "a range of pairs is one mapping"_test = [] {
      const entries original{{"b", 1}, {"a", 2}, {"b", 3}};
      expect(glz::write_yaml(original).value() == "b: 1\na: 2\nb: 3\n");
      expect(glz::write_yaml<flow>(original).value() == "{b: 1, a: 2, b: 3}");
      expect(glz::write_yaml(entries{}).value() == "{}");

      // The order and the repeated key are kept, and what was there before is not
      entries decoded{{"old", 9}, {"old", 9}, {"old", 9}, {"old", 9}};
      expect(!glz::read_yaml(decoded, std::string{"b: 1\na: 2\nb: 3\n"}));
      expect(decoded == original);
      expect(!glz::read_yaml(decoded, std::string{"{}"}));
      expect(decoded.empty());
   };

   "every kind of range of pairs round trips"_test = [] {
      round_trip_all(entries{{"a", 1}, {"b", 2}});
      round_trip_all(entries{});
      round_trip_all(std::deque<entry>{{"a", 1}, {"b", 2}});
      round_trip_all(std::list<entry>{{"a", 1}, {"b", 2}});
      round_trip_all(std::set<entry>{{"a", 1}, {"b", 2}});
      round_trip_all(std::array<entry, 2>{{{"a", 1}, {"b", 2}}});
      round_trip_all(glz::inplace_vector<entry, 2>{{"a", 1}, {"b", 2}});
      round_trip_all(std::vector<std::pair<int, std::string>>{{2, "x"}, {-1, "y"}, {2, "z"}});
      // Keys that could be taken for something else
      round_trip_all(
         entries{{"-", 1}, {"- a", 2}, {"[x]", 3}, {"", 4}, {"a: b", 5}, {"-a", 6}, {"{}", 7}, {"x\ny", 8}});
   };

   "a range of pairs in every position"_test = [] {
      const entries two{{"b", 1}, {"a", 2}};
      outer value{{},
                  two,
                  {two, 5},
                  {{two, 6}, {{}, 7}, {two, 8}},
                  {{"k", two}, {"l", {}}},
                  two,
                  {{{"b", 1}, {"a", 2}}},
                  {two, {}, two},
                  {{"p", two}, {"q", {}}},
                  9};
      round_trip_all(value);
      value.opt.reset();
      round_trip_all(value);

      expect(glz::write_yaml(inner{two, 5}).value() == "m:\n  b: 1\n  a: 2\nx: 5\n");
      expect(glz::write_yaml(inner{{}, 5}).value() == "m: {}\nx: 5\n");
   };

   "ranges of pairs with a fixed size or capacity"_test = [] {
      const std::string yaml = "a: 1\nb: 2\n";
      std::array<entry, 3> larger{};
      larger.fill({"old", 9});
      expect(!glz::read_yaml(larger, yaml));
      expect(larger == std::array<entry, 3>{{{"a", 1}, {"b", 2}, {}}});

      for (const std::string& input : {yaml, std::string{"{a: 1, b: 2}"}}) {
         std::array<entry, 1> smaller{};
         expect(glz::read_yaml(smaller, input) == glz::error_code::exceeded_static_array_size);
         glz::inplace_vector<entry, 1> bounded{};
         expect(glz::read_yaml(bounded, input) == glz::error_code::exceeded_static_array_size);
      }
   };

   "ranges of pairs without concatenate"_test = [] {
      const entries original{{"a", 1}, {"b", 2}};
      expect(glz::write_yaml<separate>(original).value() == "- a: 1\n- b: 2\n");
      expect(glz::write_yaml<separate_flow>(original).value() == "[{a: 1}, {b: 2}]");
      entries decoded;
      expect(bool(glz::read_yaml<separate>(decoded, std::string{"a: 1\nb: 2\n"})));
      expect(bool(glz::read_yaml<separate>(decoded, std::string{"{a: 1, b: 2}"})));
   };

   // Maps as well, which used to write a null entry whatever skip_null_members said
   "null entries are skipped like null members"_test = [] {
      const std::vector<nullable_entry> range{{"a", 1}, {"b", std::nullopt}};
      const std::map<std::string, std::optional<int>> map{range.begin(), range.end()};
      constexpr glz::yaml::yaml_opts keep_nulls{.skip_null_members = false};

      expect(glz::write_yaml(range).value() == "a: 1\n");
      expect(glz::write_yaml(map).value() == "a: 1\n");
      expect(glz::write_yaml<flow>(range).value() == "{a: 1}");
      expect(glz::write_yaml<flow>(map).value() == "{a: 1}");
      expect(glz::write_yaml<keep_nulls>(range).value() == "a: 1\nb: null\n");
      expect(glz::write_yaml<keep_nulls>(map).value() == "a: 1\nb: null\n");
      expect(glz::write_yaml<separate>(range).value() == "- a: 1\n- {}\n");

      // Nothing is left to write, which is the empty mapping wherever it appears
      const std::vector<nullable_entry> nulls{range[1]};
      expect(glz::write_yaml(nulls).value() == "{}");
      expect(glz::write_yaml(std::vector{nulls, range}).value() == "- {}\n-\n  a: 1\n");
      expect(glz::write_yaml(std::map<std::string, std::vector<nullable_entry>>{{"k", nulls}}).value() == "k: {}\n");

      // A single pair is then empty too, and reading it leaves the pair unchanged
      expect(glz::write_yaml(range[1]).value() == "{}");
      expect(glz::write_yaml<flow>(range[1]).value() == "{}");
      expect(glz::write_yaml(std::map<std::string, nullable_entry>{{"k", range[1]}}).value() == "k: {}\n");
      nullable_entry pair{"unchanged", 7};
      expect(!glz::read_yaml(pair, std::string{"{}"}));
      expect(pair == nullable_entry{"unchanged", 7});

      std::vector<nullable_entry> decoded;
      expect(!glz::read_yaml(decoded, std::string{"a: 1\nb: null\n"}));
      expect(decoded == range);

      // A null that a dynamic value holds is a value of its own, as in JSON
      glz::generic dynamic{};
      expect(!glz::read_json(dynamic, R"({"a":null})"));
      expect(glz::write_yaml(dynamic).value() == "a: null\n");
   };

   // Whatever a map reads, a range of pairs reads as the same entries
   "a range of pairs reads what a map reads"_test = [] {
      for (const std::string yaml :
           {"# c\na: 1\nb: 2\n", "---\na: 1\n...\n", "  a: 1\n  b: 2\n", "!!map\na: 1\n", "!!map {a: 1}", "&x\na: 1\n",
            "&x {a: 1, b: 2}", "{ # c\n a: 1,\n b: 2\n}", "? a\n: 1\n", "[x]: 1\ny: 2\n", "-a: 1\n-b: 2\n", "-5: 1\n",
            // and rejects what a map rejects
            "!!seq {a: 1}", "!!map [{a: 1}]", "{a: 1}x", "a", "a: 1\nb", "a: 1\n b: 2\n", "null"}) {
         std::map<std::string, int> map;
         entries range;
         const auto ec = glz::read_yaml(map, yaml);
         expect(glz::read_yaml(range, yaml) == ec.ec) << yaml;
         if (!ec) {
            expect(range == entries(map.begin(), map.end())) << yaml;
         }
      }
   };

   "a range of pairs reads the lists it read before"_test = [] {
      for (const std::string yaml : {"# c\n- a: 1\n- b: 2\n", "---\n- a: 1\n", "  - a: 1\n  - b: 2\n", "!!seq [{a: 1}]",
                                     "&x [{a: 1}]", "-\n  a: 1\n", "[a: 1, b: 2]", "- {}\n- a: 1\n",
                                     // and rejects the ones that it rejected
                                     "&x\n- a: 1\n", "- a: 1\n  b: 2\n", "[{a: 1}] x", "[{a: 1}"}) {
         entries before;
         entries after;
         const auto ec = glz::read_yaml<separate>(before, yaml);
         expect(glz::read_yaml(after, yaml) == ec.ec) << yaml;
         if (!ec) {
            expect(after == before) << yaml;
         }
      }

      // As a member, where the sequence may share its key's column
      for (const std::string yaml :
           {"m:\n- a: 1\n- b: 2\nx: 3\n", "m:\n  - a: 1\n  - b: 2\nx: 3\n", "m:\n  # c\n  - a: 1\n\n  - b: 2\nx: 3\n",
            "m: [{a: 1}]\nx: 3\n", "m:\n  - a: 1\n - b: 2\nx: 3\n", "m: &q\n  - a: 1\nx: 3\n"}) {
         inner before;
         inner after;
         const auto ec = glz::read_yaml<separate>(before, yaml);
         expect(glz::read_yaml(after, yaml) == ec.ec) << yaml;
         if (!ec) {
            expect(after == before) << yaml;
         }
      }
   };

   "aliases to a range of pairs"_test = [] {
      for (const std::string yaml : {"m: &x {a: 1, b: 2}\nn: *x\n", "m: &x\n  a: 1\n  b: 2\nn: *x\n"}) {
         std::map<std::string, entries> decoded;
         const auto ec = glz::read_yaml(decoded, yaml);
         expect(!ec) << glz::format_error(ec, yaml);
         expect(decoded["m"] == entries{{"a", 1}, {"b", 2}});
         expect(decoded["n"] == decoded["m"]);
      }
   };

   // The map reader shares this, and used to accept a flow mapping that ends after its '{' or a comma
   "truncated flow mappings are rejected"_test = [] {
      const std::string whole = "{a: 1, b: 2}";
      for (size_t n = 1; n < whole.size(); ++n) {
         // Sized to its contents, so that reading past the end is caught by the sanitizer
         const std::vector<char> truncated(whole.begin(), whole.begin() + n);
         entries range;
         expect(bool(glz::read_yaml(range, truncated))) << n;
         std::map<std::string, int> map;
         expect(bool(glz::read_yaml(map, truncated))) << n;
      }
   };

   "a range of pairs takes one level of nesting, as a map does"_test = [] {
      const size_t limit = glz::yaml::max_yaml_recursive_depth;
      for (const size_t depth : {limit - 1, limit, limit + 1}) {
         std::string nested;
         for (size_t i = 0; i < depth; ++i) {
            nested += "{a: ";
         }
         nested += '1' + std::string(depth, '}');
         std::map<std::string, glz::generic> map;
         std::vector<std::pair<std::string, glz::generic>> range;
         const auto ec = glz::read_yaml(range, nested);
         expect(ec == glz::read_yaml(map, nested).ec) << depth;
         expect(bool(ec) == (depth > limit)) << depth;
      }
   };

   "a range of pairs in a variant"_test = [] {
      using V = std::variant<int, std::string, std::vector<int>, entries>;
      for (const V& original : {V{5}, V{"text"}, V{std::vector<int>{1, 2}}, V{std::vector<int>{}},
                                V{entries{{"a", 1}, {"b", 2}}}, V{entries{}}}) {
         round_trip<block, block>(original);
         round_trip<flow, block>(original);
         round_trip<block, block>(std::map<std::string, V>{{"k", original}, {"l", 1}});
         round_trip<block, block>(std::vector<V>{original, 1});
      }
      using with_list = std::variant<int, entries>;
      round_trip<separate, block>(with_list{entries{{"a", 1}, {"b", 2}}});
      round_trip<separate_flow, block>(with_list{entries{{"a", 1}, {"b", 2}}});
   };
};
