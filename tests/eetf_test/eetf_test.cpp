// Glaze Library
// For the license information refer to glaze.hpp

#define UT_RUN_TIME_ONLY

#include <array>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <limits>
#include <map>
#include <string>
#include <tuple>
#include <variant>

#include <ei.h>

#include "glaze/eetf/eetf_to_json.hpp"
#include "glaze/eetf/read.hpp"
#include "glaze/eetf/wrappers.hpp"
#include "glaze/eetf/write.hpp"
#include "glaze/eetf/tags.hpp"
#include "glaze/json/read.hpp"
#include "glaze/trace/trace.hpp"
#include "erlis/erlis.h"
#include "scratch_directory.hpp"
#include "ut/ut.hpp"

using namespace glz::eetf;

using namespace ut;

glz::trace trace{};

// Relative scratch paths in this file resolve inside a private directory rather than
// wherever the binary was launched from. This must precede the first suite: ut runs a
// suite from its constructor, during static initialization.
const glz_test::scratch_directory scratch{"eetf_test"};

suite start_trace = [] { trace.begin("eetf_test", "Full test suite duration."); };

suite erlang_protocol = [] {
   "erlang writes protocol version 131"_test = [] {
      // The protocol version is the very first byte of every term, and this library supports
      // only 131 (glz::eetf_magic_version). This suite is declared before every other
      // real-Erlang test on purpose: if the version Erlang writes no longer matches, that is
      // the one thing to report, and nothing after it can pass.
      const auto res = erlis::try_binary_terms({"0"});
      expect(res.ok) << "erl unavailable: " << res.error;
      if (!res.ok) {
         return;
      }
      expect(res.terms.size() == 1 && !res.terms[0].empty()) << "erl produced no term";
      if (res.terms.size() != 1 || res.terms[0].empty()) {
         return;
      }

      const auto version = static_cast<unsigned>(res.terms[0].front());
      expect(version == glz::eetf_magic_version)
         << std::format("Erlang writes protocol version {} - this library supports only {}", version,
                        glz::eetf_magic_version);
      if (version != glz::eetf_magic_version) {
         std::cerr << std::format(
            "FATAL: the Erlang external term format protocol version is now {}, but this library "
            "supports only {}.\n"
            "The protocol changed - every other EETF test would fail for that reason alone, so "
            "the run stops here.\n",
            version, glz::eetf_magic_version);
         std::exit(1);
      }
   };
};

/*
T = #{a => atom_term, arr => [9,8,7], d => 3.1415926, hello => "Hello Erlang Term", i => 1}.
io:format("~p", [erlang:term_to_binary(T)]).
*/

std::array<std::uint8_t, 81> term_map_001{
   131, 116, 0,   0,   0,  5,   100, 0,   1,   97,  100, 0,   9,   97,  116, 111, 109, 95,  116, 101, 114,
   109, 100, 0,   3,   97, 114, 114, 107, 0,   3,   9,   8,   7,   100, 0,   1,   100, 70,  64,  9,   33,
   251, 77,  18,  216, 74, 100, 0,   5,   104, 101, 108, 108, 111, 107, 0,   17,  72,  101, 108, 108, 111,
   32,  69,  114, 108, 97, 110, 103, 32,  84,  101, 114, 109, 100, 0,   1,   105, 97,  1};

std::array<std::uint8_t, 92> term_proplist_001{
   131, 108, 0,   0,   0,   5,   104, 2,   100, 0,   1,  97,  100, 0,   9,   97,  116, 111, 109, 95,  116, 101, 114,
   109, 104, 2,   100, 0,   3,   97,  114, 114, 107, 0,  3,   9,   8,   7,   104, 2,   100, 0,   1,   100, 70,  64,
   9,   33,  251, 77,  18,  216, 74,  104, 2,   100, 0,  5,   104, 101, 108, 108, 111, 107, 0,   17,  72,  101, 108,
   108, 111, 32,  69,  114, 108, 97,  110, 103, 32,  84, 101, 114, 109, 104, 2,   100, 0,   1,   105, 97,  1,   106};

std::array<std::uint8_t, 16> term_atom{131, 116, 0, 0, 0, 1, 100, 0, 1, 97, 100, 0, 3, 113, 119, 101};

struct simple
{
   int a;
};

struct my_struct
{
   int i = 287;
   double d = 3.14;
   std::string hello = "Hello World";
   glz::eetf::atom a = "elang_atom_field"_atom;
   std::array<uint64_t, 3> arr = {1, 2, 3};
   bool b = false;
};

struct my_struct_meta
{
   my_struct_meta() : val_i{287}, val_d{3.14}, val_str{"Hello World"}, val_arr{1, 2, 3} {}
   my_struct_meta(int i, double d, std::string s, std::vector<uint64_t> v)
      : val_i{i}, val_d{d}, val_str{s}, val_arr{std::move(v)}
   {}

   int val_i;
   double val_d;
   std::string val_str;
   std::vector<uint64_t> val_arr;
};

template <>
struct glz::meta<my_struct_meta>
{
   using T = my_struct_meta;
   static constexpr auto value = object("i", &T::val_i, //
                                        "d", &T::val_d, //
                                        "hello", &T::val_str, //
                                        "arr", &T::val_arr //
   );
};

struct atom_rw
{
   std::string a;
};

template <>
struct glz::meta<atom_rw>
{
   using T = atom_rw;
   static constexpr auto value = object("a", glz::atom_as_string<&T::a>);
};

static_assert(glz::write_supported<my_struct_meta, glz::EETF>);
static_assert(glz::read_supported<my_struct_meta, glz::EETF>);

namespace
{

   auto expect_unexpected_end = [](const auto& buffer) {
      std::string json{};
      const auto ec = glz::eetf_to_json(buffer, json);
      expect(ec.ec == glz::error_code::unexpected_end);
   };

}

