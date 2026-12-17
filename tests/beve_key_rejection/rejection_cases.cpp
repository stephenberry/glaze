// Each GLZ_REJECT_CASE_* below must FAIL to compile. The build target for each case is driven by a
// ctest entry, so a guard that stops firing turns into a failing test rather than into keys that are
// silently corrupted on a round trip.
//
// The BEVE object header declares the key type for every key: string, signed integer, or unsigned
// integer. A floating-point or complex key has no type to declare, so its raw bytes would be written
// under an integer or string header and read back as a different value. A bool key has no type to
// declare either. The cases cover each way a key type resolves to one of these (directly, through
// glz::meta at any nesting depth, glz::cast, an enum's underlying type, a duration's rep, a
// count-based time point's rep) and each container shape that writes keys (maps, pairs, ranges of
// pairs). Reads are covered for each container shape.
//
// What must keep compiling (integer, enum, string, and glz::meta-wrapped integer keys) is covered in
// beve_test.

#include <chrono>
#include <complex>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "glaze/beve.hpp"

struct price_t
{
   double value{};
   auto operator<=>(const price_t&) const = default;
};

template <>
struct glz::meta<price_t>
{
   static constexpr auto value = &price_t::value;
};

struct cast_price_t
{
   float value{};
   auto operator<=>(const cast_price_t&) const = default;
};

template <>
struct glz::meta<cast_price_t>
{
   static constexpr auto value = glz::cast<&cast_price_t::value, double>;
};

struct nested_price_t
{
   price_t inner{};
   auto operator<=>(const nested_price_t&) const = default;
};

template <>
struct glz::meta<nested_price_t>
{
   static constexpr auto value = &nested_price_t::inner;
};

enum class flag_t : bool { no, yes };

#if defined(GLZ_REJECT_CASE_FLOAT_MAP_KEY)
using tested_t = std::map<float, float>;
#elif defined(GLZ_REJECT_CASE_DOUBLE_MAP_KEY_READ)
using tested_t = std::map<double, int>;
#define GLZ_REJECT_READ
#elif defined(GLZ_REJECT_CASE_PAIR_FIRST)
using tested_t = std::pair<double, int>;
#elif defined(GLZ_REJECT_CASE_PAIR_FIRST_READ)
using tested_t = std::pair<double, int>;
#define GLZ_REJECT_READ
#elif defined(GLZ_REJECT_CASE_RANGE_OF_PAIRS)
using tested_t = std::vector<std::pair<double, double> >;
#elif defined(GLZ_REJECT_CASE_RANGE_OF_PAIRS_READ)
using tested_t = std::vector<std::pair<double, double> >;
#define GLZ_REJECT_READ
#elif defined(GLZ_REJECT_CASE_META_WRAPPED_KEY)
using tested_t = std::map<price_t, int>;
#elif defined(GLZ_REJECT_CASE_CAST_KEY)
using tested_t = std::map<cast_price_t, int>;
#elif defined(GLZ_REJECT_CASE_NESTED_META_KEY)
using tested_t = std::map<nested_price_t, int>;
#elif defined(GLZ_REJECT_CASE_DURATION_KEY)
using tested_t = std::map<std::chrono::duration<double>, int>;
#elif defined(GLZ_REJECT_CASE_TIME_POINT_KEY)
using tested_t = std::map<std::chrono::time_point<std::chrono::steady_clock, std::chrono::duration<double> >, int>;
#elif defined(GLZ_REJECT_CASE_COMPLEX_KEY)
using tested_t = std::pair<std::complex<double>, int>;
#elif defined(GLZ_REJECT_CASE_BOOL_KEY)
using tested_t = std::map<bool, int>;
#elif defined(GLZ_REJECT_CASE_BOOL_ENUM_KEY)
using tested_t = std::map<flag_t, int>;
#endif

int main()
{
   tested_t value{};
   std::string buffer{};
#if defined(GLZ_REJECT_READ)
   return int(glz::read_beve(value, buffer).ec);
#else
   return int(bool(glz::write_beve(value, buffer)));
#endif
}
