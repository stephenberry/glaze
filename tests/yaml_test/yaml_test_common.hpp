// Glaze Library
// For the license information refer to glaze.hpp

// yaml_test is compiled from several source files (yaml_test.cpp, yaml_test_2.cpp and so on) rather than one: as a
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
// Clang in Debug with sanitizers), start the next yaml_test_N.cpp and add it to CMakeLists.txt.

#pragma once

#include <array>
#include <chrono>
#include <cmath>
#include <concepts>
#include <cstdio>
#include <deque>
#include <forward_list>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "glaze/json/generic.hpp"
#include "glaze/yaml.hpp"
#include "minimal_buffer.hpp"
#include "scratch_directory.hpp"
#include "ut/ut.hpp"

using namespace ut;

// Test structures
struct simple_struct
{
   int x{};
   double y{};
   std::string name{};
};

template <>
struct glz::meta<simple_struct>
{
   using T = simple_struct;
   static constexpr auto value = object("x", &T::x, "y", &T::y, "name", &T::name);
};

struct nested_struct
{
   std::string title{};
   simple_struct data{};
   std::vector<int> numbers{};
};

template <>
struct glz::meta<nested_struct>
{
   using T = nested_struct;
   static constexpr auto value = object("title", &T::title, "data", &T::data, "numbers", &T::numbers);
};

struct yaml_custom_read_struct
{
   int value{};

   void read_value(const std::string& input) { value = std::stoi(input); }
};

template <>
struct glz::meta<yaml_custom_read_struct>
{
   using T = yaml_custom_read_struct;
   static constexpr auto value = object("value", custom<&T::read_value, &T::value>);
};

// A type that opts into custom_write (supplying its own to<Format,T>) while its glz::meta value is
// also a glz::custom getter returning an object. Writing it must honor the user's to<Format,T>,
// not the getter's object shape.
struct yaml_custom_write_sequence_layout
{
   double x{};
   double y{};
};

struct yaml_custom_write_sequence
{
   double x{};
   double y{};
};

template <>
struct glz::meta<yaml_custom_write_sequence>
{
   static constexpr auto value =
      glz::custom<[](yaml_custom_write_sequence& v, const yaml_custom_write_sequence_layout& o) {
         v.x = o.x;
         v.y = o.y;
      },
                  [](const yaml_custom_write_sequence& v) { return yaml_custom_write_sequence_layout{v.x, v.y}; }>;
   static constexpr bool custom_write = true;
};

namespace glz
{
   template <uint32_t Format>
   struct to<Format, yaml_custom_write_sequence>
   {
      template <auto Opts, class B>
      static void op(auto&&, is_context auto&& ctx, B&& b, auto& ix)
      {
         serialize<Format>::template op<Opts>(std::string_view{"USER_TO"}, ctx, b, ix);
      }
   };
}

// Relative scratch paths in these files resolve inside one private directory rather than wherever the binary was
// launched from. Each file gets its own reference here, ahead of its suites, so the directory exists before the first
// suite of whichever file is initialized first (ut runs a suite from its constructor, during static initialization).
static const glz_test::scratch_directory& scratch = glz_test::shared_scratch_directory("yaml_test");

// Opt in to control-character escaping, which is off by default so that the common
// write path pays nothing for it.
struct yaml_escape_opts : glz::opts
{
   bool escape_control_characters = true;
};

// Tagged variants: a meta::tag discriminator key selects the alternative (meta::ids names each
// type). Mirrors the JSON behavior so the same definitions round-trip across both formats.
namespace yaml_tagged_variant_tests
{
   struct put_action
   {
      std::map<std::string, int> data{};
      bool operator==(const put_action&) const = default;
   };
   struct delete_action
   {
      std::string data{};
      bool operator==(const delete_action&) const = default;
   };

   using tagged_variant = std::variant<put_action, delete_action>;

   // Automatic ids (default to glz::name_v) plus a monostate "none" alternative.
   using tagged_variant_auto = std::variant<put_action, delete_action, std::monostate>;

   // The discriminator name is also a member of each alternative.
   struct option_a
   {
      std::string tag{};
      int a{};
      bool operator==(const option_a&) const = default;
   };
   struct option_b
   {
      std::string tag{};
      int a{};
      bool operator==(const option_b&) const = default;
   };
   using tagged_object = std::variant<option_a, option_b>;

   // Integral discriminator ids.
   struct event_open
   {
      int fd{};
      bool operator==(const event_open&) const = default;
   };
   struct event_close
   {
      std::string reason{};
      bool operator==(const event_close&) const = default;
   };
   using int_tagged = std::variant<event_open, event_close>;

   struct holder
   {
      tagged_variant v{};
      bool operator==(const holder&) const = default;
   };
}

template <>
struct glz::meta<yaml_tagged_variant_tests::put_action>
{
   using T = yaml_tagged_variant_tests::put_action;
   static constexpr auto value = object("data", &T::data);
};
template <>
struct glz::meta<yaml_tagged_variant_tests::delete_action>
{
   using T = yaml_tagged_variant_tests::delete_action;
   static constexpr auto value = object("data", &T::data);
};
template <>
struct glz::meta<yaml_tagged_variant_tests::tagged_variant>
{
   static constexpr std::string_view tag = "action";
   static constexpr auto ids = std::array{"PUT", "DELETE"};
};
template <>
struct glz::meta<yaml_tagged_variant_tests::tagged_variant_auto>
{
   static constexpr std::string_view tag = "type";
   static constexpr auto ids = std::array{"PUT", "DELETE", "NONE"};
};
template <>
struct glz::meta<yaml_tagged_variant_tests::option_a>
{
   using T = yaml_tagged_variant_tests::option_a;
   static constexpr auto value = object("tag", &T::tag, "a", &T::a);
};
template <>
struct glz::meta<yaml_tagged_variant_tests::option_b>
{
   using T = yaml_tagged_variant_tests::option_b;
   static constexpr auto value = object("tag", &T::tag, "a", &T::a);
};
template <>
struct glz::meta<yaml_tagged_variant_tests::tagged_object>
{
   static constexpr std::string_view tag = "tag";
   static constexpr auto ids = std::array{"A", "B"};
};
template <>
struct glz::meta<yaml_tagged_variant_tests::event_open>
{
   using T = yaml_tagged_variant_tests::event_open;
   static constexpr auto value = object("fd", &T::fd);
};
template <>
struct glz::meta<yaml_tagged_variant_tests::event_close>
{
   using T = yaml_tagged_variant_tests::event_close;
   static constexpr auto value = object("reason", &T::reason);
};
template <>
struct glz::meta<yaml_tagged_variant_tests::int_tagged>
{
   static constexpr std::string_view tag = "code";
   static constexpr auto ids = std::array{10, 20};
};
template <>
struct glz::meta<yaml_tagged_variant_tests::holder>
{
   using T = yaml_tagged_variant_tests::holder;
   static constexpr auto value = object("v", &T::v);
};
