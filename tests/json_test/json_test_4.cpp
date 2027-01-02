// Glaze Library
// For the license information refer to glaze.hpp

#include <cstdio>
#include <vector>

#include "json_test_common.hpp"

struct MemberFunctionThing
{
   std::string name{};
   auto get_description() const -> std::string { return "something"; }
};

namespace glz
{
   template <>
   struct meta<MemberFunctionThing>
   {
      using T = MemberFunctionThing;
      static constexpr auto value = object("name", &T::name, "description", &T::get_description);
   };
} // namespace glz

struct struct_t
{
   uint8_t f1_{42};
   auto f1() const noexcept { return f1_; }
};

namespace glz
{
   template <>
   struct meta<struct_t>
   {
      static constexpr auto value = object("f1", &struct_t::f1);
   };
} // namespace glz

// Issue #2455: structs with many fields to test fixed_padding + prettify
struct issue2455_data
{
   int a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q, r, s, t, u, v;
};
struct issue2455_wrapper
{
   issue2455_data d;
};

struct struct_c_arrays
{
   uint16_t ints[2]{1, 2};
   float floats[1]{3.14f};

   struct glaze
   {
      using T = struct_c_arrays;
      static constexpr auto value = glz::object(&T::ints, &T::floats);
   };
};

struct struct_c_arrays_meta
{
   uint16_t ints[2]{1, 2};
   float floats[1]{3.14f};
};

template <>
struct glz::meta<struct_c_arrays_meta>
{
   using T = struct_c_arrays_meta;
   static constexpr auto value = object(&T::ints, &T::floats);
};

suite c_style_arrays = [] {
   "uint32_t c array"_test = [] {
      uint32_t arr[4] = {1, 2, 3, 4};
      std::string s{};
      expect(not glz::write_json(arr, s));
      expect(s == "[1,2,3,4]") << s;
      std::memset(arr, 0, 4 * sizeof(uint32_t));
      expect(arr[0] == 0);
      expect(!glz::read_json(arr, s));
      expect(arr[0] == 1);
      expect(arr[1] == 2);
      expect(arr[2] == 3);
      expect(arr[3] == 4);
   };

   "const double c array"_test = [] {
      const double arr[4] = {1.1, 2.2, 3.3, 4.4};
      std::string s{};
      expect(not glz::write_json(arr, s));
      expect(s == "[1.1,2.2,3.3,4.4]") << s;
   };

   "double c array"_test = [] {
      double arr[4] = {1.1, 2.2, 3.3, 4.4};
      std::string s{};
      expect(not glz::write_json(arr, s));
      expect(s == "[1.1,2.2,3.3,4.4]") << s;
      std::memset(arr, 0, 4 * sizeof(double));
      expect(arr[0] == 0.0);
      expect(!glz::read_json(arr, s));
      expect(arr[0] == 1.1);
      expect(arr[1] == 2.2);
      expect(arr[2] == 3.3);
      expect(arr[3] == 4.4);
   };

   "struct_c_arrays"_test = [] {
      struct_c_arrays obj{};
      std::string s{};
      expect(not glz::write_json(obj, s));
      expect(s == R"({"ints":[1,2],"floats":[3.14]})") << s;

      obj.ints[0] = 0;
      obj.ints[1] = 1;
      obj.floats[0] = 0.f;
      expect(!glz::read_json(obj, s));
      expect(obj.ints[0] == 1);
      expect(obj.ints[1] == 2);
      expect(obj.floats[0] == 3.14f);
   };

   "struct_c_arrays_meta"_test = [] {
      struct_c_arrays_meta obj{};
      std::string s{};
      expect(not glz::write_beve(obj, s));

      obj.ints[0] = 0;
      obj.ints[1] = 1;
      obj.floats[0] = 0.f;
      expect(!glz::read_beve(obj, s));
      expect(obj.ints[0] == 1);
      expect(obj.ints[1] == 2);
      expect(obj.floats[0] == 3.14f);
   };
};

struct sum_hash_obj_t
{
   int aa{};
   int aab{};
   int cab{};
   int zac{};
};

template <>
struct glz::meta<sum_hash_obj_t>
{
   using T = sum_hash_obj_t;
   static constexpr auto value = object(&T::aa, &T::aab, &T::cab, &T::zac);
};

suite sum_hash_obj_test = [] {
   "sum_hash_obj"_test = [] {
      sum_hash_obj_t obj{};
      const auto s = glz::write_json(obj).value_or("error");
      expect(s == R"({"aa":0,"aab":0,"cab":0,"zac":0})");
      expect(!glz::read_json(obj, s));
   };
};

struct write_precision_t
{
   double pi = std::numbers::pi_v<double>;

   struct glaze
   {
      using T = write_precision_t;
      static constexpr auto value = glz::object("pi", glz::write_float32<&T::pi>);
   };
};

struct float_opts : glz::opts
{
   glz::float_precision float_max_write_precision{};
};

struct mixed_write_precision_t
{
   double f32 = std::numbers::pi_v<double>;
   double f64 = std::numbers::pi_v<double>;
   double full = std::numbers::pi_v<double>;

   struct glaze
   {
      using T = mixed_write_precision_t;
      static constexpr auto value = glz::object("f32", glz::write_float32<&T::f32>, "f64", glz::write_float64<&T::f64>,
                                                "full", glz::write_float_full<&T::full>);
   };
};

struct conversions_opts : glz::opts
{
   bool allow_conversions = true;
};

suite set_opt_tests = [] {
   "set_opt adds a missing inheritable option"_test = [] {
      static constexpr auto conversions = glz::set_opt<glz::opts{}, glz::allow_conversions_opt_tag{}>(false);
      static_assert(!glz::check_allow_conversions(conversions));

      static constexpr auto precision =
         glz::set_opt<glz::opts{}, glz::float_max_write_precision_opt_tag{}>(glz::float_precision::float32);
      static_assert(glz::check_float_max_write_precision(precision) == glz::float_precision::float32);
   };

   "set_opt updates an existing inheritable option"_test = [] {
      static constexpr auto conversions = glz::set_opt<conversions_opts{}, glz::allow_conversions_opt_tag{}>(false);
      static_assert(std::same_as<std::remove_cv_t<decltype(conversions)>, conversions_opts>);
      static_assert(!conversions.allow_conversions);

      static constexpr auto precision =
         glz::set_opt<float_opts{}, glz::float_max_write_precision_opt_tag{}>(glz::float_precision::float64);
      static_assert(std::same_as<std::remove_cv_t<decltype(precision)>, float_opts>);
      static_assert(precision.float_max_write_precision == glz::float_precision::float64);
   };
};

suite max_write_precision_tests = [] {
   "max_write_precision"_test = [] {
      double pi = std::numbers::pi_v<double>;
      std::string json_double = glz::write_json(pi).value_or("error");

      constexpr float_opts options{{}, glz::float_precision::float32};
      std::string json_float = glz::write<options>(pi).value_or("error");
      expect(json_double != json_float);
      expect(json_float == glz::write_json(std::numbers::pi_v<float>));
      expect(!glz::read_json(pi, json_float));

      std::vector<double> double_array{pi, 2 * pi};
      json_double = glz::write_json(double_array).value_or("error");
      json_float = glz::write<options>(double_array).value_or("error");
      expect(json_double != json_float);
      expect(json_float == glz::write_json(std::array{std::numbers::pi_v<float>, 2 * std::numbers::pi_v<float>}));
      expect(!glz::read_json(double_array, json_float));
   };

   "write_precision_t"_test = [] {
      write_precision_t obj{};
      std::string json_float = glz::write<float_opts{}>(obj).value_or("error");
      expect(json_float == R"({"pi":3.1415927})") << json_float;
   };

   "write_float wrappers with default opts"_test = [] {
      write_precision_t obj{};
      std::string json = glz::write_json(obj).value_or("error");
      expect(json == R"({"pi":3.1415927})") << json;

      mixed_write_precision_t mixed{};
      json = glz::write_json(mixed).value_or("error");
      expect(json == R"({"f32":3.1415927,"f64":3.141592653589793,"full":3.141592653589793})") << json;

      // The wrappers override a float_max_write_precision set in a custom options struct
      json = glz::write<float_opts{{}, glz::float_precision::float32}>(mixed).value_or("error");
      expect(json == R"({"f32":3.1415927,"f64":3.141592653589793,"full":3.141592653589793})") << json;

      expect(!glz::read_json(mixed, R"({"f32":1.5,"f64":2.5,"full":3.5})"));
      expect(mixed.f32 == 1.5 && mixed.f64 == 2.5 && mixed.full == 3.5);
   };

   "float32 narrowing of finite values beyond float's range"_test = [] {
      constexpr float_opts options{{}, glz::float_precision::float32};
      constexpr auto dbl_max = std::numeric_limits<double>::max();
      for (const double v : {3.4028235999999999e+38, 1e39, -1e39, 1e100, dbl_max, -dbl_max}) {
         const auto json = glz::write<options>(v).value_or("error");
         expect(json == glz::write_json(v).value_or("error")) << json;
         double back{};
         expect(!glz::read_json(back, json)) << json;
         expect(back == v) << json;
      }

      // Values that narrow to a finite float are still written at float precision
      constexpr auto flt_max = double(std::numeric_limits<float>::max());
      expect(glz::write<options>(flt_max).value_or("error") == "3.4028235E38");
      expect(glz::write<options>(-flt_max).value_or("error") == "-3.4028235E38");

      // Non-finite values are still written as null
      expect(glz::write<options>(std::numeric_limits<double>::infinity()).value_or("error") == "null");
      expect(glz::write<options>(-std::numeric_limits<double>::infinity()).value_or("error") == "null");
      expect(glz::write<options>(std::numeric_limits<double>::quiet_NaN()).value_or("error") == "null");

      write_precision_t obj{1e100};
      const auto json = glz::write<float_opts{}>(obj).value_or("error");
      expect(json == R"({"pi":1E100})") << json;
      write_precision_t back{};
      expect(!glz::read_json(back, json));
      expect(back.pi == 1e100);
   };
};

// float_format option structs for testing various format specifiers
struct float_format_2f : glz::opts
{
   static constexpr std::string_view float_format = "{:.2f}";
};

struct float_format_0f : glz::opts
{
   static constexpr std::string_view float_format = "{:.0f}";
};

struct float_format_6f : glz::opts
{
   static constexpr std::string_view float_format = "{:.6f}";
};

struct float_format_2e : glz::opts
{
   static constexpr std::string_view float_format = "{:.2e}";
};

struct float_format_4E : glz::opts
{
   static constexpr std::string_view float_format = "{:.4E}";
};

struct float_format_6g : glz::opts
{
   static constexpr std::string_view float_format = "{:.6g}";
};

struct float_format_high_precision : glz::opts
{
   // High precision to test buffer resize path (exceeds 64 byte pre-allocation)
   static constexpr std::string_view float_format = "{:.80f}";
};

struct float_format_coordinates
{
   double lat;
   double lon;
};

struct float_format_mixed_t
{
   int count;
   double value;
   std::string name;
};

suite float_format_tests = [] {
   // === Basic formatting tests ===

   "float_format_fixed_2_decimals"_test = [] {
      double pi = std::numbers::pi_v<double>;
      std::string json = glz::write<float_format_2f{}>(pi).value_or("error");
      expect(json == "3.14") << json;
   };

   "float_format_fixed_6_decimals"_test = [] {
      double pi = std::numbers::pi_v<double>;
      std::string json = glz::write<float_format_6f{}>(pi).value_or("error");
      expect(json == "3.141593") << json;
   };

   "float_format_fixed_0_decimals"_test = [] {
      double value = 3.7;
      std::string json = glz::write<float_format_0f{}>(value).value_or("error");
      expect(json == "4") << json;

      value = 3.2;
      json = glz::write<float_format_0f{}>(value).value_or("error");
      expect(json == "3") << json;
   };

   "float_format_scientific_lowercase"_test = [] {
      double value = 1234567.89;
      std::string json = glz::write<float_format_2e{}>(value).value_or("error");
      expect(json == "1.23e+06") << json;
   };

   "float_format_scientific_uppercase"_test = [] {
      double value = 1234567.89;
      std::string json = glz::write<float_format_4E{}>(value).value_or("error");
      expect(json == "1.2346E+06") << json;
   };

   "float_format_general"_test = [] {
      double value = 0.000123456;
      std::string json = glz::write<float_format_6g{}>(value).value_or("error");
      expect(json == "0.000123456") << json;

      value = 1234567.89;
      json = glz::write<float_format_6g{}>(value).value_or("error");
      expect(json == "1.23457e+06") << json;
   };

   // === Rounding behavior tests ===

   "float_format_rounding_up"_test = [] {
      double value = 45.9999999999;
      std::string json = glz::write<float_format_2f{}>(value).value_or("error");
      expect(json == "46.00") << json;

      json = glz::write<float_format_0f{}>(value).value_or("error");
      expect(json == "46") << json;
   };

   "float_format_rounding_down"_test = [] {
      double value = 16.0000000001;
      std::string json = glz::write<float_format_2f{}>(value).value_or("error");
      expect(json == "16.00") << json;
   };

   "float_format_rounding_half"_test = [] {
      double value = 2.5;
      std::string json = glz::write<float_format_0f{}>(value).value_or("error");
      // Banker's rounding or round half to even
      expect(json == "2" || json == "3") << json;

      value = 3.5;
      json = glz::write<float_format_0f{}>(value).value_or("error");
      expect(json == "4" || json == "3") << json;
   };

   // === Edge case value tests ===

   "float_format_zero"_test = [] {
      double value = 0.0;
      std::string json = glz::write<float_format_2f{}>(value).value_or("error");
      expect(json == "0.00") << json;

      json = glz::write<float_format_2e{}>(value).value_or("error");
      expect(json == "0.00e+00") << json;
   };

   "float_format_negative_zero"_test = [] {
      double value = -0.0;
      std::string json = glz::write<float_format_2f{}>(value).value_or("error");
      expect(json == "-0.00" || json == "0.00") << json;
   };

   "float_format_negative_values"_test = [] {
      double value = -3.14159;
      std::string json = glz::write<float_format_2f{}>(value).value_or("error");
      expect(json == "-3.14") << json;

      json = glz::write<float_format_2e{}>(value).value_or("error");
      expect(json == "-3.14e+00") << json;
   };

   "float_format_very_small"_test = [] {
      double value = 0.000000123;
      std::string json = glz::write<float_format_2e{}>(value).value_or("error");
      expect(json == "1.23e-07") << json;

      json = glz::write<float_format_6g{}>(value).value_or("error");
      expect(json == "1.23e-07") << json;
   };

   "float_format_very_large"_test = [] {
      double value = 1.23e15;
      std::string json = glz::write<float_format_2e{}>(value).value_or("error");
      expect(json == "1.23e+15") << json;

      json = glz::write<float_format_0f{}>(value).value_or("error");
      expect(json == "1230000000000000") << json;
   };

   // === Float type (32-bit) tests ===

   "float_format_float32_basic"_test = [] {
      float pi = std::numbers::pi_v<float>;
      std::string json = glz::write<float_format_2f{}>(pi).value_or("error");
      expect(json == "3.14") << json;
   };

   "float_format_float32_scientific"_test = [] {
      float value = 1.23e10f;
      std::string json = glz::write<float_format_2e{}>(value).value_or("error");
      expect(json == "1.23e+10") << json;
   };

   "float_format_float32_negative"_test = [] {
      float value = -2.5f;
      std::string json = glz::write<float_format_2f{}>(value).value_or("error");
      expect(json == "-2.50") << json;
   };

   // === Buffer handling tests ===

   "float_format_high_precision_buffer_resize"_test = [] {
      // This tests the buffer resize path - output exceeds 64 byte pre-allocation
      double pi = std::numbers::pi_v<double>;
      std::string json = glz::write<float_format_high_precision{}>(pi).value_or("error");
      expect(json.size() > 64) << "Expected output > 64 chars, got: " << json.size();
      expect(json.starts_with("3.14159265358979")) << json;
   };

   "float_format_into_preallocated_string"_test = [] {
      double pi = std::numbers::pi_v<double>;
      std::string buffer;
      buffer.reserve(100);
      auto ec = glz::write<float_format_2f{}>(pi, buffer);
      expect(!ec) << "Expected no error";
      expect(buffer == "3.14") << buffer;
   };

   // === Container tests ===

   "float_format_vector"_test = [] {
      std::vector<double> values{3.14159, 2.71828, 1.41421};
      std::string json = glz::write<float_format_2f{}>(values).value_or("error");
      expect(json == R"([3.14,2.72,1.41])") << json;
   };

   "float_format_array_fixed"_test = [] {
      std::array<double, 3> values{1.111, 2.222, 3.333};
      std::string json = glz::write<float_format_2f{}>(values).value_or("error");
      expect(json == R"([1.11,2.22,3.33])") << json;
   };

   "float_format_nested_array"_test = [] {
      std::vector<std::vector<double>> matrix{{1.1, 2.2}, {3.3, 4.4}};
      std::string json = glz::write<float_format_2f{}>(matrix).value_or("error");
      expect(json == R"([[1.10,2.20],[3.30,4.40]])") << json;
   };

   // === Object tests ===

   "float_format_object"_test = [] {
      float_format_coordinates point{16.0000000001, 45.9999999999};
      std::string json = glz::write<float_format_2f{}>(point).value_or("error");
      expect(json == R"({"lat":16.00,"lon":46.00})") << json;
   };

   "float_format_map"_test = [] {
      std::map<std::string, double> data{{"pi", 3.14159}, {"e", 2.71828}};
      std::string json = glz::write<float_format_2f{}>(data).value_or("error");
      expect(json == R"({"e":2.72,"pi":3.14})") << json;
   };

   // === Default behavior (no float_format) still works ===

   "float_format_default_unchanged"_test = [] {
      double pi = std::numbers::pi_v<double>;
      std::string json_default = glz::write_json(pi).value_or("error");
      std::string json_formatted = glz::write<float_format_2f{}>(pi).value_or("error");

      // Default should have full precision
      expect(json_default.size() > json_formatted.size())
         << "Default: " << json_default << ", Formatted: " << json_formatted;
      expect(json_default == "3.141592653589793") << json_default;
   };

   // === Mixed integer and float in objects ===

   "float_format_mixed_types"_test = [] {
      float_format_mixed_t obj{42, 3.14159, "test"};
      std::string json = glz::write<float_format_2f{}>(obj).value_or("error");
      expect(json == R"({"count":42,"value":3.14,"name":"test"})") << json;
   };
};

// === Per-member float_format wrapper tests ===

struct per_member_float_format_t
{
   double value{3.14159265358979};
   float other{2.71828f};
};

template <>
struct glz::meta<per_member_float_format_t>
{
   using T = per_member_float_format_t;
   static constexpr auto value =
      glz::object("value", glz::float_format<&T::value, "{:.2f}">, "other", glz::float_format<&T::other, "{:.4f}">);
};

struct mixed_member_format_t
{
   double formatted{std::numbers::pi_v<double>};
   double unformatted{std::numbers::e_v<double>};
   int count{42};
};

template <>
struct glz::meta<mixed_member_format_t>
{
   using T = mixed_member_format_t;
   static constexpr auto value = glz::object("formatted", glz::float_format<&T::formatted, "{:.3f}">, "unformatted",
                                             &T::unformatted, "count", &T::count);
};

struct scientific_format_t
{
   double large{1234567.89};
   double small_val{0.000123456}; // "small" is a macro on Windows (rpcndr.h)
};

