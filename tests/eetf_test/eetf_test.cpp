// Glaze Library
// For the license information refer to glaze.hpp

#define UT_RUN_TIME_ONLY

#include <array>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <map>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

#include "glaze/eetf/eetf_to_json.hpp"
#include "glaze/eetf/read.hpp"
#include "glaze/eetf/wrappers.hpp"
#include "glaze/eetf/write.hpp"
#include "glaze/json/read.hpp"
#include "glaze/trace/trace.hpp"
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
      my_struct sw{.i = 123, .d = 2.71827, .hello = "Hello write", .a = "qwe"_atom, .arr = {45, 67, 89}};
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
      my_struct sw{.i = 123, .d = 2.71827, .hello = "Hello write", .a = "qwe"_atom, .arr = {45, 67, 89}};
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
      const std::array<char, 7> storage{char(glz::eetf_magic_version), char(ERL_STRING_EXT), 0, 3, 'a', 'b', 'c'};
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
      const std::array<std::uint8_t, 5> buffer{uint8_t(glz::eetf_magic_version), uint8_t(ERL_SMALL_BIG_EXT), 1, 0, 42};

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == "42") << json;
   };

   "eetf_to_json truncated small big integer"_test = [] {
      const std::array<std::uint8_t, 2> missing_size{uint8_t(glz::eetf_magic_version), uint8_t(ERL_SMALL_BIG_EXT)};
      const std::array<std::uint8_t, 3> missing_sign{uint8_t(glz::eetf_magic_version), uint8_t(ERL_SMALL_BIG_EXT), 1};
      const std::array<std::uint8_t, 4> missing_digits{uint8_t(glz::eetf_magic_version), uint8_t(ERL_SMALL_BIG_EXT), 8,
                                                       0};
      const std::array<std::uint8_t, 6> partial_digits{
         uint8_t(glz::eetf_magic_version), uint8_t(ERL_SMALL_BIG_EXT), 3, 0, 1, 2};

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
         uint8_t(glz::eetf_magic_version), uint8_t(ERL_MAP_EXT), 0, 0, 0, 1};
      // ERL_MAP_EXT arity 1 with a key tag (ERL_ATOM_EXT) as the final byte: the tag must be
      // classified without ei_get_type reading its 2-byte length header past the end.
      const std::array<std::uint8_t, 7> truncated_key{
         uint8_t(glz::eetf_magic_version), uint8_t(ERL_MAP_EXT), 0, 0, 0, 1, uint8_t(ERL_ATOM_EXT)};

      expect_unexpected_end(missing_entries);
      expect_unexpected_end(truncated_key);
   };

   "eetf_to_json list missing tail"_test = [] {
      // ERL_LIST_EXT, one element (small integer 5), but the ERL_NIL_EXT tail is missing.
      const std::array<std::uint8_t, 8> missing_tail{
         uint8_t(glz::eetf_magic_version), uint8_t(ERL_LIST_EXT), 0, 0, 0, 1, uint8_t(ERL_SMALL_INTEGER_EXT), 5};
      std::string json{};
      const auto ec = glz::eetf_to_json(missing_tail, json);
      expect(ec.ec == glz::error_code::unexpected_end);

      // The same list with the NIL tail present parses cleanly: the tail guard must not reject it.
      const std::array<std::uint8_t, 9> with_tail{uint8_t(glz::eetf_magic_version),
                                                  uint8_t(ERL_LIST_EXT),
                                                  0,
                                                  0,
                                                  0,
                                                  1,
                                                  uint8_t(ERL_SMALL_INTEGER_EXT),
                                                  5,
                                                  uint8_t(ERL_NIL_EXT)};
      json.clear();
      expect(!glz::eetf_to_json(with_tail, json));
      expect(json == "[5]") << json;
   };

   "eetf_to_json list improper tail"_test = [] {
      // ERL_LIST_EXT with one element and a non-NIL tail tag (ERL_MAP_EXT) as the final byte. The
      // tail must be classified from its single tag byte without ei_get_type reading the 4-byte
      // length header past the end of the buffer.
      const std::array<std::uint8_t, 9> buffer{uint8_t(glz::eetf_magic_version),
                                               uint8_t(ERL_LIST_EXT),
                                               0,
                                               0,
                                               0,
                                               1,
                                               uint8_t(ERL_SMALL_INTEGER_EXT),
                                               5,
                                               uint8_t(ERL_MAP_EXT)};
      std::string json{};
      const auto ec = glz::eetf_to_json(buffer, json);
      expect(ec.ec == glz::error_code::array_element_not_found);
   };

   "eetf_to_json truncated scalar"_test = [] {
      // Numeric tags whose fixed payload is cut off after the tag: ei_decode_long/double must not
      // read it off the raw pointer before the bounds check.
      const std::array<std::uint8_t, 2> small_int{uint8_t(glz::eetf_magic_version), uint8_t(ERL_SMALL_INTEGER_EXT)};
      const std::array<std::uint8_t, 2> integer{uint8_t(glz::eetf_magic_version), uint8_t(ERL_INTEGER_EXT)};
      const std::array<std::uint8_t, 4> integer_partial{uint8_t(glz::eetf_magic_version), uint8_t(ERL_INTEGER_EXT), 0,
                                                        0};
      const std::array<std::uint8_t, 2> new_float{uint8_t(glz::eetf_magic_version), uint8_t(NEW_FLOAT_EXT)};
      const std::array<std::uint8_t, 2> old_float{uint8_t(glz::eetf_magic_version), uint8_t(ERL_FLOAT_EXT)};

      expect_unexpected_end(small_int);
      expect_unexpected_end(integer);
      expect_unexpected_end(integer_partial);
      expect_unexpected_end(new_float);
      expect_unexpected_end(old_float);
   };

   "eetf_to_json truncated container header"_test = [] {
      // Container tags whose 1- or 4-byte arity is cut off after the tag: decode_*_header must not
      // read it off the raw pointer before the bounds check.
      const std::array<std::uint8_t, 2> list{uint8_t(glz::eetf_magic_version), uint8_t(ERL_LIST_EXT)};
      const std::array<std::uint8_t, 4> list_partial{uint8_t(glz::eetf_magic_version), uint8_t(ERL_LIST_EXT), 0, 0};
      const std::array<std::uint8_t, 2> map{uint8_t(glz::eetf_magic_version), uint8_t(ERL_MAP_EXT)};
      const std::array<std::uint8_t, 2> small_tuple{uint8_t(glz::eetf_magic_version), uint8_t(ERL_SMALL_TUPLE_EXT)};
      const std::array<std::uint8_t, 2> large_tuple{uint8_t(glz::eetf_magic_version), uint8_t(ERL_LARGE_TUPLE_EXT)};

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
                                               uint8_t(ERL_LIST_EXT),
                                               0xFF,
                                               0xFF,
                                               0xFF,
                                               0xFF,
                                               uint8_t(ERL_SMALL_INTEGER_EXT),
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
         uint8_t(glz::eetf_magic_version), uint8_t(ERL_BINARY_EXT), 0x0, 0x0, 0x0, 0x0};

      std::string json{};
      expect(!glz::eetf_to_json(buffer, json));
      expect(json == "\"\"") << json;
   };

   "eetf_to_json 1-byte binary"_test = [] {
      std::array<std::uint8_t, 7> buffer{
         uint8_t(glz::eetf_magic_version), uint8_t(ERL_BINARY_EXT), 0x0, 0x0, 0x0, 0x1, 0};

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
         uint8_t(glz::eetf_magic_version), uint8_t(ERL_BINARY_EXT), 0, 0, 0x03, 0xE8};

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
      constexpr std::array<std::uint8_t, 2> no_size{uint8_t(glz::eetf_magic_version), uint8_t(ERL_BINARY_EXT)};
      constexpr std::array<std::uint8_t, 3> truncated_size{uint8_t(glz::eetf_magic_version), uint8_t(ERL_BINARY_EXT),
                                                           0x1};
      constexpr std::array<std::uint8_t, 6> truncated_body{
         uint8_t(glz::eetf_magic_version), uint8_t(ERL_BINARY_EXT), 0x0, 0x0, 0x0, 0x1};

      expect_unexpected_end(no_size);
      expect_unexpected_end(truncated_size);
      expect_unexpected_end(truncated_body);
   };

   "eetf_to_json binary key map"_test = [] {
      constexpr std::array<std::uint8_t, 18> buffer{uint8_t(glz::eetf_magic_version),
                                                    uint8_t(ERL_MAP_EXT),
                                                    0,
                                                    0,
                                                    0,
                                                    1,
                                                    uint8_t(ERL_BINARY_EXT),
                                                    0,
                                                    0,
                                                    0,
                                                    1,
                                                    'a',
                                                    uint8_t(ERL_BINARY_EXT),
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
                                                    uint8_t(ERL_MAP_EXT),
                                                    0,
                                                    0,
                                                    0,
                                                    1,
                                                    uint8_t(ERL_BINARY_EXT),
                                                    0,
                                                    0,
                                                    0,
                                                    1,
                                                    '0',
                                                    uint8_t(ERL_BINARY_EXT),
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
                                                    ERL_MAP_EXT,
                                                    0,
                                                    0,
                                                    0,
                                                    1,
                                                    uint8_t(ERL_SMALL_ATOM_UTF8_EXT),
                                                    4,
                                                    't',
                                                    'r',
                                                    'u',
                                                    'e',
                                                    uint8_t(ERL_SMALL_INTEGER_EXT),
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
         uint8_t(glz::eetf_magic_version), uint8_t(ERL_BINARY_EXT), 0, 0, 0, 3, 'a', 1, 'b'};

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
         uint8_t(glz::eetf_magic_version), uint8_t(ERL_BINARY_EXT), 0, 0, 0, 5, '\b', '\t', '\n', '\f', '\r'};

      std::string tail_json{};
      expect(!glz::eetf_to_json(tail, tail_json)) << tail_json;
      expect(tail_json == R"("\b\t\n\f\r")") << tail_json;

      // Long enough that the run lands past the scalar tail, in the writer's block scan, which
      // rejects at a separate site.
      const std::string payload = std::string(64, 'a') + "\b\t\n\f\r" + std::string(64, 'b');
      std::string buffer{};
      buffer.push_back(char(glz::eetf_magic_version));
      buffer.push_back(char(ERL_BINARY_EXT));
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
};

