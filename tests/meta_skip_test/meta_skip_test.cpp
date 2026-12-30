// Glaze Library
// For the license information refer to glaze.hpp

// meta<T>::skip must mean the same thing in every format that writes keyed objects: a key skipped on
// serialize is absent from the output, a key skipped on parse is consumed without touching the member,
// and a skipped member's reader and writer are never instantiated, so skipping is also how a member
// with no representation in a format is kept out of it.
//
// The same goes for meta<T>::skip_if, which decides per value: whatever it excludes is absent from the
// output of every format, and in the formats that write a member count ahead of the members, from the
// count as well.

#include <array>
#include <concepts>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <ut/ut.hpp>
#include <variant>
#include <vector>

#include "glaze/beve.hpp"
#include "glaze/bson.hpp"
#include "glaze/cbor.hpp"
#include "glaze/json.hpp"
#include "glaze/jsonb.hpp"
#include "glaze/msgpack.hpp"
#include "glaze/toml.hpp"
#include "glaze/yaml.hpp"

using namespace ut;

// "secret" is skipped on serialize only, and sits between two written members
struct write_skipped
{
   int a = 1;
   int secret = 2;
   int b = 3;
};

template <>
struct glz::meta<write_skipped>
{
   static constexpr bool skip(const std::string_view key, const meta_context& ctx)
   {
      return ctx.op == operation::serialize && key == "secret";
   }
};

// The same keys with no skip, to read back what write_skipped wrote
struct write_skipped_mirror
{
   int a = -1;
   int secret = -1;
   int b = -1;
};

struct point
{
   int x{};
   int y{};
};

// Every "ignored" key is skipped on parse only. Object and array members are included because TOML
// writes them as [table] and [[array]] sections whose bodies follow the header, and a member after
// them checks that reading resumes in the right place.
struct read_skipped
{
   int a{};
   int ignored{};
   point ignored_table{};
   std::vector<point> ignored_tables{};
   point kept{};
};

template <>
struct glz::meta<read_skipped>
{
   static constexpr bool skip(const std::string_view key, const meta_context& ctx)
   {
      return ctx.op == operation::parse && key.starts_with("ignored");
   }
};

// The same keys with no skip, to produce input that carries the ignored keys
struct read_skipped_source
{
   int a = 5;
   int ignored = 7;
   point ignored_table{1, 2};
   std::vector<point> ignored_tables{{3, 4}, {5, 6}};
   point kept{8, 9};
};

// Has no reader or writer in any format
struct unserializable
{
   static constexpr bool glaze_reflect = false;
   int value{};
};

// "opaque" is skipped both ways, so this struct is readable and writable in every format even though
// its member is not. That only compiles if the skipped member's reader and writer are never
// instantiated.
struct holds_unserializable
{
   int a = 1;
   unserializable opaque{};
   int b = 2;
};

template <>
struct glz::meta<holds_unserializable>
{
   static constexpr bool skip(const std::string_view key, const meta_context&) { return key == "opaque"; }
};

template <uint32_t Format>
void check_meta_skip(const std::string_view format_name)
{
   static constexpr glz::opts Opts{.format = Format};

   {
      std::string buffer{};
      expect(not glz::write<Opts>(write_skipped{}, buffer)) << format_name;
      write_skipped_mirror mirror{};
      expect(not glz::read<Opts>(mirror, buffer)) << format_name;
      expect(mirror.a == 1) << format_name;
      expect(mirror.secret == -1) << format_name << ": a key skipped on serialize was written";
      expect(mirror.b == 3) << format_name;
   }

   {
      std::string buffer{};
      expect(not glz::write<Opts>(read_skipped_source{}, buffer)) << format_name;
      read_skipped value{};
      // error_on_unknown_keys is on by default: a skipped key is known, just not read
      expect(not glz::read<Opts>(value, buffer)) << format_name;
      expect(value.a == 5) << format_name;
      expect(value.ignored == 0) << format_name << ": a key skipped on parse was read";
      expect(value.ignored_table.x == 0) << format_name;
      expect(value.ignored_tables.empty()) << format_name;
      expect(value.kept.x == 8 && value.kept.y == 9) << format_name;
   }

   {
      std::string buffer{};
      expect(not glz::write<Opts>(holds_unserializable{.a = 3, .opaque = {}, .b = 4}, buffer)) << format_name;
      holds_unserializable value{};
      expect(not glz::read<Opts>(value, buffer)) << format_name;
      expect(value.a == 3) << format_name;
      expect(value.b == 4) << format_name;
   }
}