template <>
struct glz::meta<scientific_format_t>
{
   using T = scientific_format_t;
   static constexpr auto value =
      glz::object("large", glz::float_format<&T::large, "{:.2e}">, "small", glz::float_format<&T::small_val, "{:.3E}">);
};

suite float_format_wrapper_tests = [] {
   "float_format_wrapper_basic_write"_test = [] {
      per_member_float_format_t obj{};
      std::string json;
      auto ec = glz::write_json(obj, json);
      expect(!ec) << glz::format_error(ec, json);
      expect(json == R"({"value":3.14,"other":2.7183})") << json;
   };

   "float_format_wrapper_basic_read"_test = [] {
      per_member_float_format_t obj{};
      std::string input = R"({"value":1.5,"other":2.5})";
      auto ec = glz::read_json(obj, input);
      expect(!ec) << glz::format_error(ec, input);
      expect(obj.value == 1.5);
      expect(obj.other == 2.5f);
   };

   "float_format_wrapper_roundtrip"_test = [] {
      per_member_float_format_t obj{123.456789, 9.87654f};
      std::string json;
      expect(!glz::write_json(obj, json));
      // Written with format, read back should work
      per_member_float_format_t obj2{};
      expect(!glz::read_json(obj2, json));
      // Values will be truncated due to formatting
      expect(std::abs(obj2.value - 123.46) < 0.01);
      expect(std::abs(obj2.other - 9.8765f) < 0.0001f);
   };

   "float_format_wrapper_mixed_members"_test = [] {
      mixed_member_format_t obj{};
      std::string json;
      expect(!glz::write_json(obj, json));
      // formatted uses 3 decimal places, unformatted has full precision
      expect(json.find("\"formatted\":3.142") != std::string::npos) << json;
      expect(json.find("\"count\":42") != std::string::npos) << json;
   };

   "float_format_wrapper_mixed_read"_test = [] {
      mixed_member_format_t obj{};
      std::string input = R"({"formatted":1.5,"unformatted":2.5,"count":100})";
      expect(!glz::read_json(obj, input));
      expect(obj.formatted == 1.5);
      expect(obj.unformatted == 2.5);
      expect(obj.count == 100);
   };

   "float_format_wrapper_scientific"_test = [] {
      scientific_format_t obj{};
      std::string json;
      expect(!glz::write_json(obj, json));
      // Check scientific notation format
      expect(json.find("1.23e+06") != std::string::npos || json.find("1.23e+6") != std::string::npos) << json;
      expect(json.find("1.235E-04") != std::string::npos || json.find("1.235E-4") != std::string::npos) << json;
   };

   "float_format_wrapper_read_scientific"_test = [] {
      scientific_format_t obj{};
      std::string input = R"({"large":1e6,"small":1e-6})";
      expect(!glz::read_json(obj, input));
      expect(obj.large == 1e6);
      expect(obj.small_val == 1e-6);
   };

   "float_format_wrapper_negative_values"_test = [] {
      per_member_float_format_t obj{-123.456789, -9.87654f};
      std::string json;
      expect(!glz::write_json(obj, json));
      expect(json == R"({"value":-123.46,"other":-9.8765})") << json;
   };

   "float_format_wrapper_zero"_test = [] {
      per_member_float_format_t obj{0.0, 0.0f};
      std::string json;
      expect(!glz::write_json(obj, json));
      expect(json == R"({"value":0.00,"other":0.0000})") << json;
   };

   "float_format_wrapper_special_values"_test = [] {
      per_member_float_format_t obj{std::numeric_limits<double>::infinity(), -std::numeric_limits<float>::infinity()};
      std::string json;
      expect(!glz::write_json(obj, json));
      // std::format handles infinity
      expect(json.find("inf") != std::string::npos) << json;
   };
};

struct short_keys_t
{
   int a = 1;
   int aa = 2;
   int ab = 3;
   int ba = 4;
   int bab = 5;
   int aaa = 6;
   int cab = 7;
   int bca = 8;
   int cca = 9;
};

suite short_keys_tests = [] {
   "short_keys"_test = [] {
      short_keys_t obj{};
      std::string s{};
      expect(not glz::write_json(obj, s));
      expect(s == R"({"a":1,"aa":2,"ab":3,"ba":4,"bab":5,"aaa":6,"cab":7,"bca":8,"cca":9})") << s;
      expect(!glz::read_json(obj, s));
   };
};

struct long_keys_t
{
   int axxxxxxxxxx = 1;
   int aaxxxxxxxxxx = 2;
   int abxxxxxxxxxx = 3;
   int baxxxxxxxxxx = 4;
   int babxxxxxxxxxx = 5;
   int aaaxxxxxxxxxx = 6;
   int cabxxxxxxxxxx = 7;
   int bcaxxxxxxxxxx = 8;
   int ccaxxxxxxxxxx = 9;
};

suite long_keys_tests = [] {
   "long_keys"_test = [] {
      long_keys_t obj{};
      std::string s{};
      expect(not glz::write_json(obj, s));
      expect(!glz::read_json(obj, s));
   };
};

struct skip_obj
{
   struct glaze
   {
      using T = skip_obj;
      static constexpr auto value = glz::object("str", glz::skip{}, "opt", glz::skip{});
   };
};

suite skip_tests = [] {
   "skip"_test = [] {
      skip_obj obj{};
      std::string_view json = R"({"str":"hello","opt":null})";
      expect(!glz::read_json(obj, json));
      expect(glz::write_json(obj) == "{}");
   };
};

struct specify_only_skip_obj
{
   int i{1};
   int j{2};
   int k{3};
};

template <>
struct glz::meta<specify_only_skip_obj>
{
   static constexpr bool skip(const std::string_view key, const meta_context&) { return key == "j"; }
};

suite specify_only_skip_obj_tests = [] {
   "skip_only_one"_test = [] {
      specify_only_skip_obj obj{};
      expect(glz::write_json(obj) == R"({"i":1,"k":3})") << glz::write_json(obj).value();
   };
};

struct skip_hidden_elements
{
   int i{1};
   int hidden_j{2};
   int hidden_k{3};
   int l{4};
};

template <>
struct glz::meta<skip_hidden_elements>
{
   static constexpr bool skip(const std::string_view key, const meta_context&)
   {
      return key.starts_with(std::string_view{"hidden"});
   }
};

suite skip_hidden_elements_tests = [] {
   "skip_hidden_elements"_test = [] {
      skip_hidden_elements obj{};
      expect(glz::write_json(obj) == R"({"i":1,"l":4})") << glz::write_json(obj).value();
   };
};

struct skip_first_and_last
{
   int i{1};
   int hidden_j{2};
   int hidden_k{3};
   int l{4};
};

template <>
struct glz::meta<skip_first_and_last>
{
   static constexpr bool skip(const std::string_view key, const meta_context&) { return key == "i" || key == "l"; }
};

suite skip_first_and_last_tests = [] {
   "skip_first_and_last_tests"_test = [] {
      skip_first_and_last obj{};
      expect(glz::write_json(obj) == R"({"hidden_j":2,"hidden_k":3})") << glz::write_json(obj).value();
   };
};

// A skipped field is not part of the parse or the serialization, so neither direction may instantiate
// its reader or writer -- a field can only be skipped for being unserializable if skipping it stops
// the build from demanding a serializer for it (issue #2780).
class opaque_field_t
{
   int value_{7};

  public:
   opaque_field_t() = default;
   int value() const { return value_; }
};

struct holds_opaque_field
{
   int i{1};
   opaque_field_t opaque{};
   std::string s{"end"};
};

template <>
struct glz::meta<holds_opaque_field>
{
   static constexpr bool skip(const std::string_view key, const meta_context&) { return key == "opaque"; }
};

suite skip_unserializable_field_tests = [] {
   "skipped field needs no serializer"_test = [] {
      holds_opaque_field obj{};
      expect(glz::write_json(obj) == R"({"i":1,"s":"end"})") << glz::write_json(obj).value();

      holds_opaque_field parsed{};
      expect(!glz::read_json(parsed, R"({"i":9,"opaque":{"value":1},"s":"tail"})"));
      expect(parsed.i == 9);
      expect(parsed.s == "tail");
      expect(parsed.opaque.value() == 7);
   };

   "a skipped key is not a missing key"_test = [] {
      holds_opaque_field parsed{};
      expect(!glz::read<glz::opts{.error_on_missing_keys = true}>(parsed, R"({"i":9,"s":"tail"})"));
      expect(parsed.i == 9);
   };
};

template <size_t N>
struct FixedName
{
   std::array<char, N> buf;
   uint16_t len{};

   struct glaze
   {
      // If you change this to an lvalue then this will cause stack overflow errors and is difficult to diagnose
      // A const lvalue will work as intended
      static constexpr auto value = [](FixedName&& self) -> auto {
         return std::string_view(self.buf.data(), self.len);
      };
   };
};

struct Address
{
   std::string test = "Hello";
};

template <>
struct glz::meta<Address>
{
   static constexpr auto value = [](Address& self) -> FixedName<10> {
      FixedName<10> val;
      std::memcpy(val.buf.data(), self.test.data(), self.test.size() + 1);
      val.len = uint16_t(self.test.size());
      return val;
   };
};

suite stack_allocated_string = [] {
   "stack_allocated_string"_test = [] {
      Address obj{};
      std::string s = glz::write_json(obj).value_or("error");
      expect(s == R"("Hello")");
   };
};

struct price_t
{
   uint64_t price{};
   uint64_t volume{};
};

struct ticker_t
{
   uint64_t time{};
   std::string exchange{};
   std::string symbol{};
   std::vector<price_t> asks{};
   std::vector<price_t> bids{};
   uint64_t price{};
   uint64_t volume{};
   uint64_t open_interest{};
   uint64_t ceiling{};
   uint64_t floor{};
};

suite ticker_tests = [] {
   std::string json = R"({
  "time": 1686621452000000000,
  "exchange": "SHFE",
  "symbol": "rb2310",
  "asks": [
    {
      "price": 3698,
      "volume": 2882
    }
  ],
  "bids": [
    {
      "price": 3693,
      "volume": 789
    }
  ],
  "price": 3693,
  "volume": 820389,
  "open_interest": 1881506,
  "ceiling": 4075,
  "floor": 3268
})";

   "ticker_t"_test = [&] {
      ticker_t obj{};

      const auto ec = glz::read_json(obj, json);
      expect(!ec) << glz::format_error(ec, json);
      std::string s = glz::write_json(obj).value_or("error");
      expect(s == glz::minify_json(json)) << s;
   };

   "vector<ticker_t>"_test = [&] {
      std::vector<ticker_t> v{};
      v.resize(4);
      for (size_t i = 0; i < v.size(); ++i) {
         expect(!glz::read_json(v[i], json));
      }

      std::string s = glz::write_json(v).value_or("error");
      const auto ec = glz::read_json(v, s);
      expect(!ec) << glz::format_error(ec, s);
   };
};

struct my_float_struct
{
   float f;
};

suite single_float_struct = [] {
   "single_float_struct"_test = [] {
      std::vector<uint8_t> buf;
      my_float_struct obj{};
      expect(not glz::write_json(obj, buf));
      std::string out{};
      out.resize(buf.size());
      std::memcpy(out.data(), buf.data(), buf.size());
      expect(out == R"({"f":0})") << out;
   };
};

struct raw_struct
{
   std::string str{};
   Color color{};
};

template <>
struct glz::meta<raw_struct>
{
   using T = raw_struct;
   static constexpr auto value = object("str", glz::unquoted<&T::str>, "color", glz::unquoted<&T::color>);
};

suite raw_test = [] {
   "raw"_test = [] {
      raw_struct obj{.str = R"("Hello")", .color = Color::Blue};
      expect(glz::write_json(obj) == R"({"str":"Hello","color":Blue})");
   };
};

struct bools_as_numbers_struct
{
   bool a{};
   bool b{};
   bool c{};
   bool d{};

   struct glaze
   {
      using T = bools_as_numbers_struct;
      static constexpr auto value =
         glz::object("a", glz::bools_as_numbers<&T::a>, "b", glz::bools_as_numbers<&T::b>, &T::c, &T::d);
   };
};

suite bools_as_numbers_test = [] {
   struct bools_as_numbers_opts : glz::opts
   {
      bool bools_as_numbers = true;
   };

   "bools_as_numbers"_test = [] {
      std::string s = R"({"a":1,"b":0,"c":true,"d":false})";
      bools_as_numbers_struct obj{};
      expect(!glz::read_json(obj, s));
      expect(obj.a == true);
      expect(obj.b == false);
      expect(glz::write_json(obj) == s);
   };

   "bools_as_numbers_array"_test = [] {
      std::string s = R"([1,0,1,0])";
      std::array<bool, 4> obj{};
      constexpr bools_as_numbers_opts opts{};
      expect(!glz::read<opts>(obj, s));
      expect(glz::write<opts>(obj) == s);
   };

   "bools_as_numbers_vector"_test = [] {
      std::string s = R"([1,0,1,0])";
      std::vector<bool> obj{};
      constexpr bools_as_numbers_opts opts{};
      expect(!glz::read<opts>(obj, s));
      expect(glz::write<opts>(obj) == s);
   };
};

struct partial_struct
{
   std::string string{};
   int32_t integer{};
};

suite read_allocated_tests = [] {
   static constexpr glz::opts partial{.partial_read = true};

   "partial_read tuple"_test = [] {
      std::string s = R"(["hello",88,"a string we don't care about"])";
      std::tuple<std::string, int> obj{};
      expect(!glz::read<partial>(obj, s));
      expect(std::get<0>(obj) == "hello");
      expect(std::get<1>(obj) == 88);
   };

   "partial_read vector"_test = [] {
      std::string s = R"([1,2,3,4,5])";
      std::vector<int> v(2);
      expect(!glz::read<partial>(v, s));
      expect(v.size() == 2);
      expect(v[0] == 1);
      expect(v[1] == 2);
   };

   "partial_read map"_test = [] {
      std::string s = R"({"1":1,"2":2,"3":3})";
      std::map<std::string, int> obj{{"2", 0}};
      expect(!glz::read<partial>(obj, s));
      expect(obj.size() == 1);
      expect(obj.at("2") == 2);
   };

   "partial_read partial_struct"_test = [] {
      std::string s = R"({"integer":400,"string":"ha!",ignore})";
      partial_struct obj{};
      expect(!glz::read<glz::opts{.partial_read = true}>(obj, s));
      expect(obj.string == "ha!");
      expect(obj.integer == 400);
   };

   "partial_read partial_struct, error_on_unknown_keys = false"_test = [] {
      std::string s = R"({"skip":null,"integer":400,"string":"ha!",ignore})";
      partial_struct obj{};
      expect(!glz::read<glz::opts{.error_on_unknown_keys = false, .partial_read = true}>(obj, s));
      expect(obj.string == "ha!");
      expect(obj.integer == 400);
   };

   "nested partial_struct"_test = [] {
      std::map<std::string, partial_struct> obj{{"one", {"ONE", 1}}, {"two", {"TWO", 2}}};
      std::string s = R"({"zero":{}, "one":{"skip":null,"integer":400,"string":"ha!","skip again":[1,2,3]}})";
      auto ec = glz::read<glz::opts{.error_on_unknown_keys = false, .partial_read = true}>(obj, s);
      expect(!ec) << glz::format_error(ec, s);
      expect(obj.at("one").string == "ha!");
      expect(obj.at("one").integer == 400);
   };
};

struct Trade
{
   int64_t T{};
   char s[16];
};

template <>
struct glz::meta<Trade>
{
   using T = Trade;
   static constexpr auto value = object(&T::T, &T::s);
};

suite raw_char_buffer_tests = [] {
   "binance_trade"_test = [] {
      const auto* payload = R"(
            {
                "T": 123456788,
                "s": "ETHBTC"
            }
        )";
      auto result = glz::read_json<Trade>(payload);
      expect(result.has_value()) << glz::format_error(result, payload);
   };
};

struct single_symbol_info_js
{
   std::string symbol;
   std::string contractType;
   std::vector<std::unordered_map<std::string, std::variant<std::string, int64_t>>> filters;
};

suite error_on_missing_keys_symbols_tests = [] {
   "error_on_missing_keys_symbols"_test = [] {
      std::string_view payload = R"(
              {
                  "symbol": "BTCUSDT",
                  "contractType": "PERPETUAL",
                  "filters": [
                      {
                          "filterType": "PRICE_FILTER",
                          "minPrice": "0.01",
                          "maxPrice": "1000000",
                          "tickSize": "0.01"
                      },
                      {
                          "filterType": "MAX_NUM_ORDERS",
                          "maxNumOrders": 200
                      },
                      {
                          "filterType": "MAX_NUM_ALGO_ORDERS",
                          "maxNumAlgoOrders": 5
                      },
                      {
                          "filterType": "MAX_NUM_ICEBERG_ORDERS",
                          "maxNumIcebergOrders": 10
                      },
                      {
                          "filterType": "MAX_POSITION",
                          "maxPosition": 1000000
                      }
                  ]
              }
          )";

      single_symbol_info_js result;
      auto ec = glz::read<glz::opts{
                             .error_on_unknown_keys = false,
                             .error_on_missing_keys = true,
                          },
                          single_symbol_info_js>(result, payload);
      expect(not ec);
   };
};

// Test for https://github.com/stephenberry/glaze/issues/2279
// error_on_missing_keys should not require fields that are skipped via meta::skip
struct skip_on_parse_t
{
   std::string name{};
   int skipped_field{};
   int normal_field{};
};

template <>
struct glz::meta<skip_on_parse_t>
{
   using T = skip_on_parse_t;
   static constexpr auto value = object(&T::name, &T::skipped_field, &T::normal_field);

   static constexpr bool skip(const std::string_view key, const glz::meta_context& ctx)
   {
      return key == "skipped_field" && ctx.op == glz::operation::parse;
   }
};

suite error_on_missing_keys_with_skip_tests = [] {
   "error_on_missing_keys with meta::skip - skipped field missing from JSON"_test = [] {
      // When a field is skipped via meta::skip for parse, it should not be required
      // even when error_on_missing_keys is set
      skip_on_parse_t obj;
      obj.skipped_field = 42;
      std::string json = R"({"name":"test","normal_field":100})"; // skipped_field not in JSON
      constexpr glz::opts opts{.error_on_missing_keys = true};
      auto ec = glz::read<opts>(obj, json);
      expect(!ec) << glz::format_error(ec, json);
      expect(obj.name == "test");
      expect(obj.skipped_field == 42); // Unchanged, field was skipped
      expect(obj.normal_field == 100);
   };

   "error_on_missing_keys with meta::skip - required field missing"_test = [] {
      // Ensure that non-skipped fields are still required
      skip_on_parse_t obj;
      std::string json = R"({"name":"test"})"; // normal_field missing
      constexpr glz::opts opts{.error_on_missing_keys = true};
      auto ec = glz::read<opts>(obj, json);
      expect(ec == glz::error_code::missing_key);
   };

   "error_on_missing_keys with meta::skip - skipped field present in JSON"_test = [] {
      // When skipped field is present, it should be skipped (not parsed)
      skip_on_parse_t obj;
      obj.skipped_field = 42;
      std::string json = R"({"name":"test","skipped_field":999,"normal_field":100})";
      constexpr glz::opts opts{.error_on_missing_keys = true};
      auto ec = glz::read<opts>(obj, json);
      expect(!ec) << glz::format_error(ec, json);
      expect(obj.name == "test");
      expect(obj.skipped_field == 42); // Unchanged because field is skipped during parse
      expect(obj.normal_field == 100);
   };

   // A skip() that only fires on parse excludes nothing from serialization, so the writer places its
   // separators at compile time as if no skip existed. Every field must still be written, with commas
   // between all of them.
   "meta::skip on parse leaves serialization untouched"_test = [] {
      skip_on_parse_t obj{"test", 42, 100};
      expect(glz::write_json(obj) == R"({"name":"test","skipped_field":42,"normal_field":100})")
         << glz::write_json(obj).value();

      // Prettified output carries the separators through indentation and newlines, so it is worth
      // confirming that the statically placed ones land there too
      std::string pretty{};
      expect(!glz::write<glz::opts{.prettify = true}>(obj, pretty));
      expect(pretty == R"({
   "name": "test",
   "skipped_field": 42,
   "normal_field": 100
})") << pretty;
   };
};

