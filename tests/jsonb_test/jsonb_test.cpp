// Glaze Library
// For the license information refer to glaze.hpp

#include "glaze/jsonb.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <expected>
#include <filesystem>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#include "glaze/containers/inplace_vector.hpp"
#include "glaze/exceptions/jsonb_exceptions.hpp"
#include "ut/ut.hpp"

using namespace ut;

static_assert(glz::write_supported<int, glz::JSONB>);
static_assert(glz::read_supported<int, glz::JSONB>);

// --- Tagged variant test types (used by suite tagged_variant_tests below) ---

struct put_op
{
   std::string path{};
   int value = 0;
   bool operator==(const put_op&) const = default;
};

struct delete_op
{
   std::string path{};
   bool recursive = false;
   bool operator==(const delete_op&) const = default;
};

using tagged_op = std::variant<put_op, delete_op>;

template <>
struct glz::meta<tagged_op>
{
   static constexpr std::string_view tag = "op";
   static constexpr auto ids = std::array{"put", "delete"};
};

// Integer-id variant (uses default ids = struct name? — no, integers must be explicit)
struct shape_circle
{
   double radius = 1.0;
   bool operator==(const shape_circle&) const = default;
};
struct shape_square
{
   double side = 1.0;
   bool operator==(const shape_square&) const = default;
};

using tagged_shape = std::variant<shape_circle, shape_square>;

template <>
struct glz::meta<tagged_shape>
{
   static constexpr std::string_view tag = "kind";
   static constexpr auto ids = std::array<int, 2>{1, 2};
};

// Variant with multiple object alternatives — only valid because it has a tag.
using tagged_multi_obj = std::variant<put_op, delete_op, shape_circle>;

template <>
struct glz::meta<tagged_multi_obj>
{
   static constexpr std::string_view tag = "t";
   static constexpr auto ids = std::array{"put", "del", "circle"};
};

struct simple_struct
{
   int i = 287;
   double d = 3.14;
   std::string hello = "Hello World";
   std::array<uint64_t, 3> arr = {1, 2, 3};
   bool operator==(const simple_struct&) const = default;
};

struct nested_struct
{
   std::string name = "root";
   simple_struct child{};
   std::vector<int> ids = {10, 20, 30};
   bool operator==(const nested_struct&) const = default;
};

// Header-level smoke test: round-trip a single scalar and verify raw bytes.
suite header_tests = [] {
   "null scalar"_test = [] {
      std::nullptr_t n;
      std::string buf;
      expect(not glz::write_jsonb(n, buf));
      expect(buf.size() == 1);
      expect(static_cast<uint8_t>(buf[0]) == 0x00); // type 0, size 0

      std::nullptr_t out;
      expect(not glz::read_jsonb(out, buf));
   };

   "boolean scalars"_test = [] {
      std::string buf;
      expect(not glz::write_jsonb(true, buf));
      expect(buf.size() == 1);
      expect(static_cast<uint8_t>(buf[0]) == 0x01); // type 1, size 0
      bool b = false;
      expect(not glz::read_jsonb(b, buf));
      expect(b);

      buf.clear();
      expect(not glz::write_jsonb(false, buf));
      expect(buf.size() == 1);
      expect(static_cast<uint8_t>(buf[0]) == 0x02);
      expect(not glz::read_jsonb(b, buf));
      expect(not b);
   };

   "small int round-trip"_test = [] {
      std::string buf;
      expect(not glz::write_jsonb(42, buf));
      // Expect: header byte with type=3, size=2 ('4','2'), then '4','2'
      expect(buf.size() == 3);
      expect(static_cast<uint8_t>(buf[0]) == ((2u << 4) | 3u));
      expect(buf[1] == '4' && buf[2] == '2');

      int out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == 42);
   };

   "large int round-trip"_test = [] {
      std::string buf;
      const int64_t v = -1234567890123LL;
      expect(not glz::write_jsonb(v, buf));
      int64_t out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == v);
   };

   "uint64 round-trip"_test = [] {
      std::string buf;
      const uint64_t v = 9876543210123456789ULL;
      expect(not glz::write_jsonb(v, buf));
      uint64_t out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == v);
   };

   "float round-trip"_test = [] {
      std::string buf;
      expect(not glz::write_jsonb(3.14, buf));
      double out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == 3.14);
   };

   "float special values as FLOAT5"_test = [] {
      const std::array<double, 3> specials{
         std::numeric_limits<double>::quiet_NaN(),
         std::numeric_limits<double>::infinity(),
         -std::numeric_limits<double>::infinity(),
      };
      for (double v : specials) {
         std::string buf;
         expect(not glz::write_jsonb(v, buf));
         double out = 0;
         expect(not glz::read_jsonb(out, buf));
         if (std::isnan(v)) {
            expect(std::isnan(out));
         }
         else {
            expect(out == v);
         }
      }
   };

   "string round-trip"_test = [] {
      std::string buf;
      const std::string s = "Hello";
      expect(not glz::write_jsonb(s, buf));
      // No bytes needing escape, so writer emits TEXT (type 7), inline size 5 =>
      // header (5<<4)|7 = 0x57.
      expect(static_cast<uint8_t>(buf[0]) == ((5u << 4) | 7u));
      std::string out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == s);
   };

   "string requiring u8 size header"_test = [] {
      std::string buf;
      const std::string s = "Hello, world!";
      expect(not glz::write_jsonb(s, buf));
      // Size 13 > 11 inline limit, so header is 2 bytes: (12<<4)|7 = 0xC7 then 0x0D
      expect(static_cast<uint8_t>(buf[0]) == ((12u << 4) | 7u));
      expect(static_cast<uint8_t>(buf[1]) == 13u);
      std::string out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == s);
   };

   "empty string round-trip"_test = [] {
      std::string buf;
      const std::string s;
      expect(not glz::write_jsonb(s, buf));
      std::string out = "junk";
      expect(not glz::read_jsonb(out, buf));
      expect(out.empty());
   };

   "long string triggers u8_follows header"_test = [] {
      std::string s(100, 'x');
      std::string buf;
      expect(not glz::write_jsonb(s, buf));
      // Header byte: size_nibble = 12 (u8_follows), type = 7 (TEXT)
      expect(static_cast<uint8_t>(buf[0]) == ((12u << 4) | 7u));
      expect(static_cast<uint8_t>(buf[1]) == 100u);
      std::string out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == s);
   };

   "string with embedded quote written as TEXTRAW"_test = [] {
      std::string buf;
      const std::string s = "hi\"there";
      expect(not glz::write_jsonb(s, buf));
      // Contains '"' → needs JSON escape → TEXTRAW (type 10).
      expect(static_cast<uint8_t>(buf[0]) == ((8u << 4) | 10u));
      std::string out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == s);
   };

   "string with embedded backslash written as TEXTRAW"_test = [] {
      std::string buf;
      const std::string s = "a\\b";
      expect(not glz::write_jsonb(s, buf));
      expect(static_cast<uint8_t>(buf[0]) == ((3u << 4) | 10u));
      std::string out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == s);
   };

   "string with control char written as TEXTRAW"_test = [] {
      std::string buf;
      const std::string s = std::string("a") + std::string(1, '\n') + "b";
      expect(not glz::write_jsonb(s, buf));
      expect(static_cast<uint8_t>(buf[0]) == ((3u << 4) | 10u));
      std::string out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == s);
   };

   "UTF-8 high-byte string written as TEXT"_test = [] {
      // Bytes >= 0x80 don't need JSON escaping, so a plain UTF-8 payload is TEXT.
      std::string buf;
      const std::string s = "caf\xC3\xA9"; // "café" in UTF-8
      expect(not glz::write_jsonb(s, buf));
      expect((static_cast<uint8_t>(buf[0]) & 0x0Fu) == 7u);
      std::string out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == s);
   };

   "TEXT payload converts directly to JSON without scan"_test = [] {
      const std::string s = "Hello world";
      std::string blob;
      expect(not glz::write_jsonb(s, blob));
      auto json = glz::jsonb_to_json(blob);
      expect(json.has_value());
      expect(json.value() == "\"Hello world\"");
   };

   "TEXTRAW payload gets escape-converted to JSON"_test = [] {
      const std::string s = "line1\nline2";
      std::string blob;
      expect(not glz::write_jsonb(s, blob));
      // Sanity: this payload requires escaping so it's TEXTRAW.
      expect((static_cast<uint8_t>(blob[0]) & 0x0Fu) == 10u);
      auto json = glz::jsonb_to_json(blob);
      expect(json.has_value());
      expect(json.value() == "\"line1\\nline2\"");
   };
};

// Reading a FLOAT/FLOAT5 payload into an integer target casts the decoded double to the
// integer type. NaN, +/-Inf, and finite-but-out-of-range values are not representable as
// the integer and previously hit static_cast<T>(tmp) directly, which is undefined behavior
// (UBSan: "nan is outside the range of representable values of type 'int'"). These must now
// be rejected with an error, while genuinely integral floats still convert.
suite float_to_int_coercion_tests = [] {
   "NaN/Inf float payload into integer is rejected"_test = [] {
      const std::array<double, 3> nonfinite{
         std::numeric_limits<double>::quiet_NaN(),
         std::numeric_limits<double>::infinity(),
         -std::numeric_limits<double>::infinity(),
      };
      for (double v : nonfinite) {
         std::string buf;
         expect(not glz::write_jsonb(v, buf)); // emits a FLOAT5 sentinel payload
         int out = 12345;
         expect(bool(glz::read_jsonb(out, buf))); // must be an error, not UB
      }
   };

   "out-of-range finite float into integer is rejected"_test = [] {
      std::string buf;
      expect(not glz::write_jsonb(1e300, buf));
      {
         int32_t out = 0;
         expect(bool(glz::read_jsonb(out, buf)));
      }
      {
         int64_t out = 0;
         expect(bool(glz::read_jsonb(out, buf)));
      }
      {
         uint64_t out = 0;
         expect(bool(glz::read_jsonb(out, buf)));
      }
   };

   "64-bit boundary float into integer is rejected without UB"_test = [] {
      // static_cast<double>(INT64_MAX) rounds up to 2^63, so a naive `tmp <= max` guard would
      // admit exactly 2^63 and then invoke UB. It must be rejected.
      std::string buf;
      expect(not glz::write_jsonb(9223372036854775808.0, buf)); // 2^63 == INT64_MAX + 1
      int64_t out = 0;
      expect(bool(glz::read_jsonb(out, buf)));

      // The largest representable double strictly below 2^63 is in range and must convert.
      buf.clear();
      const double in_range = 9223372036854774784.0; // 2^63 - 1024
      expect(not glz::write_jsonb(in_range, buf));
      out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == static_cast<int64_t>(in_range));
   };

   "integral float into integer still converts"_test = [] {
      std::string buf;
      expect(not glz::write_jsonb(3.0, buf));
      int out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == 3);

      // Exact extremes round-trip through the float payload into the integer.
      buf.clear();
      expect(not glz::write_jsonb(2147483647.0, buf)); // INT32_MAX
      int32_t out32 = 0;
      expect(not glz::read_jsonb(out32, buf));
      expect(out32 == 2147483647);

      buf.clear();
      expect(not glz::write_jsonb(-2147483648.0, buf)); // INT32_MIN
      out32 = 0;
      expect(not glz::read_jsonb(out32, buf));
      expect(out32 == -2147483648);
   };

   "fractional float into integer truncates toward zero"_test = [] {
      // Pre-existing, well-defined behavior (the cast truncates); the UB guard preserves it.
      std::string buf;
      expect(not glz::write_jsonb(3.9, buf));
      int out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == 3);
   };
};

suite container_tests = [] {
   "vector of int"_test = [] {
      std::vector<int> v = {1, 2, 3, 4, 5};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      // Top byte: type=11 (array), size_nibble=15 (u64_follows, always-9 strategy)
      expect(glz::jsonb::get_type(static_cast<uint8_t>(buf[0])) == glz::jsonb::type::array);
      std::vector<int> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == v);
   };

   "empty vector"_test = [] {
      std::vector<int> v;
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      std::vector<int> out = {99};
      expect(not glz::read_jsonb(out, buf));
      expect(out.empty());
   };

   "nested vectors"_test = [] {
      std::vector<std::vector<int>> v = {{1, 2}, {3, 4, 5}, {}};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      std::vector<std::vector<int>> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == v);
   };

   "std::array"_test = [] {
      std::array<int, 3> a = {7, 8, 9};
      std::string buf;
      expect(not glz::write_jsonb(a, buf));
      std::array<int, 3> out{};
      expect(not glz::read_jsonb(out, buf));
      expect(out == a);
   };

   "std::tuple"_test = [] {
      std::tuple<int, std::string, double> t{42, "hi", 2.5};
      std::string buf;
      expect(not glz::write_jsonb(t, buf));
      std::tuple<int, std::string, double> out{};
      expect(not glz::read_jsonb(out, buf));
      expect(out == t);
   };

   "std::map<string, int>"_test = [] {
      std::map<std::string, int> m{{"a", 1}, {"b", 2}, {"c", 3}};
      std::string buf;
      expect(not glz::write_jsonb(m, buf));
      std::map<std::string, int> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == m);
   };

   "reflected struct (no meta)"_test = [] {
      simple_struct s{};
      std::string buf;
      expect(not glz::write_jsonb(s, buf));
      simple_struct out{};
      out.i = 0;
      out.d = 0;
      out.hello.clear();
      out.arr = {0, 0, 0};
      expect(not glz::read_jsonb(out, buf));
      expect(out == s);
   };

   "nested reflected struct"_test = [] {
      nested_struct s{};
      s.name = "parent";
      s.child.i = 99;
      s.ids = {100, 200, 300, 400};
      std::string buf;
      expect(not glz::write_jsonb(s, buf));
      nested_struct out{};
      expect(not glz::read_jsonb(out, buf));
      expect(out == s);
   };

   "optional present"_test = [] {
      std::optional<int> o = 7;
      std::string buf;
      expect(not glz::write_jsonb(o, buf));
      std::optional<int> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.has_value() && *out == 7);
   };

   "optional null"_test = [] {
      std::optional<int> o;
      std::string buf;
      expect(not glz::write_jsonb(o, buf));
      std::optional<int> out = 42;
      expect(not glz::read_jsonb(out, buf));
      expect(not out.has_value());
   };

   "variant round-trip"_test = [] {
      using V = std::variant<int, std::string, double>;
      V v = std::string("hello");
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      V out;
      expect(not glz::read_jsonb(out, buf));
      expect(std::holds_alternative<std::string>(out));
      expect(std::get<std::string>(out) == "hello");
   };

   "variant writes bare alternative (no [index, value] wrapper)"_test = [] {
      using V = std::variant<int, std::string, double>;
      V v = std::string("hi");
      std::string variant_buf;
      expect(not glz::write_jsonb(v, variant_buf));

      // The variant blob must be byte-identical to the blob you'd get writing the
      // active alternative directly — no array wrapper, no index prefix.
      std::string direct_buf;
      expect(not glz::write_jsonb(std::string("hi"), direct_buf));
      expect(variant_buf == direct_buf);
   };

   "variant deduces int vs double from JSONB type code"_test = [] {
      // JSONB's INT and FLOAT type codes are distinct, so this variant auto-deduces
      // even though Glaze's JSON convention can't distinguish numeric alternatives.
      using V = std::variant<int64_t, double, std::string, bool>;

      V v = int64_t{42};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      V out;
      expect(not glz::read_jsonb(out, buf));
      expect(std::holds_alternative<int64_t>(out));
      expect(std::get<int64_t>(out) == 42);

      v = 3.14;
      buf.clear();
      expect(not glz::write_jsonb(v, buf));
      expect(not glz::read_jsonb(out, buf));
      expect(std::holds_alternative<double>(out));
      expect(std::get<double>(out) == 3.14);

      v = true;
      buf.clear();
      expect(not glz::write_jsonb(v, buf));
      expect(not glz::read_jsonb(out, buf));
      expect(std::holds_alternative<bool>(out));
      expect(std::get<bool>(out) == true);
   };

   "variant with null alternative round-trips through NULL element"_test = [] {
      using V = std::variant<std::nullptr_t, int, std::string>;
      V v = nullptr;
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      V out = 42;
      expect(not glz::read_jsonb(out, buf));
      expect(std::holds_alternative<std::nullptr_t>(out));
   };
};

