// Glaze Library
// For the license information refer to glaze.hpp

// Every writer has to stop at the end of a buffer it cannot grow, whatever the capacity. Each value here is
// written at every capacity from zero to well past its length, with guard bytes behind the buffer: a write
// either produces the whole document or reports buffer_overflow, and never touches the guard.

#include <algorithm>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "glaze/beve/write.hpp"
#include "glaze/file/raw_or_file.hpp"
#include "glaze/json/flatten_map.hpp"
#include "glaze/json/float_format.hpp"
#include "glaze/json/lazy.hpp"
#include "glaze/json/ndjson.hpp"
#include "glaze/record/recorder.hpp"
#include "ut/ut.hpp"

using namespace ut;

struct circle_t
{
   int radius{3};
};

struct label_t
{
   std::optional<std::string> text{};
};

struct origin_t
{};

using tagged_t = std::variant<circle_t, label_t, origin_t, std::monostate>;

template <>
struct glz::meta<tagged_t>
{
   static constexpr std::string_view tag = "type";
   static constexpr auto ids = std::array{"circle", "label", "origin", "none"};
};

struct count_t
{
   int count{7};
};

using adjacent_t = std::variant<count_t, std::vector<int>, std::string>;

template <>
struct glz::meta<adjacent_t>
{
   static constexpr std::string_view tag = "type";
   static constexpr std::string_view content = "data";
   static constexpr auto ids = std::array{1, 2, 3};
};

struct holder_t
{
   std::vector<int> list{};
   std::optional<std::string> text{};
   std::map<std::string, std::vector<int>> table{};
   count_t inner{};
};

struct extra_t
{
   int known{1};
   std::map<std::string, int> unknown{{"x", 1}, {"y", 2}};
};

template <>
struct glz::meta<extra_t>
{
   using T = extra_t;
   static constexpr auto value = object("known", &T::known);
   static constexpr auto unknown_write{&T::unknown};
};

struct wrapped_t
{
   std::vector<std::pair<int, int>> flat{{1, 2}, {3, 4}};
   double rounded{1.23456};
};

template <>
struct glz::meta<wrapped_t>
{
   using T = wrapped_t;
   static constexpr auto value = object("flat", flatten_map<&T::flat>, "rounded", float_format<&T::rounded, "{:.2f}">);
};

struct functions_t
{
   void (*pointer)(int) = nullptr;
};

struct function_pointer_opts : glz::opts
{
   bool write_function_pointers = true;
};

struct quoted_num_opts : glz::opts
{
   bool quoted_num = true;
};

struct skip_nothing_opts : glz::opts
{
   bool skip_null_members = false;
};

inline constexpr auto holder_keys = glz::json_ptrs("/list", "/table", "/inner/count");
inline constexpr auto map_keys = glz::json_ptrs("/a");

inline constexpr glz::opts compact{};
inline constexpr glz::opts pretty{.prettify = true};

// `write` serializes into whichever buffer it is given. Returns the document.
template <class Write>
std::string check_capacities(std::string_view name, Write&& write)
{
   std::string document{};
   expect(not write(document)) << name;

   constexpr char guard = '\x7f';
   constexpr size_t guard_size = 64;
   // The writers may ask for more room than they use, but never for more than this
   constexpr size_t slack = 2 * glz::write_padding_bytes;

   size_t changed_guard = 0;
   size_t bad_count = 0;
   size_t wrong_error = 0;
   size_t wrong_document = 0;
   bool fits = false;
   std::string storage{};
   for (size_t capacity = 0; capacity <= document.size() + slack; ++capacity) {
      storage.assign(capacity + guard_size, guard);
      std::span<char> buffer(storage.data(), capacity);
      const auto result = write(buffer);

      changed_guard += not std::all_of(storage.begin() + capacity, storage.end(), [](char c) { return c == guard; });
      bad_count += result.count > capacity;
      fits = not result;
      if (result) {
         wrong_error += result.ec != glz::error_code::buffer_overflow;
      }
      else {
         wrong_document += std::string_view(storage).substr(0, result.count) != document;
      }
   }
   expect(changed_guard == 0u) << name << " wrote past the end at " << changed_guard << " capacities";
   expect(bad_count == 0u) << name << " reported more bytes than the buffer holds at " << bad_count << " capacities";
   expect(wrong_error == 0u) << name << " reported another error at " << wrong_error << " capacities";
   expect(wrong_document == 0u) << name << " succeeded with a wrong document at " << wrong_document << " capacities";
   expect(fits) << name << " did not fit in a buffer with room to spare";
   return document;
}

