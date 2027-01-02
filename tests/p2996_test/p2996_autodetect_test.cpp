// Glaze Library
// For the license information refer to glaze.hpp
// Verifies automatic C++26 P2996 reflection detection without -DGLZ_REFLECTION26=1

#ifdef GLZ_REFLECTION26
#error "p2996_autodetect_test must compile without a predefined GLZ_REFLECTION26 macro"
#endif

#include <string>
#include <utility>

#include "glaze/glaze.hpp"
#include "ut/ut.hpp"

static_assert(GLZ_REFLECTION26 == 1);
static_assert(glz::has_reflection26);

using namespace ut;

struct autodetect_point
{
   int x{};
   int y{};
};

struct autodetect_array
{
   int values[3]{};
};

class autodetect_base
{
  public:
   autodetect_base() = default;
   explicit autodetect_base(int i) : id(i) {}
   int id = 0;
};

class autodetect_derived : public autodetect_base
{
  public:
   autodetect_derived() = default;
   autodetect_derived(int i, std::string s) : autodetect_base(i), label(std::move(s)) {}
   std::string label{};
};

enum class autodetect_mode { fast, balanced, compact };

struct autodetect_enum_opts : glz::opts
{
   bool reflect_enums = true;
};

suite p2996_autodetect = [] {
   "aggregate json round-trip"_test = [] {
      autodetect_point p{};
      expect(not glz::read_json(p, R"({"x":1,"y":2})"));
      expect(p.x == 1);
      expect(p.y == 2);
      expect(glz::write_json(p).value_or("error") == R"({"x":1,"y":2})");
   };

   "c-style array reflection"_test = [] {
      autodetect_array a{{10, 20, 30}};
      auto json = glz::write_json(a).value_or("error");
      expect(json == R"({"values":[10,20,30]})") << json;

      autodetect_array out{};
      expect(not glz::read_json(out, json));
      expect(out.values[0] == 10);
      expect(out.values[1] == 20);
      expect(out.values[2] == 30);
   };

   "non-aggregate inheritance reflection"_test = [] {
      autodetect_derived original{7, "ok"};
      auto json = glz::write_json(original).value_or("error");
      expect(json == R"({"id":7,"label":"ok"})") << json;

      autodetect_derived decoded{};
      expect(not glz::read_json(decoded, json));
      expect(decoded.id == 7);
      expect(decoded.label == "ok");
   };

   "enum reflection with expansion statements"_test = [] {
      expect(glz::enum_to_string(autodetect_mode::balanced) == "balanced");
      expect(glz::string_to_enum<autodetect_mode>("compact") == autodetect_mode::compact);

      std::string json;
      expect(not glz::write<autodetect_enum_opts{}>(autodetect_mode::fast, json));
      expect(json == "\"fast\"");

      autodetect_mode parsed{};
      expect(not glz::read<autodetect_enum_opts{}>(parsed, json));
      expect(parsed == autodetect_mode::fast);
   };
};

int main() {}
