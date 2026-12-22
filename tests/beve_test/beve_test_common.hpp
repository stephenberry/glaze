// Glaze Library
// For the license information refer to glaze.hpp

// beve_test is compiled from several source files (beve_test.cpp, beve_test_2.cpp and so on) rather than one: as a
// single file it needed several GiB of memory to compile, enough that a few such files compiling at once could
// exhaust a CI runner. This header holds what more than one of them needs; a declaration that only one file uses
// stays in that file, next to its suites.
//
// The files are one program, so a name at namespace scope must be unique across all of them. Two files that each
// defined their own struct person would compile and link, and the linker would keep one file's serialization code for
// both types without a diagnostic. Put a type or helper that only one suite needs in a namespace named for that
// suite.
//
// New suites go in the last file. Once it takes about as much memory to compile as the others (roughly 2.5 GiB with
// Clang in Debug with sanitizers), start the next beve_test_N.cpp and add it to CMakeLists.txt.

#pragma once

#include <algorithm>
#include <bit>
#include <bitset>
#include <chrono>
#include <complex>
#include <deque>
#include <expected>
#include <filesystem>
#include <list>
#include <map>
#include <numbers>
#include <random>
#include <set>
#include <span>
#include <unordered_map>
#include <unordered_set>

#include "glaze/api/impl.hpp"
#include "glaze/base64/base64.hpp"
#include "glaze/beve/beve_to_json.hpp"
#include "glaze/beve/key_traits.hpp"
#include "glaze/beve/peek_header.hpp"
#include "glaze/beve/read.hpp"
#include "glaze/beve/size.hpp"
#include "glaze/beve/write.hpp"
#include "glaze/hardware/volatile_array.hpp"
#include "glaze/json/json_ptr.hpp"
#include "glaze/json/read.hpp"
#include "glaze/trace/trace.hpp"
#include "minimal_buffer.hpp"
#include "scratch_directory.hpp"
#include "speculation_guard.hpp"
#include "ut/ut.hpp"

using namespace ut;

struct ModuleID
{
   uint64_t value{};

   auto operator<=>(const ModuleID&) const = default;
};

template <>
struct glz::meta<ModuleID>
{
   static constexpr auto value = &ModuleID::value;
};

template <>
struct std::hash<ModuleID>
{
   size_t operator()(const ModuleID& id) const noexcept { return std::hash<uint64_t>{}(id.value); }
};

struct beve_concat_opts : glz::opts
{
   bool concatenate = true;
};

struct my_struct
{
   int i = 287;
   double d = 3.14;
   std::string hello = "Hello World";
   std::array<uint64_t, 3> arr = {1, 2, 3};
};

template <>
struct glz::meta<my_struct>
{
   using T = my_struct;
   static constexpr auto value = object("i", &T::i, //
                                        "d", &T::d, //
                                        "hello", &T::hello, //
                                        "arr", &T::arr, //
                                        "include", glz::file_include{} //
   );
};

struct sub_thing
{
   double a{3.14};
   std::string b{"stuff"};
};

template <>
struct glz::meta<sub_thing>
{
   static constexpr std::string_view name = "sub_thing";
   static constexpr auto value = object("a", &sub_thing::a, //
                                        "b", [](auto&& v) -> auto& { return v.b; } //
   );
};

struct sub_thing2
{
   double a{3.14};
   std::string b{"stuff"};
   double c{999.342494903};
   double d{0.000000000001};
   double e{203082348402.1};
   float f{89.089f};
   double g{12380.00000013};
   double h{1000000.000001};
};

template <>
struct glz::meta<sub_thing2>
{
   using T = sub_thing2;
   static constexpr std::string_view name = "sub_thing2";
   static constexpr auto value = object("include", glz::file_include{}, //
                                        "a", &T::a, //
                                        "b", &T::b, //
                                        "c", &T::c, //
                                        "d", &T::d, //
                                        "e", &T::e, //
                                        "f", &T::f, //
                                        "g", &T::g, //
                                        "h", &T::h //
   );
};

struct V3
{
   double x{3.14};
   double y{2.7};
   double z{6.5};

   bool operator==(const V3& rhs) const { return (x == rhs.x) && (y == rhs.y) && (z == rhs.z); }
};

template <>
struct glz::meta<V3>
{
   static constexpr std::string_view name = "V3";
   static constexpr auto value = array(&V3::x, &V3::y, &V3::z);
};

enum class Color { Red, Green, Blue };

template <>
struct glz::meta<Color>
{
   static constexpr std::string_view name = "Color";
   static constexpr auto value = enumerate("Red", Color::Red, //
                                           "Green", Color::Green, //
                                           "Blue", Color::Blue //
   );
};

struct var1_t
{
   double x{};
};

template <>
struct glz::meta<var1_t>
{
   using T = var1_t;
   static constexpr std::string_view name = "var1_t";
   static constexpr auto value = object("x", &T::x);
};

struct var2_t
{
   double y{};
};

template <>
struct glz::meta<var2_t>
{
   using T = var2_t;
   static constexpr std::string_view name = "var2_t";
   static constexpr auto value = object("y", &T::y);
};

struct Thing
{
   sub_thing thing{};
   std::array<sub_thing2, 1> thing2array{};
   V3 vec3{};
   std::list<int> list{6, 7, 8, 2};
   std::array<std::string, 4> array = {"as\"df\\ghjkl", "pie", "42", "foo"};
   std::vector<V3> vector = {{9.0, 6.7, 3.1}, {}};
   int i{8};
   double d{2};
   bool b{};
   char c{'W'};
   std::variant<var1_t, var2_t> v{};
   Color color{Color::Green};
   std::vector<bool> vb = {true, false, false, true, true, true, true};
   std::shared_ptr<sub_thing> sptr = std::make_shared<sub_thing>();
   std::optional<V3> optional{};
   std::deque<double> deque = {9.0, 6.7, 3.1};
   std::map<std::string, int> map = {{"a", 4}, {"f", 7}, {"b", 12}};
   std::map<int, double> mapi{{5, 3.14}, {7, 7.42}, {2, 9.63}};
   sub_thing* thing_ptr{};