suite meta_skip_in_every_format = [] {
   "json"_test = [] { check_meta_skip<glz::JSON>("json"); };
   "beve"_test = [] { check_meta_skip<glz::BEVE>("beve"); };
   "cbor"_test = [] { check_meta_skip<glz::CBOR>("cbor"); };
   "msgpack"_test = [] { check_meta_skip<glz::MSGPACK>("msgpack"); };
   "toml"_test = [] { check_meta_skip<glz::TOML>("toml"); };
   "yaml"_test = [] { check_meta_skip<glz::YAML>("yaml"); };
   "jsonb"_test = [] { check_meta_skip<glz::JSONB>("jsonb"); };
   "bson"_test = [] { check_meta_skip<glz::BSON>("bson"); };
};

suite meta_skip_beve = [] {
   // beve_size counts members separately from the writer, so it has to leave out the same keys
   "beve_size leaves out a key skipped on serialize"_test = [] {
      std::string buffer{};
      expect(not glz::write_beve(write_skipped{}, buffer));
      expect(glz::beve_size(write_skipped{}) == buffer.size());
   };

   // A positional layout has no keys for meta::skip to name, and a reader locates members by position,
   // so dropping one on write would shift every member after it.
   "structs_as_arrays keeps a key skipped on serialize"_test = [] {
      std::string buffer{};
      expect(not glz::write_beve_untagged(write_skipped{.a = 4, .secret = 5, .b = 6}, buffer));
      expect(glz::beve_size_untagged(write_skipped{}) == buffer.size());
      write_skipped value{0, 0, 0};
      expect(not glz::read_beve_untagged(value, buffer));
      expect(value.a == 4);
      expect(value.secret == 5);
      expect(value.b == 6);
   };
};

// skip_if looks at the value, so each kind of member here can be written or left out. Object and array
// members are included because TOML and YAML lay them out separately from scalars.
struct value_skipped
{
   int a{};
   std::string token{};
   point table{};
   std::vector<point> tables{};
   std::optional<int> maybe{};
   int b{};
};

struct point_or_nothing
{
   int x{};
   int y{};
};

struct skip_unset
{
   template <class T>
   static constexpr bool skip_if(T&& value, const std::string_view key, const glz::meta_context& ctx)
   {
      using V = std::decay_t<T>;
      if (ctx.op != glz::operation::serialize) {
         return false;
      }
      if constexpr (std::same_as<V, std::string>) {
         return key == "token" && value == "hidden";
      }
      else if constexpr (std::same_as<V, point>) {
         return value.x == 0;
      }
      else if constexpr (std::same_as<V, std::vector<point>>) {
         return value.size() == 1;
      }
      else if constexpr (std::same_as<V, int>) {
         return value == 0;
      }
      else {
         return false;
      }
   }
};

template <>
struct glz::meta<value_skipped> : skip_unset
{};

template <>
struct glz::meta<point_or_nothing> : skip_unset
{};

// The same members registered explicitly, which the writers reach by a different path
struct value_skipped_registered : value_skipped
{};

template <>
struct glz::meta<value_skipped_registered> : skip_unset
{
   using T = value_skipped_registered;
   static constexpr auto value = object(
      "a", [](auto&& self) -> auto& { return self.a; }, "token", &T::token, "table", &T::table, "tables", &T::tables,
      "maybe", &T::maybe, "b", &T::b);
};

// The same keys with no skip_if, to read back what was written. `type` receives a variant's tag.
struct value_skipped_mirror
{
   std::string type = "unread";
   int a = -1;
   std::string token = "unread";
   point table{-1, -1};
   std::vector<point> tables{};
   std::optional<int> maybe{-1};
   int b = -1;
};

using tagged_value_skipped = std::variant<value_skipped, point>;

template <>
struct glz::meta<tagged_value_skipped>
{
   static constexpr std::string_view tag = "type";
   static constexpr auto ids = std::array{"skipped", "point"};
};

template <class T>
T with_members_to_skip()
{
   T value{};
   value.a = 1;
   value.token = "hidden";
   value.table = {0, 9};
   value.tables = {{5, 6}};
   value.maybe = 4;
   return value;
}

