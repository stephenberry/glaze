// Glaze Library
// For the license information refer to glaze.hpp

// A field wrapper on a nullable member (glz::float_format<&T::optional_double, "{:.2f}">) applies to the value
// inside. The null state behaves as it does without the wrapper, in every format that supports the wrapper.

#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <ut/ut.hpp>
#include <vector>

#include "glaze/beve.hpp"
#include "glaze/cbor.hpp"
#include "glaze/chrono.hpp"
#include "glaze/json.hpp"
#include "glaze/json/flatten_map.hpp"
#include "glaze/jsonb.hpp"
#include "glaze/msgpack.hpp"
#include "glaze/toml.hpp"
#include "glaze/yaml.hpp"

using namespace ut;

struct point
{
   int x{};
   int y{};

   bool operator==(const point&) const = default;
};

using seconds_point = std::chrono::sys_seconds;

struct json_wrappers
{
   std::optional<double> formatted{};
   std::optional<double> float32{};
   std::optional<double> float64{};
   std::optional<double> full{};
   std::optional<std::string> raw{};
   std::optional<std::string> escaped{};
   std::optional<std::string> bytes{};
   std::optional<std::vector<int>> quoted{};
   std::optional<int> number{};
   std::optional<point> array{};
   std::optional<std::map<std::pair<int, int>, int>> flat{};
   std::optional<seconds_point> date{};
   std::optional<seconds_point> epoch{};

   bool operator==(const json_wrappers&) const = default;
};

template <>
struct glz::meta<json_wrappers>
{
   using T = json_wrappers;
   static constexpr auto value = object("formatted", glz::float_format<&T::formatted, "{:.2f}">, //
                                        "float32", glz::write_float32<&T::float32>, //
                                        "float64", glz::write_float64<&T::float64>, //
                                        "full", glz::write_float_full<&T::full>, //
                                        "raw", glz::raw_string<&T::raw>, //
                                        "escaped", glz::escaped<&T::escaped>, //
                                        "bytes", glz::escape_bytes<&T::bytes>, //
                                        "quoted", glz::quoted<&T::quoted>, //
                                        "number", glz::quoted_num<&T::number>, //
                                        "array", glz::as_array<&T::array>, //
                                        "flat", glz::flatten_map<&T::flat>, //
                                        "date", glz::date_format(&T::date, "%F %T"), //
                                        "epoch", glz::epoch_count<std::chrono::seconds>(&T::epoch));
};

suite json_nullable_wrappers = [] {
   const json_wrappers full{.formatted = 1.25,
                            .float32 = 0.5,
                            .float64 = 0.1,
                            .full = 0.1,
                            .raw = R"(a\nb)",
                            .escaped = "a\nb",
                            .bytes = std::string("a\0b", 3),
                            .quoted = std::vector{1, 2},
                            .number = 7,
                            .array = point{1, 2},
                            .flat = std::map<std::pair<int, int>, int>{{{1, 2}, 3}},
                            .date = seconds_point{std::chrono::seconds{1781786096}},
                            .epoch = seconds_point{std::chrono::seconds{1781786096}}};

   "a value goes through the wrapper"_test = [&] {
      auto value = full;
      value.formatted = 1.234;
      const auto json = glz::write_json(value).value_or("error");
      expect(
         json ==
         R"({"formatted":1.23,"float32":0.5,"float64":0.1,"full":0.1,"raw":"a\nb","escaped":"a\nb","bytes":"a\u0000b","quoted":"[1,2]","number":"7","array":[1,2],"flat":[1,2,3],"date":"2026-06-18 12:34:56","epoch":1781786096})")
         << json;

      json_wrappers parsed{};
      expect(not glz::read_json(parsed, json));
      value.formatted = 1.23;
      expect(parsed == value);
   };

   "a null member is skipped"_test = [] {
      expect(glz::write_json(json_wrappers{}) == "{}"); //
   };

   "a null member is written as null"_test = [&] {
      constexpr glz::opts opts{.skip_null_members = false};
      const auto json = glz::write<opts>(json_wrappers{}).value_or("error");
      // glz::quoted writes the JSON of its member as a string, also when that is null
      expect(
         json ==
         R"({"formatted":null,"float32":null,"float64":null,"full":null,"raw":null,"escaped":null,"bytes":null,"quoted":"null","number":null,"array":null,"flat":null,"date":null,"epoch":null})")
         << json;

      auto value = full;
      expect(not glz::read_json(value, json));
      expect(value == json_wrappers{});
   };

   "glz::quoted reads null"_test = [&] {
      for (std::string_view json : {R"({"quoted":null})", R"({"quoted": null })", R"({"quoted":"null"})"}) {
         auto value = full;
         expect(not glz::read_json(value, std::string{json})) << json;
         expect(not value.quoted) << json;
      }

      json_wrappers value{};
      expect(bool(glz::read_json(value, R"({"quoted":nul})")));
      expect(bool(glz::read_json(value, R"({"quoted":[1,2]})")));
   };

   "a nullable key is not required"_test = [] {
      constexpr glz::opts opts{.error_on_missing_keys = true};
      json_wrappers value{};
      expect(not glz::read<opts>(value, "{}"));
   };
};