suite etf_tests = [] {
   "read_map_term"_test = [] {
      trace.begin("read_map_term");
      my_struct s{};
      auto ec = glz::read_term(s, term_map_001);
      expect(not ec) << glz::format_error(ec, "can't read");
      expect(s.a == "atom_term");
      expect(s.d == 3.1415926);
      expect(s.i == 1);
      expect(s.arr == decltype(s.arr){9, 8, 7});
      expect(s.hello == "Hello Erlang Term");
      trace.end("read_map_term");
   };

   "read_map_term_meta"_test = [] {
      trace.begin("read_map_term_meta");
      my_struct_meta s{};
      auto ec = glz::read<glz::eetf::eetf_opts{.format = glz::EETF, .error_on_unknown_keys = false}>(s, term_map_001);
      expect(not ec) << glz::format_error(ec, "can't read");
      expect(s.val_d == 3.1415926);
      expect(s.val_i == 1);
      expect(s.val_arr == decltype(s.val_arr){9, 8, 7});
      expect(s.val_str == "Hello Erlang Term");
      trace.end("read_map_term_meta");
   };

   "read_proplist_term"_test = [] {
      trace.begin("read_proplist_term");
      my_struct s{};
      auto ec = glz::read_term<glz::eetf::proplist_layout>(s, term_proplist_001);
      expect(not ec) << glz::format_error(ec, "can't read");
      expect(s.a == "atom_term");
      expect(s.d == 3.1415926);
      expect(s.i == 1);
      expect(s.arr == decltype(s.arr){9, 8, 7});
      expect(s.hello == "Hello Erlang Term");
      trace.end("read_proplist_term");
   };

   "read_proplist_term_meta"_test = [] {
      trace.begin("read_proplist_term_meta");
      my_struct_meta s{};
      auto ec = glz::read<glz::eetf::eetf_opts{
         .format = glz::EETF, .layout = glz::eetf::proplist_layout, .error_on_unknown_keys = false}>(s,
                                                                                                     term_proplist_001);
      expect(not ec) << glz::format_error(ec, "can't read");
      expect(s.val_d == 3.1415926);
      expect(s.val_i == 1);
      expect(s.val_arr == decltype(s.val_arr){9, 8, 7});
      expect(s.val_str == "Hello Erlang Term");
      trace.end("read_proplist_term_meta");
   };

   "roundtrip_map_as_term (string)"_test = [] {
      trace.begin("roundtrip_map_as_term (string)");
      std::map<std::string, int> m = {{"first", 1}, {"second", 2}, {"third", 3}}, v;
      std::vector<std::uint8_t> buff;
      auto ec = glz::write_term(m, buff);

      expect(not ec) << glz::format_error(ec, "can't write map");

      ec = glz::read_term(v, buff);
      expect(not ec) << glz::format_error(ec, "can't read map");

      expect(m == v);
      trace.end("roundtrip_map_as_term (string)");
   };

   "roundtrip_map_as_term (atom)"_test = [] {
      trace.begin("roundtrip_map_as_term (atom)");
      std::map<glz::eetf::atom, int> m = {{"first"_atom, 1}, {"second"_atom, 2}, {"third"_atom, 3}}, v;
      std::vector<std::uint8_t> buff;
      auto ec = glz::write_term(m, buff);

      expect(not ec) << glz::format_error(ec, "can't write map");

      ec = glz::read_term(v, buff);
      expect(not ec) << glz::format_error(ec, "can't read map");

      expect(m == v);
      trace.end("roundtrip_map_as_term (atom)");
   };

   "write_term"_test = [] {
      trace.begin("write_term");
      my_struct sw{.i = 123, .d = 2.71827, .hello = "Hello write", .a = "qwe"_atom, .arr = {45, 67, 89}, .b = true};
      std::vector<std::uint8_t> buff;
      auto ec = glz::write_term(sw, buff);
      trace.end("write_term");

      expect(not ec) << glz::format_error(ec, "can't write");

      my_struct s{};
      ec = glz::read_term(s, buff);
      expect(not ec) << glz::format_error(ec, "can't read");

      expect(s.a == "qwe");
      expect(s.d == 2.71827);
      expect(s.i == 123);
      expect(s.arr == decltype(s.arr){45, 67, 89});
      expect(s.hello == "Hello write");
      expect(s.b == true);
   };

   "write_term_meta"_test = [] {
      trace.begin("write_term");
      my_struct_meta sw(123, 2.71827, "Hello write meta", {45, 67, 89});
      std::vector<std::uint8_t> buff;
      auto ec = glz::write_term(sw, buff);
      trace.end("write_term");

      expect(not ec) << glz::format_error(ec, "can't write");

      my_struct s{};
      ec = glz::read_term(s, buff);
      expect(not ec) << glz::format_error(ec, "can't read");

      expect(s.d == 2.71827);
      expect(s.i == 123);
      expect(s.arr == decltype(s.arr){45, 67, 89});
      expect(s.hello == "Hello write meta");
   };

   "write_proplist_term"_test = [] {
      trace.begin("write_term");
      my_struct sw{.i = 123, .d = 2.71827, .hello = "Hello write", .a = "qwe"_atom, .arr = {45, 67, 89}, .b = true};
      std::vector<std::uint8_t> buff;
      auto ec = glz::write_term<glz::eetf::proplist_layout>(sw, buff);
      trace.end("write_term");

      expect(not ec) << glz::format_error(ec, "can't write");

      my_struct s{};
      ec = glz::read_term<glz::eetf::proplist_layout>(s, buff);
      expect(not ec) << glz::format_error(ec, "can't read");

      expect(s.a == "qwe");
      expect(s.d == 2.71827);
      expect(s.i == 123);
      expect(s.arr == decltype(s.arr){45, 67, 89});
      expect(s.hello == "Hello write");
      expect(s.b == true);
   };

   "write_proplist_term_meta"_test = [] {
      trace.begin("write_term");
      my_struct_meta sw(123, 2.71827, "Hello write meta", {45, 67, 89});
      std::vector<std::uint8_t> buff;
      auto ec = glz::write_term<glz::eetf::proplist_layout>(sw, buff);
      trace.end("write_term");

      expect(not ec) << glz::format_error(ec, "can't write");

      my_struct s{};
      ec = glz::read_term<glz::eetf::proplist_layout>(s, buff);
      expect(not ec) << glz::format_error(ec, "can't read");

      expect(s.d == 2.71827);
      expect(s.i == 123);
      expect(s.arr == decltype(s.arr){45, 67, 89});
      expect(s.hello == "Hello write meta");
   };

   "read_write_string_as_atom"_test = [] {
      trace.begin("read_write_string_as_atom");
      atom_rw s{}, r{};
      auto ec = glz::read_term(s, term_atom);
      expect(not ec) << glz::format_error(ec, "can't read");
      expect(s.a == "qwe");

      std::vector<std::uint8_t> out{};
      expect(not glz::write_term(s, out)) << "can't write";
      expect(not glz::read_term(r, out)) << "can't read again";
      expect(r.a == "qwe");

      trace.end("read_write_string_as_atom");
   };

   "write_read_long_string"_test = [] {
      trace.begin("write_read_long_string");

      // 66000 elements (more than uint16)
      constexpr std::size_t items = 66000;

      std::vector<int> term_src;
      term_src.reserve(items);
      for (auto i = items; i != 0; --i) {
         term_src.push_back('0');
      }

      std::vector<std::uint8_t> out;
      expect(not glz::write_term(term_src, out)) << "can't write";

      std::string term_dst;
      expect(not glz::read_term(term_dst, out)) << "can't read";
      expect(std::equal(term_dst.begin(), term_dst.end(), term_src.begin(), term_src.end())) << "terms mismatch";

      term_src.push_back(0xFFFF);
      expect(not glz::write_term(term_src, out)) << "can't write";
      const auto res = glz::read_term(term_dst, out);
      expect(!!res);
      expect(res.ec == glz::error_code::parse_error);

      trace.end("write_read_long_string");
   };

   "roundtrip_map_as_proplist"_test = [] {
      trace.begin("roundtrip_map_as_proplist");
      std::map<std::string, int> m = {{"first", 1}, {"second", 2}, {"third", 3}}, v;
      std::vector<std::uint8_t> buff;
      auto ec = glz::write_term<glz::eetf::proplist_layout>(m, buff);

      expect(not ec) << glz::format_error(ec, "can't write map");

      ec = glz::read_term<glz::eetf::proplist_layout>(v, buff);
      expect(not ec) << glz::format_error(ec, "can't read map");

      expect(m == v);
      trace.end("roundtrip_map_as_proplist");
   };

   "write_variant"_test = [] {
      using Doubles = std::vector<double>;
      using V = std::variant<int, Doubles>;
      V v = Doubles{1.2, 3.4, 5.6};
      std::string buffer{};
      expect(not glz::write_term(v, buffer));

      // can't parse into std::variant (see comment in eetf/read.cpp)
      Doubles res;
      expect(not glz::read_term(res, buffer));
      expect(res == std::get<Doubles>(v));

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"([1.2,3.4,5.6])") << json;
   };

   "truncated string term into a byte sequence"_test = [] {
      // ERL_STRING_EXT "abc" with the buffer ending one byte early, inside a larger allocation the
      // way a frame cut out of a receive buffer would be. decode_token fails on it, and its scratch
      // string is then one byte longer than the sequence it would be copied into.
      const std::array<char, 7> storage{char(glz::eetf_magic_version), uint8_t(glz::eetf_tag::STRING), 0, 3, 'a', 'b', 'c'};
      const std::string_view truncated{storage.data(), storage.size() - 1};

      // Under AddressSanitizer the overrun shows as a heap-buffer-overflow WRITE.
      std::vector<std::uint8_t> bytes{};
      expect(glz::read_term(bytes, truncated).ec == glz::error_code::unexpected_end);

      struct
      {
         std::array<std::uint8_t, 3> bytes{};
         std::uint8_t next = 0x55;
      } fixed{};
      expect(glz::read_term(fixed.bytes, truncated).ec == glz::error_code::unexpected_end);
      expect(fixed.next == 0x55) << "the read wrote past the end of the array";
   };

   "non-numeric term into an integer is a controlled error"_test = [] {
      // decode_number must reject a non-numeric term rather than silently leaving the value
      // untouched and reporting success
      const std::array<std::uint8_t, 7> buffer{uint8_t(glz::eetf_magic_version),
                                               uint8_t(glz::eetf_tag::SMALL_ATOM_UTF8), 4,
                                               't', 'r', 'u', 'e'};
      int v = 41;
      const auto ec = glz::read_term(v, buffer);
      expect(ec.ec == glz::error_code::elements_not_convertible_to_design);
      expect(v == 41);
   };

   "tuple term into a std::tuple"_test = [] {
      const std::array<std::uint8_t, 10> buffer{uint8_t(glz::eetf_magic_version),
                                                uint8_t(glz::eetf_tag::SMALL_TUPLE), 2,
                                                uint8_t(glz::eetf_tag::SMALL_ATOM_UTF8), 3, 'a', 't', 'o',
                                                uint8_t(glz::eetf_tag::SMALL_INTEGER), 7};
      std::tuple<glz::eetf::atom, int> t{};
      const auto ec = glz::read_term(t, buffer);
      expect(not ec) << glz::format_error(ec, "can't read tuple");
      expect(std::get<0>(t) == "ato");
      expect(std::get<1>(t) == 7);
   };

   "read-binary"_test = [] {
      std::vector<std::uint8_t> term = {
         uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::BINARY), 0x0, 0x0, 0x1, 0x0};

      term.reserve(0x100);
      for (int i = 0; i < 0x100; ++i) term.push_back(1);

      std::vector<std::uint8_t> bin;
      const auto ec = glz::read_term(bin, term);
      expect(not ec) << glz::format_error(ec, "can't read binary");
      expect(0x100 == bin.size());
   };
};