template <class T>
T with_members_to_keep()
{
   T value{};
   value.a = 1;
   value.token = "shown";
   value.table = {2, 3};
   value.tables = {{4, 5}, {6, 7}};
   value.maybe = 8;
   value.b = 9;
   return value;
}

void expect_skipped(const value_skipped_mirror& mirror, const std::string_view where)
{
   expect(mirror.a == 1) << where;
   expect(mirror.token == "unread") << where << ": a string skip_if excludes was written";
   expect(mirror.table.x == -1 && mirror.table.y == -1) << where << ": an object skip_if excludes was written";
   expect(mirror.tables.empty()) << where << ": an array skip_if excludes was written";
   expect(mirror.maybe == 4) << where;
   expect(mirror.b == -1) << where << ": a number skip_if excludes was written";
}

void expect_kept(const value_skipped_mirror& mirror, const std::string_view where)
{
   expect(mirror.a == 1) << where;
   expect(mirror.token == "shown") << where;
   expect(mirror.table.x == 2 && mirror.table.y == 3) << where;
   expect(mirror.tables.size() == 2) << where;
   expect(mirror.maybe == 8) << where;
   expect(mirror.b == 9) << where;
}

template <auto Opts>
value_skipped_mirror write_then_mirror(const auto& value, const std::string_view where)
{
   std::string buffer{};
   expect(not glz::write<Opts>(value, buffer)) << where;
   value_skipped_mirror mirror{};
   const auto ec = glz::read<Opts>(mirror, buffer);
   expect(not ec) << where << ": " << glz::format_error(ec, buffer);
   return mirror;
}

template <auto Opts>
void check_skip_if(const std::string_view where)
{
   expect_skipped(write_then_mirror<Opts>(with_members_to_skip<value_skipped>(), where), where);
   expect_kept(write_then_mirror<Opts>(with_members_to_keep<value_skipped>(), where), where);
   expect_skipped(write_then_mirror<Opts>(with_members_to_skip<value_skipped_registered>(), where), where);
   expect_kept(write_then_mirror<Opts>(with_members_to_keep<value_skipped_registered>(), where), where);

   // Neighbors in a sequence, where a wrong member count misplaces everything after it
   {
      std::map<std::string, std::vector<value_skipped>> value{
         {"list", {with_members_to_skip<value_skipped>(), with_members_to_keep<value_skipped>()}}};
      std::string buffer{};
      expect(not glz::write<Opts>(value, buffer)) << where;
      std::map<std::string, std::vector<value_skipped_mirror>> mirror{};
      const auto ec = glz::read<Opts>(mirror, buffer);
      expect(not ec) << where << ": " << glz::format_error(ec, buffer);
      expect(mirror["list"].size() == 2) << where;
      if (mirror["list"].size() == 2) {
         expect_skipped(mirror["list"][0], where);
         expect_kept(mirror["list"][1], where);
      }
   }

   // Every member skipped still leaves a valid, empty object
   {
      point_or_nothing value{};
      std::string buffer{};
      expect(not glz::write<Opts>(value, buffer)) << where;
      point mirror{-1, -1};
      const auto ec = glz::read<Opts>(mirror, buffer);
      expect(not ec) << where << ": " << glz::format_error(ec, buffer);
      expect(mirror.x == -1 && mirror.y == -1) << where;
   }
}

// Internal tagging splices the tag into the object, so these writers count the members on their own
template <auto Opts>
void check_tagged_skip_if(const std::string_view where)
{
   const auto skipped = write_then_mirror<Opts>(tagged_value_skipped{with_members_to_skip<value_skipped>()}, where);
   expect(skipped.type == "skipped") << where;
   expect_skipped(skipped, where);

   const auto kept = write_then_mirror<Opts>(tagged_value_skipped{with_members_to_keep<value_skipped>()}, where);
   expect(kept.type == "skipped") << where;
   expect_kept(kept, where);
}

struct toml_inline_arrays : glz::opts
{
   bool inline_arrays = true;
};