suite tagged_variant_tests = [] {
   "tagged variant: string id round-trip (first alternative)"_test = [] {
      tagged_op v = put_op{"/users/42", 7};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));

      tagged_op out{};
      expect(not glz::read_jsonb(out, buf));
      expect(std::holds_alternative<put_op>(out));
      expect(std::get<put_op>(out) == std::get<put_op>(v));
   };

   "tagged variant: string id round-trip (second alternative)"_test = [] {
      tagged_op v = delete_op{"/sessions", true};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));

      tagged_op out{};
      expect(not glz::read_jsonb(out, buf));
      expect(std::holds_alternative<delete_op>(out));
      expect(std::get<delete_op>(out) == std::get<delete_op>(v));
   };

   "tagged variant: written as OBJECT not bare alternative"_test = [] {
      // The blob must be an OBJECT (type 12), not the alternative's own OBJECT-shape
      // wrapped bare — i.e., it has the wrapping tag in addition to the struct fields.
      tagged_op v = put_op{"/x", 1};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      expect((static_cast<uint8_t>(buf[0]) & 0x0Fu) == 12u); // OBJECT type code

      // And it should NOT be byte-identical to writing the alternative directly,
      // because the tagged write injects the tag pair.
      std::string direct;
      expect(not glz::write_jsonb(put_op{"/x", 1}, direct));
      expect(buf != direct);
      expect(buf.size() > direct.size());
   };

   "tagged variant: integer id round-trip"_test = [] {
      tagged_shape v = shape_square{2.5};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));

      tagged_shape out{};
      expect(not glz::read_jsonb(out, buf));
      expect(std::holds_alternative<shape_square>(out));
      expect(std::get<shape_square>(out).side == 2.5);
   };

   "tagged variant: multiple object alternatives disambiguated by tag"_test = [] {
      // Without a tag this would fail variant_jsonb_auto_deducible (3 object alts).
      tagged_multi_obj v = shape_circle{3.0};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));

      tagged_multi_obj out = put_op{"/foo", 1};
      expect(not glz::read_jsonb(out, buf));
      expect(std::holds_alternative<shape_circle>(out));
      expect(std::get<shape_circle>(out).radius == 3.0);
   };

   "tagged variant: vector of mixed alternatives round-trips"_test = [] {
      std::vector<tagged_op> ops{
         put_op{"/a", 1},
         delete_op{"/b", true},
         put_op{"/c", 99},
         delete_op{"/d", false},
      };
      std::string buf;
      expect(not glz::write_jsonb(ops, buf));

      std::vector<tagged_op> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.size() == ops.size());
      expect(std::get<put_op>(out[0]).path == "/a");
      expect(std::get<delete_op>(out[1]).path == "/b");
      expect(std::get<put_op>(out[2]).value == 99);
      expect(std::get<delete_op>(out[3]).recursive == false);
   };

   "tagged variant: unknown id rejected"_test = [] {
      // Build a blob by hand: OBJECT with tag "op" → "bogus", forcing
      // variant_id_to_index to fail.
      // Simplest: write a put_op blob, then we just confirm a malformed tag value path.
      tagged_op v = put_op{};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));

      // Find and replace the tag value "put" with "xxx" (same length) to force unknown.
      const auto put_pos = buf.find("put");
      expect(put_pos != std::string::npos);
      buf[put_pos] = 'x';
      buf[put_pos + 1] = 'x';
      buf[put_pos + 2] = 'x';

      tagged_op out{};
      const auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::no_matching_variant_type);
   };
};

suite error_tests = [] {
   "reserved type code rejected"_test = [] {
      // Construct a minimal invalid blob: one header byte with type=13 (reserved).
      std::string buf;
      buf.push_back(static_cast<char>((0u << 4) | 13u));
      int out = 0;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
   };

   "truncated payload rejected"_test = [] {
      // Header says payload size 5 for TEXTRAW, but the buffer has only 2 bytes of payload.
      std::string buf;
      buf.push_back(static_cast<char>((5u << 4) | 10u)); // textraw, size 5
      buf.append("ab");
      std::string out;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
   };

   "wrong type for expected scalar"_test = [] {
      // Write a string, try to read as int.
      std::string buf;
      const std::string s = "abc";
      expect(not glz::write_jsonb(s, buf));
      int out = 0;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
   };
};

suite textj_tests = [] {
   "read TEXTJ with \\n escape"_test = [] {
      // Build: type=8 (TEXTJ), payload "a\\nb" (4 bytes), header = 0x48 (size_nibble=4)
      std::string buf;
      buf.push_back(static_cast<char>((4u << 4) | 8u));
      buf.push_back('a');
      buf.push_back('\\');
      buf.push_back('n');
      buf.push_back('b');
      std::string out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == std::string("a\nb"));
   };

   "read TEXTJ with unicode escape"_test = [] {
      // Build: type=8 (TEXTJ), payload "\\u00e9" (6 bytes)
      std::string buf;
      buf.push_back(static_cast<char>((6u << 4) | 8u));
      buf += "\\u00e9";
      std::string out;
      expect(not glz::read_jsonb(out, buf));
      // UTF-8 encoding of U+00E9 = 0xC3 0xA9
      expect(out.size() == 2);
      expect(static_cast<uint8_t>(out[0]) == 0xC3);
      expect(static_cast<uint8_t>(out[1]) == 0xA9);
   };
};

suite spec_tests = [] {
   // Hand-built blobs consistent with https://sqlite.org/jsonb.html §3.

   "parse hand-built null"_test = [] {
      std::string buf{static_cast<char>(0x00)};
      std::nullptr_t out;
      expect(not glz::read_jsonb(out, buf));
   };

   "parse hand-built true / false"_test = [] {
      bool b = false;
      std::string t{static_cast<char>(0x01)};
      expect(not glz::read_jsonb(b, t));
      expect(b);

      std::string f{static_cast<char>(0x02)};
      expect(not glz::read_jsonb(b, f));
      expect(not b);
   };

   "parse hand-built INT '123'"_test = [] {
      // type=3 (INT), size=3, payload "123"
      std::string buf;
      buf.push_back(static_cast<char>((3u << 4) | 3u));
      buf += "123";
      int out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == 123);
   };

   "parse hand-built FLOAT '3.14'"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>((4u << 4) | 5u)); // type=5 (FLOAT), size=4
      buf += "3.14";
      double out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == 3.14);
   };

   "parse hand-built empty ARRAY"_test = [] {
      std::string buf{static_cast<char>((0u << 4) | 11u)}; // type=11, size=0
      std::vector<int> out{1, 2, 3};
      expect(not glz::read_jsonb(out, buf));
      expect(out.empty());
   };

   "parse hand-built ARRAY [1,2]"_test = [] {
      // ARRAY payload = two INT elements, each 2 bytes: [0x13,'1'] [0x13,'2']
      std::string buf;
      buf.push_back(static_cast<char>((4u << 4) | 11u)); // array, size 4
      buf.push_back(static_cast<char>((1u << 4) | 3u)); // INT, size 1
      buf.push_back('1');
      buf.push_back(static_cast<char>((1u << 4) | 3u));
      buf.push_back('2');
      std::vector<int> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.size() == 2);
      expect(out[0] == 1 && out[1] == 2);
   };

   "parse hand-built OBJECT {\"k\":1}"_test = [] {
      // OBJECT payload: TEXT key "k" then INT 1 — total 2 + 2 = 4 bytes.
      std::string buf;
      buf.push_back(static_cast<char>((4u << 4) | 12u)); // object, size 4
      buf.push_back(static_cast<char>((1u << 4) | 7u)); // TEXT, size 1
      buf.push_back('k');
      buf.push_back(static_cast<char>((1u << 4) | 3u)); // INT, size 1
      buf.push_back('1');
      std::map<std::string, int> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.size() == 1);
      expect(out["k"] == 1);
   };

   "parse INT5 hex payload"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>((4u << 4) | 4u)); // INT5, size 4
      buf += "0xFF";
      int out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == 255);
   };

   "parse INT5 negative hex payload"_test = [] {
      // JSON5 permits an optional leading sign before the 0x prefix. SQLite produces
      // payloads like "-0x1A"; the reader used to reject these while jsonb_to_json handled
      // them, so the two paths disagreed.
      std::string buf;
      buf.push_back(static_cast<char>((5u << 4) | 4u)); // INT5, size 5
      buf += "-0x1A";
      int out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == -26);
   };

   "parse INT5 positive-signed hex payload"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>((5u << 4) | 4u)); // INT5, size 5
      buf += "+0xFF";
      int out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == 255);
   };

   "parse INT5 negative hex into unsigned rejected"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>((5u << 4) | 4u)); // INT5, size 5
      buf += "-0x1A";
      unsigned out = 0;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
   };

   "parse INT5 negative hex edge case (INT_MIN-adjacent)"_test = [] {
      // -0x80000000 is exactly int32_t min; the two's-complement unsigned-magnitude trick
      // must handle this without UB.
      std::string buf;
      const std::string payload = "-0x80000000";
      buf.push_back(static_cast<char>((payload.size() << 4) | 4u));
      buf += payload;
      int32_t out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == (std::numeric_limits<int32_t>::min)());
   };

   "INT decimal overflow into narrower signed target rejected"_test = [] {
      // "1000" fits a long long but not int8_t — must be parse_number_failure,
      // not a silent wrap to -24.
      std::string buf;
      const std::string payload = "1000";
      buf.push_back(static_cast<char>((payload.size() << 4) | 3u)); // INT, size 4
      buf += payload;
      int8_t out = 0;
      const auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::parse_number_failure);
   };

   "INT decimal overflow into narrower unsigned target rejected"_test = [] {
      // "300" > uint8_t max (255) — must reject rather than wrap to 44.
      std::string buf;
      const std::string payload = "300";
      buf.push_back(static_cast<char>((payload.size() << 4) | 3u)); // INT, size 3
      buf += payload;
      uint8_t out = 0;
      const auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::parse_number_failure);
   };

   "INT negative into unsigned target rejected"_test = [] {
      std::string buf;
      const std::string payload = "-1";
      buf.push_back(static_cast<char>((payload.size() << 4) | 3u)); // INT, size 2
      buf += payload;
      uint32_t out = 0;
      const auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::parse_number_failure);
   };

   "INT signed underflow into narrower target rejected"_test = [] {
      // "-200" fits long long but < int8_t min (-128).
      std::string buf;
      const std::string payload = "-200";
      buf.push_back(static_cast<char>((payload.size() << 4) | 3u)); // INT, size 4
      buf += payload;
      int8_t out = 0;
      const auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::parse_number_failure);
   };

   "INT decimal boundary fits narrower target"_test = [] {
      // int8_t max (127) must still read cleanly.
      std::string buf;
      const std::string payload = "127";
      buf.push_back(static_cast<char>((payload.size() << 4) | 3u)); // INT, size 3
      buf += payload;
      int8_t out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == 127);
   };

   "INT5 hex overflow into narrower signed target rejected"_test = [] {
      // 0x1FF = 511; does not fit int8_t.
      std::string buf;
      const std::string payload = "0x1FF";
      buf.push_back(static_cast<char>((payload.size() << 4) | 4u)); // INT5, size 5
      buf += payload;
      int8_t out = 0;
      const auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::parse_number_failure);
   };

   "INT5 hex overflow into narrower unsigned target rejected"_test = [] {
      // 0x1FF = 511; does not fit uint8_t.
      std::string buf;
      const std::string payload = "0x1FF";
      buf.push_back(static_cast<char>((payload.size() << 4) | 4u)); // INT5, size 5
      buf += payload;
      uint8_t out = 0;
      const auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::parse_number_failure);
   };

   "INT5 negative hex past int32 min rejected"_test = [] {
      // -0x80000001 is one less than int32_t min.
      std::string buf;
      const std::string payload = "-0x80000001";
      buf.push_back(static_cast<char>((payload.size() << 4) | 4u)); // INT5, size 11
      buf += payload;
      int32_t out = 0;
      const auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::parse_number_failure);
   };

   "INT5 hex boundary fits signed target"_test = [] {
      // 0x7F is exactly int8_t max.
      std::string buf;
      const std::string payload = "0x7F";
      buf.push_back(static_cast<char>((payload.size() << 4) | 4u)); // INT5, size 4
      buf += payload;
      int8_t out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == 127);
   };

   "NULL with non-zero payload tolerated (forward compatibility)"_test = [] {
      // Spec: "Legacy implementations that see an element type of 0 with a non-zero
      // payload size should continue to interpret that element as 'null' for
      // compatibility." Build a NULL with a 3-byte payload of arbitrary bytes.
      std::string buf;
      buf.push_back(static_cast<char>((3u << 4) | 0u)); // NULL, size 3
      buf += "abc";
      std::nullptr_t out;
      expect(not glz::read_jsonb(out, buf));
   };

   "TRUE with non-zero payload tolerated"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>((2u << 4) | 1u)); // TRUE, size 2
      buf += "XY";
      bool out = false;
      expect(not glz::read_jsonb(out, buf));
      expect(out == true);
   };

   "FALSE with non-zero payload tolerated"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>((2u << 4) | 2u)); // FALSE, size 2
      buf += "ZZ";
      bool out = true;
      expect(not glz::read_jsonb(out, buf));
      expect(out == false);
   };

   "optional<int> with non-zero-payload null tolerated"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>((2u << 4) | 0u)); // NULL, size 2
      buf += "??";
      std::optional<int> out = 42;
      expect(not glz::read_jsonb(out, buf));
      expect(!out.has_value());
   };

   "jsonb_to_json renders NULL/TRUE/FALSE with non-zero payload"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>((3u << 4) | 0u));
      buf += "xxx";
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == "null");

      buf.clear();
      buf.push_back(static_cast<char>((1u << 4) | 1u));
      buf += "t";
      j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == "true");

      buf.clear();
      buf.push_back(static_cast<char>((2u << 4) | 2u));
      buf += "f!";
      j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == "false");
   };

   "deeply nested array rejected at depth cap"_test = [] {
      // Build an array-of-array-of-array... 1000 levels deep. Each level is a 9-byte
      // u64_follows ARRAY header whose payload contains exactly one nested element.
      // Without a recursion cap, this would stack-overflow the reader.
      const int levels = 1000;
      std::string buf;
      // Payload sizes grow from innermost outward; the innermost element is an empty
      // array (9 bytes: header-with-size-0).
      std::vector<std::string> frames;
      {
         std::string leaf;
         leaf.resize(9);
         leaf[0] = static_cast<char>((15u << 4) | 11u); // ARRAY, u64_follows, size 0
         for (int i = 1; i < 9; ++i) leaf[i] = 0;
         frames.push_back(std::move(leaf));
      }
      for (int i = 1; i < levels; ++i) {
         std::string wrapper;
         wrapper.resize(9);
         const uint64_t payload_size = frames.back().size();
         wrapper[0] = static_cast<char>((15u << 4) | 11u);
         uint64_t v = payload_size;
         if constexpr (std::endian::native == std::endian::little) v = std::byteswap(v);
         std::memcpy(&wrapper[1], &v, 8);
         wrapper += frames.back();
         frames.push_back(std::move(wrapper));
      }
      buf = frames.back();

      // Reader: glz::generic handles arbitrary nesting, so depth_guard is the stopping
      // condition (not a type-shape mismatch).
      glz::generic out;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::exceeded_max_recursive_depth);

      // Converter: same input, exceeds depth cap.
      auto j = glz::jsonb_to_json(buf);
      expect(!j.has_value());
      expect(j.error().ec == glz::error_code::exceeded_max_recursive_depth);
   };

   "jsonb_to_json binds at the same level as the readers"_test = [] {
      // Only containers take a level, so a scalar fits inside the deepest container the limit allows.
      constexpr auto limit = glz::max_recursive_depth_limit;
      const auto build = [](size_t levels, std::string innermost) {
         for (size_t i = 0; i < levels; ++i) {
            uint64_t size = innermost.size();
            if constexpr (std::endian::native == std::endian::little) size = std::byteswap(size);
            std::string header(9, '\0');
            header[0] = static_cast<char>((15u << 4) | 11u); // ARRAY, u64_follows
            std::memcpy(&header[1], &size, 8);
            innermost = header + innermost;
         }
         return innermost;
      };
      const std::string one = std::string{static_cast<char>((1u << 4) | 3u)} + "1"; // INT, size 1
      const std::string empty{static_cast<char>(11u)}; // ARRAY, size 0

      glz::generic out{};
      expect(not glz::read_jsonb(out, build(limit, one)));
      auto j = glz::jsonb_to_json(build(limit, one));
      expect(j.has_value());
      expect(j.value_or("") == std::string(limit, '[') + "1" + std::string(limit, ']'));
      expect(glz::jsonb_to_json(build(limit - 1, empty)).has_value());

      expect(glz::read_jsonb(out, build(limit, empty)) == glz::error_code::exceeded_max_recursive_depth);
      j = glz::jsonb_to_json(build(limit, empty));
      expect(!j.has_value() && j.error().ec == glz::error_code::exceeded_max_recursive_depth);
   };

   "reasonably-nested blob within depth cap succeeds"_test = [] {
      // Ten levels of nesting is comfortably under the 256 cap.
      std::vector<std::vector<std::vector<std::vector<std::vector<int>>>>> v{{{{{1, 2, 3}}}}};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      decltype(v) out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == v);
      // Converter also succeeds.
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
   };

   "reserved type codes 13/14/15 rejected"_test = [] {
      for (uint8_t code : {uint8_t(13), uint8_t(14), uint8_t(15)}) {
         std::string buf;
         buf.push_back(static_cast<char>((0u << 4) | code));
         int out = 0;
         auto ec = glz::read_jsonb(out, buf);
         expect(bool(ec));
      }
   };
};