// A nullable type that Glaze has no specialization for
template <class T>
struct user_nullable
{
   T storage{};
   bool engaged{};

   explicit operator bool() const { return engaged; }
   T& operator*() { return storage; }
   const T& operator*() const { return storage; }
   void reset() { engaged = false; }
   void emplace()
   {
      storage = {};
      engaged = true;
   }
};

struct nullable_kinds
{
   std::unique_ptr<double> unique{};
   std::shared_ptr<double> shared{};
   double* pointer{};
   std::optional<std::optional<double>> nested{};
   user_nullable<double> user{};
};

template <>
struct glz::meta<nullable_kinds>
{
   using T = nullable_kinds;
   static constexpr auto value = object("unique", glz::float_format<&T::unique, "{:.1f}">, //
                                        "shared", glz::float_format<&T::shared, "{:.1f}">, //
                                        "pointer", glz::float_format<&T::pointer, "{:.1f}">, //
                                        "nested", glz::float_format<&T::nested, "{:.1f}">, //
                                        "user", glz::float_format<&T::user, "{:.1f}">);
};

struct allocate_opts : glz::opts
{
   bool allocate_raw_pointers = true;
};

suite nullable_kinds_tests = [] {
   "every kind of nullable"_test = [] {
      constexpr std::string_view json = R"({"unique":1.0,"shared":2.0,"pointer":3.0,"nested":4.0,"user":5.0})";

      double target{};
      nullable_kinds value{.pointer = &target};
      expect(not glz::read_json(value, json));
      expect(value.unique && *value.unique == 1.0);
      expect(value.shared && *value.shared == 2.0);
      expect(target == 3.0);
      expect(value.nested && *value.nested && **value.nested == 4.0);
      expect(value.user && *value.user == 5.0);
      expect(glz::write_json(value) == json);

      expect(not glz::read_json(value, R"({"unique":null,"shared":null,"pointer":null,"nested":null,"user":null})"));
      expect(not value.unique && not value.shared && not value.nested && not value.user);
      expect(value.pointer == &target) << "null does not touch a raw pointer";
   };

   "a raw pointer is only allocated on request"_test = [] {
      nullable_kinds value{};
      expect(glz::read_json(value, R"({"pointer":3})") == glz::error_code::invalid_nullable_read);
      expect(not glz::read<allocate_opts{}>(value, R"({"pointer":3})"));
      expect(value.pointer && *value.pointer == 3.0);
      delete value.pointer;
   };
};

struct plain_wrappers
{
   point array{1, 2};
   std::map<std::pair<int, int>, int> flat{{{1, 2}, 3}};
};

template <>
struct glz::meta<plain_wrappers>
{
   using T = plain_wrappers;
   static constexpr auto value = object("array", glz::as_array<&T::array>, "flat", glz::flatten_map<&T::flat>);
};

suite const_objects_tests = [] {
   "as_array and flatten_map write a const object"_test = [] {
      const plain_wrappers value{};
      expect(glz::write_json(value) == R"({"array":[1,2],"flat":[1,2,3]})");
   };
};

struct any_format
{
   std::optional<int> constrained{};
   int last{};
};

template <>
struct glz::meta<any_format>
{
   using T = any_format;
   static constexpr auto below_ten = [](const T&, const std::optional<int>& v) { return !v || *v < 10; };
   static constexpr auto value =
      object("constrained", glz::read_constraint<&T::constrained, below_ten, "too big">, "last", &T::last);
};

struct binary_wrappers
{
   std::optional<point> array{};
   user_nullable<int> user{};
   int last{};
};

