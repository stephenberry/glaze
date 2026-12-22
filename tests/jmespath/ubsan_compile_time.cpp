// Glaze Library
// For the license information refer to glaze.hpp

// Compiled with -fsanitize=undefined (see CMakeLists.txt) and never run. JMESPath expressions and JSON pointers given
// as template arguments are parsed at compile time; under UBSan instrumentation some standard library searches stop
// being constant expressions over template parameter objects, and these instantiations then fail to compile.

#include <string>
#include <vector>

#include "glaze/glaze.hpp"
#include "glaze/json/jmespath.hpp"

struct ubsan_compile_time_doc
{
   int x{};
   std::vector<int> v{};
};

int instantiate_compile_time_paths()
{
   std::string buffer = R"({"x":1,"v":[1,2,3]})";
   int failures = 0;

   failures += !glz::get_view_json<"/x">(buffer).has_value();
   failures += !glz::get_sv_json<"/v/1">(buffer).has_value();
   failures += !glz::get_as_json<int, "/x">(buffer).has_value();
   failures += bool(glz::write_at<"/x">("2", buffer));

   std::vector<int> slice{};
   failures += bool(glz::read_jmespath<"v[0:2]">(slice, buffer));
   int first{};
   failures += bool(glz::read_jmespath<"v[0]">(first, buffer));
   ubsan_compile_time_doc doc{};
   failures += bool(glz::read_jmespath<"x">(doc.x, buffer));

   return failures;
}