suite converter_tests = [] {
   "jsonb_to_json scalars"_test = [] {
      std::string buf;
      expect(not glz::write_jsonb(42, buf));
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == "42");

      buf.clear();
      expect(not glz::write_jsonb(true, buf));
      j = glz::jsonb_to_json(buf);
      expect(j.value() == "true");

      buf.clear();
      expect(not glz::write_jsonb(nullptr, buf));
      j = glz::jsonb_to_json(buf);
      expect(j.value() == "null");
   };

   "jsonb_to_json string escapes control chars"_test = [] {
      std::string buf;
      const std::string s = "a\nb\"c";
      expect(not glz::write_jsonb(s, buf));
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      // Expect: "a\nb\"c" with backslash-escaped \n and \"
      expect(j.value() == std::string(R"("a\nb\"c")"));
   };

   "jsonb_to_json array"_test = [] {
      std::vector<int> v{1, 2, 3};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == "[1,2,3]");
   };

   "jsonb_to_json object"_test = [] {
      std::map<std::string, int> m{{"a", 1}, {"b", 2}};
      std::string buf;
      expect(not glz::write_jsonb(m, buf));
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      // std::map iterates in key order — deterministic.
      expect(j.value() == R"({"a":1,"b":2})");
   };

   "jsonb_to_json reflected struct"_test = [] {
      simple_struct s{};
      std::string buf;
      expect(not glz::write_jsonb(s, buf));
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      // Reflected order: i, d, hello, arr
      expect(j.value() == R"({"i":287,"d":3.14,"hello":"Hello World","arr":[1,2,3]})");
   };

   "jsonb_to_json handles INT5 hex"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>((4u << 4) | 4u)); // INT5, size 4
      buf += "0xFF";
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == "255");
   };

   "jsonb_to_json INT5 hex sign-bit magnitudes"_test = [] {
      auto convert = [](const std::string& payload) {
         std::string buf;
         buf.push_back(static_cast<char>((12u << 4) | 4u)); // INT5, u8_follows
         buf.push_back(static_cast<char>(payload.size()));
         buf += payload;
         return glz::jsonb_to_json(buf);
      };

      // "-0x8000000000000000" is exactly int64 min; negating the signed magnitude was UB.
      auto j = convert("-0x8000000000000000");
      expect(j.has_value());
      expect(j.value() == "-9223372036854775808");

      // Positive magnitudes with the sign bit set used to wrap to a negative int.
      j = convert("0x8000000000000000");
      expect(j.has_value());
      expect(j.value() == "9223372036854775808");

      j = convert("0xFFFFFFFFFFFFFFFF");
      expect(j.has_value());
      expect(j.value() == "18446744073709551615");

      // A negative magnitude past int64 min has no representation and is rejected.
      expect(!convert("-0x8000000000000001").has_value());
   };

   "jsonb_to_json maps NaN to null and infinities to 9e999"_test = [] {
      std::string buf;
      expect(not glz::write_jsonb(std::numeric_limits<double>::quiet_NaN(), buf));
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == "null");

      buf.clear();
      expect(not glz::write_jsonb(std::numeric_limits<double>::infinity(), buf));
      j = glz::jsonb_to_json(buf);
      expect(j.value() == "9e999");

      buf.clear();
      expect(not glz::write_jsonb(-std::numeric_limits<double>::infinity(), buf));
      j = glz::jsonb_to_json(buf);
      expect(j.value() == "-9e999");
   };

   "jsonb_to_json TEXTJ passthrough"_test = [] {
      // Hand-built TEXTJ payload containing a \u escape: "a\uD83D\uDE00"
      const std::string payload = "a\\uD83D\\uDE00";
      std::string buf;
      buf.push_back(static_cast<char>((12u << 4) | 8u)); // TEXTJ, size_nibble=u8_follows
      buf.push_back(static_cast<char>(payload.size()));
      buf += payload;
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      // Expected: "a\uD83D\uDE00"
      expect(j.value() == std::string("\"") + payload + "\"");
   };

   "jsonb_to_json rejects a TEXT/TEXTJ payload that is not a JSON string body"_test = [] {
      // TEXT and TEXTJ are emitted verbatim between quotes, so a payload that violates
      // the spec would splice its own bytes into the output document.
      auto scalar = [](uint8_t type_code, const std::string& payload) {
         std::string buf;
         if (payload.size() <= 11) {
            buf.push_back(static_cast<char>((payload.size() << 4) | type_code));
         }
         else {
            buf.push_back(static_cast<char>((12u << 4) | type_code)); // u8_follows
            buf.push_back(static_cast<char>(payload.size()));
         }
         buf += payload;
         return glz::jsonb_to_json(buf);
      };

      for (const uint8_t tc : {uint8_t(7), uint8_t(8)}) { // TEXT, TEXTJ
         expect(!scalar(tc, "a\"b").has_value()); // unescaped quote ends the string early
         expect(!scalar(tc, "a\\").has_value()); // dangling escape
         expect(!scalar(tc, std::string("a\nb")).has_value()); // raw control character
      }
      expect(!scalar(8, "\\q").has_value()); // not a JSON escape
      expect(!scalar(8, "\\u00g1").has_value()); // \u without four hex digits
      expect(!scalar(8, "\\u00").has_value()); // \u truncated by the payload end
      expect(!scalar(8, "\\uD83D").has_value()); // high surrogate with no low surrogate
      expect(!scalar(8, "\\uDE00").has_value()); // low surrogate on its own
      expect(!scalar(8, "\\uD83Dx").has_value()); // high surrogate not followed by \u
      expect(scalar(8, "\\uD83D\\uDE00").value() == R"("\uD83D\uDE00")"); // a proper pair

      // An unescaped quote in a TEXT value used to close the string and let the rest of
      // the payload be read as further object members.
      const std::string key = "a";
      const std::string value = "x\",\"b\":\"y";
      std::string members;
      members.push_back(static_cast<char>((key.size() << 4) | 7u));
      members += key;
      members.push_back(static_cast<char>((value.size() << 4) | 7u));
      members += value;
      std::string blob;
      blob.push_back(static_cast<char>((12u << 4) | 12u)); // object, size_nibble=u8_follows
      blob.push_back(static_cast<char>(members.size()));
      blob += members;
      expect(!glz::jsonb_to_json(blob).has_value());

      // The same bytes carried as TEXTRAW are escaped, not rejected.
      expect(scalar(10, value).value() == R"("x\",\"b\":\"y")");
   };

   "jsonb_to_json rejects an INT/FLOAT payload that is not a JSON number"_test = [] {
      // INT and FLOAT are copied out verbatim to preserve the blob's exact decimal
      // representation, so the payload has to be checked against the JSON grammar first.
      auto scalar = [](uint8_t type_code, const std::string& payload) {
         std::string buf;
         if (payload.size() <= 11) {
            buf.push_back(static_cast<char>((payload.size() << 4) | type_code));
         }
         else {
            buf.push_back(static_cast<char>((12u << 4) | type_code)); // u8_follows
            buf.push_back(static_cast<char>(payload.size()));
         }
         buf += payload;
         return glz::jsonb_to_json(buf);
      };

      for (const uint8_t tc : {uint8_t(3), uint8_t(5)}) { // INT, FLOAT
         expect(scalar(tc, "0").value() == "0");
         expect(scalar(tc, "-7").value() == "-7");
         expect(scalar(tc, "1e10").value() == "1e10"); // exact bytes preserved
         expect(!scalar(tc, "").has_value());
         expect(!scalar(tc, "-").has_value());
         expect(!scalar(tc, "1e").has_value());
         expect(!scalar(tc, "1.").has_value());
         expect(!scalar(tc, "01").has_value()); // leading zero belongs to INT5
         expect(!scalar(tc, "0x10").has_value()); // hex belongs to INT5
         expect(!scalar(tc, "+1").has_value()); // leading plus belongs to INT5
         expect(!scalar(tc, "1,\"b\":2").has_value()); // would fabricate a sibling member
      }

      // FLOAT5 carries JSON5-only float syntax, which is normalized textually: a leading
      // '+' is dropped and the digit the payload omits on one side of the '.' is supplied.
      // These are the spellings SQLite's json() produces, byte for byte.
      expect(scalar(6, ".5").value() == "0.5");
      expect(scalar(6, "+1.5").value() == "1.5");
      expect(scalar(6, "5.").value() == "5.0");
      expect(scalar(6, "-.5").value() == "-0.5");
      expect(scalar(6, "-5.").value() == "-5.0");
      expect(scalar(6, "-0.").value() == "-0.0");
      expect(scalar(6, "5.e3").value() == "5.0e3"); // the omitted digit is not always trailing
      expect(scalar(6, ".5E+3").value() == "0.5E+3");
      expect(scalar(6, "+.5").value() == "0.5");

      // Normalizing textually rather than through a double keeps payloads that are already
      // valid JSON exact, including ones binary64 cannot represent or even hold.
      expect(scalar(6, "1e400").value() == "1e400");
      expect(scalar(6, ".12345678901234567890123").value() == "0.12345678901234567890123");

      expect(!scalar(6, "1,\"b\":2").has_value());
      expect(!scalar(6, "abc").has_value());
      expect(!scalar(6, "0x10").has_value()); // hex belongs to INT5
      // A '.' with a digit on neither side is not JSON5 either, so it is rejected rather
      // than normalized into a number it never denoted.
      expect(!scalar(6, ".").has_value());
      expect(!scalar(6, ".e5").has_value());
      expect(!scalar(6, "1.2.3").has_value());
      // fast_float would accept these spellings; none of them is JSON5.
      expect(!scalar(6, "nan").has_value());
      expect(!scalar(6, "inf").has_value());
      expect(!scalar(6, "infinity").has_value());

      // The JSON5 sentinels keep their existing renderings.
      expect(scalar(6, "NaN").value() == "null");
      expect(scalar(6, "Infinity").value() == "9e999");
      expect(scalar(6, "+Infinity").value() == "9e999");
      expect(scalar(6, "-Infinity").value() == "-9e999");
   };

   "jsonb_to_json rejects a non-text object key"_test = [] {
      // A key slot holding anything but a text type would be emitted as a bare unquoted
      // key, e.g. {{}:false}.
      auto object_with_key = [](uint8_t key_type) {
         std::string members;
         members.push_back(static_cast<char>((0u << 4) | key_type)); // empty payload
         members.push_back(static_cast<char>((1u << 4) | 1u)); // true, size 1
         members.push_back('x');
         std::string buf;
         buf.push_back(static_cast<char>((12u << 4) | 12u)); // object, size_nibble=u8_follows
         buf.push_back(static_cast<char>(members.size()));
         buf += members;
         return glz::jsonb_to_json(buf);
      };

      expect(!object_with_key(0).has_value()); // null
      expect(!object_with_key(1).has_value()); // true
      expect(!object_with_key(11).has_value()); // array
      expect(!object_with_key(12).has_value()); // object
      expect(object_with_key(7).value() == R"({"":true})"); // text keys still work
   };

   "jsonb_to_json escapes control characters in TEXTRAW and TEXT5"_test = [] {
      // These two arms hand the payload to the JSON string writer, which leaves control
      // characters unescaped by default for performance. A blob is untrusted input, so the
      // converter forces that option on: a raw control byte would otherwise be copied into
      // the output document and the result would not be JSON.
      auto scalar = [](uint8_t type_code, const std::string& payload) {
         std::string buf;
         buf.push_back(static_cast<char>((payload.size() << 4) | type_code));
         buf += payload;
         return glz::jsonb_to_json(buf);
      };

      expect(scalar(10,
                    "a\x1c"
                    "b")
                .value() == R"("a\u001Cb")"); // TEXTRAW
      expect(scalar(9,
                    "a\x1c"
                    "b")
                .value() == R"("a\u001Cb")"); // TEXT5
      expect(scalar(10, std::string("a\0b", 3)).value() == R"("a\u0000b")");
      // The escapes with short forms still use them.
      expect(scalar(10, "a\nb").value() == R"("a\nb")");
      expect(scalar(10, "a\tb").value() == R"("a\tb")");
   };

   "jsonb_to_json pins the writer options that would leak payload bytes"_test = [] {
      // escape_control_characters, raw_string and unquoted are all inheritable, so a caller's
      // opts would otherwise decide whether the converter's output is JSON at all.
      struct raw_opts : glz::opts
      {
         bool raw_string = true;
      };
      struct unquoted_opts : glz::opts
      {
         bool unquoted = true;
      };

      const std::string payload = "a\"b\\c\nd"; // quote, backslash and a control byte
      std::string buf;
      buf.push_back(static_cast<char>((payload.size() << 4) | 10u)); // TEXTRAW
      buf += payload;

      const std::string expected = R"("a\"b\\c\nd")";
      expect(glz::jsonb_to_json(buf).value() == expected);
      expect(glz::jsonb_to_json<raw_opts{}>(buf).value() == expected);
      expect(glz::jsonb_to_json<unquoted_opts{}>(buf).value() == expected);
   };

   "jsonb_to_json rejects unpaired surrogate escapes"_test = [] {
      // RFC 8259 section 7's grammar allows a lone \uD800 and SQLite's json() passes one
      // through, but Glaze's own reader rejects unpaired surrogates, so accepting one here
      // would mean emitting a document that glz::read_json refuses. Staying consistent with
      // the reader is the deliberate choice; this pins it so the divergence is not silent.
      auto textj = [](const std::string& payload) {
         std::string buf;
         if (payload.size() <= 11) {
            buf.push_back(static_cast<char>((payload.size() << 4) | 8u)); // TEXTJ
         }
         else {
            buf.push_back(static_cast<char>((12u << 4) | 8u)); // u8_follows
            buf.push_back(static_cast<char>(payload.size()));
         }
         buf += payload;
         return glz::jsonb_to_json(buf);
      };

      expect(!textj("\\uD800").has_value()); // lone high surrogate
      expect(!textj("\\uDC00").has_value()); // lone low surrogate
      // A proper pair is kept as written: TEXTJ is copied out, not decoded and re-encoded.
      expect(textj("\\uD83D\\uDE00").value() == R"("\uD83D\uDE00")");
   };

   "jsonb_to_json validates UTF-8 in every text arm"_test = [] {
      // RFC 8259 section 8.1 requires JSON text to be UTF-8. A blob's text payload is someone
      // else's bytes, so all four text types get checked rather than copied on faith.
      auto scalar = [](uint8_t type_code, const std::string& payload) {
         std::string buf;
         buf.push_back(static_cast<char>((payload.size() << 4) | type_code));
         buf += payload;
         return glz::jsonb_to_json(buf);
      };

      const std::string lone_ff =
         "a\xff"
         "b"; // 0xFF never appears in well-formed UTF-8
      const std::string truncated = "a\xc3"; // 2-byte sequence cut short by the payload end
      const std::string valid =
         "a\xc3\xa9"
         "b"; // U+00E9 as a well-formed 2-byte sequence

      for (const uint8_t tc : {uint8_t(7), uint8_t(8), uint8_t(9), uint8_t(10)}) {
         expect(!scalar(tc, lone_ff).has_value());
         expect(!scalar(tc, truncated).has_value());
         expect(scalar(tc, valid).value() == "\"" + valid + "\"");
      }

      // Pure ASCII takes the accumulator fast path and skips the scan entirely.
      expect(scalar(7, "plain").value() == R"("plain")");
   };

   "jsonb_to_json honors the validate_utf8 opt-out"_test = [] {
      // Callers whose blobs come from a stage that already guarantees the encoding can turn
      // the check off, exactly as on the JSON read path.
      struct unchecked_opts : glz::opts
      {
         bool validate_utf8 = false;
      };

      std::string buf;
      const std::string payload =
         "a\xff"
         "b";
      buf.push_back(static_cast<char>((payload.size() << 4) | 7u)); // TEXT
      buf += payload;

      expect(!glz::jsonb_to_json(buf).has_value());
      expect(glz::jsonb_to_json<unchecked_opts{}>(buf).value() == "\"" + payload + "\"");
   };

   "jsonb TEXT5 \\xNN is a code point, not a byte"_test = [] {
      // JSON5 "\xFF" denotes U+00FF, so it has to be UTF-8 encoded on decode. Pushing the raw
      // byte would leave the string ill-formed. SQLite renders the same input as "ÿ".
      std::string buf;
      const std::string payload = "\\xFF";
      buf.push_back(static_cast<char>((payload.size() << 4) | 9u)); // TEXT5
      buf += payload;

      expect(glz::jsonb_to_json(buf).value() == "\"\xc3\xbf\"");

      // The same decoder backs read_jsonb, so it gets the fix too.
      std::string s{};
      expect(!glz::read_jsonb(s, buf));
      expect(s == "\xc3\xbf");

      // Below U+0080 the encoding is still a single byte.
      std::string ascii_buf;
      const std::string ascii_payload = "\\x41";
      ascii_buf.push_back(static_cast<char>((ascii_payload.size() << 4) | 9u));
      ascii_buf += ascii_payload;
      expect(glz::jsonb_to_json(ascii_buf).value() == R"("A")");
   };

   "jsonb runtime map keys needing escapes convert correctly"_test = [] {
      // A map key is written by the string writer, so one containing a quote is stored as
      // TEXTRAW rather than TEXT and survives the converter's key check. (Reflected glz::meta
      // names are the caller's contract to keep valid and are written as TEXT unconditionally.)
      std::map<std::string, int> m{{"q\"uote", 1}};
      std::string blob{};
      expect(!glz::write_jsonb(m, blob));
      expect(glz::jsonb_to_json(blob).value() == R"({"q\"uote":1})");

      std::map<std::string, int> back{};
      expect(!glz::read_jsonb(back, blob));
      expect(back == m);
   };

   "jsonb_to_json TEXT5 with \\x produces strict JSON"_test = [] {
      // TEXT5 payload "A\x20B" decodes to "A B" (space). Raw pass-through would emit
      // "A\x20B" which is invalid JSON.
      const std::string payload = "A\\x20B";
      std::string buf;
      buf.push_back(static_cast<char>((payload.size() << 4) | 9u)); // TEXT5
      buf += payload;
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == R"("A B")");
   };

   "jsonb_to_json TEXT5 with \\' produces strict JSON"_test = [] {
      // TEXT5 payload "it\\'s" decodes to "it's" — raw pass-through would emit \' which
      // is invalid JSON.
      const std::string payload = "it\\'s";
      std::string buf;
      buf.push_back(static_cast<char>((payload.size() << 4) | 9u));
      buf += payload;
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == R"("it's")");
   };

   "jsonb_to_json TEXT5 with \\v produces strict JSON"_test = [] {
      // TEXT5 payload "x\\vy" decodes to "x\vy" (vertical tab) — the JSON writer will
      // escape control chars per RFC 8259.
      const std::string payload = "x\\vy";
      std::string buf;
      buf.push_back(static_cast<char>((payload.size() << 4) | 9u));
      buf += payload;
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      // The JSON writer escapes vertical tab as \u000B (or similar).
      expect(j.value().find("\\v") == std::string::npos); // no JSON5 escape in output
      expect(j.value().front() == '"' && j.value().back() == '"');
   };

   "jsonb_to_json TEXT5 with line continuation produces strict JSON"_test = [] {
      // TEXT5 payload "ab\\\nc" — the \<LF> line continuation decodes to nothing, so
      // the output is "abc".
      std::string payload;
      payload.append("ab");
      payload.push_back('\\');
      payload.push_back('\n');
      payload.append("c");
      std::string buf;
      buf.push_back(static_cast<char>((payload.size() << 4) | 9u));
      buf += payload;
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == R"("abc")");
   };
};