template <auto Opts, class T>
std::string check_value(std::string_view name, T&& value)
{
   return check_capacities(name, [&](auto& buffer) { return glz::write<Opts>(value, buffer); });
}

// A buffer of exactly the document's length has to be enough
template <auto Opts, class T>
void check_exact_fit(std::string_view expected, T&& value)
{
   expect(check_value<Opts>(expected, value) == expected);
   std::string storage(expected.size(), '\0');
   std::span<char> buffer(storage);
   expect(not glz::write<Opts>(value, buffer)) << expected;
   expect(storage == expected);
}

suite bounded_json_values = [] {
   "empty containers and null fit exactly"_test = [] {
      check_exact_fit<compact>("[]", std::vector<int>{});
      check_exact_fit<compact>("{}", std::map<std::string, int>{});
      check_exact_fit<compact>("null", std::optional<int>{});
      check_exact_fit<compact>("null", std::optional<std::string>{});
      check_exact_fit<compact>("{}", std::pair<std::string, std::optional<int>>{"key", std::nullopt});
      check_exact_fit<compact>("{}", glz::expected<void, std::string>{});
      check_exact_fit<compact>("{}", glz::obj{});
      check_exact_fit<compact>("null", glz::lazy_json_view<compact>{});
      check_exact_fit<compact>(R"({"type":"none"})", tagged_t{std::monostate{}});
      check_exact_fit<pretty>("{\n   \"type\": \"none\"\n}", tagged_t{std::monostate{}});
   };

   "empty containers and null inside larger documents"_test = [] {
      // Longer than write_padding_bytes, so elements past the first are not covered by the room reserved
      // when the array was opened
      constexpr size_t n = 100;
      check_value<compact>("empty vectors", std::vector<std::vector<int>>(n));
      check_value<compact>("empty maps", std::vector<std::map<std::string, int>>(n));
      check_value<compact>("null strings", std::vector<std::optional<std::string>>(n));
      check_value<compact>("tuple", std::tuple<std::vector<int>, std::optional<std::string>, std::map<int, int>>{});
      check_value<compact>("holders", std::vector<holder_t>(8));
      check_value<skip_nothing_opts{}>("holders with nulls", std::vector<holder_t>(8));
      check_value<pretty>("pretty holders", std::vector<holder_t>(8));
   };

   "maps and pairs"_test = [] {
      const std::map<std::string, std::vector<int>> map{{"a", {}}, {"b", {1, 2}}};
      check_value<compact>("map", map);
      check_value<pretty>("pretty map", map);
      const std::pair<std::string, int> pair{"key", 1};
      check_value<compact>("pair", pair);
      check_value<pretty>("pretty pair", pair);
   };

   "variants"_test = [] {
      const std::vector<tagged_t> tagged{circle_t{}, label_t{}, label_t{"text"}, origin_t{}, std::monostate{}};
      for (auto& value : tagged) {
         check_value<compact>("tagged", value);
         check_value<pretty>("pretty tagged", value);
      }
      std::vector<tagged_t> many{};
      for (size_t i = 0; i < 6; ++i) {
         many.insert(many.end(), tagged.begin(), tagged.end());
      }
      check_value<compact>("tagged array", many);

      for (auto& value : {adjacent_t{count_t{}}, adjacent_t{std::vector<int>{}}, adjacent_t{"text"}}) {
         check_value<compact>("adjacent", value);
         check_value<pretty>("pretty adjacent", value);
      }

      tagged_t circle{circle_t{}};
      const glz::array_variant_wrapper<tagged_t> wrapper{circle};
      const std::string document = check_value<compact>("array variant", wrapper);
      expect(document == R"(["circle",{"radius":3}])") << document;
      check_value<pretty>("pretty array variant", wrapper);
   };

   "obj, merge and unknown members"_test = [] {
      const auto obj = glz::obj{"a", 1, "b", std::vector<int>{}, "c", "text"};
      check_value<compact>("obj", obj);
      check_value<pretty>("pretty obj", obj);
      const std::map<std::string, int> map{{"x", 1}};
      const std::map<std::string, int> empty{};
      check_value<compact>("merge", glz::merge{obj, map});
      check_value<pretty>("pretty merge", glz::merge{obj, map});
      check_value<compact>("empty merge", glz::merge{empty, empty});
      check_value<compact>("unknown members", extra_t{});
      check_value<pretty>("pretty unknown members", extra_t{});
   };

   "wrappers"_test = [] {
      wrapped_t wrapped{};
      check_value<compact>("wrapped", wrapped);
      check_value<pretty>("pretty wrapped", wrapped);
      check_value<quoted_num_opts{}>("quoted wrapped", wrapped);
      check_value<function_pointer_opts{}>("function pointer", functions_t{});
   };
};