// Untrusted input through the reader. Each case here read past the end of its buffer or
// trusted a wire count before the fix; under ASan the test binary is the oracle for the
// over-reads, and the error code is the check that the count is now refused.
suite etf_untrusted_input_tests = [] {
   "truncated_list_header_is_unexpected_end"_test = [] {
      // version | LIST_EXT, and nothing else: the 4 byte arity is not in the buffer
      const std::array<uint8_t, 2> buffer{131, uint8_t(ERL_LIST_EXT)};
      std::vector<int32_t> value{};
      const auto ec = glz::read_term(value, buffer);
      expect(ec.ec == glz::error_code::unexpected_end) << glz::format_error(ec, "");
      expect(value.empty());
   };

   "list_arity_beyond_buffer_is_not_allocated"_test = [] {
      // version | LIST_EXT | arity 0x7FFFFFFF, no elements. A six byte message must not reach
      // the allocator with a count of two billion.
      const std::array<uint8_t, 6> buffer{131, uint8_t(ERL_LIST_EXT), 0x7F, 0xFF, 0xFF, 0xFF};
      std::vector<int32_t> value{};
      const auto ec = glz::read_term(value, buffer);
      expect(ec.ec == glz::error_code::unexpected_end) << glz::format_error(ec, "");
      expect(value.empty());
   };

   "truncated_tuple_element_is_unexpected_end"_test = [] {
      // version | SMALL_TUPLE_EXT arity 2, no elements. Used to leave both members at their
      // defaults and report success.
      const std::array<uint8_t, 3> buffer{131, uint8_t(ERL_SMALL_TUPLE_EXT), 2};
      std::tuple<int32_t, int32_t> value{};
      const auto ec = glz::read_term(value, buffer);
      expect(ec.ec == glz::error_code::unexpected_end) << glz::format_error(ec, "");
   };

   "map_entry_count_beyond_buffer_is_unexpected_end"_test = [] {
      // version | MAP_EXT | arity 0xFFFFFFFF, no entries
      const std::array<uint8_t, 6> buffer{131, uint8_t(ERL_MAP_EXT), 0xFF, 0xFF, 0xFF, 0xFF};
      std::map<std::string, std::string> value{};
      const auto ec = glz::read_term(value, buffer);
      expect(ec.ec == glz::error_code::unexpected_end) << glz::format_error(ec, "");
      expect(value.empty());
   };

   "truncated_skipped_value_is_unexpected_end"_test = [] {
      // version | MAP_EXT arity 1 | SMALL_ATOM_UTF8_EXT 'b' (a key the struct does not have) |
      // LIST_EXT and nothing else: skipping the unknown value runs off the end of the buffer.
      const std::array<uint8_t, 10> buffer{131, uint8_t(ERL_MAP_EXT), 0, 0, 0, 1, uint8_t(ERL_SMALL_ATOM_UTF8_EXT), 1,
                                           'b', uint8_t(ERL_LIST_EXT)};
      simple value{};
      constexpr auto opts = glz::eetf::eetf_opts{.format = glz::EETF, .error_on_unknown_keys = false};
      const auto ec = glz::read<opts>(value, buffer);
      expect(ec.ec == glz::error_code::unexpected_end) << glz::format_error(ec, "");
   };

   "short_terms_at_the_end_of_the_buffer_are_read"_test = [] {
      // STRING_EXT and ATOM_EXT carry a two byte length, so a term holding one byte is four bytes
      // long, shorter than the header of a term whose length takes four.
      std::string buffer{};
      expect(not glz::write_term(std::string{"a"}, buffer));
      expect(buffer.size() == 5u);
      std::string text{};
      auto ec = glz::read_term(text, buffer);
      expect(not ec) << glz::format_error(ec, "");
      expect(text == "a") << text;

      // Erlang sends a list of small integers as a string: [5]
      const std::array<uint8_t, 5> list{131, uint8_t(ERL_STRING_EXT), 0, 1, 5};
      std::vector<int32_t> values{};
      ec = glz::read_term(values, list);
      expect(not ec) << glz::format_error(ec, "");
      expect(values == std::vector<int32_t>{5});

      for (const auto tag : {ERL_ATOM_EXT, ERL_ATOM_UTF8_EXT}) {
         const std::array<uint8_t, 5> term{131, uint8_t(tag), 0, 1, 'a'};
         glz::eetf::atom atom{};
         ec = glz::read_term(atom, term);
         expect(not ec) << glz::format_error(ec, "");
         expect(atom == "a");
      }
   };

   "truncated_string_length_is_unexpected_end"_test = [] {
      const std::array<uint8_t, 3> buffer{131, uint8_t(ERL_STRING_EXT), 0};
      std::string value{};
      const auto ec = glz::read_term(value, buffer);
      expect(ec.ec == glz::error_code::unexpected_end) << glz::format_error(ec, "");
      expect(value.empty());
   };

   "skip_over_references_lands_on_next_entry"_test = [] {
      // Two entries: an unknown key 'b' whose value is a reference term, then 'a' : 5. The skip
      // must consume exactly the reference (2 byte count, atom, creation, 4 bytes per id), so the
      // second key is read where it starts. Both reference forms, since their creation widths
      // differ and the count must not be mistaken for the tag that selects the width.
      constexpr auto opts = glz::eetf::eetf_opts{.format = glz::EETF, .error_on_unknown_keys = false};

      std::vector<uint8_t> buffer{131, uint8_t(ERL_MAP_EXT), 0, 0, 0, 2}; // version, map arity 2
      buffer.insert(buffer.end(), {uint8_t(ERL_SMALL_ATOM_UTF8_EXT), 1, 'b'}); // key 'b'
      buffer.insert(buffer.end(), {uint8_t(ERL_NEW_REFERENCE_EXT), 0, 1}); // count 1
      buffer.insert(buffer.end(), {uint8_t(ERL_SMALL_ATOM_UTF8_EXT), 4, 'n', 'o', 'd', 'e'}); // node "node"
      buffer.insert(buffer.end(), {0}); // creation, one byte
      buffer.insert(buffer.end(), {0, 0, 0, 7}); // id
      buffer.insert(buffer.end(), {uint8_t(ERL_SMALL_ATOM_UTF8_EXT), 1, 'a', uint8_t(ERL_SMALL_INTEGER_EXT), 5});
      simple value{};
      const auto ec = glz::read<opts>(value, buffer);
      expect(not ec) << glz::format_error(ec, "");
      expect(value.a == 5);

      buffer.clear();
      buffer.insert(buffer.end(), {131, uint8_t(ERL_MAP_EXT), 0, 0, 0, 2}); // version, map arity 2
      buffer.insert(buffer.end(), {uint8_t(ERL_SMALL_ATOM_UTF8_EXT), 1, 'b'}); // key 'b'
      buffer.insert(buffer.end(), {uint8_t(ERL_NEWER_REFERENCE_EXT), 0, 2}); // count 2
      buffer.insert(buffer.end(), {uint8_t(ERL_SMALL_ATOM_UTF8_EXT), 4, 'n', 'o', 'd', 'e'}); // node "node"
      buffer.insert(buffer.end(), {0, 0, 0, 0}); // creation, four bytes
      buffer.insert(buffer.end(), {0, 0, 0, 1, 0, 0, 0, 2}); // two ids
      buffer.insert(buffer.end(), {uint8_t(ERL_SMALL_ATOM_UTF8_EXT), 1, 'a', uint8_t(ERL_SMALL_INTEGER_EXT), 5});
      simple value2{};
      const auto ec2 = glz::read<opts>(value2, buffer);
      expect(not ec2) << glz::format_error(ec2, "");
      expect(value2.a == 5);
   };

   "valid_list_still_reads"_test = [] {
      const std::array<uint8_t, 11> buffer{
         131, // version
         uint8_t(ERL_LIST_EXT),
         0,
         0,
         0,
         2, // arity 2
         uint8_t(ERL_SMALL_INTEGER_EXT),
         7, //
         uint8_t(ERL_SMALL_INTEGER_EXT),
         9, //
         uint8_t(ERL_NIL_EXT), // tail
      };
      std::vector<int32_t> value{};
      const auto ec = glz::read_term(value, buffer);
      expect(not ec) << glz::format_error(ec, "");
      expect(value == std::vector<int32_t>{7, 9});
   };

   "valid_skipped_value_still_skips"_test = [] {
      const std::array<uint8_t, 16> buffer{
         131, // version
         uint8_t(ERL_MAP_EXT),
         0,
         0,
         0,
         2, // arity 2
         uint8_t(ERL_SMALL_ATOM_UTF8_EXT),
         1,
         'b', // key 'b': not a member of `simple`
         uint8_t(ERL_SMALL_INTEGER_EXT),
         3, // ... skipped
         uint8_t(ERL_SMALL_ATOM_UTF8_EXT),
         1,
         'a', // key 'a'
         uint8_t(ERL_SMALL_INTEGER_EXT),
         5, // value 5
      };
      simple value{};
      constexpr auto opts = glz::eetf::eetf_opts{.format = glz::EETF, .error_on_unknown_keys = false};
      const auto ec = glz::read<opts>(value, buffer);
      expect(not ec) << glz::format_error(ec, "");
      expect(value.a == 5);
   };
};