suite large_container_tests = [] {
   "vector with u16 size header"_test = [] {
      // A vector whose serialized payload > 255 bytes → forces u16_follows container header on read path
      // (write uses always-9 strategy, reader just sees payload_size ≥ 256).
      std::vector<int> v;
      for (int i = 0; i < 200; ++i) v.push_back(i);
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      std::vector<int> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == v);
   };

   "deeply nested structure"_test = [] {
      using Node = std::vector<std::vector<std::vector<int>>>;
      Node root;
      for (int i = 0; i < 3; ++i) {
         std::vector<std::vector<int>> mid;
         for (int j = 0; j < 3; ++j) {
            mid.push_back({i, j, i * j});
         }
         root.push_back(std::move(mid));
      }
      std::string buf;
      expect(not glz::write_jsonb(root, buf));
      Node out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == root);
   };

   "unicode in string round-trip"_test = [] {
      // UTF-8 encoded: "héllo · 世界 · 🌍"
      std::string s = "h\xC3\xA9llo \xC2\xB7 \xE4\xB8\x96\xE7\x95\x8C \xC2\xB7 \xF0\x9F\x8C\x8D";
      std::string buf;
      expect(not glz::write_jsonb(s, buf));
      std::string out;
      expect(not glz::read_jsonb(out, buf));
      expect(out == s);
   };
};

struct many_fields
{
   int alpha{};
   int beta{};
   int gamma{};
   int delta{};
   int epsilon{};
   int zeta{};
   int eta{};
   int theta{};
   int iota{};
   int kappa{};
   bool operator==(const many_fields&) const = default;
};

suite hash_lookup_tests = [] {
   "reflected struct with many fields"_test = [] {
      many_fields mf{1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
      std::string buf;
      expect(not glz::write_jsonb(mf, buf));
      many_fields out{};
      expect(not glz::read_jsonb(out, buf));
      expect(out == mf);
   };

   "unknown keys are skipped by default"_test = [] {
      // Object with an extra "unknown" field between known ones.
      // Build by hand: {"alpha":1, "unknown":"ignoreme", "beta":2}
      std::string buf;
      // Reserve 9-byte object header
      buf.resize(9);
      const size_t payload_start = buf.size();

      auto push_textraw = [&](std::string_view s) {
         const size_t n = s.size();
         if (n <= 11) {
            buf.push_back(static_cast<char>((n << 4) | 10u));
         }
         else {
            buf.push_back(static_cast<char>((12u << 4) | 10u));
            buf.push_back(static_cast<char>(n));
         }
         buf.append(s.data(), s.size());
      };
      auto push_int = [&](int v) {
         std::string digits = std::to_string(v);
         const size_t n = digits.size();
         buf.push_back(static_cast<char>((n << 4) | 3u));
         buf.append(digits);
      };

      push_textraw("alpha");
      push_int(1);
      push_textraw("unknown");
      push_textraw("ignoreme");
      push_textraw("beta");
      push_int(2);

      const uint64_t payload_size = buf.size() - payload_start;
      // Patch 9-byte header: (0xFx | 0x0C) size_code u64_follows, type object (12)
      buf[0] = static_cast<char>((15u << 4) | 12u);
      uint64_t v = payload_size;
      if constexpr (std::endian::native == std::endian::little) {
         v = std::byteswap(v);
      }
      std::memcpy(&buf[1], &v, 8);

      many_fields out{};
      constexpr glz::opts opts{.format = glz::JSONB, .error_on_unknown_keys = false};
      expect(not glz::read<opts>(out, buf));
      expect(out.alpha == 1);
      expect(out.beta == 2);
      expect(out.gamma == 0); // unchanged default
   };

   "unknown key errors by default"_test = [] {
      // Same hand-built buffer as above, but confirm the default opts error on unknown keys.
      std::string buf;
      buf.resize(9);
      const size_t payload_start = buf.size();
      auto push_textraw = [&](std::string_view s) {
         const size_t n = s.size();
         if (n <= 11)
            buf.push_back(static_cast<char>((n << 4) | 10u));
         else {
            buf.push_back(static_cast<char>((12u << 4) | 10u));
            buf.push_back(static_cast<char>(n));
         }
         buf.append(s.data(), s.size());
      };
      auto push_int = [&](int v) {
         std::string digits = std::to_string(v);
         buf.push_back(static_cast<char>((digits.size() << 4) | 3u));
         buf.append(digits);
      };
      push_textraw("alpha");
      push_int(1);
      push_textraw("unknown");
      push_textraw("ignoreme");
      const uint64_t payload_size = buf.size() - payload_start;
      buf[0] = static_cast<char>((15u << 4) | 12u);
      uint64_t v = payload_size;
      if constexpr (std::endian::native == std::endian::little) v = std::byteswap(v);
      std::memcpy(&buf[1], &v, 8);

      many_fields out{};
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::unknown_key);
   };

   "TEXTJ key matches reflected field"_test = [] {
      // Hand-built object with TEXTJ key "alp\u0068a" (which decodes to "alpha") and value 42.
      std::string buf;
      buf.resize(9);
      const size_t payload_start = buf.size();

      // Key: TEXTJ, payload "alp\u0068a" (9 bytes)
      const std::string textj_key = "alp\\u0068a";
      buf.push_back(static_cast<char>((12u << 4) | 8u)); // TEXTJ, u8_follows
      buf.push_back(static_cast<char>(textj_key.size()));
      buf.append(textj_key);

      // Value: INT "42"
      buf.push_back(static_cast<char>((2u << 4) | 3u));
      buf.append("42");

      const uint64_t payload_size = buf.size() - payload_start;
      buf[0] = static_cast<char>((15u << 4) | 12u);
      uint64_t v = payload_size;
      if constexpr (std::endian::native == std::endian::little) {
         v = std::byteswap(v);
      }
      std::memcpy(&buf[1], &v, 8);

      many_fields out{};
      expect(not glz::read_jsonb(out, buf));
      expect(out.alpha == 42);
   };
};