struct eetf_escape_opts : glz::eetf::eetf_opts
{
   bool escape_control_characters = true;
};

suite eetf_to_json_tests = [] {
   "eetf_to_json binds at the same level as the readers"_test = [] {
      // Only containers take a level, so a scalar fits inside the deepest container the limit allows.
      constexpr auto limit = glz::max_recursive_depth_limit;
      const auto build = [](size_t levels, std::string_view innermost) {
         std::string b{char(131)}; // format version
         for (size_t i = 0; i < levels; ++i) {
            b += std::string_view{"l\0\0\0\1", 5}; // LIST_EXT of one element
         }
         b += innermost;
         b.append(levels, 'j'); // each list's NIL_EXT tail
         return b;
      };
      const std::string one{'a', char(1)}; // SMALL_INTEGER_EXT
      const std::string empty{'j'}; // NIL_EXT, written as []

      std::string json{};
      expect(not glz::eetf_to_json(build(limit, one), json));
      expect(json == std::string(limit, '[') + "1" + std::string(limit, ']'));
      expect(not glz::eetf_to_json(build(limit - 1, empty), json));
      expect(glz::eetf_to_json(build(limit, empty), json) == glz::error_code::exceeded_max_recursive_depth);
   };

   "eetf_to_json true"_test = [] {
      bool b = true;
      std::string buffer{};
      expect(not glz::write_term(b, buffer));

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"(true)");
   };

   "eetf_to_json false"_test = [] {
      bool b = false;
      std::string buffer{};
      expect(not glz::write_term(b, buffer));

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"(false)");
   };

   "eetf_to_json double"_test = [] {
      double v = 3.14;
      std::string buffer{};
      expect(not glz::write_term(v, buffer));

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"(3.14)") << json;
      double res{};
      expect(!glz::read_json(res, json));
      expect(v == res);
   };

   "eetf_to_json string"_test = [] {
      std::string v = "Hello World";
      std::string buffer{};
      expect(not glz::write_term(v, buffer));

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"("Hello World")") << json;
   };

   "eetf_to_json atom"_test = [] {
      auto v = "hello"_atom;
      std::string buffer{};
      expect(not glz::write_term(v, buffer));

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"("hello")") << json;
   };

   "eetf_to_json std::map"_test = [] {
      std::map<std::string, int> v = {{"first", 1}, {"second", 2}, {"third", 3}};
      std::string buffer{};
      expect(not glz::write_term(v, buffer));

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"({"first":1,"second":2,"third":3})") << json;

      expect(!glz::eetf_to_json<glz::opts{.prettify = true}>(buffer, json));
      expect(json ==
             R"({
   "first": 1,
   "second": 2,
   "third": 3
})") << json;
   };

   "eetf_to_json std::vector<int32_t>"_test = [] {
      std::vector<int32_t> v = {1, 2, 3, 4, 5};
      std::string buffer{};
      expect(not glz::write_term(v, buffer));

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"([1,2,3,4,5])") << json;
   };

   "eetf_to_json empty std::vector"_test = [] {
      std::vector<int32_t> v{};
      std::string buffer{};
      expect(not glz::write_term(v, buffer));

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"([])") << json;
   };

   "eetf_to_json std::vector<double>"_test = [] {
      std::vector<double> v = {1.0, 2.0, 3.0, 4.0, 5.0};
      std::string buffer{};
      expect(not glz::write_term(v, buffer));

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"([1,2,3,4,5])") << json;
   };

   "eetf_to_json std::vector<std::string>"_test = [] {
      std::vector<std::string> v = {"one", "two", "three"};
      std::string buffer{};
      expect(not glz::write_term(v, buffer));

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"(["one","two","three"])") << json;
   };

   "eetf_to_json std::tuple<int, std::string>"_test = [] {
      std::tuple<int, std::string> v = {99, "spiders"};
      std::string buffer{};
      expect(not glz::write_term(v, buffer));

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"([99,"spiders"])") << json;
   };

   "eetf_to_json small big integer"_test = [] {
      const std::array<std::uint8_t, 5> buffer{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::SMALL_BIG), 1, 0, 42};

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == "42") << json;
   };

   "eetf_to_json truncated small big integer"_test = [] {
      const std::array<std::uint8_t, 2> missing_size{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::SMALL_BIG)};
      const std::array<std::uint8_t, 3> missing_sign{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::SMALL_BIG), 1};
      const std::array<std::uint8_t, 4> missing_digits{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::SMALL_BIG), 8,
                                                       0};
      const std::array<std::uint8_t, 6> partial_digits{
         uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::SMALL_BIG), 3, 0, 1, 2};

      expect_unexpected_end(missing_size);
      expect_unexpected_end(missing_sign);
      expect_unexpected_end(missing_digits);
      expect_unexpected_end(partial_digits);
   };

   "eetf_to_json empty buffer"_test = [] {
      // No version byte at all: the entry guard rejects before decode_version reads the tag.
      const std::string buffer{};
      std::string json{};
      const auto ec = glz::eetf_to_json(buffer, json);
      expect(ec.ec == glz::error_code::no_read_input);
   };

   "eetf_to_json truncated map"_test = [] {
      // ERL_MAP_EXT declares arity 1 but the buffer ends before any key/value entry.
      const std::array<std::uint8_t, 6> missing_entries{
         uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::MAP), 0, 0, 0, 1};
      // ERL_MAP_EXT arity 1 with a key tag (ERL_ATOM_EXT) as the final byte: the tag must be
      // classified without ei_get_type reading its 2-byte length header past the end.
      const std::array<std::uint8_t, 7> truncated_key{
         uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::MAP), 0, 0, 0, 1, uint8_t(glz::eetf_tag::ATOM)};

      expect_unexpected_end(missing_entries);
      expect_unexpected_end(truncated_key);
   };

   "eetf_to_json list missing tail"_test = [] {
      // ERL_LIST_EXT, one element (small integer 5), but the ERL_NIL_EXT tail is missing.
      const std::array<std::uint8_t, 8> missing_tail{
         uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::LIST), 0, 0, 0, 1, uint8_t(glz::eetf_tag::SMALL_INTEGER), 5};
      std::string json{};
      const auto ec = glz::eetf_to_json(missing_tail, json);
      expect(ec.ec == glz::error_code::unexpected_end);

      // The same list with the NIL tail present parses cleanly: the tail guard must not reject it.
      const std::array<std::uint8_t, 9> with_tail{uint8_t(glz::eetf_magic_version),
                                                  uint8_t(glz::eetf_tag::LIST),
                                                  0,
                                                  0,
                                                  0,
                                                  1,
                                                  uint8_t(glz::eetf_tag::SMALL_INTEGER),
                                                  5,
                                                  uint8_t(glz::eetf_tag::NIL)};
      json.clear();
      expect(!glz::eetf_to_json(with_tail, json));
      expect(json == "[5]") << json;
   };

   "eetf_to_json list improper tail"_test = [] {
      // ERL_LIST_EXT with one element and a non-NIL tail tag (ERL_MAP_EXT) as the final byte. The
      // tail must be classified from its single tag byte without ei_get_type reading the 4-byte
      // length header past the end of the buffer.
      const std::array<std::uint8_t, 9> buffer{uint8_t(glz::eetf_magic_version),
                                               uint8_t(glz::eetf_tag::LIST),
                                               0,
                                               0,
                                               0,
                                               1,
                                               uint8_t(glz::eetf_tag::SMALL_INTEGER),
                                               5,
                                               uint8_t(glz::eetf_tag::MAP)};
      std::string json{};
      const auto ec = glz::eetf_to_json(buffer, json);
      expect(ec.ec == glz::error_code::array_element_not_found);
   };

   "eetf_to_json truncated scalar"_test = [] {
      // Numeric tags whose fixed payload is cut off after the tag: ei_decode_long/double must not
      // read it off the raw pointer before the bounds check.
      const std::array<std::uint8_t, 2> small_int{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::SMALL_INTEGER)};
      const std::array<std::uint8_t, 2> integer{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::INTEGER)};
      const std::array<std::uint8_t, 4> integer_partial{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::INTEGER), 0,
                                                        0};
      const std::array<std::uint8_t, 2> new_float{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::FLOAT_NEW)};
      const std::array<std::uint8_t, 2> old_float{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::FLOAT)};

      expect_unexpected_end(small_int);
      expect_unexpected_end(integer);
      expect_unexpected_end(integer_partial);
      expect_unexpected_end(new_float);
      expect_unexpected_end(old_float);
   };

   "eetf_to_json truncated container header"_test = [] {
      // Container tags whose 1- or 4-byte arity is cut off after the tag: decode_*_header must not
      // read it off the raw pointer before the bounds check.
      const std::array<std::uint8_t, 2> list{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::LIST)};
      const std::array<std::uint8_t, 4> list_partial{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::LIST), 0, 0};
      const std::array<std::uint8_t, 2> map{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::MAP)};
      const std::array<std::uint8_t, 2> small_tuple{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::SMALL_TUPLE)};
      const std::array<std::uint8_t, 2> large_tuple{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::LARGE_TUPLE)};

      expect_unexpected_end(list);
      expect_unexpected_end(list_partial);
      expect_unexpected_end(map);
      expect_unexpected_end(small_tuple);
      expect_unexpected_end(large_tuple);
   };

   "eetf_to_json oversized list arity terminates"_test = [] {
      // List header declares 2^32-1 elements but only one is present. The sequence loop must stop
      // on the first exhausted read rather than spinning through the declared arity.
      const std::array<std::uint8_t, 8> buffer{uint8_t(glz::eetf_magic_version),
                                               uint8_t(glz::eetf_tag::LIST),
                                               0xFF,
                                               0xFF,
                                               0xFF,
                                               0xFF,
                                               uint8_t(glz::eetf_tag::SMALL_INTEGER),
                                               1};
      std::string json{};
      const auto ec = glz::eetf_to_json(buffer, json);
      expect(ec.ec == glz::error_code::unexpected_end);
   };

   "eetf_to_json no header"_test = [] {
      constexpr int items = 3;
      std::vector<simple> v;
      for (int idx = 0; idx < items; idx++) {
         v.push_back({idx});
      }

      std::string buffer{};
      expect(not glz::write_term(v, buffer));

      // parse list header manually and iterate through items
      int index{0};
      int version;
      int res = ei_decode_version(buffer.data(), &index, &version);
      expect(res == 0);
      expect(version == glz::eetf_magic_version);

      int arity;
      res = ei_decode_list_header(buffer.data(), &index, &arity);
      expect(res == 0);
      expect(arity == items);

      for (int idx = 0; idx < arity; idx++) {
         std::string json;
         int curr = index;
         res = ei_skip_term(buffer.data(), &index);
         expect(res == 0);

         expect(!glz::eetf_to_json<glz::no_header_on<glz::eetf::eetf_opts{}>()>(
            std::string_view{buffer.data() + curr, static_cast<size_t>(index - curr)}, json));
         expect(json == std::format(R"({{"a":{}}})", idx));
      }
   };

   "eetf_to_json empty binary"_test = [] {
      const std::array<std::uint8_t, 6> buffer{
         uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::BINARY), 0x0, 0x0, 0x0, 0x0};

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == "\"\"") << json;
   };

   "eetf_to_json 1-byte binary"_test = [] {
      std::array<std::uint8_t, 7> buffer{
         uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::BINARY), 0x0, 0x0, 0x0, 0x1, 0};

      std::string json{};
      expect(!glz::eetf_to_json<glz::eetf::eetf_opts{.binary_as_base64 = true}>(buffer, json));
      expect(json == "\"AA==\"") << json;

      buffer[6] = '0';
      expect(!glz::eetf_to_json<glz::eetf::eetf_opts{.binary_as_base64 = true}>(buffer, json));
      expect(json == "\"MA==\"") << json;
   };

   "eetf_to_json check big-endian size"_test = [] {
      // 0x03E8 == 1000, and the payload is 1000 zero bytes.
      constexpr std::array<std::uint8_t, 1006> buffer{
         uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::BINARY), 0, 0, 0x03, 0xE8};

      // A binary of NULs is the case the default exists for. Before, this converted "successfully"
      // to 1995 bytes of which 1993 were NUL: not JSON, and reported as a success.
      std::string rejected{};
      expect(glz::eetf_to_json(buffer, rejected).ec == glz::error_code::invalid_control_character);

      // The length decode is what this test is about, so escape and check the result is a
      // well formed string of 1000 escaped NULs.
      std::string json{};
      expect(!glz::eetf_to_json<eetf_escape_opts{}>(buffer, json));
      expect(json.size() == 2 + 1000 * 6) << json.size();

      std::string round_trip{};
      expect(!glz::read_json(round_trip, json));
      expect(round_trip == std::string(1000, '\0'));
   };

   "eetf_to_json truncated binary"_test = [] {
      constexpr std::array<std::uint8_t, 2> no_size{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::BINARY)};
      constexpr std::array<std::uint8_t, 3> truncated_size{uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::BINARY),
                                                           0x1};
      constexpr std::array<std::uint8_t, 6> truncated_body{
         uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::BINARY), 0x0, 0x0, 0x0, 0x1};

      expect_unexpected_end(no_size);
      expect_unexpected_end(truncated_size);
      expect_unexpected_end(truncated_body);
   };

   "eetf_to_json binary key map"_test = [] {
      constexpr std::array<std::uint8_t, 18> buffer{uint8_t(glz::eetf_magic_version),
                                                    uint8_t(glz::eetf_tag::MAP),
                                                    0,
                                                    0,
                                                    0,
                                                    1,
                                                    uint8_t(glz::eetf_tag::BINARY),
                                                    0,
                                                    0,
                                                    0,
                                                    1,
                                                    'a',
                                                    uint8_t(glz::eetf_tag::BINARY),
                                                    0,
                                                    0,
                                                    0,
                                                    1,
                                                    '1'};

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"({"a":"1"})") << json;
   };

   "eetf_to_json binary key map explicit convert"_test = [] {
      constexpr std::array<std::uint8_t, 18> buffer{uint8_t(glz::eetf_magic_version),
                                                    uint8_t(glz::eetf_tag::MAP),
                                                    0,
                                                    0,
                                                    0,
                                                    1,
                                                    uint8_t(glz::eetf_tag::BINARY),
                                                    0,
                                                    0,
                                                    0,
                                                    1,
                                                    '0',
                                                    uint8_t(glz::eetf_tag::BINARY),
                                                    0,
                                                    0,
                                                    0,
                                                    1,
                                                    1};

      // The subject here is the binary map key. The value byte is a control character, which the
      // converter refuses by default, so this opts into escaping to keep exercising the key path.
      std::string json{};
      expect(!glz::eetf_to_json<eetf_escape_opts{}>(buffer, json));
      expect(json == "{\"0\":\"\\u0001\"}") << json;

      std::string rejected{};
      expect(glz::eetf_to_json(buffer, rejected).ec == glz::error_code::invalid_control_character);
   };

   "eetf_to_json quotes an atom object key"_test = [] {
      // A JSON object key must be a string. The true/false atoms emit as bare literals in value
      // position, which is right, but as a key that produced `{true:1}` and reported success.
      constexpr std::array<std::uint8_t, 14> buffer{uint8_t(glz::eetf_magic_version),
                                                    std::uint8_t(glz::eetf_tag::MAP),
                                                    0,
                                                    0,
                                                    0,
                                                    1,
                                                    uint8_t(glz::eetf_tag::SMALL_ATOM_UTF8),
                                                    4,
                                                    't',
                                                    'r',
                                                    'u',
                                                    'e',
                                                    uint8_t(glz::eetf_tag::SMALL_INTEGER),
                                                    1};

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == R"({"true":1})") << json;

      std::map<std::string, int> round_trip{};
      expect(!glz::read_json(round_trip, json)) << json;
      expect(round_trip == std::map<std::string, int>{{"true", 1}});
   };

   "eetf_to_json binary rejects control characters by default"_test = [] {
      // binary_as_base64 is off by default, so an ERL_BINARY_EXT payload is emitted as a JSON
      // string. Its bytes are arbitrary, so a control byte among them is entirely possible, and
      // it cannot be written as JSON without \uXXXX. Refused rather than mangled.
      constexpr std::array<std::uint8_t, 9> buffer{
         uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::BINARY), 0, 0, 0, 3, 'a', 1, 'b'};

      std::string json{};
      expect(glz::eetf_to_json(buffer, json).ec == glz::error_code::invalid_control_character);

      // Two ways across: escape the byte, or carry the binary as base64.
      std::string escaped{};
      expect(!glz::eetf_to_json<eetf_escape_opts{}>(buffer, escaped));
      expect(escaped == "\"a\\u0001b\"") << escaped;

      std::string round_trip{};
      expect(!glz::read_json(round_trip, escaped)) << escaped;
      expect(round_trip == std::string("a\001b"));
   };
   "eetf_to_json binary passes through control characters that have a short escape"_test = [] {
      // The default refuses only control characters with no two-character JSON escape. Backspace,
      // tab, newline, form feed and carriage return have one, so they keep converting normally.
      // The reject sits in the else of the escape table lookup and cannot see them.
      constexpr std::array<std::uint8_t, 11> tail{
         uint8_t(glz::eetf_magic_version), uint8_t(glz::eetf_tag::BINARY), 0, 0, 0, 5, '\b', '\t', '\n', '\f', '\r'};

      std::string tail_json{};
      expect(!glz::eetf_to_json(tail, tail_json)) << tail_json;
      expect(tail_json == R"("\b\t\n\f\r")") << tail_json;

      // Long enough that the run lands past the scalar tail, in the writer's block scan, which
      // rejects at a separate site.
      const std::string payload = std::string(64, 'a') + "\b\t\n\f\r" + std::string(64, 'b');
      std::string buffer{};
      buffer.push_back(char(glz::eetf_magic_version));
      buffer.push_back(char(glz::eetf_tag::BINARY));
      for (int shift = 24; shift >= 0; shift -= 8) {
         buffer.push_back(char(uint8_t(payload.size() >> shift)));
      }
      buffer += payload;

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json)) << json;

      std::string round_trip{};
      expect(!glz::read_json(round_trip, json)) << json;
      expect(round_trip == payload);
   };

   "eetf_to_json rejects a changed protocol version"_test = [] {
      // 132 where 131 is expected: the conversion must say so before it looks at the term
      const std::array<std::uint8_t, 3> buffer{132, uint8_t(glz::eetf_tag::SMALL_INTEGER), 1};
      std::string json{};
      expect(glz::eetf_to_json(buffer, json).ec == glz::error_code::version_mismatch);
   };
};