// glz::raw_or_file is deprecated; it is covered until it is removed.
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)
#endif

suite bounded_raw_or_file = [] {
   "raw_or_file"_test = [] {
      glz::raw_or_file value{};
      value.str = '"' + std::string(2 * glz::write_padding_bytes, 'x') + '"';
      check_value<compact>("raw_or_file", value);
   };
};

#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

suite bounded_partial_writes = [] {
   "compile time partial"_test = [] {
      const holder_t value{};
      check_capacities("partial", [&](auto& buffer) { return glz::write<holder_keys, compact>(value, buffer); });
      check_capacities("pretty partial", [&](auto& buffer) { return glz::write<holder_keys, pretty>(value, buffer); });

      const std::map<std::string, int> map{{"a", 1}};
      check_capacities("beve partial",
                       [&](auto& buffer) { return glz::write<map_keys, glz::opts{.format = glz::BEVE}>(map, buffer); });
   };

   "runtime partial and exclude"_test = [] {
      const holder_t value{};
      for (auto& keys : {std::vector<std::string>{}, std::vector<std::string>{"list", "text", "inner"}}) {
         check_capacities("partial", [&](auto& buffer) { return glz::write_json_partial(value, keys, buffer); });
         check_capacities("pretty partial",
                          [&](auto& buffer) { return glz::write_json_partial<pretty>(value, keys, buffer); });
         check_capacities("exclude", [&](auto& buffer) { return glz::write_json_exclude(value, keys, buffer); });
         check_capacities("pretty exclude",
                          [&](auto& buffer) { return glz::write_json_exclude<pretty>(value, keys, buffer); });
      }
   };
};

suite bounded_other_formats = [] {
   "ndjson"_test = [] {
      constexpr glz::opts ndjson{.format = glz::NDJSON};
      check_value<ndjson>("ndjson array", std::vector<std::vector<int>>(100));
      check_value<ndjson>("ndjson tuple", std::tuple<std::vector<int>, std::string>{std::vector<int>{}, "text"});
   };

   "recorder"_test = [] {
      double x = 1.5;
      int y = 2;
      glz::recorder<double, int> rec;
      rec["a_column_name"] = x;
      rec["another_column_name"] = y;
      for (int i = 0; i < 3; ++i) {
         rec.update();
      }
      check_value<compact>("recorder", rec);
      check_value<pretty>("pretty recorder", rec);
      check_value<glz::opts_csv{}>("rowwise csv recorder", rec);
      check_value<glz::opts_csv{.layout = glz::colwise}>("colwise csv recorder", rec);
   };

   "beve delimited"_test = [] {
      const std::vector<int> values{1, 2, 3};
      check_capacities("beve delimited", [&](auto& buffer) { return glz::write_beve_delimited(values, buffer); });
   };
};

int main() { return 0; }