suite generic_tests = [] {
   "generic scalar round-trips"_test = [] {
      {
         glz::generic g = nullptr;
         std::string buf;
         expect(not glz::write_jsonb(g, buf));
         glz::generic out;
         expect(not glz::read_jsonb(out, buf));
         expect(out.is_null());
      }
      {
         glz::generic g = true;
         std::string buf;
         expect(not glz::write_jsonb(g, buf));
         glz::generic out;
         expect(not glz::read_jsonb(out, buf));
         expect(out.is_boolean());
         expect(out.get<bool>() == true);
      }
      {
         glz::generic g = "hello";
         std::string buf;
         expect(not glz::write_jsonb(g, buf));
         glz::generic out;
         expect(not glz::read_jsonb(out, buf));
         expect(out.is_string());
         expect(out.get<std::string>() == "hello");
      }
   };

   "generic number — default f64 mode"_test = [] {
      glz::generic g = 42.5;
      std::string buf;
      expect(not glz::write_jsonb(g, buf));
      // Header byte: type should be FLOAT (5) since generic<f64> always stores doubles.
      expect(glz::jsonb::get_type(static_cast<uint8_t>(buf[0])) == glz::jsonb::type::float_);
      glz::generic out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.get<double>() == 42.5);
   };

   "generic_i64 emits INT for integer values"_test = [] {
      glz::generic_i64 g;
      g.data = int64_t{42};
      std::string buf;
      expect(not glz::write_jsonb(g, buf));
      expect(glz::jsonb::get_type(static_cast<uint8_t>(buf[0])) == glz::jsonb::type::int_);
      glz::generic_i64 out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.is_int64());
      expect(out.get<int64_t>() == 42);
   };

   "generic_u64 preserves large unsigned"_test = [] {
      glz::generic_u64 g;
      g.data = uint64_t{9876543210123456789ULL};
      std::string buf;
      expect(not glz::write_jsonb(g, buf));
      glz::generic_u64 out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.is_uint64());
      expect(out.get<uint64_t>() == 9876543210123456789ULL);
   };

   "generic array round-trip"_test = [] {
      glz::generic g;
      glz::generic::array_t arr;
      arr.emplace_back();
      arr.back().data = 1.0;
      arr.emplace_back();
      arr.back().data = std::string("two");
      arr.emplace_back();
      arr.back().data = true;
      g.data = std::move(arr);

      std::string buf;
      expect(not glz::write_jsonb(g, buf));
      expect(glz::jsonb::get_type(static_cast<uint8_t>(buf[0])) == glz::jsonb::type::array);
      glz::generic out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.is_array());
      const auto& a = out.get_array();
      expect(a.size() == 3);
      expect(a[0].get<double>() == 1.0);
      expect(a[1].get<std::string>() == "two");
      expect(a[2].get<bool>() == true);
   };

   "generic object round-trip"_test = [] {
      glz::generic g;
      glz::generic::object_t obj;
      glz::generic a;
      a.data = 1.0;
      glz::generic b;
      b.data = std::string("s");
      obj.insert(std::make_pair(std::string("a"), std::move(a)));
      obj.insert(std::make_pair(std::string("b"), std::move(b)));
      g.data = std::move(obj);

      std::string buf;
      expect(not glz::write_jsonb(g, buf));
      expect(glz::jsonb::get_type(static_cast<uint8_t>(buf[0])) == glz::jsonb::type::object);
      glz::generic out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.is_object());
      const auto& o = out.get_object();
      expect(o.size() == 2);
   };

   // The integer alternatives are tried in declaration order, as the JSON reader tries them: a
   // negative value has no unsigned alternative to land in, and reading it as one failed outright
   // rather than falling through to int64_t.
   "generic_u64 negative integer falls back to int64_t"_test = [] {
      glz::generic_u64 g;
      expect(not glz::read_json(g, R"({"i":-7})"));
      std::string buf;
      expect(not glz::write_jsonb(g, buf));
      glz::generic_u64 out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.is_object());
      expect(out["i"].is_int64());
      expect(out["i"].get<int64_t>() == -7);
   };

   "generic_i64 integer past its range falls back to double"_test = [] {
      glz::generic_u64 g;
      g.data = (std::numeric_limits<uint64_t>::max)();
      std::string buf;
      expect(not glz::write_jsonb(g, buf));
      glz::generic_i64 out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.is_double());
      expect(out.get<double>() == static_cast<double>((std::numeric_limits<uint64_t>::max)()));
   };

   // Glaze writes a number of this magnitude as a float element, so this blob has to be built by
   // hand -- but SQLite's jsonb() emits an INT token with arbitrary digits, and JSONB is the format
   // where blobs come from elsewhere. Every mode must reach double rather than fail.
   "generic integer past every integer alternative falls back to double"_test = [] {
      const std::string digits = "99999999999999999999999";
      std::string blob;
      blob.push_back(char((12 << 4) | glz::jsonb::type::int_)); // 12: one size byte follows
      blob.push_back(char(digits.size()));
      blob += digits;

      const double expected = 1e23;

      glz::generic_u64 as_u64;
      expect(not glz::read_jsonb(as_u64, blob));
      expect(as_u64.is_double());
      expect(as_u64.get<double>() == expected);

      glz::generic_i64 as_i64;
      expect(not glz::read_jsonb(as_i64, blob));
      expect(as_i64.is_double());
      expect(as_i64.get<double>() == expected);

      glz::generic as_f64;
      expect(not glz::read_jsonb(as_f64, blob));
      expect(as_f64.get<double>() == expected);
   };

   "generic round-trips through JSON parse"_test = [] {
      glz::generic g;
      expect(not glz::read_json(g, R"({"x":1.5,"y":[true,null,"z"]})"));
      std::string buf;
      expect(not glz::write_jsonb(g, buf));
      glz::generic out;
      expect(not glz::read_jsonb(out, buf));
      // Dump back to JSON and compare after normalizing key order.
      std::string dumped;
      expect(not glz::write_json(out, dumped));
      expect(dumped == R"({"x":1.5,"y":[true,null,"z"]})");
   };
};

suite integer_boundary_tests = [] {
   "int8_t extremes"_test = [] {
      for (int8_t v : {(std::numeric_limits<int8_t>::min)(), int8_t{-1}, int8_t{0}, int8_t{1},
                       (std::numeric_limits<int8_t>::max)()}) {
         std::string buf;
         expect(not glz::write_jsonb(v, buf));
         int8_t out = 0;
         expect(not glz::read_jsonb(out, buf));
         expect(out == v);
      }
   };

   "int32_t extremes"_test = [] {
      for (int32_t v :
           {(std::numeric_limits<int32_t>::min)(), int32_t{-1}, int32_t{0}, (std::numeric_limits<int32_t>::max)()}) {
         std::string buf;
         expect(not glz::write_jsonb(v, buf));
         int32_t out = 0;
         expect(not glz::read_jsonb(out, buf));
         expect(out == v);
      }
   };

   "int64_t extremes"_test = [] {
      for (int64_t v : {(std::numeric_limits<int64_t>::min)(), int64_t{-1}, int64_t{0}, int64_t{1},
                        (std::numeric_limits<int64_t>::max)()}) {
         std::string buf;
         expect(not glz::write_jsonb(v, buf));
         int64_t out = 0;
         expect(not glz::read_jsonb(out, buf));
         expect(out == v);
      }
   };

   "uint64_t extremes"_test = [] {
      for (uint64_t v :
           {uint64_t{0}, uint64_t{1}, uint64_t{255}, uint64_t{65535}, (std::numeric_limits<uint64_t>::max)()}) {
         std::string buf;
         expect(not glz::write_jsonb(v, buf));
         uint64_t out = 0;
         expect(not glz::read_jsonb(out, buf));
         expect(out == v);
      }
   };
};

suite float_edge_tests = [] {
   "negative zero preserved"_test = [] {
      double v = -0.0;
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      double out = 0;
      expect(not glz::read_jsonb(out, buf));
      // Check bit-pattern equality (so -0 != +0 even though -0 == +0 is true)
      uint64_t vb, ob;
      std::memcpy(&vb, &v, 8);
      std::memcpy(&ob, &out, 8);
      expect(vb == ob);
   };

   "smallest subnormal"_test = [] {
      double v = std::numeric_limits<double>::denorm_min();
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      double out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == v);
   };

   "largest finite"_test = [] {
      double v = (std::numeric_limits<double>::max)();
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      double out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == v);
   };

   "float precision round-trip"_test = [] {
      // Value that exercises full double precision.
      double v = 1.0 + std::numeric_limits<double>::epsilon();
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      double out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(out == v);
   };
};

suite robustness_tests = [] {
   "empty buffer"_test = [] {
      std::string buf;
      int out = 0;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      // The top-level read driver reports no_read_input for empty buffers before
      // reaching our read<JSONB> path.
      expect(ec.ec == glz::error_code::no_read_input);
   };

   "truncated multi-byte header (u16 size_code, missing size bytes)"_test = [] {
      std::string buf;
      // TEXTRAW (type 10) + size_nibble=13 (u16_follows), but no size bytes.
      buf.push_back(static_cast<char>((13u << 4) | 10u));
      std::string out;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
   };

   "truncated payload"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>((5u << 4) | 10u)); // TEXTRAW, size=5 inline
      buf.append("abc"); // only 3 bytes of payload instead of 5
      std::string out;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
   };

   "extra bytes after value rejected at top level"_test = [] {
      // Per the SQLite JSONB spec: "The element must exactly fill the BLOB." Trailing
      // bytes after a valid top-level element must be rejected.
      std::string buf;
      expect(not glz::write_jsonb(42, buf));
      const auto original_size = buf.size();
      buf.append(3, '\0');
      int out = 0;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::syntax_error);
      // ec.count should report how many bytes of the input were successfully parsed
      // (the valid element), so diagnostic tools can point at the trailing garbage.
      expect(ec.count == original_size);
   };

   "exact-fill check: single-byte valid blob accepted"_test = [] {
      // Sanity: a minimal 1-byte blob (NULL = 0x00) where count == buffer.size() succeeds.
      std::string buf{static_cast<char>(0x00)};
      std::nullptr_t out;
      expect(not glz::read_jsonb(out, buf));
   };

   "exact-fill check: trailing byte after container rejected"_test = [] {
      std::vector<int> v{1, 2, 3};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      buf.push_back('X');
      std::vector<int> out;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::syntax_error);
   };

   "container with mismatched payload size"_test = [] {
      // Array claiming size 10 but containing just 2 bytes of elements.
      std::string buf;
      buf.push_back(static_cast<char>((10u << 4) | 11u)); // array, size=10
      // Two INT "1" elements = 4 bytes only.
      buf.push_back(static_cast<char>((1u << 4) | 3u));
      buf.push_back('1');
      buf.push_back(static_cast<char>((1u << 4) | 3u));
      buf.push_back('1');
      buf.append(6, '\0'); // pad up to 10 bytes of "payload" so size check passes

      std::vector<int> out;
      auto ec = glz::read_jsonb(out, buf);
      // Reader should either error (bogus interior bytes) or stop at the reported size.
      expect(bool(ec));
   };

   "non-string key in object rejected"_test = [] {
      // Object with a numeric key (type INT, not a TEXT variant) — invalid per spec.
      std::string buf;
      buf.resize(9); // 9-byte object header
      const size_t payload_start = buf.size();

      buf.push_back(static_cast<char>((1u << 4) | 3u)); // INT key "1"
      buf.push_back('1');
      buf.push_back(static_cast<char>((1u << 4) | 3u)); // INT value "1"
      buf.push_back('1');

      const uint64_t payload_size = buf.size() - payload_start;
      buf[0] = static_cast<char>((15u << 4) | 12u); // object, u64_follows
      uint64_t v = payload_size;
      if constexpr (std::endian::native == std::endian::little) v = std::byteswap(v);
      std::memcpy(&buf[1], &v, 8);

      std::map<std::string, int> out;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
   };

   "invalid INT5 payload with wrong hex digits"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>((5u << 4) | 4u)); // INT5, size 5
      buf.append("0xZZZ");
      int out = 0;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
   };

   "INT with non-numeric payload"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>((3u << 4) | 3u)); // INT, size 3
      buf.append("abc");
      int out = 0;
      auto ec = glz::read_jsonb(out, buf);
      expect(bool(ec));
   };
};

suite file_io_tests = [] {
   "read_file / write_file round-trip"_test = [] {
      const auto path = std::filesystem::temp_directory_path() / "glaze_jsonb_roundtrip.bin";
      const std::string pstr = path.string();

      simple_struct s{};
      s.hello = "file io test";
      s.i = 777;
      s.d = -0.5;
      s.arr = {100, 200, 300};

      std::string write_buf;
      auto write_ec = glz::write_file_jsonb(s, pstr, write_buf);
      expect(!bool(write_ec));

      simple_struct out{};
      std::string read_buf;
      auto read_ec = glz::read_file_jsonb(out, pstr, read_buf);
      expect(!bool(read_ec));
      expect(out == s);

      std::error_code ignored;
      std::filesystem::remove(path, ignored);
   };
};

suite expected_tests = [] {
   "expected<int, string> write success"_test = [] {
      std::expected<int, std::string> v = 42;
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      // Should be INT "42" directly — not wrapped.
      expect(buf.size() == 3);
      expect(glz::jsonb::get_type(static_cast<uint8_t>(buf[0])) == glz::jsonb::type::int_);
   };

   "expected<int, string> write error"_test = [] {
      std::expected<int, std::string> v = std::unexpected(std::string("bad"));
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      // Should be an OBJECT with one key "unexpected" → "bad"
      expect(glz::jsonb::get_type(static_cast<uint8_t>(buf[0])) == glz::jsonb::type::object);
   };

   "expected<int, string> read success round-trip"_test = [] {
      std::expected<int, std::string> v = 123;
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      std::expected<int, std::string> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.has_value());
      expect(*out == 123);
   };

   "expected<int, string> read error round-trip"_test = [] {
      std::expected<int, std::string> v = std::unexpected(std::string("oops"));
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      std::expected<int, std::string> out = 0;
      expect(not glz::read_jsonb(out, buf));
      expect(not out.has_value());
      expect(out.error() == "oops");
   };
};

struct with_optionals
{
   int id{};
   std::optional<std::string> nickname{};
   std::unique_ptr<int> score{};
};

struct with_defaults
{
   // skip_default_members compares against the zero/empty value, not the declared
   // initializer — so these are all zero-initialized defaults.
   int a{};
   int b{};
   std::string s{};
   std::vector<int> v{};
};

struct required_fields_struct
{
   std::string name;
   int age{};
   std::optional<std::string> nickname;
};