suite etf_from_erlang = [] {
   "terms encoded by real Erlang convert to the documented JSON forms"_test = [] {
      const auto build_seq = [](int n) {
         std::string s = "[";
         for (int i = 1; i <= n; ++i) {
            if (i > 1) {
               s += ',';
            }
            s += std::to_string(i);
         }
         s += ']';
         return s;
      };

      struct ok_case
      {
         std::string name;
         std::string_view term;
         std::string expected;
         // compare by parsed value, not raw string: Erlang serializes map entries in
         // arbitrary order, so the key order in the wire form is not stable
         bool semantic = false;
      };
      const std::vector<ok_case> ok_cases = {
         // integers: every encoding the writers are known to emit
         {"small integer", "0", "0"},
         {"small integer max", "255", "255"},
         {"integer", "256", "256"},
         {"signed integer min", "-2147483648", "-2147483648"},
         {"small big unsigned", "4294967295", "4294967295"},
         // the largest magnitude the 8-byte SMALL_BIG digit array can hold; 2^64 itself
         // needs 9 bytes and is a controlled error below
         {"small big uint64 max", "(1 bsl 64) - 1", "18446744073709551615"},
         {"small big -2^32", "-(1 bsl 32)", "-4294967296"},
         // floats
         {"float", "1.25", "1.25"},
         {"negative float", "-0.5", "-0.5"},
         // atoms
         {"atom", "hello", "\"hello\""},
         // a non-Latin-1 atom arrives as SMALL_ATOM_UTF8 with a UTF-8 payload; built at runtime,
         // because erl_parse (used by -eval) does not accept quoted atom literals
         {"unicode atom", "list_to_atom(\"hëllo\")", "\"hëllo\""},
         // booleans
         {"true", "true", "true"},
         {"false", "false", "false"},
         // lists, strings and tuples. A value over 255 keeps each list out of the
         // charlist encoding: real Erlang writes a proper list of integers 0..255 as
         // ERL_STRING_EXT, which this library maps to a JSON string, not a JSON array.
         {"empty list", "[]", "[]"},
         {"list", "[1, 300, 3]", "[1,300,3]"},
         {"nested list", "[1, [300, [500]]]", "[1,[300,[500]]]"},
         {"charlist is a string", "[104,101,108,108,111]", "\"hello\""},
         {"small tuple", "{1,2,3}", "[1,2,3]"},
         {"large tuple", "list_to_tuple(lists:seq(1,300))", build_seq(300)},
         // binaries
         {"binary", "<<\"hello\">>", "\"hello\""},
         {"empty binary", "<<>>", "\"\""},
         // maps
         {"atom keys", "#{a => 1, b => [104,101,108,108,111]}", "{\"a\":1,\"b\":\"hello\"}", true},
         {"charlist keys", "#{\"k\" => 1}", "{\"k\":1}"},
         {"binary keys", "#{<<\"k\">> => <<\"v\">>}", "{\"k\":\"v\"}"},
         {"true as a key", "#{true => 1}", "{\"true\":1}"},
         // everything at once
         {"mixed nesting", "[{a, [#{b => c}]}]", "[[\"a\",[{\"b\":\"c\"}]]]"},
      };

      struct bad_case
      {
         std::string name;
         std::string_view term;
         glz::error_code ec;
         std::string_view escaped; // expected with eetf_escape_opts, when the term is worth converting
      };
      const std::vector<bad_case> bad_cases = {
         // no JSON form this library promises to produce
         {"reference", "make_ref()", glz::error_code::syntax_error, ""},
         {"pid", "self()", glz::error_code::syntax_error, ""},
         {"port", "erlang:open_port({spawn, [\"true\"]}, [])", glz::error_code::syntax_error, ""},
         {"local function", "(fun() -> ok end)", glz::error_code::syntax_error, ""},
         {"remote function", "fun lists:reverse/1", glz::error_code::syntax_error, ""},
         {"bit binary", "<<101:3>>", glz::error_code::syntax_error, ""},
         {"large big 2^2041", "(1 bsl 2041)", glz::error_code::syntax_error, ""},
         {"integer map key", "#{1 => 2}", glz::error_code::syntax_error, ""},
         // fits in no variant alternative
         {"small big 2^64", "(1 bsl 64)", glz::error_code::no_matching_variant_type, ""},
         {"small big 2^100", "(1 bsl 100)", glz::error_code::no_matching_variant_type, ""},
         // has a JSON form, but not one a sequence target or a JSON string can carry
         {"improper list", "[1,2|3]", glz::error_code::array_element_not_found, ""},
         {"binary with control character",
          "<<\"a\",1,\"b\">>",
          glz::error_code::invalid_control_character,
          "\"a\\u0001b\""},
         // a charlist of control bytes takes the same ERL_STRING_EXT path as the binary above
         {"charlist of control bytes",
          "[1,2,3]",
          glz::error_code::invalid_control_character,
          "\"\\u0001\\u0002\\u0003\""},
      };

      std::vector<std::string_view> literals;
      literals.reserve(ok_cases.size() + bad_cases.size());
      for (const auto& c : ok_cases) {
         literals.push_back(c.term);
      }
      for (const auto& c : bad_cases) {
         literals.push_back(c.term);
      }

      const auto res = erlis::try_binary_terms(literals);
      expect(res.ok) << "erl failed: " << res.error;
      if (!res.ok) {
         return;
      }
      expect(res.terms.size() == literals.size())
         << std::format("expected {} terms, got {}", literals.size(), res.terms.size());
      if (res.terms.size() != literals.size()) {
         return;
      }

      std::size_t idx = 0;
      for (const auto& c : ok_cases) {
         std::string json{};
         const auto ec = glz::eetf_to_json(res.terms[idx++], json);
         expect(not ec) << std::format("{}: {}", c.name, glz::format_error(ec));
         if (c.semantic) {
            // parse both sides into a key-sorted object so entry order cannot affect the result
            std::map<std::string, std::variant<int64_t, std::string>> got{};
            std::map<std::string, std::variant<int64_t, std::string>> want{};
            const auto eg = glz::read_json(got, json);
            const auto ew = glz::read_json(want, c.expected);
            expect(not eg && not ew && got == want)
               << std::format("{}: expected {}, got {}", c.name, c.expected, json);
         }
         else {
            expect(json == c.expected)
               << std::format("{}: expected {}, got {}", c.name, c.expected, json);
         }
      }
      for (const auto& c : bad_cases) {
         const auto& term = res.terms[idx++];
         std::string json{};
         const auto ec = glz::eetf_to_json(term, json);
         expect(ec.ec == c.ec)
            << std::format("{}: expected {}, got {}", c.name, glz::format_error(c.ec), glz::format_error(ec));
         if (not c.escaped.empty()) {
            std::string escaped{};
            const auto e2 = glz::eetf_to_json<eetf_escape_opts{}>(term, escaped);
            expect(not e2) << std::format("{}: {}", c.name, glz::format_error(e2));
            expect(escaped == c.escaped) << std::format("{}: expected {}, got {}", c.name, c.escaped, escaped);
         }
      }
   };

   "unknown fields skip over every term kind"_test = [] {
      // One field per term kind the skipper must get past: a pid, a reference, a port, a list
      // with a nested list, a map holding an improper list, and a tuple.
      const auto res = erlis::try_binary_terms({
         "#{i => 42, d => 3.5, hello => \"Hello skip\", a => \"extra_atom\", arr => [9,8,7], "
         "unused_pid => self(), "
         "unused_ref => make_ref(), "
         "unused_port => erlang:open_port({spawn, [\"true\"]}, []), "
         "unused_list => [1,[2,3]], "
         "unused_map => #{x => [1|2]}, "
         "unused_tuple => {1, 2}}",
      });
      expect(res.ok) << "erl failed: " << res.error;
      if (!res.ok) {
         return;
      }

      my_struct s{};
      const auto ec =
         glz::read<glz::eetf::eetf_opts{.format = glz::EETF, .error_on_unknown_keys = false}>(s, res.terms[0]);
      expect(not ec) << glz::format_error(ec, "can't read");
      expect(s.i == 42);
      expect(s.d == 3.5);
      expect(s.hello == "Hello skip");
      expect(s.a == "extra_atom");
      expect(s.arr == decltype(s.arr){9, 8, 7});
      expect(s.b == false);
   };
};