struct large_struct_t
{
   bool a = false;
   bool b = false;
   bool c = false;
   bool d = false;
   bool e = false;
   bool f = false;
   bool g = false;
   bool h = false;
   bool i = false;
   bool j = false;
   bool k = false;
   bool l = false;
   bool m = false;
   bool n = false;
   bool o = false;
   bool p = false;
   bool q = false;
   bool r = false;
   bool s = false;
   bool t = false;
   bool u = false;
   bool v = false;
   bool w = false;
   bool x = false;
   bool y = false;
   bool z = false;
   bool one = false;
   bool two = false;
   bool three = false;
   bool four = false;
   bool five = false;
   bool six = false;
   bool seven = false;
};

template <>
struct glz::meta<large_struct_t>
{
   using T = large_struct_t;
   static constexpr auto value =
      object(&T::a, &T::b, &T::c, &T::d, &T::e, &T::f, &T::g, &T::h, &T::i, &T::j, &T::k, &T::l, &T::m, &T::n, &T::o,
             &T::p, &T::q, &T::r, &T::s, &T::t, &T::u, &T::v, &T::w, &T::x, &T::y, &T::z, &T::one, &T::two, &T::three,
             &T::four, &T::five, &T::six, &T::seven);
};

suite large_struct_tests = [] {
   "large_struct"_test = [] {
      large_struct_t obj{};
      std::string s = glz::write_json(obj).value_or("error");
      expect(
         s ==
         R"({"a":false,"b":false,"c":false,"d":false,"e":false,"f":false,"g":false,"h":false,"i":false,"j":false,"k":false,"l":false,"m":false,"n":false,"o":false,"p":false,"q":false,"r":false,"s":false,"t":false,"u":false,"v":false,"w":false,"x":false,"y":false,"z":false,"one":false,"two":false,"three":false,"four":false,"five":false,"six":false,"seven":false})")
         << s;
      expect(not glz::read_json(obj, s));
   };
};

struct thread_msg
{
   uint64_t id{};
   std::string val{};
};

suite threading_tests = [] {
   "threading"_test = [] {
      auto serialize = [](const auto& msg) {
         std::vector<uint8_t> buf{};
         if (glz::write_json(msg, buf)) {
            std::abort();
         }
         buf.push_back('\0');
         return buf;
      };

      auto deserialize = [](std::vector<uint8_t>&& stream) -> std::optional<thread_msg> {
         thread_msg msg{};
         auto err = glz::read_json(msg, stream);

         if (err) {
            return {};
         }
         return {msg};
      };

      std::array<std::future<void>, 8> threads{};
      for (uint_fast32_t i = 0; i < threads.size(); i++) {
         threads[i] = std::async([&] {
            thread_msg msg{20, "five hundred"};
            for (size_t j = 0; j < 1'000; ++j) {
               auto res = serialize(msg);
               auto msg2 = deserialize(std::move(res));
               if (msg2->id != msg.id || msg2->val != msg.val) {
                  std::abort();
               }
            }
         });
      }
   };
};

// JSON concepts
static_assert(glz::json_string<std::string>);
static_assert(glz::json_string<std::string_view>);
static_assert(glz::json_object<my_struct>);
static_assert(glz::json_array<std::array<float, 3>>);
static_assert(glz::json_boolean<bool>);
static_assert(glz::json_number<float>);
static_assert(glz::json_integer<uint64_t>);
static_assert(glz::json_null<std::nullptr_t>);

suite directory_tests = [] {
   "directory"_test = [] {
      std::map<std::filesystem::path, my_struct> files{{"./dir/alpha.json", {}}, {"./dir/beta.json", {.i = 0}}};
      expect(not glz::write_directory(files, "./dir"));

      std::map<std::filesystem::path, my_struct> input{};
      expect(not glz::read_directory(input, "./dir"));
      expect(input.size() == 2);
      expect(input.contains("./dir/alpha.json"));
      expect(input.contains("./dir/beta.json"));
      expect(input["./dir/beta.json"].i == 0);
   };

   // read_directory must report a missing directory through its error_ctx rather
   // than throwing a std::filesystem_error out of directory_to_buffers.
   "read_directory nonexistent"_test = [] {
      std::map<std::filesystem::path, my_struct> input{};
      const auto ec = glz::read_directory(input, "./directory_that_does_not_exist_9f3a");
      expect(bool(ec));
      expect(input.empty());
   };
};