// "secret" is excluded by key, "token" by value
struct eetf_skipped
{
   int a = 1;
   std::string secret = "secret";
   std::string token = "hidden";
   int b = 2;
};

template <>
struct glz::meta<eetf_skipped>
{
   static constexpr bool skip(const std::string_view key, const meta_context& ctx)
   {
      return ctx.op == operation::serialize && key == "secret";
   }

   template <class T>
   static constexpr bool skip_if(T&& value, const std::string_view key, const meta_context&)
   {
      if constexpr (std::same_as<std::decay_t<T>, std::string>) {
         return key == "token" && value == "hidden";
      }
      else {
         return false;
      }
   }
};

struct eetf_skipped_mirror
{
   int a = -1;
   std::string secret = "unread";
   std::string token = "unread";
   int b = -1;
};

// The arity precedes the members, so it has to leave out the same ones
suite eetf_skip_tests = [] {
   const auto check = []<uint8_t Layout>(const std::string_view layout) {
      const auto mirror_of = [&](const eetf_skipped& value) {
         std::string buffer{};
         expect(not glz::write_term<Layout>(value, buffer)) << layout;
         eetf_skipped_mirror mirror{};
         const auto ec = glz::read_term<Layout>(mirror, buffer);
         expect(not ec) << layout << ": " << glz::format_error(ec, "");
         return mirror;
      };

      const auto skipped = mirror_of({});
      expect(skipped.a == 1) << layout;
      expect(skipped.secret == "unread") << layout << ": a key skip excludes was written";
      expect(skipped.token == "unread") << layout << ": a value skip_if excludes was written";
      expect(skipped.b == 2) << layout;

      const auto kept = mirror_of({.token = "shown"});
      expect(kept.a == 1) << layout;
      expect(kept.secret == "unread") << layout;
      expect(kept.token == "shown") << layout;
      expect(kept.b == 2) << layout;
   };

   "skip_and_skip_if_map_layout"_test = [&] { check.template operator()<glz::eetf::map_layout>("map"); };
   "skip_and_skip_if_proplist_layout"_test = [&] { check.template operator()<glz::eetf::proplist_layout>("proplist"); };
};