   Thing() : thing_ptr(&thing) {};
};

template <>
struct glz::meta<Thing>
{
   using T = Thing;
   static constexpr std::string_view name = "Thing";
   static constexpr auto value = object(
      "thing", &T::thing, //
      "thing2array", &T::thing2array, //
      "vec3", &T::vec3, //
      "list", &T::list, //
      "deque", &T::deque, //
      "vector", [](auto&& v) -> auto& { return v.vector; }, //
      "i", [](auto&& v) -> auto& { return v.i; }, //
      "d", &T::d, //
      "b", &T::b, //
      "c", &T::c, //
      "v", &T::v, //
      "color", &T::color, //
      "vb", &T::vb, //
      "sptr", &T::sptr, //
      "optional", &T::optional, //
      "array", &T::array, //
      "map", &T::map, //
      "mapi", &T::mapi, //
      "thing_ptr", &T::thing_ptr //
   );
};

struct aligned_opts : glz::opts
{
   bool aligned_arrays = true;
};

inline constexpr aligned_opts aligned_beve_opts{glz::opts{.format = glz::BEVE}};

// Relative scratch paths in these files resolve inside one private directory rather than wherever the binary was
// launched from. Each file gets its own reference here, ahead of its suites, so the directory exists before the first
// suite of whichever file is initialized first (ut runs a suite from its constructor, during static initialization).
static const glz_test::scratch_directory& scratch = glz_test::shared_scratch_directory("beve_test");

struct beve_escape_opts : glz::opts
{
   bool escape_control_characters = true;
};

// ============================================================================
// Tests for skipping typed arrays (std::vector<bool>, std::vector<std::string>)
// ============================================================================

namespace skip_typed_array_tests
{
   struct WithBoolArray
   {
      int id = 0;
      std::vector<bool> flags;
      std::string name;
      bool operator==(const WithBoolArray&) const = default;
   };

   struct WithoutBoolArray
   {
      int id = 0;
      std::string name;
      bool operator==(const WithoutBoolArray&) const = default;
   };

   struct WithStringArray
   {
      int id = 0;
      std::vector<std::string> names;
      int count = 0;
      bool operator==(const WithStringArray&) const = default;
   };

   struct WithoutStringArray
   {
      int id = 0;
      int count = 0;
      bool operator==(const WithoutStringArray&) const = default;
   };

   struct WithIntArray
   {
      int id = 0;
      std::vector<int> values;
      std::string label;
      bool operator==(const WithIntArray&) const = default;
   };

   struct WithoutIntArray
   {
      int id = 0;
      std::string label;
      bool operator==(const WithoutIntArray&) const = default;
   };

   struct WithFloatArray
   {
      int id = 0;
      std::vector<float> values;
      std::string label;
      bool operator==(const WithFloatArray&) const = default;
   };

   struct ComplexStruct
   {
      int id = 0;
      std::vector<bool> bool_arr;
      std::vector<std::string> str_arr;
      std::vector<int> int_arr;
      std::string name;
      bool operator==(const ComplexStruct&) const = default;
   };

   struct SimpleStruct
   {
      int id = 0;
      std::string name;
      bool operator==(const SimpleStruct&) const = default;
   };
}

template <>
struct glz::meta<skip_typed_array_tests::WithBoolArray>
{
   using T = skip_typed_array_tests::WithBoolArray;
   static constexpr auto value = object("id", &T::id, "flags", &T::flags, "name", &T::name);
};

template <>
struct glz::meta<skip_typed_array_tests::WithoutBoolArray>
{
   using T = skip_typed_array_tests::WithoutBoolArray;
   static constexpr auto value = object("id", &T::id, "name", &T::name);
};

template <>
struct glz::meta<skip_typed_array_tests::WithStringArray>
{
   using T = skip_typed_array_tests::WithStringArray;
   static constexpr auto value = object("id", &T::id, "names", &T::names, "count", &T::count);
};

template <>
struct glz::meta<skip_typed_array_tests::WithoutStringArray>
{
   using T = skip_typed_array_tests::WithoutStringArray;
   static constexpr auto value = object("id", &T::id, "count", &T::count);
};

template <>
struct glz::meta<skip_typed_array_tests::WithIntArray>
{
   using T = skip_typed_array_tests::WithIntArray;
   static constexpr auto value = object("id", &T::id, "values", &T::values, "label", &T::label);
};

template <>
struct glz::meta<skip_typed_array_tests::WithoutIntArray>
{
   using T = skip_typed_array_tests::WithoutIntArray;
   static constexpr auto value = object("id", &T::id, "label", &T::label);
};

template <>
struct glz::meta<skip_typed_array_tests::WithFloatArray>
{
   using T = skip_typed_array_tests::WithFloatArray;
   static constexpr auto value = object("id", &T::id, "values", &T::values, "label", &T::label);
};

template <>
struct glz::meta<skip_typed_array_tests::ComplexStruct>
{
   using T = skip_typed_array_tests::ComplexStruct;
   static constexpr auto value =
      object("id", &T::id, "bool_arr", &T::bool_arr, "str_arr", &T::str_arr, "int_arr", &T::int_arr, "name", &T::name);
};

template <>
struct glz::meta<skip_typed_array_tests::SimpleStruct>
{
   using T = skip_typed_array_tests::SimpleStruct;
   static constexpr auto value = object("id", &T::id, "name", &T::name);
};