suite buffer_to_file_tests = [] {
   // buffer_to_file must write bytes verbatim: text-mode newline translation would
   // corrupt binary formats on Windows (0x0A -> 0x0D 0x0A) and break byte-exact
   // round-trips. On POSIX this passes regardless; it guards the Windows path.
   "buffer_to_file byte-exact round trip"_test = [] {
      const std::string path = "./verbatim_roundtrip.bin";
      std::string payload{};
      for (int rep = 0; rep < 4; ++rep) {
         for (int b = 0; b < 256; ++b) {
            payload.push_back(static_cast<char>(b)); // includes 0x0A and 0x0D
         }
      }
      payload += "a\nb\r\nc\r"; // explicit newline combinations

      expect(glz::buffer_to_file(payload, path) == glz::error_code::none);

      std::string readback{};
      expect(glz::file_to_buffer(readback, path) == glz::error_code::none);
      expect(readback.size() == payload.size());
      expect(readback == payload);

      std::error_code fs_ec{};
      std::filesystem::remove(path, fs_ec);
   };

   // Regression test for issue #3278: file_to_buffer must read the whole open file
   // whatever the path's size says, since the path can refer to a different
   // (shorter, longer, or removed) file after an atomic replace.
   "file_to_buffer reads the open handle rather than the path"_test = [] {
      const std::string long_path = "./open_handle_long_3278.json";
      const std::string short_path = "./open_handle_short_3278.json";
      expect(glz::buffer_to_file(std::string_view{"123456"}, long_path) == glz::error_code::none);
      expect(glz::buffer_to_file(std::string_view{"98"}, short_path) == glz::error_code::none);

      auto open_rb = [](const std::string& p) -> std::FILE* {
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
         return std::fopen(p.c_str(), "rb");
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
      };

      // Open the longer file while passing a shorter file's path: must read the full
      // open file, not a prefix as long as the shorter path's file.
      {
         auto* file = open_rb(long_path);
         expect(file != nullptr);
         std::string data{};
         expect(glz::file_to_buffer(data, file, short_path) == glz::error_code::none);
         expect(data == "123456");
      }

      // Open the shorter file while passing a longer file's path.
      {
         auto* file = open_rb(short_path);
         expect(file != nullptr);
         std::string data{};
         expect(glz::file_to_buffer(data, file, long_path) == glz::error_code::none);
         expect(data == "98");
      }

      // Open handle remains readable even if the path no longer exists.
      {
         auto* file = open_rb(long_path);
         expect(file != nullptr);
         std::string data{};
         expect(glz::file_to_buffer(data, file, "./nonexistent_path_3278.json") == glz::error_code::none);
         expect(data == "123456");
      }

      // A file far larger than the path's size takes several reads.
      {
         std::string large(100'000, '\0');
         for (size_t i = 0; i < large.size(); ++i) {
            large[i] = static_cast<char>('a' + i % 26);
         }
         expect(glz::buffer_to_file(large, long_path) == glz::error_code::none);
         for (const char* path : {short_path.c_str(), "./nonexistent_path_3278.json"}) {
            auto* file = open_rb(long_path);
            expect(file != nullptr);
            std::vector<char> data{};
            expect(glz::file_to_buffer(data, file, path) == glz::error_code::none);
            expect(std::string_view{data.data(), data.size()} == large);
         }
      }

      std::error_code fs_ec{};
      std::filesystem::remove(long_path, fs_ec);
      std::filesystem::remove(short_path, fs_ec);
   };

   "file_to_buffer empty file and directory handling"_test = [] {
      const std::string empty_path = "./empty_file_3278.json";
      const std::string dir_path = "./dir_not_a_file_3278";
      expect(glz::buffer_to_file(std::string_view{""}, empty_path) == glz::error_code::none);

      {
         std::string data = "stale";
         expect(glz::file_to_buffer(data, empty_path) == glz::error_code::none);
         expect(data.empty());
      }
      {
         std::vector<char> data{'x', 'y'};
         expect(glz::file_to_buffer(data, empty_path) == glz::error_code::none);
         expect(data.empty());
      }

      std::error_code fs_ec{};
      std::filesystem::create_directories(dir_path, fs_ec);
      expect(!fs_ec);
      {
         std::string data{};
         expect(glz::file_to_buffer(data, dir_path) == glz::error_code::file_open_failure);
      }

      std::filesystem::remove(empty_path, fs_ec);
      std::filesystem::remove_all(dir_path, fs_ec);
   };

#if !defined(_WIN32)
   // Direct POSIX reproduction of issue #3278: renaming a shorter file over the path
   // between fopen and file_to_buffer must still read the complete already-open file.
   "file_to_buffer atomic rename to shorter file"_test = [] {
      const std::string value_path = "./replace_value_3278.json";
      const std::string next_path = "./replace_next_3278.json";
      expect(glz::buffer_to_file(std::string_view{"123456"}, value_path) == glz::error_code::none);
      expect(glz::buffer_to_file(std::string_view{"98"}, next_path) == glz::error_code::none);

      auto* file = std::fopen(value_path.c_str(), "rb");
      expect(file != nullptr);
      expect(std::rename(next_path.c_str(), value_path.c_str()) == 0);

      std::string data{};
      expect(glz::file_to_buffer(data, file, value_path) == glz::error_code::none);
      expect(data == "123456");

      // A subsequent open sees the replacement file.
      std::string next_data{};
      expect(glz::file_to_buffer(next_data, value_path) == glz::error_code::none);
      expect(next_data == "98");

      // Unlinking the path after opening still reads the open inode.
      auto* unlinked = std::fopen(value_path.c_str(), "rb");
      expect(unlinked != nullptr);
      std::error_code fs_ec{};
      std::filesystem::remove(value_path, fs_ec);
      expect(!fs_ec);

      std::string unlinked_data{};
      expect(glz::file_to_buffer(unlinked_data, unlinked, value_path) == glz::error_code::none);
      expect(unlinked_data == "98");

      std::filesystem::remove(next_path, fs_ec);
      std::filesystem::remove(value_path, fs_ec);
   };
#endif
};

struct WorkshopModConfig
{
   uint32_t type;

   std::string title;
   std::string version;
   std::string author;
};

suite msvc_ice_tests = [] {
   "WorkshopModConfig"_test = [] {
      std::string buffer;

      WorkshopModConfig settings{};

      auto ec = glz::write<glz::opts{
         .comments = true, .error_on_unknown_keys = true, .skip_null_members = true, .prettify = false}>(settings,
                                                                                                         buffer);
      expect(not ec) << glz::format_error(ec, buffer);
   };
};

suite error_codes_test = [] {
   expect(glz::format_error(glz::error_ctx{0, glz::error_code::none}) == "none");
   expect(glz::format_error(glz::error_ctx{0, glz::error_code::expected_brace}) == "expected_brace");
};

struct front_16_t
{
   int aa{0};
   int ab{0};
   int acc{0};
   int cb{0};
};

static_assert(bool(glz::hash_info<front_16_t>.type));

suite front_16_test = [] {
   "front_16"_test = [] {
      front_16_t obj{};

      std::string buffer = R"({"aa":1,"ab":2,"acc":3,"cb":4})";
      auto ec = glz::read_json(obj, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(obj.aa = 1);
      expect(obj.ab = 2);
      expect(obj.acc = 3);
      expect(obj.cb = 4);
   };
};

struct custom_errors_t
{
   uint32_t a{};
   uint32_t alpha{};
};

template <>
struct glz::meta<custom_errors_t>
{
   using T = custom_errors_t;
   static constexpr auto value = object(&T::a, &T::alpha);
};

namespace glz
{
   template <>
   struct from<JSON, custom_errors_t>
   {
      template <auto Opts>
      static void op(auto&, is_context auto& ctx, auto&&...)
      {
         ctx.custom_error_message = "custom_errors_t read error";
      }
   };

   template <>
   struct to<JSON, custom_errors_t>
   {
      template <auto Opts>
      static void op(auto&, is_context auto& ctx, auto&&...) noexcept
      {
         ctx.custom_error_message = "custom_errors_t write error";
      }
   };
}

suite custom_error = [] {
   "custom_errors_t"_test = [] {
      custom_errors_t obj{};

      std::string buffer{};
      auto ec = glz::write_json(obj, buffer);
      expect(ec.custom_error_message == "custom_errors_t write error");

      ec = glz::read_json(obj, "{}");
      expect(ec.custom_error_message == "custom_errors_t read error");
   };
};

suite minify_prettify_safety = [] {
   "invalid minify"_test = [] {
      // A lone 'f' is not a document. Minifying used to answer "false", because the type table
      // matched on that one byte and the step over the rest of the literal landed in padding that
      // the caller never supplied; the output was three bytes of nothing. Bounded, it is an error
      // and nothing is written.
      std::string buffer("f");
      auto minified = glz::minify_json(buffer);
      expect(minified == "");

      buffer = "tru";
      minified = glz::minify_json(buffer);
      expect(minified == "");

      buffer = "nul";
      minified = glz::minify_json(buffer);
      expect(minified == "");

      buffer = "true";
      minified = glz::minify_json(buffer);
      expect(minified == "true");

      buffer = "\"";
      minified = glz::minify_json(buffer);
      expect(minified == "");

      buffer = "\" ";
      minified = glz::minify_json(buffer);
      expect(minified == "");
   };

   "invalid prettify"_test = [] {
      std::string_view buffer = "\"";
      auto prettified = glz::prettify_json(buffer);
      expect(prettified == "");
   };

   "invalid prettify"_test = [] {
      std::array<char, 4> buffer{'7', '7', '7', '['}; // non-null terminated
      auto prettified = glz::prettify_json(buffer);
      expect(prettified == "777[") << prettified;
   };

   "prettify"_test = [] {
      const char* d = "{{{{{{{{{{{[{{{[{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{";
      std::vector<char> buf{d, d + std::strlen(d)};
      buf.push_back('\0');
      auto beautiful = glz::prettify_json(buf);
   };
};

struct TestSettingsData
{
   std::string VERSION = "0.0.2";

   std::map<std::string, float> video = {{"scale", 0.5F}, {"monitor", 2.F}};
   std::map<std::string, std::string> controls = {{"jump", "A"}, {"crouch", "L_CNTRL"}};

   std::string username = "MISSING";
};

struct opts_allow_conversions : glz::opts
{
   bool allow_conversions = true;
};

suite TestSettingsData_test = [] {
   "TestSettingsData"_test = [] {
      TestSettingsData obj{};
      std::string buffer{};
      expect(not glz::write_json(obj, buffer));
      auto ec = glz::read_json(obj, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
   };

   static constexpr opts_allow_conversions write_options{{glz::opts{.comments = true, .prettify = true}}};
   static constexpr opts_allow_conversions read_options{{glz::opts{
      .comments = true, .error_on_unknown_keys = false, .skip_null_members = true, .error_on_missing_keys = false}}};

   "TestSettingsData options"_test = [] {
      TestSettingsData obj{};
      std::string buffer{};
      expect(not glz::write<write_options>(obj, buffer));
      auto ec = glz::read<read_options>(obj, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
   };

   "TestSettingsData options file"_test = [] {
      TestSettingsData obj{};
      std::string buffer{};
      expect(not glz::write_file_json<write_options>(obj, "test_settings.json", buffer));
      auto ec = glz::read_file_json<read_options>(obj, "test_settings.json", buffer);
      expect(not ec) << glz::format_error(ec, buffer);
   };
};

suite depth_limits_test = [] {
   // test to check for guard against stack overflow
   "massive [ depth"_test = [] {
      std::string buffer{};
      buffer.insert(0, 4096, '[');
      glz::generic json{};
      auto ec = glz::read_json(json, buffer);
      expect(ec);
   };

   "massive { depth"_test = [] {
      std::string buffer{};
      buffer.insert(0, 4096, '{');
      glz::generic json{};
      auto ec = glz::read_json(json, buffer);
      expect(ec);
   };

   "depth should be valid: 1"_test = [] {
      std::string buffer = R"({"keys":[)";
      for (size_t i = 0; i < 512; ++i) {
         buffer += R"({ "key": 1 },)";
         buffer += "\n";
      }
      buffer += R"({ "key": 1 }]})";
      glz::generic json{};
      auto ec = glz::read_json(json, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
   };

   "depth should be valid: 2"_test = [] {
      std::string buffer = R"({"arrays":[)";
      for (size_t i = 0; i < 512; ++i) {
         buffer += R"([ 1, 2 ],)";
         buffer += "\n";
      }
      buffer += R"([ 1, 2 ]]})";
      glz::generic json{};
      auto ec = glz::read_json(json, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
   };

   "depth should be valid: mixed"_test = [] {
      std::string buffer = R"({"values":[)";
      for (size_t i = 0; i < 512; ++i) {
         buffer += R"({ "key": 1 },)";
         buffer += "\n";
         buffer += R"([ 1, 2 ],)";
         buffer += "\n";
      }
      buffer += R"([ 1, 2 ]]})";
      glz::generic json{};
      auto ec = glz::read_json(json, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
   };
};

suite string_view_value_tests = [] {
   "string_view value"_test = [] {
      std::string_view value = "";
      expect(not glz::read_json(value, R"("hello")"));
      expect(value == "hello");
   };
};

suite array_char_tests = [] {
   "array<char... value"_test = [] {
      std::array<char, 8> value{};
      expect(not glz::read_json(value, R"("hello")"));
      expect(std::string_view{value.data()} == "hello");
      // After fix for issue #1760: std::array<char, N> now respects array bounds
      // instead of scanning for null terminator (which could cause buffer overflow).
      // The output includes all 8 characters of the array.
      // Use const char* for null-terminated C-style string semantics.
      auto result = glz::write_json(value);
      expect(result.has_value());
      expect(result->size() > 7) << "Output should include full array contents";
      expect(result->front() == '"' && result->back() == '"');
      expect(glz::read_json(value, R"("hello---too long")"));
      expect(not glz::read_json(value, R"("bye")"));
      expect(std::string_view{value.data()} == "bye");
   };

   "const char* for null-terminated strings"_test = [] {
      // const char* retains null-terminated semantics for C API compatibility
      const char* cstr = "hello";
      expect(glz::write_json(cstr).value_or("error") == R"("hello")");
   };
};

template <size_t N>
struct naive_static_string_t
{
   using value_type = char;
   using size_type = size_t;

   naive_static_string_t() = default;
   naive_static_string_t(std::string_view sv) { assign(sv.data(), sv.size()); }
   operator std::string_view() const { return std::string_view(buffer, length); }

   size_t size() const { return length; }
   size_t capacity() const { return N; }
   const char* data() const { return buffer; }

   naive_static_string_t& assign(const char* v, size_t sz)
   {
      const auto bytes_to_copy = (std::min)(N, sz);
      length = bytes_to_copy;
      memcpy(buffer, v, bytes_to_copy);
      return *this;
   }

   void resize(size_t sz)
   {
      const auto bytes_to_keep = (std::min)(N, sz);
      length = bytes_to_keep;
   }

   size_t length{};
   char buffer[N]{};
};

template <size_t N>
struct glz::meta<naive_static_string_t<N>>
{
   static constexpr auto glaze_static_string = true;
};

static_assert(std::constructible_from<std::string_view, std::decay_t<naive_static_string_t<3>>>);
static_assert(glz::has_assign<naive_static_string_t<3>>);
static_assert(glz::is_static_string<naive_static_string_t<3>>);
static_assert(glz::static_string_t<naive_static_string_t<3>>);

suite static_string_tests = [] {
   "static_str<N> value"_test = [] {
      naive_static_string_t<6> value{};
      expect(not glz::read_json(value, R"("hello")"));
      expect(std::string_view{value} == "hello");
      expect(glz::write_json(value).value_or("error") == R"("hello")");

      expect(not glz::read_json(value, R"("hello!")"));
      expect(std::string_view{value} == "hello!");
      expect(glz::write_json(value).value_or("error") == R"("hello!")");

      // too long!!
      expect(glz::read_json(value, R"("hello!!")"));

      expect(not glz::read_json(value, R"("bye")"));
      expect(std::string_view{value} == "bye");
   };
};

template <class T>
struct response_t
{
   T& result;
   uint32_t id{};
   std::optional<std::string> error{};
};

template <class T>
response_t(T) -> response_t<T>;

template <>
struct response_t<void>
{
   uint32_t id{};
   std::optional<std::string> error{};
};

template <class V>
struct glz::meta<response_t<V>>
{
   using T = response_t<V>;
   static constexpr auto value =
      object("result", [](auto& s) -> auto& { return s.result; }, "id", &T::id, "error", &T::error);
};

template <>
struct glz::meta<response_t<void>>
{
   using T = response_t<void>;
   static constexpr auto value = object("id", &T::id, "error", &T::error);
};

struct float_entry
{
   std::string name{};
   float value{};
};

suite response_test = [] {
   "response"_test = [] {
      std::vector<float_entry> entries{{"bright", 5.6f}, {"dull", 6.7f}};
      response_t res{entries};

      using T = decltype(res);
      static_assert(std::same_as<glz::refl_t<T, 0>, std::vector<float_entry>&>);
      static_assert(std::same_as<glz::refl_t<T, 1>, uint32_t&>);
      static_assert(std::same_as<glz::refl_t<T, 2>, std::optional<std::string>&>);
      std::string buffer{};
      expect(not glz::write_json(res, buffer));
      expect(buffer == R"({"result":[{"name":"bright","value":5.6},{"name":"dull","value":6.7}],"id":0})") << buffer;
   };
};

enum struct fishes { salmon, shark, tuna };

template <>
struct glz::meta<fishes>
{
   using enum fishes;
   static constexpr std::array keys{"salmon", "shark", "tuna"};
   static constexpr std::array value{salmon, shark, tuna};
};

suite meta_keys_tests = [] {
   "fishes enum"_test = [] {
      using enum fishes;
      fishes fish = shark;
      auto json = glz::write_json(fish).value();
      expect(json == R"("shark")");

      fish = salmon;
      expect(not glz::read_json(fish, json));
      expect(fish == shark);

      fish = tuna;
      json = glz::write_json(fish).value();
      expect(json == R"("tuna")");

      fish = salmon;
      expect(not glz::read_json(fish, json));
      expect(fish == tuna);
   };
};

struct point3d
{
   int x{}, y{}, z{};
};

suite simple_mod_hashes = [] {
   "mod hash"_test = [] {
      point3d obj{};
      expect(not glz::read_json(obj, R"({"x":1,"y":2,"z":3})"));
      expect(obj.x == 1);
      expect(obj.y == 2);
      expect(obj.z == 3);
   };
};

struct same_length_keys
{
   int abcdefghijk{0};
   int abcdefghijl{1};
   int abcdefghijm{2};
   int abcdefghijn{3};
   int abcdefghikk{4};
   int abcdefghill{5};
   int abcdefghlll{6};
};

suite same_length_keys_test = [] {
   "same_length_keys"_test = [] {
      static constexpr auto info = glz::make_keys_info(glz::reflect<same_length_keys>::keys);
      static_assert(info.type == glz::hash_type::full_flat);

      same_length_keys obj{};
      std::string buffer{};
      expect(not glz::write_json(obj, buffer));
      expect(not glz::read_json(obj, buffer));
      expect(obj.abcdefghill == 5);
      expect(obj.abcdefghlll == 6);
   };
};

struct offset_one
{
   int abcdefghijk{0};
   int abcdefghijl{1};
   int abcdefghijm{2};
   int abcdefghijn{3};
   int abcdefghikk{4};
   int abcdefghill{5};
   int abcdefghlllo{6};
};

suite offset_one_test = [] {
   "offset_one"_test = [] {
      static constexpr auto info = glz::make_keys_info(glz::reflect<same_length_keys>::keys);
      static_assert(info.type == glz::hash_type::full_flat);

      offset_one obj{};
      std::string buffer{};
      expect(not glz::write_json(obj, buffer));
      expect(not glz::read_json(obj, buffer));
      expect(obj.abcdefghill == 5);
      expect(obj.abcdefghlllo == 6);
   };
};

suite flat_map_tests = [] {
   "flat_map"_test = [] {
      glz::flat_map<std::string_view, int> map{{"one", 1}, {"two", 2}};

      std::string buffer{};
      expect(not glz::write_json(map, buffer));
      expect(buffer == R"({"one":1,"two":2})") << buffer;
      map.clear();
      expect(not glz::read_json(map, buffer));
      expect(map.at("one") == 1);
      expect(map.at("two") == 2);
   };
};

struct Foo
{
   int x;
};

suite ndjson_options = [] {
   "ndjson_options"_test = [] {
      std::vector<Foo> assets{};

      struct opts : glz::opts
      {
         bool validate_skipped = true;
      };

      const auto ec = glz::read<opts{{glz::opts{.format = glz::NDJSON, .error_on_unknown_keys = false}}}>(
         assets, "{\"x\":1}\n{\"x\":2}");
      expect(not ec);
   };
};

struct atomic_pair
{
   int a{};
   int b{};
};

struct atomic_pair_holder
{
   std::atomic<atomic_pair> p{};
};

suite atomics = [] {
   "atomics"_test = [] {
      std::atomic<int> i{};
      static_assert(glz::is_atomic<decltype(i)>);
      expect(not glz::read_json(i, R"(55)"));
      expect(i.load() == 55);

      std::string buffer{};
      expect(not glz::write_json(i, buffer));
      expect(buffer == R"(55)");

      std::atomic<bool> b{};
      expect(not glz::read_json(b, R"(true)"));
      expect(b);

      expect(not glz::write_json(b, buffer));
      expect(buffer == R"(true)");
   };

   "atomic read failure leaves value unchanged"_test = [] {
      std::atomic<int> i{5};
      expect(glz::read_json(i, R"(not_a_number)"));
      expect(i.load() == 5);

      std::atomic<bool> b{true};
      expect(glz::read_json(b, R"(42)"));
      expect(b.load());
   };

   // partial_read_complete is a non-error code, so the parsed value still has to be stored
   "atomic partial read stores the value"_test = [] {
      atomic_pair_holder h{};
      h.p.store(atomic_pair{7, 8});
      constexpr glz::opts opts{.error_on_unknown_keys = false, .partial_read = true};
      expect(not glz::read<opts>(h, R"({"p":{"a":1,"b":2,"junk":3}})"));
      expect(h.p.load().a == 1) << h.p.load().a;
      expect(h.p.load().b == 2) << h.p.load().b;
   };
};

namespace trr
{
   struct Address
   {
      std::string street;
   };

   struct Person
   {
      Person(Address* const p_add) : p_add(p_add) {};
      std::string name;
      Address* const p_add; // pointer is const, Address object is mutable
   };
}

template <>
struct glz::meta<trr::Person>
{
   using T = trr::Person;
   static constexpr auto value = object(&T::name, &T::p_add);
};

suite const_pointer_tests = [] {
   "const pointer"_test = [] {
      std::string buffer = R"({"name":"Foo Bar","p_add":{"street":"Baz Yaz"}})";
      trr::Address add{};
      trr::Person p{&add};
      auto ec = glz::read<error_on_const_read_opts{}>(p, buffer);
      if (ec) {
         std::cout << glz::format_error(ec, buffer) << std::endl;
      }
      expect(p.name == "Foo Bar");
      expect(p.p_add->street == "Baz Yaz");
   };
};

template <class T>
struct custom_nullable_t
{
   std::optional<T> val{};

   bool has_value() const { return val.has_value(); }

   T& value() { return *val; }

   const T& value() const { return *val; }

   template <class... Args>
   void emplace(Args&&... args)
   {
      val.emplace(std::forward<Args>(args)...);
   }
};

struct custom_nullable_container_t
{
   custom_nullable_t<double> x{};
};

suite custom_nullable_with_specialization = [] {
   "custom_nullable_with_specialization"_test = [] {
      custom_nullable_t<double> obj{};
      obj.val = 3.14;
      std::string buffer{};
      expect(not glz::write_json(obj, buffer));
      obj.val = {};
      expect(not glz::read_json(obj, buffer));
      expect(obj.val == 3.14);
      obj.val = {};
      expect(not glz::write_json(obj, buffer));
      expect(buffer == "null");
   };

   "custom_nullable_with_specialization_container"_test = [] {
      custom_nullable_container_t obj{};
      obj.x.val = 3.14;
      std::string buffer{};
      expect(not glz::write_json(obj, buffer));
      obj.x.val = {};
      expect(not glz::read_json(obj, buffer));
      expect(obj.x.val == 3.14);
      obj.x.val = {};
      expect(not glz::write_json(obj, buffer));
      expect(buffer == "{}");
   };
};

struct birds
{
   std::string crow{};
   std::string sparrow{};
   std::string hawk{};
};

template <>
struct glz::meta<birds>
{
   using T = birds;
   static constexpr std::array keys{"crow", "sparrow", "hawk"};
   static constexpr glz::tuple value{&T::crow, &T::sparrow, &T::hawk};
};

suite meta_keys_for_struct = [] {
   "meta_keys birds"_test = [] {
      birds obj{"caw", "chirp", "screech"};

      std::string buffer{};
      expect(not glz::write_json(obj, buffer));
      expect(buffer == R"({"crow":"caw","sparrow":"chirp","hawk":"screech"})") << buffer;

      obj = {};
      expect(not glz::read_json(obj, buffer));
      expect(obj.crow == "caw");
      expect(obj.sparrow == "chirp");
      expect(obj.hawk == "screech");
   };
};

struct append_obj
{
   std::vector<std::string> names{};
   std::vector<std::array<int, 2>> arrays{};
};

template <>
struct glz::meta<append_obj>
{
   using T = append_obj;
   static constexpr auto value = object("names", append_arrays<&T::names>, "arrays", append_arrays<&T::arrays>);
};

struct append_arrays_opts : glz::opts
{
   bool append_arrays = true;
};

suite append_arrays_tests = [] {
   "append_arrays vector"_test = [] {
      std::vector<int> v{};
      constexpr append_arrays_opts append_opts{};
      expect(not glz::read<append_opts>(v, "[1,2,3]"));
      expect(v == std::vector<int>{1, 2, 3});
      expect(not glz::read<append_opts>(v, "[4,5,6]"));
      expect(v == std::vector<int>{1, 2, 3, 4, 5, 6});
   };

   "append_arrays deque"_test = [] {
      std::deque<int> v{};
      constexpr append_arrays_opts append_opts{};
      expect(not glz::read<append_opts>(v, "[1,2,3]"));
      expect(v == std::deque<int>{1, 2, 3});
      expect(not glz::read<append_opts>(v, "[4,5,6]"));
      expect(v == std::deque<int>{1, 2, 3, 4, 5, 6});
   };

   "append_arrays append_obj"_test = [] {
      append_obj obj{};
      expect(not glz::read_json(obj, R"({"names":["Bob"],"arrays":[[0,0]]})"));
      expect(obj.names == std::vector<std::string>{"Bob"});
      expect(obj.arrays == std::vector<std::array<int, 2>>{{0, 0}});

      expect(not glz::read_json(obj, R"({"names":["Liz"],"arrays":[[1,1]]})"));
      expect(obj.names == std::vector<std::string>{"Bob", "Liz"});
      expect(obj.arrays == std::vector<std::array<int, 2>>{{0, 0}, {1, 1}});
   };
};

suite asan_test = [] {
   "asan_non_null_terminated"_test = [] {
      const std::string_view data = R"({"x":"")";
      const auto heap_buf = std::make_unique_for_overwrite<char[]>(data.size());
      std::ranges::copy(data, heap_buf.get());
      const std::string_view buf{heap_buf.get(), data.size()};

      constexpr glz::opts OPTS{
         .null_terminated = false,
         .error_on_unknown_keys = false,
         .minified = true,
      };

      struct
      {
      } t;
      expect(glz::read<OPTS>(t, buf));
   };
};

class private_fields_t
{
  private:
   double cash = 22.0;
   std::string currency = "$";

   friend struct glz::meta<private_fields_t>;
};

template <>
struct glz::meta<private_fields_t>
{
   using T = private_fields_t;
   static constexpr auto value = object(&T::cash, &T::currency);
};

suite private_fields_tests = [] {
   "private fields"_test = [] {
      private_fields_t obj{};
      std::string buffer{};
      expect(not glz::write_json(obj, buffer));
      expect(buffer == R"({"cash":22,"currency":"$"})");

      buffer = R"({"cash":2200.0, "currency":"¢"})";
      expect(not glz::read_json(obj, buffer));
      buffer.clear();
      expect(not glz::write_json(obj, buffer));
      expect(buffer == R"({"cash":2200,"currency":"¢"})");
   };
};

struct ImmutableStruct
{
   const int val1;
   const float val2;
};

struct MyStruct
{
   std::vector<ImmutableStruct> vals;
};

struct ImmutableStructInserter_t
{
   std::vector<ImmutableStruct>& container;
   int parsedInt{};
   float parsedFloat{};
};

template <auto Member>
constexpr auto ImmutableStructInserter = [] { return [](auto&& v) { return ImmutableStructInserter_t{v.*Member}; }; }();

template <>
struct glz::meta<ImmutableStructInserter_t>
{
   using T = ImmutableStructInserter_t;
   static constexpr auto insert = [](ImmutableStructInserter_t& s) {
      s.container.emplace_back(s.parsedInt, s.parsedFloat);
      return true;
   };

   static constexpr auto value = object("val1", &T::parsedInt, "val2", manage<&T::parsedFloat, insert, nullptr>);
};

template <>
struct glz::meta<MyStruct>
{
   using T = MyStruct;
   static constexpr auto value = object("vals", custom<array_apply<ImmutableStructInserter<&T::vals>>, &T::vals>);
};

suite immutable_array_read_tests = [] {
   "immutable_read"_test = [] {
      MyStruct myStruct;
      myStruct.vals.emplace_back(1, 1.1f);
      myStruct.vals.emplace_back(2, 2.1f);
      myStruct.vals.emplace_back(3, 3.1f);

      std::string buffer = glz::write_json(myStruct).value_or("error");

      myStruct.vals.clear();
      expect(not glz::read_json(myStruct, buffer));
      buffer = glz::write<glz::opts{.format = glz::JSON}>(myStruct).value_or("error");
      expect(buffer == R"({"vals":[{"val1":1,"val2":1.1},{"val1":2,"val2":2.1},{"val1":3,"val2":3.1}]})") << buffer;
   };
};

suite factor8_strings = [] {
   // string parsing invokes separate path when there's >= 8 chars to parse.  There was a bug where
   // inputs of exact factors of 8 chars caused overwriting, therefore not terminated correctly.

   "exactly 8"_test = [] {
      const auto payload = R"("abcdefg")"; // 8 chars after open quote
      const auto parsed = glz::read_json<std::string>(payload);
      expect(parsed.has_value());
      expect(parsed->data()[parsed->size()] == '\0');
   };

   "factor of 8"_test = [] {
      const auto payload = R"("abcdefghijklmno")"; // 16 chars after open quote
      const auto parsed = glz::read_json<std::string>(payload);
      expect(parsed.has_value());
      expect(parsed->data()[parsed->size()] == '\0');
   };
};

struct cast_obj
{
   int integer{};
};

template <>
struct glz::meta<cast_obj>
{
   using T = cast_obj;
   static constexpr auto value = object("integer", cast<&T::integer, double>, //
                                        "indirect", cast<[](T& s) -> auto& { return s.integer; }, double>);
};

struct glaze_value_nullable_field
{
   std::optional<int> my_val;
   struct glaze
   {
      static constexpr auto value{&glaze_value_nullable_field::my_val};
   };
};

struct glaze_value_nullable_obj
{
   glaze_value_nullable_field field_name{};
   std::string required_field{};
};

struct glaze_value_ptr_field
{
   std::unique_ptr<int> ptr;
   struct glaze
   {
      static constexpr auto value{&glaze_value_ptr_field::ptr};
   };
};

struct glaze_value_nullable_multi_obj
{
   glaze_value_nullable_field a{};
   glaze_value_ptr_field b{};
   std::string c{};
   glaze_value_nullable_field d{};
};

struct cast_nullable_obj
{
   std::optional<double> a;
   std::string b;
};

template <>
struct glz::meta<cast_nullable_obj>
{
   using T = cast_nullable_obj;
   static constexpr auto value = object("a", cast<&T::a, std::optional<int>>, "b", &T::b);
};

suite cast_tests = [] {
   "cast"_test = [] {
      cast_obj obj{};

      std::string buffer = R"({"integer":5.7})";
      expect(not glz::read_json(obj, buffer));

      expect(obj.integer == 5);

      obj.integer = 77;
      expect(not glz::write_json(obj, buffer));
      expect(buffer == R"({"integer":77,"indirect":77})");

      buffer = R"({"indirect":33.5})";
      expect(not glz::read_json(obj, buffer));
      expect(obj.integer == 33);

      obj.integer = 77;
      expect(not glz::write_json(obj, buffer));
      expect(buffer == R"({"integer":77,"indirect":77})");
   };

   "cast nullable with error_on_missing_keys"_test = [] {
      constexpr auto opts = glz::opts{
         .format = glz::JSON,
         .skip_null_members = true,
         .error_on_missing_keys = true,
      };

      std::string_view data = R"({"b":"hello"})";
      cast_nullable_obj obj{};

      auto ec = glz::read<opts>(obj, data);
      expect(!ec) << glz::format_error(ec, data);
      expect(!obj.a.has_value());
      expect(obj.b == "hello");

      // Test with value present
      data = R"({"a":42,"b":"world"})";
      ec = glz::read<opts>(obj, data);
      expect(!ec) << glz::format_error(ec, data);
      expect(obj.a.has_value());
      expect(obj.a.value() == 42.0);
      expect(obj.b == "world");

      // Test missing required field
      data = R"({"a":null})";
      ec = glz::read<opts>(obj, data);
      expect(ec == glz::error_code::missing_key);
   };

   "glaze_value_t nullable skip_null_members write"_test = [] {
      // When skip_null_members is enabled (default), writing a glaze_value_t
      // wrapping a nullable type should skip the field when the inner value is null
      glaze_value_nullable_obj obj{};
      obj.required_field = "hello";
      // field_name.my_val is std::nullopt by default

      auto result = glz::write_json(obj);
      expect(result.has_value());
      expect(result.value() == R"({"required_field":"hello"})") << result.value();

      // With value present, the field should be written
      obj.field_name.my_val = 42;
      result = glz::write_json(obj);
      expect(result.has_value());
      expect(result.value() == R"({"field_name":42,"required_field":"hello"})") << result.value();
   };

   "glaze_value_t nullable unique_ptr inner type"_test = [] {
      glaze_value_nullable_multi_obj obj{};
      obj.c = "hello";
      // a (optional) and b (unique_ptr) and d (optional) are all null

      auto result = glz::write_json(obj);
      expect(result.has_value());
      expect(result.value() == R"({"c":"hello"})") << result.value();

      // Set only the unique_ptr field
      obj.b.ptr = std::make_unique<int>(99);
      result = glz::write_json(obj);
      expect(result.has_value());
      expect(result.value() == R"({"b":99,"c":"hello"})") << result.value();

      // Set all fields
      obj.a.my_val = 1;
      obj.d.my_val = 4;
      result = glz::write_json(obj);
      expect(result.has_value());
      expect(result.value() == R"({"a":1,"b":99,"c":"hello","d":4})") << result.value();
   };

   "glaze_value_t nullable skip_null_members false"_test = [] {
      constexpr auto opts = glz::opts{.format = glz::JSON, .skip_null_members = false};

      glaze_value_nullable_obj obj{};
      obj.required_field = "hello";

      auto result = glz::write<opts>(obj);
      expect(result.has_value());
      expect(result.value() == R"({"field_name":null,"required_field":"hello"})") << result.value();
   };

   "glaze_value_t nullable write then read round-trip"_test = [] {
      // Round-trip with null field: field is skipped, reading into default object preserves nullopt
      glaze_value_nullable_obj obj{};
      obj.required_field = "hello";

      auto json = glz::write_json(obj);
      expect(json.has_value());

      glaze_value_nullable_obj obj2{};
      auto ec = glz::read_json(obj2, json.value());
      expect(!ec) << glz::format_error(ec, json.value());
      expect(!obj2.field_name.my_val.has_value());
      expect(obj2.required_field == "hello");

      // Round-trip with value present
      obj.field_name.my_val = 42;
      json = glz::write_json(obj);
      expect(json.has_value());

      ec = glz::read_json(obj2, json.value());
      expect(!ec) << glz::format_error(ec, json.value());
      expect(obj2.field_name.my_val.has_value());
      expect(obj2.field_name.my_val.value() == 42);
   };

   "glaze_value_t nullable with error_on_missing_keys"_test = [] {
      constexpr auto opts = glz::opts{
         .format = glz::JSON,
         .error_on_missing_keys = true,
      };

      // Missing nullable value-type field should not error
      std::string_view data = R"({"required_field":"hello"})";
      glaze_value_nullable_obj obj{};
      auto ec = glz::read<opts>(obj, data);
      expect(!ec) << glz::format_error(ec, data);
      expect(!obj.field_name.my_val.has_value());
      expect(obj.required_field == "hello");

      // With value present
      data = R"({"field_name":42,"required_field":"world"})";
      ec = glz::read<opts>(obj, data);
      expect(!ec) << glz::format_error(ec, data);
      expect(obj.field_name.my_val.has_value());
      expect(obj.field_name.my_val.value() == 42);

      // Missing required (non-nullable) field should still error
      data = R"({"field_name":42})";
      ec = glz::read<opts>(obj, data);
      expect(ec == glz::error_code::missing_key);
   };
};

struct versioned_data_t
{
   std::string name{};
   int version{};
   std::string computed_field{};
   std::string input_only_field{};
};

template <>
struct glz::meta<versioned_data_t>
{
   static constexpr bool skip(const std::string_view key, const meta_context& ctx)
   {
      // Skip computed_field during parsing (reading) - it should only be written
      if (key == "computed_field" && ctx.op == glz::operation::parse) {
         return true;
      }

      // Skip input_only_field during serialization (writing) - it should only be read
      if (key == "input_only_field" && ctx.op == glz::operation::serialize) {
         return true;
      }

      return false;
   }
};

suite operation_specific_skipping_tests = [] {
   "operation_specific_skipping"_test = [] {
      versioned_data_t obj{"TestData", 1, "computed_value", "input_value"};
      std::string buffer{};

      // Writing JSON - skips input_only_field
      expect(not glz::write_json(obj, buffer));
      expect(buffer == R"({"name":"TestData","version":1,"computed_field":"computed_value"})") << buffer;

      // Reading JSON - skips computed_field
      const char* json = R"({"name":"NewData","version":2,"computed_field":"ignored","input_only_field":"new_input"})";
      expect(glz::read_json(obj, json) == glz::error_code::none);
      expect(obj.name == "NewData");
      expect(obj.version == 2);
      expect(obj.computed_field == "computed_value"); // Should retain original value
      expect(obj.input_only_field == "new_input");
   };
};

suite glaze_error_category_tests = [] {
   "error_category_name"_test = [] {
      const auto& category = glz::error_category;
      expect(std::string_view(category.name()) == "glaze");
   };

   "make_error_code_function"_test = [] {
      auto ec = glz::make_error_code(glz::error_code::parse_error);

      expect(ec.category() == glz::error_category);
      expect(ec.value() == static_cast<int>(glz::error_code::parse_error));
      expect(ec.message() == "parse_error");
      expect(bool(ec) == true); // non-zero error codes are truthy
   };

   "make_error_code_none"_test = [] {
      auto ec = glz::make_error_code(glz::error_code::none);

      expect(ec.category() == glz::error_category);
      expect(ec.value() == static_cast<int>(glz::error_code::none));
      expect(ec.message() == "none");
      expect(bool(ec) == false); // error_code::none should be falsy
   };

   "error_code_enum_compatibility"_test = [] {
      // Test that glz::error_code can be implicitly converted to std::error_code
      std::error_code ec = glz::error_code::expected_brace;

      expect(ec.category() == glz::error_category);
      expect(ec.value() == static_cast<int>(glz::error_code::expected_brace));
      expect(ec.message() == "expected_brace");
   };

   "error_code_comparison"_test = [] {
      auto ec1 = glz::make_error_code(glz::error_code::syntax_error);
      auto ec2 = glz::make_error_code(glz::error_code::syntax_error);
      auto ec3 = glz::make_error_code(glz::error_code::parse_error);

      expect(ec1 == ec2);
      expect(ec1 != ec3);
      expect(ec1.value() == ec2.value());
      expect(ec1.value() != ec3.value());
   };

   "error_code_direct_comparison"_test = [] {
      std::error_code ec = glz::error_code::unknown_key;

      // Test direct comparison with glz::error_code
      expect(ec == glz::error_code::unknown_key);
      expect(ec != glz::error_code::missing_key);
   };

   "error_code_boolean_conversion"_test = [] {
      std::error_code none_ec = glz::error_code::none;
      std::error_code error_ec = glz::error_code::parse_error;

      expect(!none_ec); // none should be falsy
      expect(bool(error_ec)); // any non-none error should be truthy
   };

   "error_code_message_consistency"_test = [] {
      // Test that the message from error_code and error_category are consistent

      using enum glz::error_code;
      for (auto err : {none, parse_error, expected_brace, expected_bracket, expected_quote, syntax_error, unknown_key,
                       missing_key, constraint_violated}) {
         std::error_code ec = err;
         expect(ec.message() == glz::error_category.message(static_cast<int>(err)));
      }
   };

   "unknown error codes have a fallback message"_test = [] {
      expect(glz::error_category.message(-1) == "unknown glaze error code -1");
      expect(glz::error_category.message(1 << 30) == "unknown glaze error code 1073741824");
   };

   "error_ctx_compatibility"_test = [] {
      glz::error_ctx ctx{};
      ctx.ec = glz::error_code::expected_comma;
      ctx.custom_error_message = "custom message";

      // Test that error_ctx works with the error category
      std::error_code ec = ctx.ec;
      expect(ec.category() == glz::error_category);
      expect(ec.message() == "expected_comma");
      expect(bool(ctx) == true); // ctx should be truthy when error is set
      expect(ctx == glz::error_code::expected_comma);
   };
};

suite explicit_string_view_support = [] {
   "write json from explicit string_view"_test = [] {
      struct explicit_string_view_type
      {
         std::string storage{};

         explicit explicit_string_view_type(std::string_view s) : storage(s) {}

         explicit operator std::string_view() const noexcept { return storage; }
      };

      explicit_string_view_type value{std::string_view{"explicit"}};

      std::string buffer{};
      expect(not glz::write_json(value, buffer));
      expect(buffer == R"("explicit")");

      buffer.clear();
      expect(not glz::write<glz::opt_true<glz::opts{}, glz::raw_string_opt_tag{}>>(value, buffer));
      expect(buffer == R"("explicit")");
   };
};

suite span_char_serialization = [] {
   "write json from std::span<const char>"_test = [] {
      const char data[] = "hello span";
      std::span<const char> span{data, 10};

      std::string buffer{};
      expect(not glz::write_json(span, buffer));
      expect(buffer == R"("hello span")");
   };

   "write json from std::span<char>"_test = [] {
      char data[] = "mutable";
      std::span<char> span{data, 7};

      std::string buffer{};
      expect(not glz::write_json(span, buffer));
      expect(buffer == R"("mutable")");
   };

   "write json from empty std::span<const char>"_test = [] {
      std::span<const char> span{};

      std::string buffer{};
      expect(not glz::write_json(span, buffer));
      expect(buffer == R"("")");
   };

   "write json from std::span<const char> with raw_string option"_test = [] {
      const char data[] = "raw span";
      std::span<const char> span{data, 8};

      std::string buffer{};
      expect(not glz::write<glz::opt_true<glz::opts{}, glz::raw_string_opt_tag{}>>(span, buffer));
      expect(buffer == R"("raw span")");
   };

   "write json from std::array<char, N> without null terminator"_test = [] {
      // This tests the fix for issue #1760 buffer overflow
      // Array has no null terminator - must respect array bounds
      std::array<char, 5> arr = {'h', 'e', 'l', 'l', 'o'};

      std::string buffer{};
      expect(not glz::write_json(arr, buffer));
      expect(buffer == R"("hello")") << buffer;
   };

   "write json from std::array<char, N> with null terminator"_test = [] {
      // Array contains null terminator as part of the data
      // The full array size should be used, including the null
      std::array<char, 6> arr = {'h', 'e', 'l', 'l', 'o', '\0'};

      std::string buffer{};
      expect(not glz::write_json(arr, buffer));
      // The null character is included in the output (escaped as \u0000 or similar)
      expect(buffer.size() > 2) << "Buffer should contain data";
      expect(buffer.front() == '"' && buffer.back() == '"') << "Should be quoted string";
   };

   "write json from std::array<char, N> with embedded null"_test = [] {
      // Array with embedded null - should serialize full array
      std::array<char, 5> arr = {'a', '\0', 'b', 'c', 'd'};

      std::string buffer{};
      expect(not glz::write_json(arr, buffer));
      // Should contain all 5 characters, with embedded null escaped
      expect(buffer.size() > 2) << buffer;
   };

   "const char* uses null-terminated semantics"_test = [] {
      // const char* should still use null-terminated semantics for C API compatibility
      const char* cstr = "c-string";

      std::string buffer{};
      expect(not glz::write_json(cstr, buffer));
      expect(buffer == R"("c-string")") << buffer;
   };
};

suite member_function_pointer_serialization = [] {
   "member function pointer skipped in json write"_test = [] {
      MemberFunctionThing thing{};
      thing.name = "test_item";
      std::string buffer{};
      expect(not glz::write_json(thing, buffer));
      expect(buffer == R"({"name":"test_item"})") << buffer;
   };

   "member function pointer explicitly skipped when write_function_pointers = false"_test = [] {
      MemberFunctionThing thing{};
      thing.name = "test_item";

      struct opts_without_function_pointers : glz::opts
      {
         bool write_function_pointers = false;
      };

      std::string buffer{};
      expect(not glz::write<opts_without_function_pointers{}>(thing, buffer));
      expect(buffer == R"({"name":"test_item"})") << buffer;
   };

   "member function pointer opt-in write produces function signature"_test = [] {
      MemberFunctionThing thing{};
      thing.name = "test_item";

      struct opts_with_function_pointers : glz::opts
      {
         bool write_function_pointers = true;
      };

      std::string buffer{};
      expect(not glz::write<opts_with_function_pointers{}>(thing, buffer));
#if GLZ_REFLECTION26
      // P2996 display_string_of behavior varies by compiler:
      // - Bloomberg Clang: "(member-function-pointer-type)"
      // - GCC: full signature like traditional GCC
      bool pass =
         (buffer == R"json({"name":"test_item","description":"(member-function-pointer-type)"})json") ||
         (buffer ==
          R"({"name":"test_item","description":"std::__cxx11::basic_string<char> (MemberFunctionThing::*)() const"})") ||
         (buffer == R"({"name":"test_item","description":"std::basic_string<char> (MemberFunctionThing::*)() const"})");
      expect(pass) << buffer;
#elif defined(__GNUC__) && !defined(__clang__)
#if defined(_GLIBCXX_USE_CXX11_ABI) && _GLIBCXX_USE_CXX11_ABI == 0
      // Old ABI uses std::basic_string<char> without __cxx11 namespace
      expect(buffer ==
             R"({"name":"test_item","description":"std::basic_string<char> (MemberFunctionThing::*)() const"})")
         << buffer;
#else
      expect(
         buffer ==
         R"({"name":"test_item","description":"std::__cxx11::basic_string<char> (MemberFunctionThing::*)() const"})")
         << buffer;
#endif
#elif defined(_MSC_VER)
      // MSVC produces fully qualified type names with calling convention
      expect(buffer.find("MemberFunctionThing") != std::string::npos && buffer.find("test_item") != std::string::npos)
         << buffer;
#elif defined(__clang__) && defined(__GLIBCXX__)
      // Clang printing libstdc++ types strips the __cxx11 inline namespace regardless of ABI.
      expect(buffer ==
             R"({"name":"test_item","description":"std::basic_string<char> (MemberFunctionThing::*)() const"})")
         << buffer;
#else
      expect(buffer == R"({"name":"test_item","description":"std::string (MemberFunctionThing::*)() const"})")
         << buffer;
#endif
   };

   "member function only serialization"_test = [] {
      struct_t s{};
      s.f1_ = 42;

      std::string buffer1{};
      expect(not glz::write_json(s, buffer1));
      expect(buffer1 == R"({})") << buffer1;

      struct opts_with_function_pointers : glz::opts
      {
         bool write_function_pointers = true;
      };

      std::string buffer2{};
      expect(not glz::write<opts_with_function_pointers{}>(s, buffer2));
#if GLZ_REFLECTION26
      // P2996 display_string_of behavior varies by compiler:
      // - Bloomberg Clang: "(member-function-pointer-type)"
      // - GCC: full signature like traditional output
      bool pass = (buffer2 == R"json({"f1":"(member-function-pointer-type)"})json") ||
                  (buffer2 == R"({"f1":"unsigned char (struct_t::*)() const noexcept"})");
      expect(pass) << buffer2;
#elif defined(_MSC_VER)
      // MSVC produces different type names and calling conventions
      expect(buffer2.find("struct_t") != std::string::npos && buffer2.find("f1") != std::string::npos) << buffer2;
#else
      expect(buffer2 == R"({"f1":"unsigned char (struct_t::*)() const noexcept"})") << buffer2;
#endif
   };
};

// Test struct for requires_key customization point during parsing
// Demonstrates making non-nullable fields optional without using std::optional
struct requires_key_parsing_test
{
   int required_field1{};
   int optional_field{}; // Non-nullable but made optional via requires_key
   int required_field2{};
   int reserved_internal{}; // Internal field that shouldn't be required
};

template <>
struct glz::meta<requires_key_parsing_test>
{
   static constexpr bool requires_key(const std::string_view key, const bool is_nullable)
   {
      // Make optional_field not required, even though it's not a nullable type
      if (key == "optional_field") {
         return false;
      }
      // Make reserved_internal not required
      if (key == "reserved_internal") {
         return false;
      }
      // All other non-nullable fields are required
      return !is_nullable;
   }
};

// Test struct for mixing nullable types with requires_key
struct mixed_nullable_and_requires_key_test
{
   int required{};
   std::optional<int> optional_by_type{};
   int optional_by_key{};
};

template <>
struct glz::meta<mixed_nullable_and_requires_key_test>
{
   static constexpr bool requires_key(std::string_view key, bool is_nullable)
   {
      if (key == "optional_by_key") {
         return false;
      }
      return !is_nullable;
   }
};

suite requires_key_parsing_tests = [] {
   using namespace ut;

   "requires_key allows non-nullable fields to be optional during parsing"_test = [] {
      // Test 1: All required fields present, optional fields missing
      {
         std::string json = R"({"required_field1":1,"required_field2":2})";
         requires_key_parsing_test obj{};
         constexpr auto opts = glz::opts{.error_on_missing_keys = true};

         auto ec = glz::read<opts>(obj, json);
         expect(not ec) << glz::format_error(ec, json);
         expect(obj.required_field1 == 1);
         expect(obj.required_field2 == 2);
         expect(obj.optional_field == 0); // Default value
         expect(obj.reserved_internal == 0); // Default value
      }

      // Test 2: Missing a required field should fail
      {
         std::string json = R"({"required_field1":1,"optional_field":99})";
         requires_key_parsing_test obj{};
         constexpr auto opts = glz::opts{.error_on_missing_keys = true};

         auto ec = glz::read<opts>(obj, json);
         expect(ec == glz::error_code::missing_key) << glz::format_error(ec, json);
      }

      // Test 3: All fields present including optional
      {
         std::string json = R"({"required_field1":1,"optional_field":99,"required_field2":2,"reserved_internal":77})";
         requires_key_parsing_test obj{};
         constexpr auto opts = glz::opts{.error_on_missing_keys = true};

         auto ec = glz::read<opts>(obj, json);
         expect(not ec) << glz::format_error(ec, json);
         expect(obj.required_field1 == 1);
         expect(obj.optional_field == 99);
         expect(obj.required_field2 == 2);
         expect(obj.reserved_internal == 77);
      }

      // Test 4: Only optional fields present should fail
      {
         std::string json = R"({"optional_field":99,"reserved_internal":77})";
         requires_key_parsing_test obj{};
         constexpr auto opts = glz::opts{.error_on_missing_keys = true};

         auto ec = glz::read<opts>(obj, json);
         expect(ec == glz::error_code::missing_key);
      }
   };

   "requires_key works with nullable types"_test = [] {
      // All three fields can be missing except 'required'
      std::string json = R"({"required":42})";
      mixed_nullable_and_requires_key_test obj{};
      constexpr auto opts = glz::opts{.error_on_missing_keys = true};

      auto ec = glz::read<opts>(obj, json);
      expect(not ec) << glz::format_error(ec, json);
      expect(obj.required == 42);
      expect(not obj.optional_by_type.has_value());
      expect(obj.optional_by_key == 0);
   };
};

// Tests for bounded buffer overflow detection (issue #1285)
namespace bounded_buffer_test_types
{
   struct simple_short
   {
      int x = 42;
      std::string name = "hi";
   };

   struct simple_long
   {
      int x = 42;
      std::string name = "hello world this is a long string";
   };

   struct simple_int_only
   {
      int x = 42;
   };

   struct simple_medium
   {
      int x = 42;
      std::string name = "hello";
   };

   struct simple_very_long
   {
      int x = 42;
      std::string long_name = "this is a very long string that won't fit";
   };

   // For deeply nested test
   struct Inner
   {
      int x = 42;
   };

   struct Middle
   {
      Inner inner{};
      std::string name = "test";
   };

   struct Outer
   {
      Middle middle{};
      std::vector<int> data = {1, 2, 3, 4, 5};
   };

   // For round-trip test
   struct ComplexStruct
   {
      int id = 123;
      std::string name = "test object";
      std::vector<double> values = {1.1, 2.2, 3.3};
      std::optional<std::string> optional_field = "present";
      bool active = true;
   };

   // For ec.count accuracy test - use vector to trigger overflow (string serialization has gaps)
   struct OverflowTest
   {
      int a = 1;
      std::vector<int> data = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20};
      int b = 2;
   };

   // escape_control_characters is an inheritable option rather than a member of glz::opts.
   struct escape_control_opts : glz::opts
   {
      bool escape_control_characters = true;
   };
}

suite bounded_buffer_overflow_tests = [] {
   using namespace bounded_buffer_test_types;

   "write to std::array with sufficient space succeeds"_test = [] {
      simple_short obj{};
      std::array<char, 512> buffer{}; // Minimum 512 bytes for bounded buffers

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "write should succeed with sufficient buffer";
      expect(result.count > 0) << "count should be non-zero";
      expect(result.count < buffer.size()) << "count should be less than buffer size";

      std::string_view json(buffer.data(), result.count);
      expect(json == R"({"x":42,"name":"hi"})") << "JSON should match expected";
   };

   "write to std::array that is too small returns buffer_overflow"_test = [] {
      simple_long obj{};
      std::array<char, 10> buffer{}; // Too small

      auto result = glz::write_json(obj, buffer);
      expect(result.ec == glz::error_code::buffer_overflow) << "should return buffer_overflow error";
   };

   "write to a C array preserves its capacity"_test = [] {
      simple_short obj{};
      char buffer[512]{};

      auto result = glz::write_json(obj, buffer);
      expect(not result);
      expect(std::string_view(buffer, result.count) == R"({"x":42,"name":"hi"})");
   };

   "write to a small C array reports overflow"_test = [] {
      simple_long obj{};
      char buffer[16]{};

      auto result = glz::write_json(obj, buffer);
      expect(result.ec == glz::error_code::buffer_overflow);
      expect(result.count <= sizeof(buffer));
   };

   "a failed object member does not write a closing brace past a bounded buffer"_test = [] {
      simple_long obj{};
      std::array<char, 1> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(result.ec == glz::error_code::buffer_overflow);
      expect(result.count <= buffer.size());
   };

   "partial and exclude writes bound C arrays"_test = [] {
      simple_long obj{};
      std::array<std::string_view, 1> include_keys{"name"};
      std::array<std::string_view, 1> exclude_keys{"x"};
      char partial[16]{};
      char excluded[16]{};

      auto partial_result = glz::write_json_partial(obj, include_keys, partial);
      auto exclude_result = glz::write_json_exclude(obj, exclude_keys, excluded);
      expect(partial_result.ec == glz::error_code::buffer_overflow);
      expect(exclude_result.ec == glz::error_code::buffer_overflow);
      expect(partial_result.count <= sizeof(partial));
      expect(exclude_result.count <= sizeof(excluded));
   };

   "a C array is a bounded output buffer, not a raw pointer"_test = [] {
      static_assert(glz::output_buffer<char (&)[8]>);
      static_assert(glz::output_buffer<unsigned char (&)[8]>);
      static_assert(not glz::output_buffer<const char (&)[8]>);
      static_assert(not glz::raw_buffer<char (&)[8]>);
      static_assert(glz::raw_buffer<char*>);
      static_assert(glz::raw_buffer<char*&>);
   };

   "minify and prettify into a C array"_test = [] {
      std::string compact = R"({"a":[1,2],"b":"c"})";
      const std::string pretty = glz::prettify_json(compact);

      char pretty_out[512]{};
      const auto pretty_ec = glz::prettify_json(compact, pretty_out);
      expect(not pretty_ec);
      expect(std::string_view(pretty_out, pretty_ec.count) == pretty);

      std::string pretty_in = pretty;
      char compact_out[512]{};
      const auto compact_ec = glz::minify_json(pretty_in, compact_out);
      expect(not compact_ec);
      expect(std::string_view(compact_out, compact_ec.count) == compact);

      char small[4]{};
      const auto overflow = glz::prettify_json(compact, small);
      expect(bool(overflow));
      expect(overflow.count <= sizeof(small));
   };

   "bounded buffer reserves what an escaped string escapes to"_test = [] {
      // escape_control_characters reserves 6 bytes per character, a ceiling only a string of
      // nothing but control characters reaches. A resizable buffer over-allocates against it,
      // but a fixed one has nowhere to grow, so the ceiling would reject output that fits.
      const std::string value = std::string(100, 'a') + '\001' + std::string(100, 'b');
      std::array<char, 512> buffer{}; // 208 bytes of output, 1216 of worst case

      auto result = glz::write<escape_control_opts{}>(value, buffer);
      expect(not result) << "208 bytes of output should fit in a 512 byte buffer";
      expect(std::string_view(buffer.data(), result.count) ==
             '"' + std::string(100, 'a') + "\\u0001" + std::string(100, 'b') + '"');
   };

   "escaped_string_size matches what the writer emits"_test = [] {
      // The bounded buffer reservation is only correct while this stays exact, and it skips
      // whole 8-byte blocks, so cover every byte value at offsets landing in the block scan
      // and in the scalar tail.
      constexpr std::array lengths{size_t(1), size_t(7), size_t(8), size_t(9), size_t(16), size_t(40)};
      size_t mismatches = 0;
      size_t checked = 0;
      size_t expected = 0;
      for (int byte = 0; byte < 256; ++byte) {
         for (size_t len : lengths) {
            expected += len;
            for (size_t pos = 0; pos < len; ++pos) {
               std::string value(len, 'x');
               value[pos] = char(byte);
               std::string out{};
               if (glz::write<escape_control_opts{}>(value, out)) {
                  ++mismatches;
                  continue;
               }
               ++checked;
               if (glz::detail::escaped_string_size(value) != out.size() - 2) { // less the quotes
                  ++mismatches;
               }
            }
         }
      }
      expect(checked == expected) << checked << " of " << expected;
      expect(mismatches == 0) << mismatches;
   };

   "bounded buffer still overflows when the escaped string does not fit"_test = [] {
      // Measuring the string must not lose the overflow error for output that genuinely
      // does not fit: every character here escapes to 6 bytes.
      const std::string value(100, '\001');
      std::array<char, 128> buffer{};

      auto result = glz::write<escape_control_opts{}>(value, buffer);
      expect(result.ec == glz::error_code::buffer_overflow) << "600 bytes of escapes must not fit in 128";
   };

   "write to std::span with sufficient space succeeds"_test = [] {
      simple_int_only obj{};
      std::array<char, 512> storage{}; // Minimum 512 bytes for bounded buffers
      std::span<char> buffer(storage);

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "write should succeed with sufficient buffer";
      expect(result.count > 0) << "count should be non-zero";

      std::string_view json(buffer.data(), result.count);
      expect(json == R"({"x":42})") << "JSON should match expected";
   };

   "write to std::span that is too small returns buffer_overflow"_test = [] {
      simple_medium obj{};
      std::array<char, 5> storage{};
      std::span<char> buffer(storage); // Too small

      auto result = glz::write_json(obj, buffer);
      expect(result.ec == glz::error_code::buffer_overflow) << "should return buffer_overflow error";
   };

   "write array to bounded buffer works correctly"_test = [] {
      std::vector<int> arr{1, 2, 3, 4, 5};
      std::array<char, 512> buffer{}; // Minimum 512 bytes for bounded buffers

      auto result = glz::write_json(arr, buffer);
      expect(not result) << "write should succeed";
      std::string_view json(buffer.data(), result.count);
      expect(json == "[1,2,3,4,5]") << "JSON array should match";
   };

   "write large array to small bounded buffer fails"_test = [] {
      std::vector<int> arr{1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
      std::array<char, 8> buffer{}; // Too small

      auto result = glz::write_json(arr, buffer);
      expect(result.ec == glz::error_code::buffer_overflow) << "should return buffer_overflow for large array";
   };

   "resizable buffer still works as before"_test = [] {
      simple_medium obj{};
      std::string buffer;

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "write to resizable buffer should succeed";
      expect(buffer == R"({"x":42,"name":"hello"})") << "JSON should match expected";
   };

   "error_ctx count reflects bytes written before overflow"_test = [] {
      simple_very_long obj{};
      std::array<char, 20> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(result.ec == glz::error_code::buffer_overflow) << "should return buffer_overflow";
      // count should reflect some bytes were written before overflow
      expect(result.count > 0) << "some bytes should have been written before overflow";
   };

   // Test #3: Prettified output to bounded buffer
   "prettified json to bounded buffer"_test = [] {
      simple_short obj{};
      std::array<char, 1024> buffer{};

      auto result = glz::write<glz::opts{.prettify = true}>(obj, buffer);
      expect(not result) << "prettified write should succeed";
      expect(result.count > 0) << "count should be non-zero";

      std::string_view json(buffer.data(), result.count);
      // Verify output is actually prettified (contains newlines and indentation)
      expect(json.find('\n') != std::string_view::npos) << "prettified output should contain newlines";
      expect(json.find("   ") != std::string_view::npos) << "prettified output should contain indentation";
   };

   // Test #4: Deeply nested structures
   "deeply nested struct to bounded buffer"_test = [] {
      Outer obj{};
      std::array<char, 1024> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "nested struct write should succeed";
      expect(result.count > 0) << "count should be non-zero";

      // Verify round-trip
      Outer parsed{};
      auto read_result = glz::read_json(parsed, std::string_view(buffer.data(), result.count));
      expect(not read_result) << "read should succeed";
      expect(parsed.middle.inner.x == obj.middle.inner.x) << "nested value should match";
      expect(parsed.middle.name == obj.middle.name) << "nested string should match";
      expect(parsed.data == obj.data) << "nested vector should match";
   };

   // Test #5: Array serialization (map with string keys triggers unimplemented string path)
   "vector to bounded buffer succeeds"_test = [] {
      std::vector<int> obj{1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "vector write should succeed";
      expect(result.count > 0) << "count should be non-zero";

      std::string_view json(buffer.data(), result.count);
      expect(json == "[1,2,3,4,5,6,7,8,9,10]") << "should match expected array";
   };

   "large vector to small bounded buffer fails"_test = [] {
      std::vector<int> obj;
      for (int i = 0; i < 200; ++i) {
         obj.push_back(i);
      }
      // 512 bytes minimum - but too small for 200 integers
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(result.ec == glz::error_code::buffer_overflow) << "large vector should overflow small buffer";
   };

   // Test: Map with string keys to bounded buffer
   "map with string keys to bounded buffer succeeds"_test = [] {
      std::map<std::string, int> obj{{"alpha", 1}, {"beta", 2}, {"gamma", 3}};
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "map write should succeed";
      expect(result.count > 0) << "count should be non-zero";

      std::string_view json(buffer.data(), result.count);
      // Map order is sorted by key
      expect(json == R"({"alpha":1,"beta":2,"gamma":3})") << "should match expected map JSON";
   };

   "map with long string keys to small buffer fails"_test = [] {
      std::map<std::string, int> obj;
      // Create keys that will exceed the buffer
      for (int i = 0; i < 50; ++i) {
         obj["key_with_a_reasonably_long_name_" + std::to_string(i)] = i;
      }
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(result.ec == glz::error_code::buffer_overflow) << "large map should overflow small buffer";
   };

   "struct with string member to bounded buffer"_test = [] {
      ComplexStruct obj{};
      obj.name = "a test string that should serialize correctly";
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "struct with string should serialize successfully";
      expect(result.count > 0) << "count should be non-zero";

      // Verify round-trip
      std::string_view json(buffer.data(), result.count);
      ComplexStruct parsed{};
      auto read_result = glz::read_json(parsed, json);
      expect(not read_result) << "read should succeed";
      expect(parsed.name == obj.name) << "string member should match";
   };

   // Test #8: Round-trip test with complex structure
   "bounded buffer round-trip"_test = [] {
      ComplexStruct original{};
      std::array<char, 2048> buffer{};

      auto write_result = glz::write_json(original, buffer);
      expect(not write_result) << "write should succeed";

      std::string_view json(buffer.data(), write_result.count);
      ComplexStruct parsed{};
      auto read_result = glz::read_json(parsed, json);
      expect(not read_result) << "read should succeed";

      expect(parsed.id == original.id) << "id should match";
      expect(parsed.name == original.name) << "name should match";
      expect(parsed.values == original.values) << "values should match";
      expect(parsed.optional_field == original.optional_field) << "optional_field should match";
      expect(parsed.active == original.active) << "active should match";
   };

   // Test #10: ec.count accuracy on overflow (more detailed)
   "ec.count accurately reflects bytes written before overflow"_test = [] {
      OverflowTest obj{};
      // Add more data to ensure overflow
      for (int i = 21; i < 200; ++i) {
         obj.data.push_back(i);
      }

      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(result.ec == glz::error_code::buffer_overflow) << "should return buffer_overflow";
      expect(result.count > 0) << "count should be positive";
      expect(result.count <= buffer.size()) << "count should not exceed buffer size";

      // The partial output should start with {"a":1,"data":[
      std::string_view partial(buffer.data(), result.count);
      expect(partial.find("{\"a\":1") != std::string_view::npos) << "partial should contain start of object";
   };

   // Test: String with escape characters to bounded buffer
   "string with escapes to bounded buffer"_test = [] {
      std::string obj = "Hello \"World\"\nWith\tEscapes\\And\\More";
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "string with escapes should serialize successfully";
      expect(result.count > 0) << "count should be non-zero";

      // Verify round-trip
      std::string_view json(buffer.data(), result.count);
      std::string parsed;
      auto read_result = glz::read_json(parsed, json);
      expect(not read_result) << "read should succeed";
      expect(parsed == obj) << "escaped string should round-trip correctly";
   };

   "long string with escapes overflows small buffer"_test = [] {
      // Create a string with many escape characters
      std::string obj;
      for (int i = 0; i < 100; ++i) {
         obj += "\"escape\"\t";
      }
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(result.ec == glz::error_code::buffer_overflow) << "long escaped string should overflow";
   };

   // Test: Vector of strings to bounded buffer
   "vector of strings to bounded buffer"_test = [] {
      std::vector<std::string> obj{"hello", "world", "test", "strings"};
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "vector of strings should serialize successfully";

      std::string_view json(buffer.data(), result.count);
      expect(json == R"(["hello","world","test","strings"])") << "should match expected JSON";

      // Verify round-trip
      std::vector<std::string> parsed;
      auto read_result = glz::read_json(parsed, json);
      expect(not read_result) << "read should succeed";
      expect(parsed == obj) << "vector of strings should round-trip correctly";
   };

   "large vector of strings overflows"_test = [] {
      std::vector<std::string> obj;
      for (int i = 0; i < 100; ++i) {
         obj.push_back("string_number_" + std::to_string(i));
      }
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(result.ec == glz::error_code::buffer_overflow) << "large vector of strings should overflow";
   };

   // Test: Single character serialization
   "single char to bounded buffer"_test = [] {
      char obj = 'X';
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "single char should serialize successfully";

      std::string_view json(buffer.data(), result.count);
      expect(json == "\"X\"") << "should be quoted character";
   };

   "escaped char to bounded buffer"_test = [] {
      char obj = '\n';
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "escaped char should serialize successfully";

      std::string_view json(buffer.data(), result.count);
      expect(json == "\"\\n\"") << "should be escaped newline";
   };

   // Test: Empty string edge case
   "empty string to bounded buffer"_test = [] {
      std::string obj;
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "empty string should serialize successfully";

      std::string_view json(buffer.data(), result.count);
      expect(json == "\"\"") << "should be empty quoted string";
   };

   // Test: Long string that causes overflow mid-serialization
   "long string overflow detection"_test = [] {
      // Create a string longer than the buffer
      std::string obj(600, 'x');
      std::array<char, 512> buffer{};

      auto result = glz::write_json(obj, buffer);
      expect(result.ec == glz::error_code::buffer_overflow) << "long string should overflow";
   };

   // Test: always_null_t (glz::generic null) to bounded buffer (issue #2362)
   "always_null_t to bounded buffer"_test = [] {
      glz::generic obj{}; // default constructed generic is null
      std::array<char, 512> storage{};
      std::span<char> buffer(storage);

      auto result = glz::write_json(obj, buffer);
      expect(not result) << "always_null_t write to span should succeed";
      std::string_view json(buffer.data(), result.count);
      expect(json == "null") << "should serialize as null";
   };

   "always_null_t to small bounded buffer"_test = [] {
      glz::generic obj{}; // default constructed generic is null
      std::array<char, 2> storage{};
      std::span<char> buffer(storage);

      auto result = glz::write_json(obj, buffer);
      expect(result.ec == glz::error_code::buffer_overflow) << "should return buffer_overflow for too-small buffer";
   };

   // Regression test for issue #2455: out-of-bounds write with prettify + quoted_num
   "prettify with fixed_padding struct"_test = [] {
      issue2455_wrapper w{};
      std::memset(&w, 128, sizeof(w));
      std::string buffer;
      constexpr auto opts = glz::opt_on<glz::opts{.prettify = true}, glz::quoted_num_opt_tag{}>();
      auto ec = glz::write<opts>(w, buffer);
      expect(not ec) << "prettify with many fields should not crash";
      expect(buffer.size() > 0) << "output should not be empty";
   };

   "prettify into a bounded buffer that is too small"_test = [] {
      // `dump` grows a resizable destination but writes straight through a bounded one, so
      // prettify owes it the room for every write. Without those checks this ran off the end of
      // the array and reported nothing at all.
      const std::string in = R"({"a":1,"b":[1,2,3]})";
      std::array<char, 8> buffer{};

      glz::context ctx{};
      glz::detail::prettify_json<glz::opts{}>(ctx, in, buffer);
      expect(ctx.error == glz::error_code::buffer_overflow) << int(ctx.error);
   };

   "prettify into a bounded buffer that fits exactly"_test = [] {
      // The two sizes below pin the reservations from both sides, which is the only way to catch a
      // reservation that is wrong rather than merely present. Exactly enough room has to succeed,
      // or some reserve is asking for more than its write stores and output that fits is being
      // refused. One byte less has to be refused, which is the case that walks off the end of the
      // array without the checks. A buffer with room to spare proves neither, since it never
      // reaches a reservation that can fail. The comment carries a write of its own, which is why
      // the input is JSONC.
      const std::string in = R"({"a":1,/* note */"b":[1,2,3]})";
      const std::string expected = glz::prettify_jsonc(in);
      expect(expected.size() == 65u) << expected.size();

      std::array<char, 65> exact{};
      glz::context exact_ctx{};
      glz::detail::prettify_json<glz::opts{.comments = true}>(exact_ctx, in, exact);
      expect(not bool(exact_ctx.error)) << int(exact_ctx.error);
      expect(std::string_view{exact.data(), exact.size()} == expected);

      // And one byte short has to be refused rather than rounded off
      std::array<char, 64> short_by_one{};
      glz::context short_ctx{};
      glz::detail::prettify_json<glz::opts{.comments = true}>(short_ctx, in, short_by_one);
      expect(short_ctx.error == glz::error_code::buffer_overflow) << int(short_ctx.error);
   };

   "prettify does not write inside a line comment it could not close"_test = [] {
      // The break a line comment defers is itself a write, so on a bounded output it can be the
      // write that runs out of room. Reporting that rather than swallowing it is what keeps the
      // token behind the comment out of it: with the failure ignored, a 23 byte output comes back
      // as `// c"b"`, which is not a truncated document but a wrong one, with the key commented
      // out. 23 is the size that tells the two apart -- the break needs four bytes and does not
      // fit, while the three the key needs still do.
      const std::string in = "{\"a\":1, // c\n\"b\":2}";

      std::array<char, 23> tight{};
      glz::context tight_ctx{};
      const auto written = glz::detail::prettify_json<glz::opts{.comments = true}>(tight_ctx, in, tight);
      expect(tight_ctx.error == glz::error_code::buffer_overflow) << int(tight_ctx.error);
      expect(written == 20u) << written;
      expect(std::string_view{tight.data(), written} == "{\n   \"a\": 1,\n   // c")
         << std::string_view{tight.data(), written};

      // With room for the break the document completes
      std::array<char, 32> roomy{};
      glz::context roomy_ctx{};
      const auto complete = glz::detail::prettify_json<glz::opts{.comments = true}>(roomy_ctx, in, roomy);
      expect(not bool(roomy_ctx.error)) << int(roomy_ctx.error);
      expect(std::string_view{roomy.data(), complete} == glz::prettify_jsonc(in));
   };

   "prettify grows past twice its input"_test = [] {
      // Pins the premise rather than the fix: prettified output has no bound that a single upfront
      // reservation could use, which is why the writes are checked one at a time. A resizable
      // destination starts at twice the input size and every nesting level adds a newline and its
      // indentation, so this document expands more than sixteen fold.
      const std::string in = "[[[[[[[[[[1]]]]]]]]]]";
      auto pretty = glz::prettify_json(in);
      expect(pretty.size() > 2 * in.size()) << pretty.size();
      expect(glz::minify_json(pretty) == in) << pretty;
   };
};

namespace json_depth
{
   struct list_node
   {
      std::unique_ptr<list_node> next{};
      int n{};
   };

   struct one_field
   {
      int a{};
   };

   struct alt_a
   {
      int a{};
   };
   struct alt_b
   {
      int b{};
   };

   inline std::string nested_objects(size_t levels, std::string_view key = "next")
   {
      std::string b;
      for (size_t i = 0; i < levels; ++i) {
         b += "{\"";
         b += key;
         b += "\":";
      }
      b += "null";
      b.append(levels, '}');
      return b;
   }

   // Two array alternatives, so the variant is not auto-deducible and each level tries both.
   struct node;
   using two_arrays = std::variant<std::vector<node>, std::list<node>>;
   struct node
   {
      two_arrays child{};
   };

   inline std::string nested_arrays(size_t levels)
   {
      std::string b;
      b.append(levels, '[');
      b.append(levels, ']');
      return b;
   }
}

suite json_recursion_depth_limit = [] {
   using namespace json_depth;

   "a recursive type is bounded by the depth limit, not by the stack"_test = [] {
      // Nesting is driven by the input, not by the type, so the readers have to count it. 100k levels
      // of "{\"next\":" is 900 KB against a default 8 MB stack (1 MB on Windows).
      list_node deep_out{};
      expect(glz::read_json(deep_out, nested_objects(100'000)) == glz::error_code::exceeded_max_recursive_depth);

      list_node ok_out{};
      expect(not glz::read_json(ok_out, nested_objects(100))) << "nesting within the limit must still read";
   };

   "the limit binds at max_recursive_depth_limit levels"_test = [] {
      list_node at_limit{};
      expect(not glz::read_json(at_limit, nested_objects(glz::max_recursive_depth_limit)));

      list_node past_limit{};
      expect(glz::read_json(past_limit, nested_objects(glz::max_recursive_depth_limit + 1)) ==
             glz::error_code::exceeded_max_recursive_depth);
   };

   "untyped reads are bounded too"_test = [] {
      glz::generic out{};
      expect(glz::read_json(out, nested_arrays(100'000)) == glz::error_code::exceeded_max_recursive_depth);
   };

   "prettify binds at the same level as the readers"_test = [] {
      // Prettify has to accept every document the validator does, and reject the next level with the
      // same error.
      const auto at_limit = nested_arrays(glz::max_recursive_depth_limit);
      expect(not glz::validate_jsonc(at_limit));
      std::string pretty{};
      expect(not glz::prettify_jsonc(at_limit, pretty));
      expect(glz::minify_json(pretty) == at_limit);

      const auto past_limit = nested_arrays(glz::max_recursive_depth_limit + 1);
      expect(glz::validate_jsonc(past_limit) == glz::error_code::exceeded_max_recursive_depth);
      expect(glz::prettify_jsonc(past_limit, pretty) == glz::error_code::exceeded_max_recursive_depth);
      expect(glz::prettify_json(past_limit, pretty) == glz::error_code::exceeded_max_recursive_depth);

      expect(not glz::prettify_jsonc(nested_objects(glz::max_recursive_depth_limit), pretty));
      expect(glz::prettify_jsonc(nested_objects(glz::max_recursive_depth_limit + 1), pretty) ==
             glz::error_code::exceeded_max_recursive_depth);
   };

   "a validated skip of an unknown key is bounded"_test = [] {
      // The default skip walks the nest iteratively; validate_skipped parses it, which recurses.
      struct validating : glz::opts
      {
         bool validate_skipped = true;
      };
      static constexpr validating opts{{glz::opts{.error_on_unknown_keys = false}}};

      std::string buffer = R"({"zz":)";
      buffer += nested_arrays(100'000);
      buffer += "}";

      one_field out{};
      expect(glz::read<opts>(out, buffer) == glz::error_code::exceeded_max_recursive_depth);
   };

   "an over-nested variant errors instead of retrying every alternative"_test = [] {
      // Two array alternatives make this variant non-auto-deducible, so each level tries both. Past
      // the limit every level fails identically, and a retry that rewound the depth handed the next
      // alternative a fresh budget to re-descend on: N^depth work for a 1.5 KB buffer. The limit is
      // reached at 128 levels here because the array and the object each count. This must error
      // immediately, so a regression shows up as a hung test rather than a failed assertion.
      const auto build = [](size_t levels) {
         std::string b;
         for (size_t i = 0; i < levels; ++i) b += R"([{"child":)";
         b += "[]";
         for (size_t i = 0; i < levels; ++i) b += "}]";
         return b;
      };

      two_arrays under{};
      expect(not glz::read_json(under, build(glz::max_recursive_depth_limit / 2 - 1)));

      two_arrays over{};
      expect(glz::read_json(over, build(glz::max_recursive_depth_limit / 2)) ==
             glz::error_code::exceeded_max_recursive_depth);

      two_arrays far_over{};
      expect(glz::read_json(far_over, build(5000)) == glz::error_code::exceeded_max_recursive_depth);
   };

   "std::expected does not spend a level per value"_test = [] {
      // The wrapper reader holds a level while it scans for the "unexpected" key, and every path has
      // to give it back -- the two that rewind and re-read the object through a counting reader
      // included. Leaking it capped a run of wrappers at 256.
      //
      // Reads share one context rather than filling a std::vector<std::expected<...>>, which is the
      // same test but instantiates vector's iterator comparison against std::expected; libc++ on the
      // P2996 clang recurses into its own operator== constraint there and fails to compile.
      glz::context ctx{};
      for (size_t i = 0; i < 2 * glz::max_recursive_depth_limit; ++i) {
         std::expected<one_field, std::string> out{};
         const auto ec = glz::read<glz::opts{}>(out, R"({"a":1})", ctx);
         expect(not ec) << "read " << i << ": " << glz::format_error(ec);
         if (ec) break;
      }
      expect(ctx.depth == 0) << "the reader must leave the depth balanced: " << ctx.depth;

      // Holding the level on the error paths is what still catches a truncated wrapper when the
      // buffer is not null terminated.
      static constexpr glz::opts nnt{.null_terminated = false};
      for (const std::string_view prefix : {R"({"unexpected")", R"({"unexpected":"boom")"}) {
         std::vector<char> buf{prefix.begin(), prefix.end()};
         const std::string_view view{buf.data(), buf.data() + buf.size()};
         std::expected<one_field, std::string> trunc{};
         expect(bool(glz::read<nnt>(trunc, view))) << "truncated wrapper must not succeed: " << prefix;
      }
   };

   "partial_read leaves the depth balanced"_test = [] {
      // A partial read stops on a success path, so it has to close its level like any other exit;
      // otherwise the count creeps up across reads that share a context.
      static constexpr glz::opts partial{.partial_read = true};

      glz::context ctx{};
      for (size_t i = 0; i < 2 * glz::max_recursive_depth_limit; ++i) {
         one_field out{};
         const auto ec = glz::read<partial>(out, R"({"a":1,"zz":2})", ctx);
         expect(not ec) << "read " << i << ": " << glz::format_error(ec);
         if (ec) break;
      }
      expect(ctx.depth == 0) << ctx.depth;
   };

   "an ambiguous nest cannot multiply the work of resolving it"_test = [] {
      // The JSON analogue of the BEVE cascade: two array alternatives, so every level tries both,
      // with a malformed leaf at the bottom that every level retries. 339 bytes took 40 seconds
      // before the speculation budget capped the total re-parsed bytes; the cost no longer grows
      // with depth. See speculation_guard.hpp for what is timed.
      const auto build = [](size_t levels) {
         std::string b;
         for (size_t i = 0; i < levels; ++i) b += R"([{"child":)";
         b += "[{]"; // malformed leaf
         for (size_t i = 0; i < levels; ++i) b += "}]";
         return b;
      };

      glz_test::expect_bounded_by_speculation_budget(
         build,
         [](const std::string& buffer, glz::context& ctx) {
            two_arrays out{};
            return glz::read<glz::opts{}>(out, buffer, ctx);
         },
         glz::error_code::expected_quote, 8, 24, 96);
   };

   "rejected variant alternatives do not spend the depth budget"_test = [] {
      // Each element tries alt_a first and fails inside its object, which leaves that level counted
      // until the alternative is rewound. Without the rewind this errors once 256 elements have been
      // attempted, even though the document is two levels deep.
      std::string buffer = "[";
      for (size_t i = 0; i < 2 * glz::max_recursive_depth_limit; ++i) {
         if (i) buffer += ',';
         buffer += R"({"b":1})";
      }
      buffer += "]";

      std::vector<std::variant<alt_a, alt_b>> out{};
      const auto ec = glz::read<glz::opts{.error_on_unknown_keys = false}>(out, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(out.size() == 2 * glz::max_recursive_depth_limit);
   };
};

// Buffers that promise only what glaze's concepts require; see tests/minimal_buffer.hpp.
// Regression coverage for GitHub issue #2854.
using test_buffers::qt_style_buffer;
using test_buffers::read_only_buffer;

// contiguous is the constraint glz::read actually selects on; is_buffer is the weaker public
// spelling the issue reported against. Both must hold.
static_assert(glz::contiguous<qt_style_buffer>);
static_assert(glz::is_buffer<qt_style_buffer>);
static_assert(glz::contiguous<read_only_buffer>);

struct no_empty_payload
{
   int i{};
   std::string s{};
};

suite buffer_without_member_empty = [] {
   "round trip"_test = [] {
      qt_style_buffer buffer{};
      expect(not glz::write_json(no_empty_payload{42, "hello"}, buffer));
      expect(std::string_view(buffer.data(), buffer.size()) == R"({"i":42,"s":"hello"})");

      no_empty_payload value{};
      expect(not glz::read_json(value, buffer));
      expect(value.i == 42);
      expect(value.s == "hello");
   };

   "empty buffer reports no_read_input"_test = [] {
      qt_style_buffer buffer{};
      no_empty_payload value{};
      expect(glz::read_json(value, buffer).ec == glz::error_code::no_read_input);
   };

   "get_view_json"_test = [] {
      qt_style_buffer buffer{};
      expect(not glz::write_json(no_empty_payload{5, "view"}, buffer));

      const auto view = glz::get_view_json<"/i">(buffer);
      expect(view.has_value());
      if (view) {
         expect(std::string_view(view->data(), view->size()) == "5");
      }
   };

   "get_view_json with a runtime pointer"_test = [] {
      // A separate overload from the compile-time one above, with its own empty check.
      qt_style_buffer buffer{};
      expect(not glz::write_json(no_empty_payload{6, "runtime"}, buffer));

      const auto view = glz::get_view_json("/i", buffer);
      expect(view.has_value());
      if (view) {
         expect(std::string_view(view->data(), view->size()) == "6");
      }
   };

   "get_view_json on an empty buffer"_test = [] {
      qt_style_buffer buffer{};
      const auto view = glz::get_view_json<"/i">(buffer);
      expect(not view.has_value());
      if (not view) {
         expect(view.error().ec == glz::error_code::no_read_input);
      }
   };

   "prettify and minify"_test = [] {
      qt_style_buffer buffer{};
      expect(not glz::write_json(no_empty_payload{9, "p"}, buffer));

      // Both sides are custom buffers: the output side is what catches prettify reaching for
      // clear(), which output_buffer never promised.
      qt_style_buffer pretty{};
      glz::prettify_json(buffer, pretty);
      expect(std::string_view(pretty.data(), pretty.size()).contains("\n"));

      qt_style_buffer minified{};
      glz::minify_json(pretty, minified);
      expect(std::string_view(minified.data(), minified.size()) == R"({"i":9,"s":"p"})");
   };

   // A buffer that keeps no '\0' of its own is read with bounds rather than a sentinel, because
   // nothing pads it any more. Nothing here can be spelled with std::string: it terminates itself,
   // so it never takes that path.
   "buffer without its own terminator"_test = [] {
      static_assert(not glz::self_terminating<qt_style_buffer>);
      static_assert(glz::self_terminating<std::string>);

      qt_style_buffer buffer{};
      buffer.assign(R"({"i":7,"s":"tail"})");
      no_empty_payload value{};
      expect(not glz::read_json(value, buffer));
      expect(value.i == 7);
      expect(value.s == "tail");
      // The read must not have grown it to make room for a sentinel, or shrunk it back after.
      expect(buffer.size() == 18);

      // Every truncation of a valid document is rejected rather than read off the end of the buffer.
      const std::string_view full = R"({"i":7,"s":"aéb"})";
      for (size_t n = 1; n < full.size(); ++n) {
         qt_style_buffer cut{};
         cut.assign(full.substr(0, n));
         no_empty_payload partial{};
         expect(bool(glz::read_json(partial, cut))) << "truncation at " << n;
      }
   };

   "prettify an empty buffer"_test = [] {
      qt_style_buffer in{};
      qt_style_buffer out{};
      out.assign("stale");
      glz::prettify_json(in, out);
      expect(out.size() == 0);
   };

   "minify_jsonc"_test = [] {
      // The two-argument overload once took `in` by const reference while the implementation
      // resized it, so no argument type could ever match it. Nothing resizes the input now, but the
      // overload still has to be callable.
      std::string in = R"({"i":1, /* note */ "s":"x"})";
      std::string out{};
      glz::minify_jsonc(in, out);
      expect(out == R"({"i":1,/* note */"s":"x"})") << out;
   };

   "jsonc line comments survive the formatters (#2864)"_test = [] {
      // A line comment used to be scanned as a block comment: the scan looked for a closing
      // delimiter all the way to the end of the buffer, found none, and everything after the
      // comment was dropped without a word.
      std::string in = "{\"i\":1, // note\n \"s\":\"x\"}";
      expect(glz::minify_jsonc(in) == R"({"i":1,"s":"x"})") << glz::minify_jsonc(in);

      // A file that opens with a comment, which is how most hand-written ones do, is still a
      // document afterwards. This whole input used to minify to an empty string.
      std::string header = "// Copyright 2026 Example Corp\n// SPDX-License-Identifier: MIT\n{\n  \"a\": 1\n}\n";
      expect(glz::minify_jsonc(header) == R"({"a":1})") << glz::minify_jsonc(header);

      // Block comments are still carried through as written
      std::string block = R"({"a":1, /* note */ "b":2})";
      expect(glz::minify_jsonc(block) == R"({"a":1,/* note */"b":2})") << glz::minify_jsonc(block);

      // Comment delimiters inside a string are string content, not comments
      std::string strings = R"({"u":"http://x","v":"a/*b"})";
      expect(glz::minify_jsonc(strings) == strings) << glz::minify_jsonc(strings);
   };

   "jsonc line comments in prettify end their line (#2864)"_test = [] {
      // Prettifying drops the newline that ends a line comment along with the rest of the input's
      // whitespace, so it has to emit one of its own or the comment swallows the rest of the line.
      const std::string in = "{\"i\":1, // note\n \"s\":\"x\"}";
      std::string out{};
      expect(not glz::prettify_jsonc(in, out));
      expect(out == "{\n   \"i\": 1,\n   // note\n   \"s\": \"x\"\n}") << out;

      // The same document either way round
      auto canonical = [](const std::string& text) {
         glz::generic value{};
         std::string copy = text;
         if (glz::read_jsonc(value, copy)) {
            return std::string{"<unreadable>"};
         }
         std::string serialized{};
         (void)glz::write_json(value, serialized);
         return serialized;
      };
      expect(canonical(out) == canonical(in)) << canonical(out) << " vs " << canonical(in);

      // A leading comment takes its own line, and the value behind it survives
      std::string leading = "// c\n{\"a\":1}";
      std::string leading_out{};
      expect(not glz::prettify_jsonc(leading, leading_out));
      expect(leading_out == "// c\n{\n   \"a\": 1\n}") << leading_out;

      // Two in a row each get a line
      std::string pair_in = "{\n// one\n// two\n\"a\":1}";
      std::string pair_out{};
      expect(not glz::prettify_jsonc(pair_in, pair_out));
      expect(pair_out == "{\n   // one\n   // two\n   \"a\": 1\n}") << pair_out;

      // A comment at the end of the input does not leave a trailing newline behind: the break is
      // deferred to the next write, and there is none.
      std::string trailing = R"({"a":1} // tail)";
      std::string trailing_out{};
      expect(not glz::prettify_jsonc(trailing, trailing_out));
      expect(trailing_out == "{\n   \"a\": 1\n}// tail") << trailing_out;
   };

   "jsonc a line comment before a closing bracket keeps its own line (#2864)"_test = [] {
      // The deferred break must neither go missing nor be doubled when the write that follows a
      // line comment is a closing bracket, which emits a break of its own.
      std::string object = "{\"a\":1, // c\n}";
      std::string object_out{};
      expect(not glz::prettify_jsonc(object, object_out));
      expect(object_out == "{\n   \"a\": 1,\n   // c\n}") << object_out;

      std::string array = "[\"a\", // c\n]";
      std::string array_out{};
      expect(not glz::prettify_jsonc(array, array_out));
      expect(array_out == "[\n   \"a\",\n   // c\n]") << array_out;
   };

   "jsonc line comments end on a carriage return (#2864)"_test = [] {
      // A carriage return ends a line comment on its own, so a document written with CR line
      // endings is not swallowed from its first comment onwards.
      for (const std::string& in :
           {std::string{"{\"a\":1, // c\r\"b\":2}"}, std::string{"{\"a\":1, // c\r\n\"b\":2}"}}) {
         std::string copy = in;
         expect(glz::minify_jsonc(copy) == R"({"a":1,"b":2})") << in;

         glz::generic value{};
         std::string read_copy = in;
         expect(not glz::read_jsonc(value, read_copy)) << in;
         expect(not glz::validate_jsonc(std::string_view{in})) << in;

         std::string pretty{};
         expect(not glz::prettify_jsonc(in, pretty)) << in;
         expect(pretty.find("// c\n") != std::string::npos) << pretty;
         glz::generic round_tripped{};
         std::string pretty_copy = pretty;
         expect(not glz::read_jsonc(round_tripped, pretty_copy)) << pretty;
      }
   };

   "jsonc unterminated comments and strings are reported (#2864)"_test = [] {
      // An empty view out of the string and comment scanners was indistinguishable from a
      // successful scan. Minify read it as nothing to write and truncated; prettify handed it to a
      // memcpy that read from a null pointer. Both report the reason for it now.
      std::string out{};

      std::string unterminated_comment = R"({"a":1} /* oops)";
      expect(glz::minify_jsonc(unterminated_comment, out) == glz::error_code::expected_end_comment);
      expect(glz::prettify_jsonc(unterminated_comment, out) == glz::error_code::expected_end_comment);

      std::string unterminated_string = R"({"a":"oops)";
      expect(glz::minify_jsonc(unterminated_string, out) == glz::error_code::unexpected_end);
      expect(glz::prettify_jsonc(unterminated_string, out) == glz::error_code::unexpected_end);

      // A '/' that opens no comment, and one that is the last byte there is
      std::string opens_nothing = R"({"a":1}/x)";
      expect(glz::minify_jsonc(opens_nothing, out) == glz::error_code::expected_end_comment);
      std::string lone_slash = R"({"a":1}/)";
      expect(glz::minify_jsonc(lone_slash, out) == glz::error_code::unexpected_end);

      // The validator checks what follows a complete value, which is where a comment left open at
      // the end of a document sits. It used to accept these silently.
      expect(glz::validate_jsonc(std::string_view{unterminated_comment}) == glz::error_code::expected_end_comment);
      expect(bool(glz::validate_jsonc(std::string_view{unterminated_string})));
      expect(bool(glz::validate_jsonc(std::string_view{opens_nothing})));

      // A read validates the value itself rather than what trails it, so the open comment is
      // covered here from inside the document.
      glz::generic value{};
      std::string inner = R"({"a":1 /* oops)";
      expect(glz::read_jsonc(value, inner) == glz::error_code::expected_end_comment);

      // A line comment is ended by the end of the buffer, so this one is well formed
      std::string no_newline = R"({"a":1} // no newline at eof)";
      expect(not glz::minify_jsonc(no_newline, out));
      expect(out == R"({"a":1})") << out;
   };

   "jsonc a block comment is not closed by its own opening (#2864)"_test = [] {
      // The scan took any '*' before a '/' as the closing delimiter, including the '*' of the
      // opener, so "/*/" looked complete and swallowed whatever followed it.
      std::string out{};
      std::string bare = R"({"a":1, /*/ "b":2})";
      expect(glz::minify_jsonc(bare, out) == glz::error_code::expected_end_comment);
      glz::generic value{};
      std::string bare_copy = bare;
      expect(glz::read_jsonc(value, bare_copy) == glz::error_code::expected_end_comment);

      // Given the rest of it, the delimiter that counts is the real one
      std::string closed = R"({"a":1} /*/ x */)";
      expect(not glz::minify_jsonc(closed, out));
      expect(out == R"({"a":1}/*/ x */)") << out;
   };

   "jsonc a run of stars before the closing delimiter (#2864)"_test = [] {
      // skip_comment stepped two bytes over every star it did not close on, so a star was examined
      // as a candidate delimiter only at an even offset within its run: the closing delimiter of
      // "/***\/" sat in plain sight and was never looked at. The formatters scanned these
      // correctly, so minify_jsonc emitted comments read_jsonc could not read back.
      //
      // Both parities are exercised because only the even ones used to fail.
      for (size_t stars = 1; stars <= 8; ++stars) {
         const std::string comment = "/*" + std::string(stars, '*') + "/";
         std::string in = "{" + comment + " \"s\":\"x\"}";

         glz::generic value{};
         std::string copy = in;
         expect(not glz::read_jsonc(value, copy)) << comment;
         expect(not glz::validate_jsonc(std::string_view{in})) << comment;
         expect(value["s"].get<std::string>() == "x") << comment;

         const std::string minified = glz::minify_jsonc(in);
         glz::generic round_tripped{};
         std::string minified_copy = minified;
         expect(not glz::read_jsonc(round_tripped, minified_copy)) << comment << " -> " << minified;
         expect(round_tripped["s"].get<std::string>() == "x") << comment << " -> " << minified;
      }

      // Two delimiter sequences in a row are where the stepping and the self-closing scan pulled in
      // opposite directions: the reader accepted all three of these, closing on the second
      // delimiter and swallowing the stray bytes, while the formatter closed on the first and
      // truncated its output without a word. What matters is that the three entry points now agree,
      // whichever way each shape falls -- "/*" "/***" "/" is one whole comment, the other two leave
      // a stray "*" "/" behind -- so this asks for agreement rather than pinning a verdict.
      for (std::string_view shape : {"/***/*/", "/*/***/", "/***/***/"}) {
         const std::string in = "{\"a\":1, " + std::string{shape} + " \"b\":2}";

         glz::generic value{};
         std::string copy = in;
         const bool read_rejected = bool(glz::read_jsonc(value, copy));
         const bool validate_rejected = bool(glz::validate_jsonc(std::string_view{in}));
         std::string out{};
         std::string minify_copy = in;
         const bool minify_rejected = bool(glz::minify_jsonc(minify_copy, out));

         expect(read_rejected == validate_rejected) << shape;
         expect(read_rejected == minify_rejected) << shape;

         // And when they all accept it, the output has to read back to the same value
         if (not read_rejected) {
            glz::generic round_tripped{};
            std::string out_copy = out;
            expect(not glz::read_jsonc(round_tripped, out_copy)) << shape << " -> " << out;
            expect(round_tripped["b"].get<double>() == 2.0) << shape << " -> " << out;
         }
      }
   };

   "the formatters report no error on valid jsonc (#2864)"_test = [] {
      // Minifying ended its null terminated run by classifying the terminator, which is not a JSON
      // token, so it left syntax_error behind on every input it was ever given, valid or not. That
      // is what made the error not worth returning, so a spurious error here is worth failing on.
      auto expect_no_error = [](const std::string& in) {
         std::string copy = in;
         std::string minified{};
         expect(not glz::minify_jsonc(copy, minified)) << in;

         std::string pretty{};
         expect(not glz::prettify_jsonc(in, pretty)) << in;

         // And the same for the non-comment entry points, which share the scan
         std::string plain_copy = in;
         std::string plain_minified{};
         expect(not glz::minify_json(plain_copy, plain_minified) || in.find('/') != std::string::npos) << in;
         return minified;
      };

      expect(expect_no_error(R"({"a":1,"b":2})") == R"({"a":1,"b":2})");
      expect(expect_no_error(R"({"a":1, /* c */ "b":2})") == R"({"a":1,/* c */"b":2})");
      expect(expect_no_error("{\"a\":1, // c\n \"b\":2}") == R"({"a":1,"b":2})");
      expect(expect_no_error(R"({"in_place":/* c */1})") == R"({"in_place":/* c */1})");
      (void)expect_no_error(R"([1,2,3])");
      (void)expect_no_error(R"({"nested":{"deep":[{"x":null},true,false]}})");
      (void)expect_no_error(R"({"empty":{},"earr":[],"s":"","num":-1.5e3})");
   };

   "the formatters do not invent literal bytes (#2864)"_test = [] {
      // The type table matches a literal on its first byte, and the writers then dump their own
      // spelling of it: {"a":tru } came out as {"a":true}, a well-formed document the input never
      // said. Five such inputs round-tripped to a different value.
      std::string out{};
      for (std::string_view in : {R"({"a":tru })", R"({"a":fals })", R"([nul ])", R"({"a":nulll})"}) {
         std::string copy{in};
         expect(bool(glz::minify_jsonc(copy, out))) << in;
         expect(bool(glz::prettify_jsonc(copy, out))) << in;
      }

      // And an input that stops inside a literal is short rather than wrong
      std::string truncated = R"([tru)";
      expect(glz::minify_jsonc(truncated, out) == glz::error_code::unexpected_end);

      // The literals themselves still pass
      std::string literals = R"([null,true,false])";
      expect(not glz::minify_jsonc(literals, out));
      expect(out == literals) << out;
   };

   "the plain JSON formatters both reject a comment (#2864)"_test = [] {
      // Without comments enabled a '/' opens nothing, and prettify_json used to skip it as though
      // it were whitespace: the bytes behind it were formatted as document content, so
      // {"a":1} // tail came out as {"a":1}true, the 't' of "tail" taken for a literal.
      // minify_json has always reported it.
      // The bodies that start with a digit or a structural byte are the ones that pin this: with a
      // body like `tail` the literal check rejects the input first, so the whole test passed with
      // the Comment case reverted to skipping the '/' as whitespace.
      for (std::string_view in : {R"({"a":1} // 123)", R"({"a":1} // {"b":2})", R"({"a":1} // tail)",
                                  R"({"a":1, /* c */ "b":2})", R"(// head)"}) {
         std::string out{};
         std::string copy{in};
         expect(bool(glz::minify_json(copy, out))) << in;
         expect(bool(glz::prettify_json(in, out))) << in;

         // The JSONC entry points are the ones that accept them
         std::string jsonc_copy{in};
         std::string jsonc_out{};
         expect(not glz::minify_jsonc(jsonc_copy, jsonc_out)) << in;
         expect(not glz::prettify_jsonc(in, jsonc_out)) << in;
      }
   };

   "minify bounds a fixed-capacity output (#2864)"_test = [] {
      // Dumping into the output is unchecked, which the one-shot sizing covers for a resizable
      // destination. A bounded one used to get no check at all and was written past the end of,
      // which ASan reports, on valid JSON with no comments in it.
      const std::string in = R"({"a":1,"b":[1,2,3]})";

      // Not named `small`: the Windows SDK's rpcndr.h defines that as a macro for `char`
      std::array<char, 8> cramped{};
      std::string cramped_in = in;
      expect(glz::minify_json(cramped_in, cramped) == glz::error_code::buffer_overflow);

      std::array<char, 64> roomy{};
      std::string roomy_in = in;
      // A bounded output has no size to be shrunk to the result, so the byte count in the
      // error_ctx is the only way the caller learns where its output ends
      const auto ec = glz::minify_json(roomy_in, roomy);
      expect(not ec);
      expect(ec.count == in.size()) << ec.count;
      expect(std::string_view{roomy.data(), ec.count} == in);
   };

   "minify accepts an output sized to the minified length (#2864)"_test = [] {
      // Reserving the input's length in one call up front is the obvious way to bound this, and it
      // is wrong: minifying shrinks, so sizing the output to the result is the natural thing for a
      // caller to do, and the whole input's length refuses a buffer that fits. Checking each write
      // instead costs a bounded destination one compare per token and a resizable one nothing.
      const std::string in = R"({ "a" : 1 })"; // 11 bytes in, 7 out

      std::array<char, 7> exact{};
      std::string exact_in = in;
      const auto exact_ec = glz::minify_json(exact_in, exact);
      expect(not exact_ec) << int(exact_ec.ec);
      expect(exact_ec.count == 7u) << exact_ec.count;
      expect(std::string_view{exact.data(), exact.size()} == R"({"a":1})");

      // And one byte short is still refused
      std::array<char, 6> short_by_one{};
      std::string short_in = in;
      expect(glz::minify_json(short_in, short_by_one) == glz::error_code::buffer_overflow);
   };

   "the formatters return nothing rather than a truncated document (#2864)"_test = [] {
      // The overloads that return the text have nowhere to report a failure, and the prefix the
      // scan managed is not a document: `{"a":"` is an unterminated string. Handing that back is
      // the silent truncation this change is about, one layer up.
      std::string unterminated_string = R"({"a":"oops)";
      expect(glz::minify_jsonc(unterminated_string).empty()) << glz::minify_jsonc(unterminated_string);
      expect(glz::prettify_jsonc(unterminated_string).empty());

      std::string unterminated_comment = R"({"a":1 /* oops)";
      expect(glz::minify_jsonc(unterminated_comment).empty());
      expect(glz::prettify_jsonc(unterminated_comment).empty());

      // A document that formats cleanly still comes back
      std::string good = R"({"a":1, /* c */ "b":2})";
      expect(glz::minify_jsonc(good) == R"({"a":1,/* c */"b":2})");
   };

   "prettify keeps its break for a whitespace only container (#2864)"_test = [] {
      // The break before a closing bracket stays unconditional, so whitespace inside an otherwise
      // empty container still produces the blank indented line it always has. Pinned because the
      // line comment handling had to start routing every break through one place.
      const std::string in = R"({"a":1,"b":[1,2],"c":{ }})";
      std::string out{};
      const auto ec = glz::prettify_json(in, out);
      expect(not ec);
      expect(out == "{\n   \"a\": 1,\n   \"b\": [\n      1,\n      2\n   ],\n   \"c\": {\n      \n   }\n}") << out;
      expect(ec.count == out.size()) << ec.count;
   };

   "format_error on a failed read"_test = [] {
      // The call that follows a failed read must accept the buffer the read accepted.
      qt_style_buffer buffer{};
      buffer.assign(R"({"i":1,)"
                    "\n"
                    R"( "s":})");

      no_empty_payload value{};
      const auto ec = glz::read_json(value, buffer);
      expect(bool(ec));

      const auto message = glz::format_error(ec, buffer);
      expect(message.starts_with("2:6:")) << message; // line 2, column 6, where the bad value sits
   };

   "read through a buffer that is only contiguous"_test = [] {
      // No subscript, no iterators, no emptiness member of any spelling. Const, so this is also
      // the unpadded read path.
      const read_only_buffer buffer{R"({"i":3,"s":"minimal"})"};
      no_empty_payload value{};
      expect(not glz::read_json(value, buffer));
      expect(value.i == 3);
      expect(value.s == "minimal");

      const read_only_buffer empty{};
      expect(glz::read_json(value, empty).ec == glz::error_code::no_read_input);
      expect(glz::format_error(glz::read_json(value, empty), empty).size() > 0);
   };
};

namespace empty_pair_object
{
   struct holder
   {
      int a{};
      std::pair<std::string, std::optional<int>> p{};
      int z{};
   };

   // Reads doc into a copy of initial, once null terminated and once not, and hands each result to check along with
   // the nesting depth the read left behind. The unterminated buffer is a heap allocation of exactly the document's
   // size, so that a sanitizer sees any read past its end.
   template <glz::opts Base = glz::opts{}, class T>
   void read_both(const std::string_view doc, const T& initial, auto&& check)
   {
      {
         const std::string buffer{doc};
         T value = initial;
         glz::context ctx{};
         const auto ec = glz::read<glz::opt_true<Base, &glz::opts::null_terminated>>(value, buffer, ctx);
         check(value, ec, ctx.depth);
      }
      {
         const std::vector<char> buffer{doc.begin(), doc.end()};
         T value = initial;
         glz::context ctx{};
         const auto ec = glz::read<glz::opt_false<Base, &glz::opts::null_terminated>>(
            value, std::string_view{buffer.data(), buffer.size()}, ctx);
         check(value, ec, ctx.depth);
      }
   }
}

suite empty_pair_object_tests = [] {
   using namespace empty_pair_object;

   "members after an empty pair are read"_test = [] {
      const holder initial{.a = 1, .p = {"kept", 5}, .z = 2};
      for (const std::string_view doc :
           {R"({"a":4,"p":{},"z":6})", R"({"a":4,"p":{ },"z":6})", "{\"a\":4,\"p\":{\n\t},\"z\":6}"}) {
         read_both(doc, initial, [&](const holder& value, const glz::error_ctx& ec, const uint32_t depth) {
            expect(not ec) << glz::format_error(ec, doc);
            expect(ec.count == doc.size()) << doc;
            expect(depth == 0) << doc;
            expect(value.a == 4) << doc;
            expect(value.p == initial.p) << doc;
            expect(value.z == 6) << doc;
         });
      }
   };

   "an array of objects holding null valued pairs round trips"_test = [] {
      // One more element than the depth limit, so a level leaked or released twice per pair would not go unnoticed.
      const std::vector<holder> source(glz::max_recursive_depth_limit + 1, holder{.a = 4, .p = {"k", {}}, .z = 6});
      const auto doc = glz::write_json(source).value_or("error");
      expect(doc.starts_with(R"([{"a":4,"p":{},"z":6},{"a":4,"p":{},"z":6},)")) << doc;

      read_both(doc, std::vector<holder>{},
                [&](const std::vector<holder>& value, const glz::error_ctx& ec, const uint32_t depth) {
                   expect(not ec) << glz::format_error(ec, doc);
                   expect(depth == 0);
                   expect(value.size() == source.size());
                   expect(std::ranges::all_of(value, [](const holder& x) { return x.a == 4 && x.z == 6; }));
                });
   };

   "a lone empty pair is consumed to its closing brace"_test = [] {
      for (const std::string_view doc : {"{}", "{ }", "{\n}"}) {
         const auto check = [&](const auto& initial) {
            read_both(doc, initial, [&](const auto& value, const glz::error_ctx& ec, const uint32_t depth) {
               expect(not ec) << glz::format_error(ec, doc);
               expect(ec.count == doc.size()) << doc;
               expect(depth == 0) << doc;
               expect(value == initial) << doc;
            });
         };
         check(std::pair<std::string, int>{"kept", 5});
         check(std::pair<int, int>{3, 5}); // a key that is not a string takes its own path through the reader
      }
   };

   "truncation around an empty pair reports unexpected_end"_test = [] {
      const auto rejects = [](const std::string_view doc, const auto& initial) {
         read_both(doc, initial, [&](const auto&, const glz::error_ctx& ec, uint32_t) {
            expect(ec == glz::error_code::unexpected_end) << doc;
         });
      };
      for (const std::string_view doc : {"{", "{ "}) {
         rejects(doc, std::pair<std::string, int>{});
      }
      for (const std::string_view doc :
           {R"({"a":4,"p":{)", R"({"a":4,"p":{ )", R"({"a":4,"p":{})", R"({"a":4,"p":{} )", R"({"a":4,"p":{},)"}) {
         rejects(doc, holder{});
      }
   };

   "error_on_missing_keys rejects an empty pair"_test = [] {
      static constexpr glz::opts options{.error_on_missing_keys = true};
      const auto rejects = [](const std::string_view doc, const auto& initial) {
         read_both<options>(doc, initial, [&](const auto&, const glz::error_ctx& ec, uint32_t) {
            expect(ec == glz::error_code::missing_key) << doc;
            expect(ec.count == doc.find('}')) << doc; // the error points at the brace, as it does for objects
         });
      };
      rejects("{}", std::pair<std::string, int>{});
      rejects("{ }", std::pair<std::string, int>{});
      rejects(R"({"a":4,"p":{},"z":6})", holder{});
   };
};