suite meta_skip_if_in_every_format = [] {
   "json skip_if"_test = [] {
      check_skip_if<glz::opts{.format = glz::JSON}>("json");
      check_skip_if<glz::opts{.format = glz::JSON, .prettify = true}>("json prettified");
      check_tagged_skip_if<glz::opts{.format = glz::JSON}>("json tagged");
   };
   "beve skip_if"_test = [] {
      check_skip_if<glz::opts{.format = glz::BEVE}>("beve");
      check_tagged_skip_if<glz::opts{.format = glz::BEVE}>("beve tagged");
   };
   "cbor skip_if"_test = [] {
      check_skip_if<glz::opts{.format = glz::CBOR}>("cbor");
      check_tagged_skip_if<glz::opts{.format = glz::CBOR}>("cbor tagged");
   };
   "msgpack skip_if"_test = [] {
      check_skip_if<glz::opts{.format = glz::MSGPACK}>("msgpack");
      check_tagged_skip_if<glz::opts{.format = glz::MSGPACK}>("msgpack tagged");
   };
   "toml skip_if"_test = [] {
      check_skip_if<glz::opts{.format = glz::TOML}>("toml");
      check_skip_if<toml_inline_arrays{{.format = glz::TOML}}>("toml inline arrays");
   };
   "yaml skip_if"_test = [] {
      check_skip_if<glz::opts{.format = glz::YAML}>("yaml");
      check_skip_if<glz::yaml::yaml_opts{.flow_style = true}>("yaml flow");
      check_tagged_skip_if<glz::opts{.format = glz::YAML}>("yaml tagged");
      check_tagged_skip_if<glz::yaml::yaml_opts{.flow_style = true}>("yaml flow tagged");
   };
   "jsonb skip_if"_test = [] {
      check_skip_if<glz::opts{.format = glz::JSONB}>("jsonb");
      check_tagged_skip_if<glz::opts{.format = glz::JSONB}>("jsonb tagged");
   };
   "bson skip_if"_test = [] { check_skip_if<glz::opts{.format = glz::BSON}>("bson"); };
};

struct nullable_member
{
   int c = 3;
   std::optional<int> d{};
};

struct merged_mirror
{
   int a = -1;
   std::string token = "unread";
   std::optional<int> maybe{};
   int b = -1;
   int c = -1;
   std::optional<int> d{};
   int e = -1;
};

suite meta_skip_if_beve = [] {
   "beve_size leaves out what skip_if excludes"_test = [] {
      const auto check = [](const auto& value) {
         std::string buffer{};
         expect(not glz::write_beve(value, buffer));
         expect(glz::beve_size(value) == buffer.size());
      };
      check(with_members_to_skip<value_skipped>());
      check(with_members_to_keep<value_skipped>());
      check(tagged_value_skipped{with_members_to_skip<value_skipped>()});
      check(point_or_nothing{});
   };

   // glz::merge writes one header for all of its objects, ahead of members that may be left out
   "merge counts only the members it writes"_test = [] {
      const auto check = [](const auto& merged) {
         std::string buffer{};
         expect(not glz::write_beve(merged, buffer));
         expect(glz::beve_size(merged) == buffer.size());
         merged_mirror mirror{};
         const auto ec = glz::read<glz::opts{.format = glz::BEVE, .error_on_unknown_keys = false}>(mirror, buffer);
         expect(not ec) << glz::format_error(ec, buffer);
         return mirror;
      };

      const auto skipped = with_members_to_skip<value_skipped>();
      nullable_member nullable{};
      {
         const auto mirror = check(glz::merge{skipped, nullable, glz::obj{"e", 5}});
         expect(mirror.a == 1);
         expect(mirror.token == "unread");
         expect(mirror.maybe == 4);
         expect(mirror.b == -1);
         expect(mirror.c == 3);
         expect(not mirror.d.has_value());
         expect(mirror.e == 5);
      }
      nullable.d = 6;
      {
         const auto mirror = check(glz::merge{nullable, with_members_to_keep<value_skipped>(), glz::obj{"e", 5}});
         expect(mirror.token == "shown");
         expect(mirror.b == 9);
         expect(mirror.c == 3);
         expect(mirror.d == 6);
         expect(mirror.e == 5);
      }
   };

   // As with skip: there are no keys, and a reader locates members by position
   "structs_as_arrays keeps what skip_if would exclude"_test = [] {
      std::string buffer{};
      point_or_nothing value{};
      expect(not glz::write_beve_untagged(value, buffer));
      expect(glz::beve_size_untagged(value) == buffer.size());
      point_or_nothing mirror{-1, -1};
      expect(not glz::read_beve_untagged(mirror, buffer));
      expect(mirror.x == 0 && mirror.y == 0);
   };
};

int main() { return 0; }