suite skip_null_members_tests = [] {
   "skip_null_members=true omits null optional + unique_ptr"_test = [] {
      with_optionals v{.id = 5};
      std::string buf;
      constexpr glz::opts O{.format = glz::JSONB, .skip_null_members = true};
      expect(not glz::write<O>(v, buf));

      // Convert to JSON to inspect structure.
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == R"({"id":5})");
   };

   "skip_null_members=false (explicit) emits nulls"_test = [] {
      with_optionals v{.id = 5};
      std::string buf;
      constexpr glz::opts O{.format = glz::JSONB, .skip_null_members = false};
      expect(not glz::write<O>(v, buf));
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == R"({"id":5,"nickname":null,"score":null})");
   };

   "skip_null_members with set optional keeps it"_test = [] {
      with_optionals v{.id = 5, .nickname = "Al"};
      std::string buf;
      constexpr glz::opts O{.format = glz::JSONB, .skip_null_members = true};
      expect(not glz::write<O>(v, buf));
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == R"({"id":5,"nickname":"Al"})");
   };

   "skip_null_members drops empty optionals from map values"_test = [] {
      std::map<std::string, std::optional<int>> in{{"a", 1}, {"b", std::nullopt}, {"c", 3}};
      std::string buf;
      constexpr glz::opts O{.format = glz::JSONB};
      expect(not glz::write<O>(in, buf));
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      // Ordered map → predictable key order.
      expect(j.value() == R"({"a":1,"c":3})");
   };

   "skip_null_members=false preserves map nulls"_test = [] {
      std::map<std::string, std::optional<int>> in{{"a", 1}, {"b", std::nullopt}};
      std::string buf;
      constexpr glz::opts O{.format = glz::JSONB, .skip_null_members = false};
      expect(not glz::write<O>(in, buf));
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == R"({"a":1,"b":null})");
   };
};

suite skip_default_members_tests = [] {
   // check_skip_default_members is off by default; define a custom opts struct that enables it.
   struct opts_with_default_skip : glz::opts
   {
      bool skip_default_members = true;
   };

   "skip_default_members omits zero/empty-valued fields"_test = [] {
      with_defaults v{}; // all zero/empty
      std::string buf;
      constexpr opts_with_default_skip O{{.format = glz::JSONB}};
      expect(not glz::write<O>(v, buf));
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == "{}");
   };

   "skip_default_members keeps non-zero fields"_test = [] {
      with_defaults v{};
      v.b = 99;
      v.s = "changed";
      v.v = {1};
      std::string buf;
      constexpr opts_with_default_skip O{{.format = glz::JSONB}};
      expect(not glz::write<O>(v, buf));
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value() == R"({"b":99,"s":"changed","v":[1]})");
   };
};

suite error_on_missing_keys_tests = [] {
   "missing required field errors"_test = [] {
      // Build JSONB for {"age":30} — "name" is missing and required (non-nullable).
      std::string buf;
      buf.resize(9);
      const size_t payload_start = buf.size();
      auto push_textraw = [&](std::string_view s) {
         buf.push_back(static_cast<char>((s.size() << 4) | 10u));
         buf.append(s.data(), s.size());
      };
      push_textraw("age");
      buf.push_back(static_cast<char>((2u << 4) | 3u));
      buf.append("30");
      const uint64_t payload_size = buf.size() - payload_start;
      buf[0] = static_cast<char>((15u << 4) | 12u);
      uint64_t v = payload_size;
      if constexpr (std::endian::native == std::endian::little) v = std::byteswap(v);
      std::memcpy(&buf[1], &v, 8);

      required_fields_struct out{};
      constexpr glz::opts O{.format = glz::JSONB, .error_on_missing_keys = true};
      auto ec = glz::read<O>(out, buf);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::missing_key);
      expect(ec.custom_error_message == "name"); // the first missing required key
   };

   "all required fields present → no error"_test = [] {
      required_fields_struct src{"Bob", 40, std::nullopt};
      std::string buf;
      expect(not glz::write_jsonb(src, buf));
      required_fields_struct out{};
      constexpr glz::opts O{.format = glz::JSONB, .error_on_missing_keys = true};
      expect(not glz::read<O>(out, buf));
      expect(out.name == "Bob");
      expect(out.age == 40);
   };

   "missing nullable field is allowed"_test = [] {
      required_fields_struct src{"Eve", 22, std::nullopt};
      std::string buf;
      // Write with skip_null_members to exclude the nullable "nickname" field entirely.
      constexpr glz::opts write_opts{.format = glz::JSONB, .skip_null_members = true};
      expect(not glz::write<write_opts>(src, buf));

      required_fields_struct out{};
      constexpr glz::opts read_opts{.format = glz::JSONB, .error_on_missing_keys = true};
      expect(not glz::read<read_opts>(out, buf));
      expect(out.name == "Eve");
      expect(!out.nickname.has_value());
   };

   "error_on_missing_keys=false (default) tolerates missing required field"_test = [] {
      // Same buffer as the first test above — name missing.
      std::string buf;
      buf.resize(9);
      const size_t payload_start = buf.size();
      buf.push_back(static_cast<char>((3u << 4) | 10u));
      buf.append("age");
      buf.push_back(static_cast<char>((2u << 4) | 3u));
      buf.append("30");
      const uint64_t payload_size = buf.size() - payload_start;
      buf[0] = static_cast<char>((15u << 4) | 12u);
      uint64_t v = payload_size;
      if constexpr (std::endian::native == std::endian::little) v = std::byteswap(v);
      std::memcpy(&buf[1], &v, 8);

      required_fields_struct out{};
      expect(not glz::read_jsonb(out, buf));
      expect(out.age == 30);
      expect(out.name.empty()); // default
   };
};

// ---------- Realistic schemas ----------

struct address
{
   std::string street;
   std::string city;
   std::string country;
   std::optional<std::string> postal_code;
   bool operator==(const address&) const = default;
};

struct user_profile
{
   uint64_t id{};
   std::string email;
   std::string display_name;
   std::optional<address> home_address;
   std::vector<std::string> tags;
   std::map<std::string, std::string> preferences;
   bool active = true;
   bool operator==(const user_profile&) const = default;
};

struct api_page_meta
{
   int total{};
   int page{};
   int page_size{};
   std::optional<std::string> next_cursor;
   bool operator==(const api_page_meta&) const = default;
};

struct api_response
{
   std::vector<user_profile> items;
   api_page_meta meta;
   bool operator==(const api_response&) const = default;
};

struct logging_config
{
   std::string level = "info";
   std::optional<std::string> file;
   bool console = true;
   bool operator==(const logging_config&) const = default;
};

struct db_config
{
   std::string host;
   int port{};
   std::optional<std::string> username;
   std::optional<std::string> password;
   bool operator==(const db_config&) const = default;
};

struct app_config
{
   std::string name;
   std::string version;
   logging_config logging;
   db_config db;
   std::vector<std::string> features;
   std::map<std::string, std::string> env;
   bool operator==(const app_config&) const = default;
};

struct line_item
{
   std::string product_id;
   std::string name;
   int quantity{};
   double unit_price{};
   std::optional<double> discount_rate;
   bool operator==(const line_item&) const = default;
};

struct shopping_cart
{
   std::string cart_id;
   std::string user_id;
   std::vector<line_item> items;
   double subtotal{};
   double tax{};
   double total{};
   std::optional<std::string> coupon_code;
   bool operator==(const shopping_cart&) const = default;
};

struct event_log_entry
{
   int64_t timestamp_ms{};
   std::string event_type;
   std::string source;
   std::variant<std::string, double, int64_t, bool> value;
   std::map<std::string, std::string> attributes;
};

// Measurement data — heavy on numeric arrays (scientific / time-series style)
struct series
{
   std::string name;
   std::string unit;
   std::vector<double> values;
   std::vector<int64_t> timestamps;
   bool operator==(const series&) const = default;
};

struct dataset
{
   std::string id;
   std::string description;
   std::vector<series> signals;
   std::map<std::string, std::string> metadata;
   bool operator==(const dataset&) const = default;
};

suite realistic_scenarios = [] {
   "user profile round-trip"_test = [] {
      user_profile u{};
      u.id = 12345;
      u.email = "alice@example.com";
      u.display_name = "Alice Q. Developer";
      u.home_address = address{"742 Evergreen Terrace", "Springfield", "US", std::string{"49007"}};
      u.tags = {"admin", "beta-tester", "vip"};
      u.preferences = {{"theme", "dark"}, {"locale", "en-US"}, {"tz", "America/Chicago"}};
      u.active = true;

      std::string buf;
      expect(not glz::write_jsonb(u, buf));
      user_profile out{};
      expect(not glz::read_jsonb(out, buf));
      expect(out == u);
   };

   "user profile with null optional address and skip_null_members"_test = [] {
      user_profile u{};
      u.id = 7;
      u.email = "bob@example.com";
      u.display_name = "Bob";
      // home_address left nullopt
      u.tags = {};
      u.preferences = {};

      std::string buf;
      constexpr glz::opts O{.format = glz::JSONB, .skip_null_members = true};
      expect(not glz::write<O>(u, buf));

      // Confirm the null home_address did not get serialized — converted JSON must not contain "home_address".
      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      expect(j.value().find("home_address") == std::string::npos);

      // Round-trip should still work.
      user_profile out{};
      expect(not glz::read_jsonb(out, buf));
      expect(out.id == 7);
      expect(!out.home_address.has_value());
   };

   "paginated api response round-trip"_test = [] {
      api_response r{};
      for (int i = 0; i < 10; ++i) {
         user_profile u{};
         u.id = static_cast<uint64_t>(1000 + i);
         u.email = "u" + std::to_string(i) + "@test";
         u.display_name = "User" + std::to_string(i);
         u.tags = {"t-" + std::to_string(i)};
         r.items.push_back(std::move(u));
      }
      r.meta.total = 137;
      r.meta.page = 1;
      r.meta.page_size = 10;
      r.meta.next_cursor = std::string{"eyJvZmZzZXQiOjEwfQ=="};

      std::string buf;
      expect(not glz::write_jsonb(r, buf));
      api_response out{};
      expect(not glz::read_jsonb(out, buf));
      expect(out == r);
      expect(out.items.size() == 10);
      expect(out.meta.next_cursor.value() == "eyJvZmZzZXQiOjEwfQ==");
   };

   "app config with skip_null_members"_test = [] {
      app_config c{};
      c.name = "glaze-service";
      c.version = "1.2.3";
      c.logging.level = "debug";
      c.logging.file = std::string{"/var/log/glaze.log"};
      c.db.host = "localhost";
      c.db.port = 5432;
      // db.username and db.password left null deliberately
      c.features = {"feature-a", "feature-b"};
      c.env = {{"ENV", "prod"}, {"REGION", "us-east-1"}};

      std::string buf;
      constexpr glz::opts O{.format = glz::JSONB, .skip_null_members = true};
      expect(not glz::write<O>(c, buf));

      auto j = glz::jsonb_to_json(buf);
      expect(j.has_value());
      // Passwords must not leak into output when null.
      expect(j.value().find("password") == std::string::npos);
      expect(j.value().find("username") == std::string::npos);

      // Round-trip: reload with skip_null_members inherits defaults for missing optionals.
      app_config out{};
      expect(not glz::read_jsonb(out, buf));
      expect(out.name == c.name);
      expect(out.db.host == "localhost");
      expect(out.db.port == 5432);
      expect(!out.db.username.has_value());
      expect(!out.db.password.has_value());
      expect(out.features == c.features);
      expect(out.env == c.env);
   };

   "shopping cart numerical precision"_test = [] {
      shopping_cart cart{};
      cart.cart_id = "cart-42";
      cart.user_id = "user-99";
      cart.items = {
         {"SKU-001", "Widget", 3, 9.99, std::nullopt},
         {"SKU-002", "Gadget", 1, 29.95, std::optional<double>{0.10}},
         {"SKU-003", "Doohickey", 2, 4.50, std::nullopt},
      };
      cart.subtotal = 68.86;
      cart.tax = 5.51;
      cart.total = 74.37;
      cart.coupon_code = std::string{"SAVE10"};

      std::string buf;
      expect(not glz::write_jsonb(cart, buf));
      shopping_cart out{};
      expect(not glz::read_jsonb(out, buf));
      expect(out == cart);
      expect(out.items[1].discount_rate.value() == 0.10);
   };

   "event log with variant payload"_test = [] {
      // A homogeneous vector of entries, each with a variant-typed value.
      std::vector<event_log_entry> log;
      {
         event_log_entry e{};
         e.timestamp_ms = 1713300000000LL;
         e.event_type = "login";
         e.source = "auth-svc";
         e.value = std::string{"ok"};
         e.attributes = {{"ip", "10.0.0.5"}};
         log.push_back(e);
      }
      {
         event_log_entry e{};
         e.timestamp_ms = 1713300001000LL;
         e.event_type = "latency";
         e.source = "api-svc";
         e.value = 42.7;
         e.attributes = {{"endpoint", "/users"}};
         log.push_back(e);
      }
      {
         event_log_entry e{};
         e.timestamp_ms = 1713300002000LL;
         e.event_type = "count";
         e.source = "worker";
         e.value = int64_t{1337};
         log.push_back(e);
      }
      {
         event_log_entry e{};
         e.timestamp_ms = 1713300003000LL;
         e.event_type = "healthy";
         e.source = "probe";
         e.value = true;
         log.push_back(e);
      }

      std::string buf;
      expect(not glz::write_jsonb(log, buf));
      std::vector<event_log_entry> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.size() == log.size());
      expect(std::get<std::string>(out[0].value) == "ok");
      expect(std::get<double>(out[1].value) == 42.7);
      expect(std::get<int64_t>(out[2].value) == 1337);
      expect(std::get<bool>(out[3].value) == true);
      expect(out[0].attributes.at("ip") == "10.0.0.5");
   };

   "scientific dataset with heavy numeric arrays"_test = [] {
      dataset d{};
      d.id = "run-2026-04-16-001";
      d.description = "voltage sweep";
      d.metadata = {{"operator", "K. Tesla"}, {"bench", "lab-3"}};

      series v{}, t{};
      v.name = "voltage";
      v.unit = "V";
      t.name = "current";
      t.unit = "A";
      for (int i = 0; i < 500; ++i) {
         v.values.push_back(0.01 * i);
         v.timestamps.push_back(1'000'000 + i * 1000);
         t.values.push_back(std::sin(0.01 * i));
         t.timestamps.push_back(1'000'000 + i * 1000);
      }
      d.signals = {std::move(v), std::move(t)};

      std::string buf;
      expect(not glz::write_jsonb(d, buf));
      dataset out{};
      expect(not glz::read_jsonb(out, buf));
      expect(out == d);
   };

   "round-trip stability: write-read-write produces identical bytes"_test = [] {
      // Byte-level stability matters when blobs are used as keys / hashed / signed.
      user_profile u{};
      u.id = 42;
      u.email = "stable@example.com";
      u.display_name = "Stability";
      u.home_address = address{"1 Main", "Anywhere", "US", std::nullopt};
      u.tags = {"alpha", "beta", "gamma"};
      u.preferences = {{"k1", "v1"}, {"k2", "v2"}};

      std::string first;
      expect(not glz::write_jsonb(u, first));

      user_profile parsed{};
      expect(not glz::read_jsonb(parsed, first));

      std::string second;
      expect(not glz::write_jsonb(parsed, second));

      expect(first == second);
   };

   "large map of profiles"_test = [] {
      // 200 keys exercises a u16-size-header object payload.
      std::map<std::string, user_profile> users;
      for (int i = 0; i < 200; ++i) {
         user_profile u{};
         u.id = static_cast<uint64_t>(i);
         u.email = "user" + std::to_string(i) + "@example.com";
         u.display_name = "User " + std::to_string(i);
         u.tags = {"t"};
         users.emplace("key_" + std::to_string(i), std::move(u));
      }

      std::string buf;
      expect(not glz::write_jsonb(users, buf));
      std::map<std::string, user_profile> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.size() == 200);
      expect(out["key_123"].email == "user123@example.com");
   };

   "nested optional optional"_test = [] {
      // std::optional<std::optional<int>> — unusual but should round-trip.
      std::optional<std::optional<int>> v = std::optional<int>{5};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      std::optional<std::optional<int>> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.has_value());
      expect(out->has_value());
      expect(**out == 5);
   };

   "vector of variant with mixed types"_test = [] {
      using V = std::variant<int, std::string, double, bool>;
      std::vector<V> v = {V{42}, V{std::string{"hello"}}, V{3.14}, V{true}, V{-7}};
      std::string buf;
      expect(not glz::write_jsonb(v, buf));
      std::vector<V> out;
      expect(not glz::read_jsonb(out, buf));
      expect(out.size() == v.size());
      expect(std::get<int>(out[0]) == 42);
      expect(std::get<std::string>(out[1]) == "hello");
      expect(std::get<double>(out[2]) == 3.14);
      expect(std::get<bool>(out[3]) == true);
      expect(std::get<int>(out[4]) == -7);
   };
};