suite etf_to_erlang = [] {
   "terms written by glaze decode in a real Erlang interpreter"_test = [] {
      struct case_t
      {
         std::string name;
         std::vector<std::uint8_t> bytes;
         std::string expected;
      };
      std::vector<case_t> cases;

      const auto add = [&](std::string name, auto&& value, std::string expected) {
         std::vector<std::uint8_t> bytes{};
         const auto ec = glz::write_term(value, bytes);
         expect(not ec) << std::format("{}: {}", name, glz::format_error(ec));
         if (ec) {
            return;
         }
         cases.push_back({std::move(name), std::move(bytes), std::move(expected)});
      };

      const auto add_proplist = [&](std::string name, auto&& value, std::string expected) {
         std::vector<std::uint8_t> bytes{};
         const auto ec = glz::write_term<glz::eetf::proplist_layout>(value, bytes);
         expect(not ec) << std::format("{}: {}", name, glz::format_error(ec));
         if (ec) {
            return;
         }
         cases.push_back({std::move(name), std::move(bytes), std::move(expected)});
      };

      add("small integer", 255, "255");
      add("negative integer", -123456, "-123456");
      add("unsigned 64 max", std::numeric_limits<std::uint64_t>::max(), "18446744073709551615");
      add("signed 64 min", std::numeric_limits<std::int64_t>::min(), "-9223372036854775808");
      add("double", 3.14, "3.14");
      add("negative zero", -0.0, "-0.0");
      add("large double", 1.0e300, "1.0e300");
      add("true", true, "true");
      add("false", false, "false");
      add("string", std::string{"Hello World"}, "[72,101,108,108,111,32,87,111,114,108,100]");
      add("empty string", std::string{}, "[]");
      add("string with control byte", std::string{"a\1b", 3}, "[97,1,98]");
      add("utf-8 string", std::string{"h\xc3\xa9llo"}, "[104,195,169,108,108,111]");
      {
         // long enough to leave ERL_STRING_EXT (65535 bytes) and take the list encoding
         constexpr int n = 65537;
         std::string expected = "[";
         expected.reserve(static_cast<std::size_t>(n) * 3);
         for (int i = 0; i < n; ++i) {
            if (i) {
               expected += ',';
            }
            expected += "97";
         }
         expected += ']';
         add("string over 65535 bytes", std::string(n, 'a'), std::move(expected));
      }
      add("atom", "hola"_atom, "hola");
      add("list", std::vector<int>{1, 2, 3}, "[1,2,3]");
      add("empty list", std::vector<int>{}, "[]");
      add("list of strings", std::vector<std::string>{"one", "two"}, "[[111,110,101],[116,119,111]]");
      add("tuple", std::tuple<int, std::string>{99, "spiders"}, "[99,[115,112,105,100,101,114,115]]");
      // std::string keys take the string path and encode as ERL_STRING_EXT, which
      // Erlang reads back as a charlist (struct keys go through the atom path instead)
      add("map", std::map<std::string, int>{{"first", 1}, {"second", 2}, {"third", 3}},
          "{map,[{[102,105,114,115,116],1},{[115,101,99,111,110,100],2},{[116,104,105,114,100],3}]}");
      add("empty map", std::map<std::string, int>{}, "{map,[]}");
      {
         my_struct ms{.i = 123, .d = 2.71827, .hello = "Hello write", .a = "qwe"_atom, .arr = {45, 67, 89},
                      .b = true};
         add("struct as map", ms,
             "{map,[{a,qwe},{arr,[45,67,89]},{b,true},{d,2.71827},"
             "{hello,[72,101,108,108,111,32,119,114,105,116,101]},{i,123}]}");
         add_proplist("struct as proplist", ms,
                      "[[i,123],[d,2.71827],[hello,[72,101,108,108,111,32,119,114,105,116,101]],"
                      "[a,qwe],[arr,[45,67,89]],[b,true]]");
      }

      std::vector<std::vector<std::uint8_t>> all;
      all.reserve(cases.size());
      for (auto& c : cases) {
         all.push_back(std::move(c.bytes));
      }

      const auto res = erlis::terms_to_text(all);
      expect(res.ok) << "erl failed: " << res.error;
      if (!res.ok) {
         return;
      }
      expect(res.lines.size() == cases.size())
         << std::format("expected {} lines, got {}", cases.size(), res.lines.size());
      for (std::size_t i = 0; i < cases.size(); ++i) {
         expect(res.lines[i] == cases[i].expected)
            << std::format("{}: expected {}, got {}", cases[i].name, cases[i].expected, res.lines[i]);
      }
   };
};

int main()
{
   trace.end("eetf_test");
   const auto ec = glz::write_file_json(trace, "eetf_test.trace.json", std::string{});
   if (ec) {
      std::cerr << "trace output failed\n";
   }

   return 0;
}