struct eetf_pair
{
   int a{};
   int b{};
   bool operator==(const eetf_pair&) const = default;
};

struct eetf_no_members
{};

// Every list here is followed by another member, which is read from the wrong place if the list's tail
// is left behind
struct eetf_lists
{
   eetf_pair first{};
   std::vector<double> doubles{};
   std::map<std::string, int> map{};
   std::map<std::string, eetf_pair> pairs{};
   std::vector<int> empty{};
   int last{};
   bool operator==(const eetf_lists&) const = default;
};

suite eetf_list_tail_tests = [] {
   const auto bytes = [](const std::initializer_list<int> values) {
      std::string result{};
      for (const auto value : values) {
         result.push_back(static_cast<char>(value));
      }
      return result;
   };

   // Without the final ERL_NIL_EXT these are not terms: Erlang's binary_to_term rejects them
   "proplist_ends_with_a_tail"_test = [&] {
      const auto expected = bytes({131,
                                   ERL_LIST_EXT,
                                   0,
                                   0,
                                   0,
                                   2, //
                                   ERL_SMALL_TUPLE_EXT,
                                   2,
                                   ERL_SMALL_ATOM_UTF8_EXT,
                                   1,
                                   'a',
                                   ERL_SMALL_INTEGER_EXT,
                                   1, //
                                   ERL_SMALL_TUPLE_EXT,
                                   2,
                                   ERL_SMALL_ATOM_UTF8_EXT,
                                   1,
                                   'b',
                                   ERL_SMALL_INTEGER_EXT,
                                   2, //
                                   ERL_NIL_EXT});
      std::string buffer{};
      expect(not glz::write_term<proplist_layout>(eetf_pair{1, 2}, buffer));
      expect(buffer == expected);

      const std::map<glz::eetf::atom, int> map{{"a"_atom, 1}, {"b"_atom, 2}};
      buffer.clear();
      expect(not glz::write_term<proplist_layout>(map, buffer));
      expect(buffer == expected);
   };

   // The header of an empty list is already the whole list
   "empty_proplist_is_a_single_nil"_test = [&] {
      const auto expected = bytes({131, ERL_NIL_EXT});
      std::string buffer{};
      expect(not glz::write_term<proplist_layout>(eetf_no_members{}, buffer));
      expect(buffer == expected);

      buffer.clear();
      expect(not glz::write_term<proplist_layout>(std::map<std::string, int>{}, buffer));
      expect(buffer == expected);

      eetf_pair value{3, 4};
      expect(not glz::read_term<proplist_layout>(value, buffer));
      expect(value == eetf_pair{3, 4});
   };

   "members_after_a_list_round_trip"_test = [] {
      const eetf_lists value{.first = {1, 2},
                             .doubles = {1.5, 2.5},
                             .map = {{"k", 3}, {"l", 4}},
                             .pairs = {{"m", {5, 6}}, {"n", {7, 8}}},
                             .empty = {},
                             .last = 9};
      const auto check = [&]<uint8_t Layout>() {
         std::string buffer{};
         expect(not glz::write_term<Layout>(value, buffer));
         eetf_lists result{};
         const auto ec = glz::read_term<Layout>(result, buffer);
         expect(not ec) << glz::format_error(ec, "");
         expect(result == value);

         // Every proper prefix is missing something, the last tail included
         for (size_t n = 0; n < buffer.size(); ++n) {
            const std::vector<char> prefix(buffer.begin(), buffer.begin() + n);
            eetf_lists partial{};
            expect(bool(glz::read_term<Layout>(partial, prefix))) << n;
         }
      };
      check.template operator()<map_layout>();
      check.template operator()<proplist_layout>();
   };

   "malformed_list_tails_are_errors"_test = [&] {
      const auto list = [&](const std::initializer_list<int> tail) {
         return bytes({131, ERL_LIST_EXT, 0, 0, 0, 1, ERL_SMALL_INTEGER_EXT, 7}) + bytes(tail);
      };
      const auto proplist = [&](const std::initializer_list<int> tail) {
         return bytes({131, ERL_LIST_EXT, 0, 0, 0, 1, ERL_SMALL_TUPLE_EXT, 2, ERL_SMALL_ATOM_UTF8_EXT, 1, 'a',
                       ERL_SMALL_INTEGER_EXT, 7}) +
                bytes(tail);
      };
      std::vector<int> values{};
      eetf_pair pair{};
      std::map<std::string, int> map{};

      expect(not glz::read_term(values, list({ERL_NIL_EXT})));
      expect(values == std::vector<int>{7});
      expect(not glz::read_term<proplist_layout>(pair, proplist({ERL_NIL_EXT})));
      expect(pair.a == 7);
      expect(not glz::read_term<proplist_layout>(map, proplist({ERL_NIL_EXT})));
      expect(map.at("a") == 7);

      // Truncated before the tail
      expect(glz::read_term(values, list({})) == glz::error_code::unexpected_end);
      expect(glz::read_term<proplist_layout>(pair, proplist({})) == glz::error_code::unexpected_end);
      expect(glz::read_term<proplist_layout>(map, proplist({})) == glz::error_code::unexpected_end);

      // An improper list, [7 | 8]
      expect(glz::read_term(values, list({ERL_SMALL_INTEGER_EXT, 8})) == glz::error_code::syntax_error);
      expect(glz::read_term<proplist_layout>(pair, proplist({ERL_SMALL_INTEGER_EXT, 8})) ==
             glz::error_code::syntax_error);
      expect(glz::read_term<proplist_layout>(map, proplist({ERL_SMALL_INTEGER_EXT, 8})) ==
             glz::error_code::syntax_error);
   };

   // Erlang writes the empty list as ERL_NIL_EXT alone, but a list header with no elements is also a
   // term, and unlike the short form it has a tail
   "zero_length_list_header_has_a_tail"_test = [&] {
      const auto buffer = bytes({131,
                                 ERL_MAP_EXT,
                                 0,
                                 0,
                                 0,
                                 2, //
                                 ERL_SMALL_ATOM_UTF8_EXT,
                                 5,
                                 'e',
                                 'm',
                                 'p',
                                 't',
                                 'y', //
                                 ERL_LIST_EXT,
                                 0,
                                 0,
                                 0,
                                 0,
                                 ERL_NIL_EXT, //
                                 ERL_SMALL_ATOM_UTF8_EXT,
                                 4,
                                 'l',
                                 'a',
                                 's',
                                 't',
                                 ERL_SMALL_INTEGER_EXT,
                                 9});
      eetf_lists value{.empty = {1, 2}};
      const auto ec = glz::read_term(value, buffer);
      expect(not ec) << glz::format_error(ec, "");
      expect(value.empty.empty());
      expect(value.last == 9);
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