#if __cpp_exceptions
suite exception_api_tests = [] {
   "ex::write_jsonb and ex::read_jsonb round-trip"_test = [] {
      auto buf = glz::ex::write_jsonb(std::vector<int>{1, 2, 3});
      auto out = glz::ex::read_jsonb<std::vector<int>>(buf);
      expect(out == std::vector<int>{1, 2, 3});
   };

   "ex::read_jsonb throws on malformed input"_test = [] {
      std::string buf;
      buf.push_back(static_cast<char>(0x00 | 13u)); // reserved type
      int out = 0;
      bool threw = false;
      try {
         glz::ex::read_jsonb(out, buf);
      }
      catch (const std::runtime_error&) {
         threw = true;
      }
      expect(threw);
   };

   "ex::jsonb_to_json"_test = [] {
      auto buf = glz::ex::write_jsonb(std::map<std::string, int>{{"a", 1}, {"b", 2}});
      const auto json = glz::ex::jsonb_to_json(buf);
      expect(json == R"({"a":1,"b":2})");
   };
};
#endif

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
      expect(bool(glz::write_jsonb(v_t{unlabeled{7}}, buffer)));
      buffer.clear();
      expect(not glz::write_jsonb(v_t{labeled{3}}, buffer)); // the labeled alternative is unaffected
   };
};

// Adjacent tagging in JSONB has the same shape and read rules as JSON, so one glz::meta serves both.
namespace jsonb_adjacent
{
   struct circle
   {
      double radius{};
      bool operator==(const circle&) const = default;
   };
   struct rectangle
   {
      double w{};
      double h{};
      bool operator==(const rectangle&) const = default;
   };

   // Every JSONB category, which internal tagging and deduction cannot both represent.
   using mixed = std::variant<circle, std::vector<double>, std::map<std::string, int>, int, double, std::string, bool,
                              std::monostate>;
   // Share a category, so only the discriminator can tell them apart.
   using same_shape = std::variant<std::vector<double>, std::deque<double>>;
   using same_keys = std::variant<circle, rectangle>;
   using integral_ids = std::variant<circle, int>;
   // An adjacent variant holding another, so its reader recurses.
   using nested = std::variant<same_shape, int>;

   // Key orders and extra keys the writer never produces, spelled as reflected structs.
   struct content_first
   {
      std::vector<double> value{};
      std::string type{};
   };
   struct with_extra
   {
      std::string type{};
      std::vector<double> value{};
      int extra{};
   };
   struct tag_only
   {
      std::string type{};
   };
   struct content_only
   {
      std::vector<double> value{};
   };
   struct wrong_id
   {
      std::string type{"nope"};
      std::vector<double> value{};
   };

   // Fills in the object header around a hand-built body, for what no struct can spell.
   inline std::string object_of(const std::string& body)
   {
      std::string out(9, '\0');
      glz::jsonb::patch_header_9(out, 0, glz::jsonb::type::object, body.size());
      return out + body;
   }

   inline std::string encoded(const auto& v)
   {
      std::string out{};
      expect(not glz::write_jsonb(v, out));
      return out;
   }

   template <class V>
   void round_trip(const V& in, std::string_view expected_json)
   {
      const auto blob = encoded(in);
      expect(glz::jsonb::get_type(static_cast<uint8_t>(blob[0])) == glz::jsonb::type::object);

      // The wire shape is JSON's, member for member.
      auto json = glz::write_json(in);
      expect(json.has_value());
      expect(*json == expected_json) << *json;
      std::string transcoded{};
      expect(not glz::jsonb_to_json(blob, transcoded));
      expect(transcoded == expected_json) << transcoded;

      V out{};
      expect(not glz::read_jsonb(out, blob));
      expect(out == in);
   }
}

template <>
struct glz::meta<jsonb_adjacent::mixed>
{
   static constexpr std::string_view tag = "type";
   static constexpr std::string_view content = "value";
   static constexpr auto ids = std::array{"circle", "vec", "map", "int", "dbl", "str", "bool", "none"};
};

template <>
struct glz::meta<jsonb_adjacent::same_shape>
{
   static constexpr std::string_view tag = "type";
   static constexpr std::string_view content = "value";
   static constexpr auto ids = std::array{"vec", "deq"};
};

template <>
struct glz::meta<jsonb_adjacent::same_keys>
{
   static constexpr std::string_view tag = "type";
   static constexpr std::string_view content = "value";
   static constexpr auto ids = std::array{"c", "r"};
};

template <>
struct glz::meta<jsonb_adjacent::integral_ids>
{
   static constexpr std::string_view tag = "t";
   static constexpr std::string_view content = "c";
   static constexpr auto ids = std::array{10, 20};
};

template <>
struct glz::meta<jsonb_adjacent::nested>
{
   static constexpr std::string_view tag = "outer";
   static constexpr std::string_view content = "inner";
   static constexpr auto ids = std::array{"shape", "num"};
};

namespace jsonb_adjacent
{
   using smart = std::variant<std::unique_ptr<circle>, std::shared_ptr<rectangle>>;

   // Fewer ids than alternatives: the first unlabeled alternative is the default for an unknown id.
   struct unlabeled_default
   {
      int code{};
      bool operator==(const unlabeled_default&) const = default;
   };
   using short_ids = std::variant<circle, unlabeled_default>;
}

template <>
struct glz::meta<jsonb_adjacent::smart>
{
   static constexpr std::string_view tag = "type";
   static constexpr std::string_view content = "value";
   static constexpr auto ids = std::array{"c", "r"};
};

template <>
struct glz::meta<jsonb_adjacent::short_ids>
{
   static constexpr std::string_view tag = "t";
   static constexpr std::string_view content = "c";
   static constexpr std::array<std::string_view, 1> ids{"known"};
};