template <>
struct glz::meta<binary_wrappers>
{
   using T = binary_wrappers;
   static constexpr auto value = object("array", glz::as_array<&T::array>, "user", &T::user, "last", &T::last);
};

struct limited
{
   std::optional<std::string> name{};
   std::unique_ptr<std::vector<int>> list{};
};

template <>
struct glz::meta<limited>
{
   using T = limited;
   static constexpr auto value = object("name", glz::max_length<&T::name, 4>, "list", glz::max_length<&T::list, 4>);
};

template <uint32_t Format>
void test_read_constraint()
{
   constexpr glz::opts opts{.format = Format};
   constexpr glz::opts null_opts{.format = Format, .skip_null_members = false};

   std::string buffer{};
   expect(not glz::write<opts>(any_format{.constrained = 5, .last = 3}, buffer));
   any_format value{};
   expect(not glz::read<opts>(value, buffer));
   expect(value.constrained == 5 && value.last == 3);

   expect(not glz::write<opts>(any_format{.last = 4}, buffer));
   expect(not glz::read<opts>(value, buffer));
   expect(value.last == 4);

   if constexpr (Format != glz::TOML) { // TOML has no null
      expect(not glz::write<null_opts>(any_format{.last = 6}, buffer));
      expect(not glz::read<opts>(value, buffer));
      expect(not value.constrained && value.last == 6);
   }

   expect(not glz::write<opts>(any_format{.constrained = 50}, buffer));
   expect(glz::read<opts>(value, buffer) == glz::error_code::constraint_violated);
}

template <uint32_t Format>
void test_as_array()
{
   constexpr glz::opts opts{.format = Format};
   constexpr glz::opts null_opts{.format = Format, .skip_null_members = false};

   std::string buffer{};
   expect(not glz::write<opts>(binary_wrappers{point{1, 2}, {3, true}, 4}, buffer));
   binary_wrappers value{};
   expect(not glz::read<opts>(value, buffer));
   expect(value.array == point{1, 2} && value.user && *value.user == 3 && value.last == 4);

   expect(not glz::write<null_opts>(binary_wrappers{.last = 5}, buffer));
   expect(not glz::read<opts>(value, buffer));
   expect(not value.array && not value.user && value.last == 5);
}

template <uint32_t Format>
void test_max_length()
{
   constexpr glz::opts opts{.format = Format};

   std::string buffer{};
   limited value{};
   expect(not glz::write<opts>(limited{"abcd", std::make_unique<std::vector<int>>(4)}, buffer));
   expect(not glz::read<opts>(value, buffer));
   expect(value.name == "abcd" && value.list && value.list->size() == 4);

   expect(not glz::write<opts>(limited{.name = "abcde"}, buffer));
   expect(glz::read<opts>(value, buffer) == glz::error_code::invalid_length);

   expect(not glz::write<opts>(limited{.list = std::make_unique<std::vector<int>>(5)}, buffer));
   expect(glz::read<opts>(value, buffer) == glz::error_code::invalid_length);
}

suite nullable_wrappers_in_other_formats = [] {
   "read_constraint"_test = [] {
      test_read_constraint<glz::JSON>();
      test_read_constraint<glz::BEVE>();
      test_read_constraint<glz::CBOR>();
      test_read_constraint<glz::MSGPACK>();
      test_read_constraint<glz::JSONB>();
      test_read_constraint<glz::TOML>();
      test_read_constraint<glz::YAML>();
   };

   "read_constraint in YAML skips null"_test = [] {
      expect(glz::write_yaml(any_format{.last = 4}) == "last: 4\n");
      constexpr glz::yaml::yaml_opts flow{.flow_style = true};
      expect(glz::write<flow>(any_format{.last = 4}) == "{last: 4}");
   };

   "read_constraint in a TOML inline table skips null"_test = [] {
      const std::vector<std::vector<any_format>> rows{{{.last = 4}, {.constrained = 5, .last = 3}}};
      expect(glz::write_toml(rows) == "[[{last = 4}, {constrained = 5, last = 3}]]");
   };

   "as_array"_test = [] {
      test_as_array<glz::JSON>();
      test_as_array<glz::BEVE>();
      test_as_array<glz::CBOR>();
      test_as_array<glz::MSGPACK>();
      test_as_array<glz::JSONB>();
   };

   "max_length"_test = [] {
      test_max_length<glz::BEVE>();
      test_max_length<glz::CBOR>();
   };
};

int main() { return 0; }