suite jsonb_adjacent_tagging = [] {
   using namespace jsonb_adjacent;

   "every alternative takes the same shape"_test = [] {
      round_trip(mixed{circle{5}}, R"({"type":"circle","value":{"radius":5}})");
      round_trip(mixed{std::vector<double>{1, 2}}, R"({"type":"vec","value":[1,2]})");
      round_trip(mixed{std::map<std::string, int>{{"k", 1}}}, R"({"type":"map","value":{"k":1}})");
      round_trip(mixed{42}, R"({"type":"int","value":42})");
      round_trip(mixed{2.5}, R"({"type":"dbl","value":2.5})");
      round_trip(mixed{std::string{"hi"}}, R"({"type":"str","value":"hi"})");
      round_trip(mixed{true}, R"({"type":"bool","value":true})");
      round_trip(mixed{std::monostate{}}, R"({"type":"none","value":null})");
   };

   "alternatives sharing a shape are told apart"_test = [] {
      round_trip(same_shape{std::deque<double>{1, 2}}, R"({"type":"deq","value":[1,2]})");
      round_trip(same_shape{std::vector<double>{3}}, R"({"type":"vec","value":[3]})");
      round_trip(same_keys{rectangle{1, 2}}, R"({"type":"r","value":{"w":1,"h":2}})");
   };

   "integral ids round trip"_test = [] {
      round_trip(integral_ids{circle{1}}, R"({"t":10,"c":{"radius":1}})");
      round_trip(integral_ids{7}, R"({"t":20,"c":7})");
   };

   "adjacent variants nest"_test = [] {
      round_trip(nested{same_shape{std::deque<double>{1}}}, R"({"outer":"shape","inner":{"type":"deq","value":[1]}})");
   };

   "smart pointer alternatives behave as a bare smart pointer does"_test = [] {
      const auto blob = encoded(smart{std::make_shared<rectangle>(rectangle{1, 2})});

      // JSONB reads into an existing pointee and does not allocate one, with or without a variant.
      smart empty{};
      expect(glz::read_jsonb(empty, blob) == glz::error_code::invalid_nullable_read);
      expect(empty.index() == 1u);

      smart out{std::make_shared<rectangle>()};
      expect(not glz::read_jsonb(out, blob));
      expect(*std::get<1>(out) == rectangle{1, 2});
   };

   "either key order reads"_test = [] {
      same_shape out{};
      expect(not glz::read_jsonb(out, encoded(content_first{{1.5, 2.5}, "deq"})));
      expect(out == same_shape{std::deque<double>{1.5, 2.5}});
   };

   "the content is read wherever it sits and the whole object is consumed"_test = [] {
      // Followed by another element in an array: stopping at the content's end would misread it.
      std::vector<same_shape> out{};
      const auto a = encoded(std::vector<content_first>{{{1.0}, "deq"}, {{2.0}, "vec"}});
      expect(not glz::read_jsonb(out, a));
      expect(out.size() == 2u);
      expect(out[0] == same_shape{std::deque<double>{1.0}});
      expect(out[1] == same_shape{std::vector<double>{2.0}});
   };

   "an unknown key is rejected unless tolerated"_test = [] {
      const auto blob = encoded(with_extra{"deq", {1.0}, 3});
      same_shape strict{std::vector<double>{9}};
      expect(glz::read_jsonb(strict, blob) == glz::error_code::unknown_key);
      expect(strict == same_shape{std::vector<double>{9}}); // rejected before the destination is disturbed

      same_shape lax{};
      expect(not glz::read<glz::opts{.format = glz::JSONB, .error_on_unknown_keys = false}>(lax, blob));
      expect(lax == same_shape{std::deque<double>{1.0}});
   };

   "a repeated key is rejected unless tolerated, and then the first counts"_test = [] {
      const auto repeated_content =
         object_of(encoded(std::string{"type"}) + encoded(std::string{"deq"}) + encoded(std::string{"value"}) +
                   encoded(std::vector<double>{1}) + encoded(std::string{"value"}) + encoded(std::vector<double>{2}));
      const auto repeated_tag =
         object_of(encoded(std::string{"type"}) + encoded(std::string{"deq"}) + encoded(std::string{"type"}) +
                   encoded(std::string{"vec"}) + encoded(std::string{"value"}) + encoded(std::vector<double>{1}));
      for (const auto& blob : {repeated_content, repeated_tag}) {
         same_shape strict{};
         expect(glz::read_jsonb(strict, blob) == glz::error_code::unknown_key);

         same_shape lax{};
         expect(not glz::read<glz::opts{.format = glz::JSONB, .error_on_unknown_keys = false}>(lax, blob));
         expect(lax == same_shape{std::deque<double>{1}});
      }
   };

   "a missing key is reported without disturbing the destination"_test = [] {
      {
         same_shape out{std::vector<double>{9}};
         glz::context ctx{};
         expect(glz::read<glz::opts{.format = glz::JSONB}>(out, encoded(tag_only{"deq"}), ctx) ==
                glz::error_code::missing_key);
         expect(ctx.custom_error_message == "value");
         expect(out == same_shape{std::vector<double>{9}});
      }
      {
         same_shape out{std::vector<double>{9}};
         expect(glz::read_jsonb(out, encoded(content_only{{1.0}})) == glz::error_code::missing_key);
         expect(out == same_shape{std::vector<double>{9}});
      }
   };

   "an id naming no alternative is an error"_test = [] {
      same_shape out{std::vector<double>{9}};
      expect(glz::read_jsonb(out, encoded(wrong_id{})) == glz::error_code::no_matching_variant_type);
      expect(out == same_shape{std::vector<double>{9}});
   };

   "an unknown id selects the unlabeled default"_test = [] {
      const auto blob = object_of(encoded(std::string{"t"}) + encoded(std::string{"future"}) +
                                  encoded(std::string{"c"}) + encoded(unlabeled_default{3}));
      short_ids out{};
      expect(not glz::read_jsonb(out, blob));
      expect(out == short_ids{unlabeled_default{3}});

      // The default has no id to write.
      std::string buffer{};
      expect(glz::write_jsonb(short_ids{unlabeled_default{3}}, buffer) == glz::error_code::no_matching_variant_type);
   };

   "an escaped key reads as the key it spells"_test = [] {
      std::string key(1, char((9 << 4) | glz::jsonb::type::textj));
      key += R"(ty\u0070e)"; // 9 bytes, spelling "type"
      same_shape out{};
      expect(not glz::read_jsonb(out, object_of(key + encoded(std::string{"deq"}) + encoded(std::string{"value"}) +
                                                encoded(std::vector<double>{1}))));
      expect(out == same_shape{std::deque<double>{1}});
   };

   "malformed objects are rejected"_test = [] {
      same_shape out{};
      expect(glz::read_jsonb(out, encoded(std::vector<double>{1})) == glz::error_code::syntax_error);
      expect(bool(glz::read_jsonb(out, encoded(std::string{"type"}))));

      // A key with no value.
      expect(bool(glz::read_jsonb(out, object_of(encoded(std::string{"type"})))));
      // A non-string discriminator where the ids are strings.
      expect(bool(glz::read_jsonb(out, object_of(encoded(std::string{"type"}) + encoded(1) +
                                                 encoded(std::string{"value"}) + encoded(std::vector<double>{1})))));
      // A value whose declared size runs past the object holding it.
      const auto good = encoded(same_shape{std::vector<double>{1, 2, 3}});
      expect(bool(glz::read_jsonb(out, std::string_view{good}.substr(0, good.size() - 1))));
      auto cut = object_of(encoded(std::string{"type"}) + encoded(std::string{"vec"}) + encoded(std::string{"value"}) +
                           encoded(std::vector<double>{1, 2, 3}));
      cut.resize(cut.size() - 1);
      glz::jsonb::patch_header_9(cut, 0, glz::jsonb::type::object, cut.size() - 9);
      expect(bool(glz::read_jsonb(out, cut)));
   };

   "a truncated value at every length is an error, never a crash"_test = [] {
      const auto blob = encoded(mixed{circle{5}});
      for (size_t n = 0; n < blob.size(); ++n) {
         mixed out{};
         expect(bool(glz::read_jsonb(out, std::string_view{blob}.substr(0, n)))) << n;
      }
   };

   "reading many adjacent variants does not leak depth"_test = [] {
      std::vector<same_shape> in(glz::max_recursive_depth_limit + 16, same_shape{std::deque<double>{1}});
      std::vector<same_shape> out{};
      expect(not glz::read_jsonb(out, encoded(in)));
      expect(out == in);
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

suite jsonb_self_constraint_tests = [] {
   "self_constraint rejects an object that violates it"_test = [] {
      const self_constrained_login weak{"eve", "short", "other"};
      std::string buffer{};
      expect(not glz::write_jsonb(weak, buffer));
      self_constrained_login out{};
      const auto ec = glz::read_jsonb(out, buffer);
      expect(ec == glz::error_code::constraint_violated);
      expect(ec.custom_error_message == "Passwords must match and be 12+ characters");
   };

   "self_constraint is checked on a nested object"_test = [] {
      const self_constrained_signup weak{7, {"eve", "short", "other"}};
      std::string buffer{};
      expect(not glz::write_jsonb(weak, buffer));
      self_constrained_signup out{};
      expect(glz::read_jsonb(out, buffer) == glz::error_code::constraint_violated);
   };

   "self_constraint accepts an object that satisfies it"_test = [] {
      const self_constrained_signup ok{7, {"alice", "correct horse battery", "correct horse battery"}};
      std::string buffer{};
      expect(not glz::write_jsonb(ok, buffer));
      self_constrained_signup out{};
      expect(not glz::read_jsonb(out, buffer));
      expect(out.id == 7);
      expect(out.login.password == ok.login.password);
   };
};

// A JSONB object read into a std::string_view-keyed map stored the key as a view. A literal
// key (TEXT/TEXTRAW) views the input buffer and is fine, but an escaped key (TEXTJ/TEXT5) is
// decoded into a per-object scratch string that the next key's decode reallocates, so the stored
// view dangled: reading a second escaped key freed the first key's bytes while the map still
// compared against them (heap use-after-free under ASan). The string value reader already refuses
// escaped text into a view; the map key reader must do the same.
suite view_key_escape_guard = [] {
   auto put_hdr = [](std::string& blob, uint8_t type, uint64_t size) {
      if (size <= 11) {
         blob.push_back(static_cast<char>((size << 4) | type));
      }
      else if (size <= 0xFF) {
         blob.push_back(static_cast<char>((0xCu << 4) | type));
         blob.push_back(static_cast<char>(size));
      }
      else {
         blob.push_back(static_cast<char>((0xDu << 4) | type));
         blob.push_back(static_cast<char>((size >> 8) & 0xFF));
         blob.push_back(static_cast<char>(size & 0xFF));
      }
   };

   "escaped key rejected for a string_view-keyed map"_test = [&] {
      // OBJECT { TEXTJ("A"*32): INT 1, TEXTJ("B"*200): INT 2 }. The second key forces the
      // scratch buffer to reallocate, freeing the first key's bytes.
      std::string body;
      put_hdr(body, 8, 32);
      body.append(32, 'A');
      put_hdr(body, 3, 1);
      body.push_back('1');
      put_hdr(body, 8, 200);
      body.append(200, 'B');
      put_hdr(body, 3, 1);
      body.push_back('2');
      std::string blob;
      put_hdr(blob, 12, body.size());
      blob += body;

      std::map<std::string_view, int> m;
      expect(bool(glz::read_jsonb(m, blob))); // rejected, not a use-after-free
      expect(m.empty());

      // The same blob into an owning-key map still decodes both escaped keys.
      std::map<std::string, int> owning;
      expect(not glz::read_jsonb(owning, blob));
      expect(owning.size() == 2);
      expect(owning.at(std::string(32, 'A')) == 1);
      expect(owning.at(std::string(200, 'B')) == 2);
   };

   "literal key still allowed for a string_view-keyed map"_test = [&] {
      // OBJECT { TEXT("aa"): INT 1, TEXT("bb"): INT 2 } -- literal keys view the input buffer.
      std::string body;
      put_hdr(body, 7, 2);
      body += "aa";
      put_hdr(body, 3, 1);
      body.push_back('1');
      put_hdr(body, 7, 2);
      body += "bb";
      put_hdr(body, 3, 1);
      body.push_back('2');
      std::string blob;
      put_hdr(blob, 12, body.size());
      blob += body;

      std::map<std::string_view, int> m;
      expect(not glz::read_jsonb(m, blob));
      expect(m.size() == 2);
      expect(m.at("aa") == 1);
      expect(m.at("bb") == 2);
   };
};

namespace jsonb_pair_ranges
{
   using entry = std::pair<std::string, int>;
   using nullable_entry = std::pair<std::string, std::optional<int>>;
   using entries = std::vector<entry>;

   struct separate_pairs_opts : glz::opts
   {
      bool concatenate = false;
   };

   constexpr separate_pairs_opts separate{{.format = glz::JSONB}};

   struct point
   {
      int x{};
      bool operator==(const point&) const = default;
   };

   struct size
   {
      int w{};
      bool operator==(const size&) const = default;
   };

   // The tag picks among the structs, and a range of pairs is written without one
   using tagged = std::variant<point, size, entries>;
}

template <>
struct glz::meta<jsonb_pair_ranges::tagged>
{
   static constexpr std::string_view tag = "kind";
   static constexpr auto ids = std::array{"point", "size", "entries"};
};

// As in JSON, a range of pairs is one object unless `concatenate` is off
suite jsonb_pair_range_tests = [] {
   using namespace jsonb_pair_ranges;

   const auto json = [](const auto& blob) { return glz::jsonb_to_json(blob).value(); };

   "a range of pairs is one object"_test = [&] {
      const entries original{{"b", 1}, {"a", 2}, {"b", 3}};
      std::string blob;
      expect(not glz::write_jsonb(original, blob));
      expect(json(blob) == R"({"b":1,"a":2,"b":3})");

      // The order and the repeated key are kept, and what was there before is not
      entries decoded{{"old", 9}, {"old", 9}, {"old", 9}, {"old", 9}};
      expect(not glz::read_jsonb(decoded, blob));
      expect(decoded == original);

      expect(not glz::write_jsonb(entries{}, blob));
      expect(json(blob) == "{}");
      expect(not glz::read_jsonb(decoded, blob));
      expect(decoded.empty());
   };

   "every kind of range of pairs round trips"_test = [&] {
      const auto round_trip = [&]<class T>(const T& original) {
         std::string blob;
         expect(not glz::write_jsonb(original, blob));
         expect(json(blob) == R"({"a":1,"b":2})");
         T decoded{};
         expect(not glz::read_jsonb(decoded, blob));
         expect(decoded == original);

         // The list of one-entry objects that earlier versions wrote still reads
         expect(not glz::write<separate>(original, blob));
         expect(json(blob) == R"([{"a":1},{"b":2}])");
         decoded = T{};
         expect(not glz::read_jsonb(decoded, blob));
         expect(decoded == original);
      };
      round_trip(entries{{"a", 1}, {"b", 2}});
      round_trip(std::deque<entry>{{"a", 1}, {"b", 2}});
      round_trip(std::list<entry>{{"a", 1}, {"b", 2}});
      round_trip(std::set<entry>{{"a", 1}, {"b", 2}});
      round_trip(std::array<entry, 2>{{{"a", 1}, {"b", 2}}});
      round_trip(glz::inplace_vector<entry, 2>{{"a", 1}, {"b", 2}});
   };

   "nested ranges of pairs"_test = [&] {
      const std::vector<std::pair<std::string, entries>> original{{"y", {{"b", 1}, {"a", 2}}}, {"x", {}}};
      std::string blob;
      expect(not glz::write_jsonb(original, blob));
      expect(json(blob) == R"({"y":{"b":1,"a":2},"x":{}})");
      auto decoded = original;
      decoded.clear();
      expect(not glz::read_jsonb(decoded, blob));
      expect(decoded == original);

      expect(not glz::write<separate>(original, blob));
      expect(json(blob) == R"([{"y":[{"b":1},{"a":2}]},{"x":[]}])");
      decoded.clear();
      expect(not glz::read_jsonb(decoded, blob));
      expect(decoded == original);
   };

   "ranges of pairs with a fixed size or capacity"_test = [&] {
      std::string blob;
      expect(not glz::write_jsonb(entries{{"a", 1}, {"b", 2}}, blob));

      std::array<entry, 3> larger{};
      larger.fill({"old", 9});
      expect(not glz::read_jsonb(larger, blob));
      expect(larger == std::array<entry, 3>{{{"a", 1}, {"b", 2}, {}}});

      std::string list;
      expect(not glz::write<separate>(entries{{"a", 1}, {"b", 2}}, list));
      for (const auto& input : {blob, list}) {
         std::array<entry, 1> smaller{};
         expect(glz::read_jsonb(smaller, input) == glz::error_code::exceeded_static_array_size);
         glz::inplace_vector<entry, 1> bounded{};
         expect(glz::read_jsonb(bounded, input) == glz::error_code::exceeded_static_array_size);
      }
   };

   "ranges of pairs without concatenate"_test = [&] {
      const entries original{{"a", 1}, {"b", 2}};
      std::string blob;
      expect(not glz::write<separate>(original, blob));
      entries decoded;
      expect(not glz::read<separate>(decoded, blob));
      expect(decoded == original);

      expect(not glz::write_jsonb(original, blob));
      expect(glz::read<separate>(decoded, blob) == glz::error_code::syntax_error);
   };

   "pairs with null values are skipped like null members"_test = [&] {
      const std::vector<nullable_entry> original{{"a", 1}, {"b", std::nullopt}};
      std::string blob;
      expect(not glz::write_jsonb(original, blob));
      expect(json(blob) == R"({"a":1})");

      expect(not glz::write_jsonb(original[1], blob));
      expect(json(blob) == "{}");
      nullable_entry pair{"unchanged", 7};
      expect(not glz::read_jsonb(pair, blob));
      expect(pair == nullable_entry{"unchanged", 7});
      constexpr glz::opts all_keys{.format = glz::JSONB, .error_on_missing_keys = true};
      expect(glz::read<all_keys>(pair, blob) == glz::error_code::missing_key);

      expect(not glz::write<separate>(original, blob));
      expect(json(blob) == R"([{"a":1},{}])");

      constexpr glz::opts keep_nulls{.format = glz::JSONB, .skip_null_members = false};
      expect(not glz::write<keep_nulls>(original, blob));
      expect(json(blob) == R"({"a":1,"b":null})");
      std::vector<nullable_entry> decoded;
      expect(not glz::read_jsonb(decoded, blob));
      expect(decoded == original);
   };

   "a range of pairs takes one level of nesting, as a map does"_test = [] {
      for (const size_t depth :
           {glz::max_recursive_depth_limit - 1, glz::max_recursive_depth_limit, glz::max_recursive_depth_limit + 1}) {
         // Each level is an object of 4 byte size holding the key "a" and the next level
         std::string nested{
            "\x13"
            "1"};
         for (size_t i = 0; i < depth; ++i) {
            const auto n = uint32_t(nested.size() + 2);
            std::string level{char(0xEC)};
            for (int shift = 24; shift >= 0; shift -= 8) {
               level += char((n >> shift) & 0xFF);
            }
            nested = level +
                     "\x17"
                     "a" +
                     nested;
         }
         std::map<std::string, glz::generic> map;
         std::vector<std::pair<std::string, glz::generic>> range;
         const auto ec = glz::read_jsonb(range, nested);
         expect(ec == glz::read_jsonb(map, nested).ec) << depth;
      }
   };

   "truncated and malformed ranges of pairs"_test = [] {
      std::string whole;
      expect(not glz::write_jsonb(entries{{"a", 1}, {"b", 100}}, whole));
      entries decoded;
      for (size_t n = 0; n < whole.size(); ++n) {
         // Sized to its contents, so that reading past the end is caught by the sanitizer
         const std::vector<char> truncated(whole.begin(), whole.begin() + n);
         expect(bool(glz::read_jsonb(decoded, truncated))) << n;
      }

      // A key without a value, and a value that runs past the end of its object
      expect(bool(glz::read_jsonb(decoded, std::string{"\x2C\x17"
                                                       "a"})));
      expect(bool(glz::read_jsonb(decoded, std::string{"\x3C\x17"
                                                       "a\x13"
                                                       "1"})));
      // A key that is not text
      expect(bool(glz::read_jsonb(decoded, std::string{"\x4C\x13"
                                                       "1\x13"
                                                       "1"})));
   };

   "a range of pairs in a variant"_test = [] {
      const auto round_trip = []<class V>(const V& original) {
         std::string blob;
         expect(not glz::write_jsonb(original, blob));
         V decoded;
         expect(not glz::read_jsonb(decoded, blob));
         expect(decoded == original);
      };
      using untagged = std::variant<int, std::vector<std::string>, entries>;
      round_trip(untagged{5});
      round_trip(untagged{std::vector<std::string>{}});
      round_trip(untagged{entries{{"a", 1}, {"b", 2}}});
      round_trip(untagged{entries{}});
      round_trip(tagged{point{3}});
      round_trip(tagged{size{4}});
      round_trip(tagged{entries{{"a", 1}, {"b", 2}}});
      round_trip(tagged{entries{}});

      // The list form is read by the range of pairs if no other alternative is an array
      std::string blob;
      expect(not glz::write<separate>(entries{{"a", 1}}, blob));
      std::variant<int, entries> decoded;
      expect(not glz::read_jsonb(decoded, blob));
      expect(decoded == std::variant<int, entries>{entries{{"a", 1}}});

      // Without concatenate it is an array, so it can be told apart from a map
      using with_map = std::variant<std::map<std::string, int>, entries>;
      for (const with_map& original : {with_map{std::map<std::string, int>{{"a", 1}}}, with_map{entries{{"a", 1}}}}) {
         expect(not glz::write<separate>(original, blob));
         with_map result;
         expect(not glz::read<separate>(result, blob));
         expect(result == original);
      }
   };

   "sets and bounded containers of other elements"_test = [] {
      std::string blob;
      expect(not glz::write_jsonb(std::set<int>{1, 2, 3}, blob));
      std::set<int> set{9};
      expect(not glz::read_jsonb(set, blob));
      expect(set == std::set<int>{1, 2, 3});
      glz::inplace_vector<int, 2> bounded{};
      expect(glz::read_jsonb(bounded, blob) == glz::error_code::exceeded_static_array_size);
   };
};

int main() { return 0; }
