// Glaze Library
// For the license information refer to glaze.hpp

#include "json_test_common.hpp"

// Custom opts for prettify without newlines in arrays
struct opts_no_array_newlines : glz::opts
{
   bool new_lines_in_arrays = false;
};

struct opts_prettify_no_array_newlines : glz::opts
{
   bool prettify = true;
   bool new_lines_in_arrays = false;
};

glz::trace trace{};

struct jsonc_comment_config
{
   std::vector<int> array_1{};
   std::vector<int> array_2{};
};

suite start_trace = [] { trace.begin("json_test", "Full test suite duration."); };

// Regression test: empty JSON string to char should yield '\0'
struct CharRoundtrip
{
   char char_val{};
   unsigned char uchar_val{};
   int int_val{};
};

namespace glz
{
   template <>
   struct meta<CharRoundtrip>
   {
      using T = CharRoundtrip;
      static constexpr auto value = object(&T::char_val, &T::uchar_val, &T::int_val);
   };
} // namespace glz

suite char_empty_string = [] {
   "char empty string deserializes to null char"_test = [] {
      CharRoundtrip original{};
      std::string buffer{};
      expect(not glz::write_json(original, buffer));

      CharRoundtrip deserialized{'a', 'b', 1};
      auto ec = glz::read_json(deserialized, buffer);
      expect(ec == glz::error_code::none) << glz::format_error(ec, buffer);
      expect(deserialized.char_val == 0);
      expect(deserialized.uchar_val == 0);
      expect(deserialized.int_val == 0);
   };
};

// Test structs for pointer tests (using pure reflection, no glz::meta)
struct ptr_struct
{
   int* val{};
};

struct multi_ptr_struct
{
   int* ptr1{};
   double* ptr2{};
   std::string* ptr3{};
};

struct ptr_opt_struct
{
   int* ptr{};
   std::optional<int> opt{};
   int value{42};
};

struct as_array_details
{
   std::string_view name;
   std::string_view surname;
   std::string_view city;
   std::string_view street;
};

struct as_array_person
{
   int id{};
   as_array_details person{};
};

template <>
struct glz::meta<as_array_person>
{
   using T = as_array_person;
   static constexpr auto value = object("id", &T::id, "person", glz::as_array<&T::person>);
};

suite as_array_wrapper_tests = [] {
   "array to struct via as_array"_test = [] {
      std::string buffer = R"({
         "id": 1,
         "person": ["Joe", "Doe", "London", "Chamber St"]
      })";

      as_array_person value{};
      expect(!glz::read_json(value, buffer));
      expect(value.id == 1);
      expect(value.person.city == "London");
      expect(value.person.street == "Chamber St");

      auto written = glz::write_json(value).value();
      expect(written == R"({"id":1,"person":["Joe","Doe","London","Chamber St"]})");
   };
};

struct reflect_array_point
{
   double x{};
   double y{};
   std::string label{};
};

template <>
struct glz::meta<reflect_array_point>
{
   static constexpr auto value = glz::reflect_array{};
};

static_assert(glz::glaze_array_t<reflect_array_point>);

struct reflect_array_local
{
   int a{};
   int b{};

   struct glaze
   {
      static constexpr auto value = glz::reflect_array{};
   };
};

static_assert(glz::glaze_array_t<reflect_array_local>);

suite reflect_array_tests = [] {
   "reflect_array round trip"_test = [] {
      reflect_array_point value{1.5, 2.5, "origin"};
      auto written = glz::write_json(value).value();
      expect(written == R"([1.5,2.5,"origin"])") << written;

      reflect_array_point parsed{};
      expect(!glz::read_json(parsed, written));
      expect(parsed.x == 1.5);
      expect(parsed.y == 2.5);
      expect(parsed.label == "origin");
   };

   "reflect_array within array of arrays"_test = [] {
      std::string buffer = R"([[1,2,"a"],[3,4,"b"]])";
      std::vector<reflect_array_point> values{};
      expect(!glz::read_json(values, buffer));
      expect(values.size() == 2);
      expect(values[0].x == 1.0);
      expect(values[0].label == "a");
      expect(values[1].y == 4.0);
      expect(values[1].label == "b");

      auto written = glz::write_json(values).value();
      expect(written == R"([[1,2,"a"],[3,4,"b"]])") << written;
   };

   "reflect_array invalid input"_test = [] {
      reflect_array_point value{};
      std::string buffer = R"({"x":1})";
      expect(bool(glz::read_json(value, buffer))); // an object should fail to parse
   };

   "reflect_array local glaze meta"_test = [] {
      reflect_array_local value{1, 2};
      auto written = glz::write_json(value).value();
      expect(written == R"([1,2])") << written;

      reflect_array_local parsed{};
      expect(!glz::read_json(parsed, R"([3,4])"));
      expect(parsed.a == 3);
      expect(parsed.b == 4);
   };
};

static_assert(glz::write_supported<my_struct, glz::JSON>);
static_assert(glz::read_supported<my_struct, glz::JSON>);

suite starter = [] {
   "example"_test = [] {
      my_struct s{};
      std::string buffer{};
      expect(not glz::write_json(s, buffer));
      expect(buffer == R"({"i":287,"d":3.14,"hello":"Hello World","arr":[1,2,3]})");
      auto pretty = glz::prettify_json(buffer);
      expect(pretty == R"({
   "i": 287,
   "d": 3.14,
   "hello": "Hello World",
   "arr": [
      1,
      2,
      3
   ]
})") << pretty;

      pretty = glz::prettify_json<opts_no_array_newlines{}>(buffer);
      expect(pretty == R"({
   "i": 287,
   "d": 3.14,
   "hello": "Hello World",
   "arr": [1, 2, 3]
})") << pretty;
   };
};

struct enum_array_t
{
   Color array[3]{};
};

template <>
struct glz::meta<enum_array_t>
{
   using T = enum_array_t;
   static constexpr auto value = object("array", [](auto& s) { return std::span{s.array, 3}; });
};

suite enum_tests = [] {
   "get_enum_name"_test = [] {
      auto color = Color::Green;

      const auto name = glz::get_enum_name(color);
      expect(name == "Green");
   };

   "array of enums"_test = [] {
      std::array<Color, 3> arr{};
      std::string_view buffer = R"(["Green", "Red", "Blue"])";
      expect(not glz::read_json(arr, buffer));
      using enum Color;
      expect(arr[0] == Green);
      expect(arr[1] == Red);
      expect(arr[2] == Blue);
   };

   "enum_array_t"_test = [] {
      enum_array_t obj{};
      std::string_view buffer = R"({"array": ["Green", "Red", "Blue"]})";
      expect(not glz::read_json(obj, buffer));
      using enum Color;
      expect(obj.array[0] == Green);
      expect(obj.array[1] == Red);
      expect(obj.array[2] == Blue);
   };
};

static constexpr auto MY_ARRAY_MAX = 2;

struct MyArrayStruct
{
   uint8_t my_array[MY_ARRAY_MAX]{};
};

enum UnscopedEnum : uint8_t {
   ENUM_VALUE_0 = 0,
   ENUM_VALUE_1,
};

template <>
struct glz::meta<UnscopedEnum>
{
   static constexpr auto value = enumerate(ENUM_VALUE_0, ENUM_VALUE_1);
};

template <>
struct glz::meta<MyArrayStruct>
{
   using T = MyArrayStruct;
   // Mapping enum parsing to a uint8_t array
   static constexpr auto value =
      object("my_array", [](auto& s) { return std::span{reinterpret_cast<UnscopedEnum*>(s.my_array), MY_ARRAY_MAX}; });
};

suite unscoped_enum_tests = [] {
   "enum_array"_test = [] {
      MyArrayStruct s;
      std::string buffer = R"({"my_array": ["ENUM_VALUE_0", "ENUM_VALUE_1"]})";

      auto ec = glz::read_json(s, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(s.my_array[0] == 0);
      expect(s.my_array[1] == 1);
   };
};

enum struct Vehicle : uint32_t { Car, Truck, Plane };

enum struct Shapes : uint32_t { circ, sq, triangle };

template <>
struct glz::meta<Vehicle>
{
   using enum Vehicle;
   static constexpr std::array keys{"Car", "Truck", "Plane"};
   static constexpr std::array value{Car, Truck, Plane};
};

template <>
struct glz::meta<Shapes>
{
   using enum Shapes;
   static constexpr std::array keys{"Circle", "Square", "Triangle"};
   static constexpr std::array value{circ, sq, triangle};
};

// static_assert(glz::reflect<Vehicle>::keys[uint32_t(Vehicle::Truck)] == "Truck");

suite glz_enum_test = [] {
   "glz_enum"_test = [] {
      auto name = glz::write_json(Vehicle::Plane).value();
      expect(name == R"("Plane")") << name;

      Vehicle vehicle{};
      auto ec = glz::read_json(vehicle, name);
      expect(not ec) << glz::format_error(ec, name);
      expect(vehicle == Vehicle::Plane);
   };

   "glz_enum_map"_test = [] {
      auto name = glz::write_json(Shapes::sq).value();
      expect(name == R"("Square")") << name;

      Shapes shape{};
      expect(not glz::read_json(shape, name));
      expect(shape == Shapes::sq);
   };
};

enum class TestData : uint8_t { None, A, B, C, D, ERROR_E = 0xFF };

struct DummyData
{
   uint32_t id{0};

   int32_t a{0};

   TestData b{TestData::None};
   TestData c{TestData::None};
   TestData d{TestData::None};
   TestData e{TestData::None};

   int64_t f{0};
};

template <>
struct glz::meta<TestData>
{
   using enum TestData;
   static constexpr auto value = enumerate(None, A, B, C, D, ERROR_E);
};

template <>
struct glz::meta<DummyData>
{
   using T = DummyData;
   static constexpr std::string_view name = "DummyData";
   static constexpr auto value = object(&T::id, &T::a, &T::b, &T::c, &T::d, &T::e, &T::f);
};

suite test_data_struct_tests = [] {
   "test_data_struct"_test = [] {
      const std::vector<DummyData> test_data = {
         DummyData{
            .id = 0,
            .a = 0,
            .b = TestData::None,
            .c = TestData::None,
            .d = TestData::None,
            .e = TestData::None,
            .f = 0x00000000,
         },
         DummyData{
            .id = 1,
            .a = 1,
            .b = TestData::A,
            .c = TestData::B,
            .d = TestData::A,
            .e = TestData::B,
            .f = 0xDDDDDDDD,
         },
         DummyData{
            .id = 2,
            .a = 6,
            .b = TestData::A,
            .c = TestData::B,
            .d = TestData::C,
            .e = TestData::D,
            .f = 0xEEEEEEEE,
         },
         DummyData{
            .id = 3,
            .a = -1,
            .b = TestData::ERROR_E,
            .c = TestData::ERROR_E,
            .d = TestData::ERROR_E,
            .e = TestData::ERROR_E,
            .f = 0xFFFFFFFF,
         },
      };
      expect(glz::reflect<TestData>::keys.size() == 6);
      std::string s = glz::write_json(test_data).value_or("error");
      expect(s != "error") << s;
      std::vector<DummyData> in_test_data;
      expect(not glz::read_json(in_test_data, s));
   };
};

struct Escaped
{
   int escaped_key{};
   std::string escaped_key2{"hi"};
   std::string escape_chars{""};
};

template <>
struct glz::meta<Escaped>
{
   static constexpr std::string_view name = "Escaped";
   using T = Escaped;
   static constexpr auto value = object(R"(escaped\"key)", &T::escaped_key, //
                                        R"(escaped\"\"key2)", &T::escaped_key2, R"(escape_chars)", &T::escape_chars);
};

suite escaping_tests = [] {
   "escaped_key"_test = [] {
      std::string out;
      Escaped obj{};
      expect(not glz::write_json(obj, out));

      expect(out == R"({"escaped\"key":0,"escaped\"\"key2":"hi","escape_chars":""})");

      std::string in = R"({"escaped\"key":5,"escaped\"\"key2":"bye"})";
      expect(!glz::read_json(obj, in));
      expect(obj.escaped_key == 5);
      expect(obj.escaped_key2 == "bye");
   };

   "ᇿ read"_test = [] {
      std::string in = R"("\u11FF")";
      std::string str{};
      expect(!glz::read_json(str, in));
      expect(str == "ᇿ") << str;
   };

   "escaped_characters read"_test = [] {
      std::string in = R"({"escape_chars":"\b\f\n\r\t\u11FF"})";
      Escaped obj{};

      expect(glz::read_json(obj, in) == glz::error_code::none);

      expect(obj.escape_chars == "\b\f\n\r\tᇿ") << obj.escape_chars;
   };

   "escaped_char read"_test = [] {
      std::string in = R"("\b")";
      char c{};
      expect(glz::read_json(c, in) == glz::error_code::none);
      expect(c == '\b');

      in = R"("\f")";
      expect(glz::read_json(c, in) == glz::error_code::none);
      expect(c == '\f');

      in = R"("\n")";
      expect(glz::read_json(c, in) == glz::error_code::none);
      expect(c == '\n');

      in = R"("\r")";
      expect(glz::read_json(c, in) == glz::error_code::none);
      expect(c == '\r');

      in = R"("\t")";
      expect(glz::read_json(c, in) == glz::error_code::none);
      expect(c == '\t');
   };

   "escaped_characters write"_test = [] {
      std::string str = "\"\\\b\f\n\r\tᇿ";
      std::string buffer{};
      expect(not glz::write_json(str, buffer));
      expect(buffer == R"("\"\\\b\f\n\r\tᇿ")") << buffer;
   };

   "escaped_char write"_test = [] {
      std::string out{};
      char c = '\b';
      expect(not glz::write_json(c, out));
      expect(out == R"("\b")");

      c = '\f';
      expect(not glz::write_json(c, out));
      expect(out == R"("\f")");

      c = '\n';
      expect(not glz::write_json(c, out));
      expect(out == R"("\n")");

      c = '\r';
      expect(not glz::write_json(c, out));
      expect(out == R"("\r")");

      c = '\t';
      expect(not glz::write_json(c, out));
      expect(out == R"("\t")");
   };
};

template <std::floating_point T>
T generate_uniform()
{
   static std::mt19937 gen(std::random_device{}());
   static std::uniform_real_distribution<double> dis(0, 1);

   int sign = (dis(gen) < 0.5) ? -1 : 1;

   int min_exp = std::numeric_limits<T>::min_exponent;
   int max_exp = std::numeric_limits<T>::max_exponent;
   std::uniform_int_distribution<> exp_dis(min_exp, max_exp);
   int exp = exp_dis(gen);

   // Generate random significand
   T sig = static_cast<T>(dis(gen));

   // Combine to create the random float
   return sign * std::ldexp(sig, exp);
}

template <std::floating_point T>
bool equal_within_ulps(T x, T y, size_t n)
{
   if (std::abs(x) < (std::numeric_limits<T>::min)()) {
      // a denormalized value - check that it is close enough to zero.
      return std::abs(y) < (std::numeric_limits<T>::min)();
   }

   // Since `epsilon()` is the gap size (ULP, unit in the last place)
   // of floating-point numbers in interval [1, 2), we can scale it to
   // the gap size in interval [2^e, 2^{e+1}), where `e` is the exponent
   // of `x` and `y`.

   // If `x` and `y` have different gap sizes (which means they have
   // different exponents), we take the smaller one. Taking the bigger
   // one is also reasonable, I guess.
   const T m = (std::min)(std::abs(x), std::abs(y));

   // Subnormal numbers have fixed exponent, which is `min_exponent - 1`.
   const int exp = m < (std::numeric_limits<T>::min)() ? std::numeric_limits<T>::min_exponent - 1 : std::ilogb(m);

   // We consider `x` and `y` equal if the difference between them is
   // within `n` ULPs.
   return std::abs(x - y) <= n * std::ldexp(std::numeric_limits<T>::epsilon(), exp);
}

template <std::floating_point T>
bool equal(T x, T y)
{
   if (std::abs(x) < (std::numeric_limits<T>::min)()) {
      // a denormalized value - check that it is close enough to zero.
      return std::abs(y) < (std::numeric_limits<T>::min)();
   }

   return x == y;
}

struct partial_reuse_inner_t
{
   int a{};
};
struct partial_reuse_outer_t
{
   partial_reuse_inner_t inner{};
};
struct partial_reuse_pair_t
{
   int a{};
   int b{};
};
struct context_reuse_node
{
   std::vector<context_reuse_node> c{};
};
struct context_reuse_nested_t
{
   partial_reuse_pair_t pair{};
   std::vector<int> list{};
};

suite basic_types = [] {
   using namespace ut;

   "double write"_test = [] {
      std::string buffer{};
      expect(not glz::write_json(3.14, buffer));
      expect(buffer == "3.14") << buffer;
      expect(not glz::write_json(9.81, buffer));
      expect(buffer == "9.81") << buffer;
      expect(not glz::write_json(0.0, buffer));
      expect(buffer == "0") << buffer;
      expect(not glz::write_json(-0.0, buffer));
      expect(buffer == "-0") << buffer;
      expect(not glz::write_json(-8536070.0, buffer));
      expect(buffer == "-8536070") << buffer;
      expect(not glz::write_json(8536070.0, buffer));
      expect(buffer == "8536070") << buffer;
      expect(not glz::write_json(std::numeric_limits<double>::infinity(), buffer));
      expect(buffer == "null") << buffer;
      expect(not glz::write_json(1.0, buffer));
      expect(buffer == "1") << buffer;
      expect(not glz::write_json(10.0, buffer));
      expect(buffer == "10") << buffer;
      expect(not glz::write_json(100.0, buffer));
      expect(buffer == "100") << buffer;
      expect(not glz::write_json(0.1, buffer));
      expect(buffer == "0.1") << buffer;
      expect(not glz::write_json(0.01, buffer));
      expect(buffer == "0.01") << buffer;
      expect(not glz::write_json(0.001, buffer));
      expect(buffer == "0.001") << buffer;
   };

   "double roundtrip"_test = [] {
      for (const double expected : {-0x1.e42427b42cb42p+949, -0x1.3ffff0d0ddb37p+725, 0x1.73d40c08b20ffp-395}) {
         double d{expected};
         auto str = glz::write_json(d).value();
         auto restored = glz::read_json<double>(str);
         expect(restored.has_value());
         expect(restored.value() == d);
      }
   };

   "float write"_test = [] {
      std::string buffer{};
      expect(not glz::write_json(3.14f, buffer));
      expect(buffer == "3.14") << buffer;
      expect(not glz::write_json(9.81f, buffer));
      expect(buffer == "9.81") << buffer;
      expect(not glz::write_json(0.0f, buffer));
      expect(buffer == "0") << buffer;
      expect(not glz::write_json(-0.0f, buffer));
      expect(buffer == "-0") << buffer;
      expect(not glz::write_json(-8536070.f, buffer));
      expect(buffer == "-8536070") << buffer;
      expect(not glz::write_json(8536070.f, buffer));
      expect(buffer == "8536070") << buffer;
      expect(not glz::write_json(std::numeric_limits<float>::infinity(), buffer));
      expect(buffer == "null") << buffer;
      expect(not glz::write_json(1.0f, buffer));
      expect(buffer == "1") << buffer;
      expect(not glz::write_json(10.0f, buffer));
      expect(buffer == "10") << buffer;
      expect(not glz::write_json(100.0f, buffer));
      expect(buffer == "100") << buffer;
      expect(not glz::write_json(0.1f, buffer));
      expect(buffer == "0.1") << buffer;
      expect(not glz::write_json(0.01f, buffer));
      expect(buffer == "0.01") << buffer;
      expect(not glz::write_json(0.001f, buffer));
      expect(buffer == "0.001") << buffer;
   };

   "double read valid"_test = [] {
      double num{};
      expect(glz::read_json(num, "3.14") == glz::error_code::none);
      expect(num == 3.14);
      expect(glz::read_json(num, "9.81") == glz::error_code::none);
      expect(num == 9.81);
      expect(glz::read_json(num, "0") == glz::error_code::none);
      expect(num == 0);
      expect(glz::read_json(num, "-0") == glz::error_code::none);
      expect(num == -0);
   };

   "double write/read"_test = [] {
      double x{};
      auto buffer = glz::write_json(-1.40129846e-45).value();
      auto ec = glz::read_json(x, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
   };

   "random double"_test = [] {
      for (size_t i = 0; i < 10000; ++i) {
         double x = generate_uniform<double>();
         auto buffer = glz::write_json(x).value();
         double y{};
         auto ec = glz::read_json(y, buffer);
         expect(not ec) << glz::format_error(ec, buffer);
         expect(equal(x, y)) << x << ", " << y;
      }
   };

   "float write/read"_test = [] {
      float x{};
      auto buffer = glz::write_json(-1.40129846e-45f).value();
      auto ec = glz::read_json(x, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
   };

   "random float"_test = [] {
      for (size_t i = 0; i < 10000; ++i) {
         float x = generate_uniform<float>();
         auto buffer = glz::write_json(x).value();
         float y{};
         auto ec = glz::read_json(y, buffer);
         expect(not ec) << glz::format_error(ec, buffer);
         expect(equal(x, y)) << x << ", " << y;
      }
   };

   "int write"_test = [] {
      std::string buffer{};
      expect(not glz::write_json(0, buffer));
      expect(buffer == "0");
      buffer.clear();
      expect(not glz::write_json(999, buffer));
      expect(buffer == "999");
      buffer.clear();
      expect(not glz::write_json(-6, buffer));
      expect(buffer == "-6");
      buffer.clear();
      expect(not glz::write_json(10000, buffer));
      expect(buffer == "10000");
   };

   "int read valid"_test = [] {
      int num{};
      expect(glz::read_json(num, "-1") == glz::error_code::none);
      expect(num == -1);
      expect(glz::read_json(num, "0") == glz::error_code::none);
      expect(num == 0);
      expect(glz::read_json(num, "999") == glz::error_code::none);
      expect(num == 999);
      expect(glz::read_json(num, "1e4") == glz::error_code::none);
      expect(num == 10000);
      uint64_t num64{};
      expect(glz::read_json(num64, "32948729483739289") == glz::error_code::none);
      expect(num64 == 32948729483739289);
   };

   "int read invalid"_test = [] {
      int num{33};
      expect(glz::read_json(num, ";adsfa") == glz::error_code::parse_number_failure);
      expect(glz::read_json(num, "{}") == glz::error_code::parse_number_failure);
      expect(glz::read_json(num, "[]") == glz::error_code::parse_number_failure);
      expect(glz::read_json(num, ".") == glz::error_code::parse_number_failure);
      expect(glz::read_json(num, "0045") == glz::error_code::parse_number_failure);
   };

   "unsigned exponent out of range"_test = [] {
      // A three-digit exponent must be rejected as out of range, not wrapped into an accepted
      // value. "1e256" denotes 10^256; the exponent accumulator used to overflow a uint8_t
      // (256 & 0xFF == 0) and decode it as 1.
      uint64_t u64{};
      expect(glz::read_json(u64, "1e256") == glz::error_code::parse_number_failure);
      expect(glz::read_json(u64, "5e256") == glz::error_code::parse_number_failure);
      expect(glz::read_json(u64, "1e260") == glz::error_code::parse_number_failure);
      expect(glz::read_json(u64, "1e275") == glz::error_code::parse_number_failure);
      expect(glz::read_json(u64, "1e512") == glz::error_code::parse_number_failure);
      expect(glz::read_json(u64, "1e100") == glz::error_code::parse_number_failure);

      uint32_t u32{};
      expect(glz::read_json(u32, "1e256") == glz::error_code::parse_number_failure);
      uint16_t u16{};
      expect(glz::read_json(u16, "7e256") == glz::error_code::parse_number_failure);
      uint8_t u8{};
      expect(glz::read_json(u8, "9e256") == glz::error_code::parse_number_failure);

      // In-range exponents still parse correctly, including leading zeros in the exponent.
      expect(glz::read_json(u64, "1e19") == glz::error_code::none);
      expect(u64 == 10000000000000000000ull);
      expect(glz::read_json(u64, "1e007") == glz::error_code::none);
      expect(u64 == 10000000ull);
   };

   "exponent leading zeros"_test = [] {
      // JSON forbids a leading zero in the integer part but allows any run of digits in the
      // exponent, so "1e007" is a valid spelling of 10^7. Reading the exponent with a fixed digit
      // count stopped mid-number, leaving the trailing digits to be rejected as trailing content.
      // These are read inside arrays because a top-level read ignores trailing content.
      std::vector<int64_t> i64s{};
      expect(glz::read_json(i64s, "[1e007,2]") == glz::error_code::none);
      expect(i64s == std::vector<int64_t>{10000000, 2});

      std::vector<uint64_t> u64s{};
      expect(glz::read_json(u64s, "[1e0007,2]") == glz::error_code::none);
      expect(u64s == std::vector<uint64_t>{10000000, 2});

      expect(glz::read_json(u64s, "[1e00000000000007,2]") == glz::error_code::none);
      expect(u64s == std::vector<uint64_t>{10000000, 2});

      std::vector<int32_t> i32s{};
      expect(glz::read_json(i32s, "[3e0004,7]") == glz::error_code::none);
      expect(i32s == std::vector<int32_t>{30000, 7});

      // A padded exponent that is still out of range must stay rejected.
      expect(glz::read_json(u64s, "[1e0020]") == glz::error_code::parse_number_failure);
      expect(glz::read_json(i64s, "[1e0019]") == glz::error_code::parse_number_failure);
      // As must an exponent long enough to overrun any fixed-width accumulator.
      expect(glz::read_json(u64s, "[1e999999]") == glz::error_code::parse_number_failure);
   };

   "signed exponent negative values"_test = [] {
      // The 64-bit signed path scaled the two's-complement bit pattern instead of the magnitude,
      // so every negative 64-bit integer written with an exponent overflowed and was rejected.
      int64_t i64{};
      expect(glz::read_json(i64, "-1e2") == glz::error_code::none);
      expect(i64 == -100);
      expect(glz::read_json(i64, "-5e7") == glz::error_code::none);
      expect(i64 == -50000000);
      expect(glz::read_json(i64, "-1e18") == glz::error_code::none);
      expect(i64 == -1000000000000000000ll);
      expect(glz::read_json(i64, "-9e18") == glz::error_code::none);
      expect(i64 == -9000000000000000000ll);
      expect(glz::read_json(i64, "-5e0007") == glz::error_code::none);
      expect(i64 == -50000000);

      expect(glz::read_json(i64, "9e18") == glz::error_code::none);
      expect(i64 == 9000000000000000000ll);
      expect(glz::read_json(i64, "-1e19") == glz::error_code::parse_number_failure);

      // The 128-bit product must be range checked at full width; narrowing it to 64 bits first
      // let an out-of-range magnitude alias onto an accepted value (9e36 truncated into range).
      expect(glz::read_json(i64, "9000000000000000000e18") == glz::error_code::parse_number_failure);
      expect(glz::read_json(i64, "-9000000000000000000e18") == glz::error_code::parse_number_failure);
      expect(glz::read_json(i64, "1000000000000000000e17") == glz::error_code::parse_number_failure);
      expect(glz::read_json(i64, "5000000000000000000e10") == glz::error_code::parse_number_failure);
   };

   "stoui exponent out of range"_test = [] {
      // Same wrap as the atoi path: a uint8_t accumulator turned "1e256" into exponent 0.
      expect(glz::stoui("1e256") == std::nullopt);
      expect(glz::stoui("5e256") == std::nullopt);
      expect(glz::stoui("1e260") == std::nullopt);
      expect(glz::stoui("1e20") == std::nullopt);
      expect(glz::stoui("1e999999") == std::nullopt);

      // A magnitude below one truncates to zero rather than aliasing onto the significand.
      expect(glz::stoui("1e-256") == std::optional<uint64_t>{0});

      expect(glz::stoui("1e19") == std::optional<uint64_t>{10000000000000000000ull});
      expect(glz::stoui("1e007") == std::optional<uint64_t>{10000000ull});
      expect(glz::stoui("1e0000000007") == std::optional<uint64_t>{10000000ull});
      expect(glz::stoui("123") == std::optional<uint64_t>{123});
   };

   "exponent scan stays in bounds"_test = [] {
      // The exponent scan stops at a non-digit rather than after a fixed digit count, so the
      // scratch buffer that the non-null-terminated overload copies into must be terminated even
      // when the input fills it. Each input gets its own exact-size heap buffer so ASAN flags any
      // read past the end. Values this long exceed the scratch buffer and so must error, but they
      // must error rather than over-read.
      static constexpr glz::opts options{.null_terminated = false};
      for (std::string_view number :
           {"1e00000000000000000000000000000000000007", "1e99999999999999999999999999999999999999",
            "12345678901234567890123456789012345678901234567890", "-1e00000000000000000000000000000000000007"}) {
         const std::string complete = "[" + std::string{number} + "]";
         std::vector<char> buf{complete.begin(), complete.end()};

         std::vector<uint64_t> u64s{};
         expect(bool(glz::read<options>(u64s, std::string_view{buf.data(), buf.size()}))) << number;

         std::vector<int64_t> i64s{};
         expect(bool(glz::read<options>(i64s, std::string_view{buf.data(), buf.size()}))) << number;
      }
   };

   "whitespace only input holds no value"_test = [] {
      // Without a terminator the reader runs out of input looking for a value and reports
      // end_reached, which at the top level otherwise means "the value ended with the buffer".
      // A buffer that never held a value must be rejected the way an empty one is, rather than
      // leaving the destination untouched and reporting success.
      // Both options are spelled out because this file is also built with GLZ_NULL_TERMINATED=false.
      static constexpr glz::opts options{.null_terminated = false};
      for (std::string_view blank : {" ", "   ", "\t\n\r "}) {
         const std::vector<char> buf{blank.begin(), blank.end()};
         const std::string_view input{buf.data(), buf.size()};

         int i{42};
         expect(glz::read<options>(i, input) == glz::error_code::no_read_input) << blank;
         expect(i == 42) << "destination must be left alone";

         std::vector<int> v{};
         expect(glz::read<options>(v, input) == glz::error_code::no_read_input) << blank;

         std::map<std::string, int> m{};
         expect(glz::read<options>(m, input) == glz::error_code::no_read_input) << blank;
      }
   };

   "comment only input holds no value"_test = [] {
      // A comment is no more a value than whitespace is. With comments enabled the reader consumes
      // one and then runs out of input the same way, so it has to reach the same answer.
      static constexpr glz::opts options{.null_terminated = false, .comments = true};
      for (std::string_view commented : {"// hi\n", " //x\n", "/* block */", "\t/*a*/ // b\n "}) {
         const std::vector<char> buf{commented.begin(), commented.end()};
         const std::string_view input{buf.data(), buf.size()};

         int i{42};
         expect(glz::read<options>(i, input) == glz::error_code::no_read_input) << commented;
         expect(i == 42) << "destination must be left alone";

         std::vector<int> v{};
         expect(glz::read<options>(v, input) == glz::error_code::no_read_input) << commented;
      }

      // An unterminated block comment is flagged by skip_comment, so it names the comment rather
      // than arriving here as an input that held no value. That used to be the answer, which is the
      // same one an empty buffer gets: true but coarse, and it left validate_jsonc accepting a
      // document with a comment left open at the end of it.
      {
         const std::string_view unterminated{"/* never closed"};
         const std::vector<char> buf{unterminated.begin(), unterminated.end()};
         const std::string_view input{buf.data(), buf.size()};
         int i{42};
         expect(glz::read<options>(i, input) == glz::error_code::expected_end_comment);
         expect(i == 42) << "destination must be left alone";
      }

      // A comment malformed in a way skip_comment does detect keeps its own error, rather than
      // being flattened into the absent-value answer.
      for (std::string_view malformed : {"/", "/x"}) {
         const std::vector<char> buf{malformed.begin(), malformed.end()};
         int i{42};
         const auto ec = glz::read<options>(i, std::string_view{buf.data(), buf.size()});
         expect(ec != glz::error_code::none) << malformed;
         expect(ec != glz::error_code::no_read_input) << malformed;
         expect(i == 42) << "destination must be left alone";
      }
   };

   "truncated number is rejected, not valued"_test = [] {
      // A number longer than the scratch buffer is copied in as a prefix, and the prefix can parse
      // cleanly on its own: "1e" followed by enough zeros reads as 1 once the copy cuts off the
      // final digit. A caller that ignores trailing content -- a top level scalar read does, the
      // same way "17abc" reads as 17 -- would then take that prefix's value as the answer. The
      // number must be rejected instead. Padding is the only way to stretch a number this far,
      // since no in-range integer needs that many characters.
      // Both options are spelled out because this file is also built with GLZ_NULL_TERMINATED=false,
      // which flips what the default would mean.
      static constexpr glz::opts options{.null_terminated = false};
      static constexpr glz::opts terminated{.null_terminated = true};
      for (size_t zeros : {size_t(30), size_t(40), size_t(64)}) {
         // 1e<zeros>5 is 100000 however long the padding is
         const std::string number = "1e" + std::string(zeros, '0') + "5";
         std::vector<char> buf{number.begin(), number.end()};
         const std::string_view input{buf.data(), buf.size()};

         uint64_t u64{};
         expect(bool(glz::read<options>(u64, input))) << number;

         int64_t i64{};
         expect(bool(glz::read<options>(i64, input))) << number;

         // Null terminated input has the whole number available and reads it exactly. std::string
         // supplies the terminator this path relies on.
         expect(glz::read<terminated>(u64, number) == glz::error_code::none) << number;
         expect(u64 == 100000ull) << number;
      }

      // A number that fits is still read from a non-null-terminated buffer, padding and all. The
      // second of these fills the scratch buffer exactly, which is not a truncation: every
      // character of the input made it in.
      for (std::string_view fits : {"1e0000000005", "1e000000000000000000000000000005"}) {
         std::vector<char> buf{fits.begin(), fits.end()};
         uint64_t u64{};
         expect(glz::read<options>(u64, std::string_view{buf.data(), buf.size()}) == glz::error_code::none) << fits;
         expect(u64 == 100000ull) << fits;
      }
   };

   "truncated input reports unexpected_end"_test = [] {
      // A non-null-terminated buffer that runs out with containers still open is truncated input.
      // end_reached is how the reader says "the buffer ran out here" and is documented as a
      // non-error code, so it must not be what the caller sees: read that way it labels a partial
      // parse a success that stopped early.
      static constexpr glz::opts options{.null_terminated = false};
      for (std::string_view truncated : {"[1,2", "[[1,2],[3", "[1,2,", "{\"a\":1", "[{\"a\":1}", "[ "}) {
         const std::vector<char> buf{truncated.begin(), truncated.end()};
         const std::string_view input{buf.data(), buf.size()};

         glz::generic j{};
         const auto ec = glz::read<options>(j, input);
         expect(ec == glz::error_code::unexpected_end) << truncated;
         expect(ec != glz::error_code::end_reached) << truncated;
      }

      // The other half of the same condition: a value whose last byte is the buffer's last byte
      // also ends in end_reached, and there it means the read completed.
      for (std::string_view complete : {"[1,2,3]", "[[1,2],[3]]", "{\"a\":1}", "42", "\"abc\"", "null"}) {
         const std::vector<char> buf{complete.begin(), complete.end()};
         glz::generic j{};
         expect(glz::read<options>(j, std::string_view{buf.data(), buf.size()}) == glz::error_code::none) << complete;
      }
   };

   // Depth is what tells a completed non-null-terminated read from a truncated one, so a read that
   // reports success has to leave it at zero. A partial read is the one that would not: it stops as
   // soon as it has the fields it wants and unwinds on an error code, so its enclosing containers
   // never decrement. A context reused after one would then see the next well-formed buffer settle
   // to unexpected_end.
   "a context reused after a partial read still reads"_test = [] {
      static constexpr glz::opts options{.null_terminated = false};
      static constexpr glz::opts partial{.null_terminated = false, .partial_read = true};

      glz::context ctx{};

      const std::string first = R"({"inner":{"a":1}})";
      const std::vector<char> buf1{first.begin(), first.end()};
      partial_reuse_outer_t o{};
      expect(glz::read<partial>(o, std::string_view{buf1.data(), buf1.size()}, ctx) == glz::error_code::none);
      expect(o.inner.a == 1);
      expect(ctx.depth == 0) << "a completed partial read must not leave depth raised";

      const std::string second = R"({"a":1,"b":2})";
      const std::vector<char> buf2{second.begin(), second.end()};
      partial_reuse_pair_t p{};
      expect(glz::read<options>(p, std::string_view{buf2.data(), buf2.size()}, ctx) == glz::error_code::none);
      expect(p.a == 1);
      expect(p.b == 2);
   };

   // A failed read has to leave nothing behind in a context that a later read would see. The reader
   // bails out of an error without closing the containers it entered, so depth used to stay raised
   // and settle every later non-null-terminated read to unexpected_end, however well formed, and
   // the error itself made the next read return it without parsing anything.
   "a context reused after a failed read still reads"_test = [] {
      static constexpr glz::opts options{.null_terminated = false};
      const std::string_view bad = R"({"a":1,"b":)";
      const std::string_view good = R"({"a":1,"b":2})";

      glz::context ctx{};
      partial_reuse_pair_t v{};
      expect(glz::read<options>(v, bad, ctx) == glz::error_code::unexpected_end);
      expect(ctx.depth == 0u) << ctx.depth;

      for (int i = 0; i < 3; ++i) {
         partial_reuse_pair_t out{};
         const auto ec = glz::read<options>(out, good, ctx);
         expect(ec == glz::error_code::none) << glz::format_error(ec, good);
         expect(out.a == 1);
         expect(out.b == 2);
      }
   };

   "a context reused after a failed read deep in a document still reads"_test = [] {
      // Each level is an object and an array, so a failure 100 levels down leaves depth near 200.
      // Carried into the next read, that would also push a valid 60 level document past the
      // recursion limit, which a null-terminated read is subject to as well.
      const auto nest = [](const size_t levels, const std::string_view innermost) {
         std::string s{};
         for (size_t i = 0; i < levels; ++i) s += R"({"c":[)";
         s += innermost;
         for (size_t i = 0; i < levels; ++i) s += "]}";
         return s;
      };
      const std::string bad = nest(100, "1");
      const std::string good = nest(60, "");

      for (const bool null_terminated : {true, false}) {
         glz::context ctx{};
         context_reuse_node first{};
         const auto ec_bad = null_terminated
                                ? glz::read<glz::opts{}>(first, bad, ctx)
                                : glz::read<glz::opts{.null_terminated = false}>(first, std::string_view{bad}, ctx);
         expect(bool(ec_bad));
         expect(ctx.depth == 0u) << ctx.depth;

         context_reuse_node second{};
         const auto ec = null_terminated
                            ? glz::read<glz::opts{}>(second, good, ctx)
                            : glz::read<glz::opts{.null_terminated = false}>(second, std::string_view{good}, ctx);
         expect(ec == glz::error_code::none) << glz::format_error(ec, good);
      }
   };

   "a context reused after a failed read reports only its own message"_test = [] {
      static constexpr glz::opts options{.error_on_missing_keys = true};
      glz::context ctx{};
      partial_reuse_pair_t v{};
      const auto ec_bad = glz::read<options>(v, std::string{R"({"a":1})"}, ctx);
      expect(ec_bad == glz::error_code::missing_key);
      expect(ec_bad.custom_error_message == "b") << ec_bad.custom_error_message;

      const auto ec = glz::read<options>(v, std::string{R"({"a":1,"b":2})"}, ctx);
      expect(ec == glz::error_code::none);
      expect(ec.custom_error_message.empty()) << ec.custom_error_message;
      expect(ctx.custom_error_message.empty()) << ctx.custom_error_message;
   };

   "an ndjson context reused after a failed read still reads"_test = [] {
      static constexpr glz::opts options{.format = glz::NDJSON, .null_terminated = false};
      const std::string_view bad = "[1,2]\n[3,";
      const std::string_view good = "[1,2]\n[3,4]";

      glz::context ctx{};
      std::vector<std::vector<int>> v{};
      expect(bool(glz::read<options>(v, bad, ctx)));
      expect(ctx.depth == 0u) << ctx.depth;

      std::vector<std::vector<int>> out{};
      const auto ec = glz::read<options>(out, good, ctx);
      expect(ec == glz::error_code::none) << glz::format_error(ec, good);
      expect(out == std::vector<std::vector<int>>{{1, 2}, {3, 4}});
   };

   // Prettified writing indents by depth, and the writer leaves a container without closing it
   // when a nested value fails, so a failed write used to indent every later write through the
   // same context further in.
   "a context reused after a failed write still writes"_test = [] {
      static constexpr glz::opts options{.prettify = true};
      const context_reuse_nested_t value{{1, 2}, {1, 2, 3}};
      const auto expected = glz::write<options>(value);
      expect(expected.has_value());

      glz::context ctx{};
      std::array<char, 24> too_small{};
      expect(glz::write<options>(value, too_small, ctx) == glz::error_code::buffer_overflow);
      expect(ctx.depth == 0u) << ctx.depth;

      std::string out{};
      expect(glz::write<options>(value, out, ctx) == glz::error_code::none);
      expect(out == expected.value()) << out;
   };

   "a write through a context left holding a read error still writes"_test = [] {
      glz::context ctx{};
      partial_reuse_pair_t v{};
      expect(bool(glz::read<glz::opts{}>(v, std::string{R"({"a":)"}, ctx)));

      std::string out{};
      const auto ec = glz::write<glz::opts{}>(partial_reuse_pair_t{1, 2}, out, ctx);
      expect(ec == glz::error_code::none);
      expect(out == R"({"a":1,"b":2})") << out;
   };

   "bool write"_test = [] {
      std::string buffer{};
      expect(not glz::write_json(true, buffer));
      expect(buffer == "true");
      buffer.clear();
      expect(not glz::write_json(false, buffer));
      expect(buffer == "false");
   };

   "bool read valid"_test = [] {
      bool val{};
      expect(glz::read_json(val, "true") == glz::error_code::none);
      expect(val == true);
      expect(glz::read_json(val, "false") == glz::error_code::none);
      expect(val == false);
   };

   "bool read invalid"_test = [] {
      bool val{};
      expect(glz::read_json(val, "tru") != glz::error_code::none);
      expect(glz::read_json(val, "alse") != glz::error_code::none);
   };

   "string write"_test = [] {
      std::string buffer{};
      expect(not glz::write_json("fish", buffer));
      expect(buffer == "\"fish\"");
      buffer.clear();
      expect(not glz::write_json("as\"df\\ghjkl", buffer));
      expect(buffer == "\"as\\\"df\\\\ghjkl\"");

      "empty"_test = [] {
         static constexpr std::string_view expected_empty{"\"\""};
         static constexpr std::string_view expected_nothing{};
         expect(glz::write_json(std::string_view{}) == expected_empty);
         expect(glz::write_json(std::string{}) == expected_empty);
         expect(glz::write_json("") == expected_empty);

         auto write_raw = [](const auto& input) {
            std::string result{};
            expect(not glz::write<glz::opt_true<glz::opts{}, glz::unquoted_opt_tag{}>>(input, result));
            return result;
         };
         expect(write_raw(std::string_view{}) == expected_nothing);
         expect(write_raw(std::string{}) == expected_nothing);
         expect(write_raw("") == expected_nothing);

         auto write_raw_str = [](const auto& input) {
            std::string result{};
            expect(not glz::write<glz::opt_true<glz::opts{}, glz::raw_string_opt_tag{}>>(input, result));
            return result;
         };
         expect(write_raw_str(std::string_view{}) == expected_empty);
         expect(write_raw_str(std::string{}) == expected_empty);
         expect(write_raw_str("") == expected_empty);

         auto write_num = [](const auto& input) {
            std::string result{};
            expect(not glz::write<glz::opt_true<glz::opts{}, glz::string_as_number_opt_tag{}>>(input, result));
            return result;
         };
         expect(write_num(std::string_view{}) == expected_nothing);
         expect(write_num(std::string{}) == expected_nothing);
         expect(write_num("") == expected_nothing);
      };
   };

   "backslash testing"_test = [] {
      std::string val{};
      expect(glz::read_json(val, "\"fish\"") == glz::error_code::none);
      expect(val == "fish");
      expect(glz::read_json(val, "\"as\\\"df\\\\ghjkl\"") == glz::error_code::none);
      expect(val == "as\"df\\ghjkl");
   };

   "string_view read"_test = [] {
      std::string_view val{};
      expect(glz::read_json(val, "\"fish\"") == glz::error_code::none);
      expect(val == "fish");
      expect(glz::read_json(val, "\"as\\\"df\\\\ghjkl\"") == glz::error_code::none);
      expect(val == "as\\\"df\\\\ghjkl");
   };
};

struct opts_concatenate : glz::opts
{
   bool concatenate = true;
};

struct pair_hash
{
   std::size_t operator()(const std::pair<int, int>& value) const noexcept
   {
      return std::hash<int>{}(value.first) ^ (std::hash<int>{}(value.second) << 1);
   }
};

template <class Map>
struct flatten_map_box
{
   Map map{};
};

template <class Map>
struct glz::meta<flatten_map_box<Map>>
{
   using T = flatten_map_box<Map>;
   static constexpr auto value = glz::object("map", glz::flatten_map<&T::map>);
};

suite container_types = [] {
   using namespace ut;
   "vector int roundtrip"_test = [] {
      std::vector<int> vec(100);
      for (auto& item : vec) item = rand();
      std::string buffer{};
      std::vector<int> vec2{};
      expect(not glz::write_json(vec, buffer));
      expect(glz::read_json(vec2, buffer) == glz::error_code::none);
      expect(vec == vec2);
   };
   "vector uint64_t roundtrip"_test = [] {
      std::uniform_int_distribution<uint64_t> dist((std::numeric_limits<uint64_t>::min)(),
                                                   (std::numeric_limits<uint64_t>::max)());
      std::mt19937 gen{};
      std::vector<uint64_t> vec(100);
      for (auto& item : vec) item = dist(gen);
      std::string buffer{};
      std::vector<uint64_t> vec2{};
      expect(not glz::write_json(vec, buffer));
      expect(glz::read_json(vec2, buffer) == glz::error_code::none);
      expect(vec == vec2);
   };
   "vector double roundtrip"_test = [] {
      std::vector<double> vec(100);
      for (auto& item : vec) item = rand() / (1.0 + rand());
      std::string buffer{};
      std::vector<double> vec2{};
      expect(not glz::write_json(vec, buffer));
      expect(glz::read_json(vec2, buffer) == glz::error_code::none);
      expect(vec == vec2);
   };
   "vector float roundtrip"_test = [] {
      std::vector<float> vec(100);
      for (auto& item : vec) item = float(rand() / (1.0 + rand()));
      std::string buffer{};
      std::vector<float> vec2{};
      expect(not glz::write_json(vec, buffer));
      expect(not glz::read_json(vec2, buffer));
      expect(vec == vec2);
   };
   "vector bool roundtrip"_test = [] {
      std::vector<bool> vec(100);
      for (auto&& item : vec) item = rand() / (1.0 + rand());
      std::string buffer{};
      std::vector<bool> vec2{};
      expect(not glz::write_json(vec, buffer));
      expect(glz::read_json(vec2, buffer) == glz::error_code::none);
      expect(vec == vec2);
   };
   "vector pair"_test = [] {
      std::vector<std::pair<int, int>> v;
      expect(!glz::read<opts_concatenate{{}, false}>(v, R"([{"1":2},{"3":4}])"));
      const auto s = glz::write<opts_concatenate{{}, false}>(v).value_or("error");
      expect(s == R"([{"1":2},{"3":4}])") << s;
   };
   "vector pair"_test = [] {
      std::vector<std::pair<int, int>> v;
      expect(!glz::read<opts_concatenate{{}, false}>(v, R"([{"1":2},{"3":4}])"));
      // constexpr glz::opts opts{.prettify = true};
      const auto s = glz::write<opts_concatenate{{glz::opts{.prettify = true}}, false}>(v).value_or("error");
      expect(s == R"([
   {
      "1": 2
   },
   {
      "3": 4
   }
])") << s;
   };
   "vector pair roundtrip"_test = [] {
      std::vector<std::pair<int, int>> v;
      expect(!glz::read_json(v, R"({"1":2,"3":4})"));
      const auto s = glz::write_json(v).value_or("error");
      expect(s == R"({"1":2,"3":4})") << s;
   };
   "vector pair roundtrip"_test = [] {
      std::vector<std::pair<int, int>> v;
      expect(!glz::read_json(v, R"({"1":2,"3":4})"));
      const auto s = glz::write<glz::opts{.prettify = true}>(v).value_or("error");
      expect(s == R"({
   "1": 2,
   "3": 4
})") << s;
   };
   "unordered_map pair key raw array roundtrip"_test = [] {
      using map_t = std::unordered_map<std::pair<int, int>, std::string, pair_hash>;

      flatten_map_box<map_t> box{};
      box.map[{1, 2}] = "example";

      std::string buffer{};
      expect(not glz::write_json(glz::flatten_map<&flatten_map_box<map_t>::map>(box), buffer));
      expect(buffer == R"([1,2,"example"])") << buffer;

      flatten_map_box<map_t> parsed{};
      auto wrapped = glz::flatten_map<&flatten_map_box<map_t>::map>(parsed);
      expect(not glz::read_json(wrapped, buffer));
      expect(parsed.map == box.map);
   };
   "flatten_map wrapper direct roundtrip"_test = [] {
      using map_t = std::unordered_map<std::pair<int, int>, std::string, pair_hash>;

      struct payload
      {
         map_t map{};
      };

      payload value{};
      value.map[{1, 2}] = "example";

      std::string buffer{};
      expect(not glz::write_json(glz::flatten_map<&payload::map>(value), buffer));
      expect(buffer == R"([1,2,"example"])") << buffer;

      payload parsed{};
      auto wrapped = glz::flatten_map<&payload::map>(parsed);
      expect(not glz::read_json(wrapped, buffer));
      expect(parsed.map == value.map);
   };
   "unordered_map pair key raw array multi entry roundtrip"_test = [] {
      using map_t = std::unordered_map<std::pair<int, int>, std::string, pair_hash>;

      flatten_map_box<map_t> parsed{};
      auto wrapped = glz::flatten_map<&flatten_map_box<map_t>::map>(parsed);
      expect(not glz::read_json(wrapped, R"([1,2,"a",3,4,"b"])"));
      expect(parsed.map.size() == size_t{2});
      expect(parsed.map.at({1, 2}) == "a");
      expect(parsed.map.at({3, 4}) == "b");

      std::vector<std::pair<std::pair<int, int>, std::string>> entries(parsed.map.begin(), parsed.map.end());
      std::sort(entries.begin(), entries.end(), [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });

      flatten_map_box<decltype(entries)> vec_box{entries};

      std::string buffer{};
      expect(not glz::write_json(glz::flatten_map<&flatten_map_box<decltype(entries)>::map>(vec_box), buffer));
      expect(buffer == R"([1,2,"a",3,4,"b"])") << buffer;
   };
   "flatten_map_wrapper top-level map"_test = [] {
      using map_t = std::unordered_map<std::pair<int, int>, std::string, pair_hash>;

      map_t map{};
      map[{1, 2}] = "example";

      std::string buffer{};
      expect(not glz::write_json(glz::flatten_map_wrapper{map}, buffer));
      expect(buffer == R"([1,2,"example"])") << buffer;

      map_t parsed{};
      auto wrapped = glz::flatten_map_wrapper{parsed};
      expect(not glz::read_json(wrapped, buffer));
      expect(parsed == map);
   };
   "flatten_map_wrapper top-level multi entry"_test = [] {
      using map_t = std::unordered_map<std::pair<int, int>, std::string, pair_hash>;

      map_t parsed{};
      auto wrapped = glz::flatten_map_wrapper{parsed};
      expect(not glz::read_json(wrapped, R"([1,2,"a",3,4,"b"])"));
      expect(parsed.size() == size_t{2});
      expect(parsed.at({1, 2}) == "a");
      expect(parsed.at({3, 4}) == "b");
   };
   "deque roundtrip"_test = [] {
      std::vector<int> deq(100);
      for (auto& item : deq) item = rand();
      std::string buffer{};
      std::vector<int> deq2{};
      expect(not glz::write_json(deq, buffer));
      expect(glz::read_json(deq2, buffer) == glz::error_code::none);
      expect(deq == deq2);
   };
   "list roundtrip"_test = [] {
      std::list<int> lis(100);
      for (auto& item : lis) item = rand();
      std::string buffer{};
      std::list<int> lis2{};
      expect(not glz::write_json(lis, buffer));
      expect(glz::read_json(lis2, buffer) == glz::error_code::none);
      expect(lis == lis2);
   };
   "forward_list roundtrip"_test = [] {
      std::forward_list<int> lis(100);
      for (auto& item : lis) item = rand();
      std::string buffer{};
      std::forward_list<int> lis2{};
      expect(not glz::write_json(lis, buffer));
      expect(glz::read_json(lis2, buffer) == glz::error_code::none);
      expect(lis == lis2);
   };
   "map string keys roundtrip"_test = [] {
      std::map<std::string, int> map;
      std::string str{"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"};
      std::mt19937 g{};
      for (auto i = 0; i < 20; ++i) {
         std::shuffle(str.begin(), str.end(), g);
         map[str] = rand();
      }
      std::string buffer{};
      std::map<std::string, int> map2{};
      static_assert(glz::writable_map_t<decltype(map2)>);
      expect(not glz::write_json(map, buffer));
      expect(glz::read_json(map2, buffer) == glz::error_code::none);
      // expect(map == map2);
      for (auto& it : map) {
         expect(map2[it.first] == it.second);
      }
   };
   "map int keys roundtrip"_test = [] {
      std::map<int, int> map;
      for (auto i = 0; i < 20; ++i) {
         map[rand()] = rand();
      }
      std::string buffer{};
      std::map<int, int> map2{};
      expect(not glz::write_json(map, buffer));
      expect(glz::read_json(map2, buffer) == glz::error_code::none);
      // expect(map == map2);
      for (auto& it : map) {
         expect(map2[it.first] == it.second);
      }
   };
   "multimap preserves duplicate keys"_test = [] {
      const std::multimap<std::string, int> source{{"a", 1}, {"a", 3}, {"b", 2}};
      std::multimap<std::string, int> result{{"old", 0}};
      std::string buffer;
      expect(not glz::write_json(source, buffer));
      expect(buffer == R"({"a":1,"a":3,"b":2})");
      expect(not glz::read_json(result, buffer));
      expect(result == source);
      expect(not glz::read_json(result, "{}"));
      expect(result.empty());
   };
   "unordered_multimap roundtrip"_test = [] {
      const std::unordered_multimap<int, std::string> source{{42, "one"}, {42, "two"}, {7, "three"}};
      std::unordered_multimap<int, std::string> result;
      std::string buffer;
      expect(not glz::write_json(source, buffer));
      expect(not glz::read_json(result, buffer));
      expect(result == source);
   };
   "multimap array roundtrip"_test = [] {
      struct array_opts : glz::opts
      {
         bool concatenate = false;
      };
      const std::multimap<std::string, int> source{{"a", 1}, {"a", 3}, {"b", 2}};
      std::multimap<std::string, int> result;
      std::string buffer;
      expect(not glz::write<array_opts{}>(source, buffer));
      expect(buffer == R"([{"a":1},{"a":3},{"b":2}])");
      expect(not glz::read<array_opts{}>(result, buffer));
      expect(result == source);
      expect(not glz::read_json(result, buffer));
      expect(result == source);
   };
   "unordered_map int keys roundtrip"_test = [] {
      std::unordered_map<int, int> map;
      for (auto i = 0; i < 20; ++i) {
         map[rand()] = rand();
      }
      std::string buffer{};
      std::unordered_map<int, int> map2{};
      expect(not glz::write_json(map, buffer));
      expect(glz::read_json(map2, buffer) == glz::error_code::none);
      // expect(map == map2);
      for (auto& it : map) {
         expect(map2[it.first] == it.second);
      }
   };
   "unordered_map<int, std::string> roundtrip"_test = [] {
      std::unordered_map<int, std::string> map;
      for (auto i = 0; i < 5; ++i) {
         map[rand()] = std::to_string(rand());
      }
      std::string buffer{};
      std::unordered_map<int, std::string> map2{};
      expect(not glz::write_json(map, buffer));
      expect(!glz::read_json(map2, buffer));
      for (auto& it : map) {
         expect(map2[it.first] == it.second);
      }
   };
   "tuple roundtrip"_test = [] {
      auto tuple = std::make_tuple(3, 2.7, std::string("curry"));
      decltype(tuple) tuple2{};
      std::string buffer{};
      expect(not glz::write_json(tuple, buffer));
      expect(glz::read_json(tuple2, buffer) == glz::error_code::none);
      expect(tuple == tuple2);
   };
   "tuple error_on_missing_array_elements"_test = [] {
      struct opts_strict_elements : glz::opts
      {
         bool error_on_missing_array_elements = true;
      };

      std::tuple<int, double, std::string> t{};

      // Exact match should succeed
      expect(glz::read<opts_strict_elements{}>(t, R"([1, 2.5, "hello"])") == glz::error_code::none);
      expect(std::get<0>(t) == 1);
      expect(std::get<1>(t) == 2.5);
      expect(std::get<2>(t) == "hello");

      // Fewer elements should error
      expect(glz::read<opts_strict_elements{}>(t, R"([1, 2.5])") == glz::error_code::array_element_not_found);

      // Fewer elements without the option should succeed (default behavior)
      expect(glz::read_json(t, R"([1, 2.5])") == glz::error_code::none);
   };
   "pair roundtrip"_test = [] {
      auto pair = std::make_pair(std::string("water"), 5.2);
      decltype(pair) pair2{};
      std::string buffer{};
      expect(not glz::write_json(pair, buffer));
      expect(glz::read_json(pair2, buffer) == glz::error_code::none);
      expect(pair == pair2);
   };
};

suite nullable_types = [] {
   using namespace ut;
   "optional"_test = [] {
      std::optional<int> oint{};
      std::string buffer{};
      expect(not glz::write_json(oint, buffer));
      expect(buffer == "null");

      expect(glz::read_json(oint, "5") == glz::error_code::none);
      expect(bool(oint) && *oint == 5);
      buffer.clear();
      expect(not glz::write_json(oint, buffer));
      expect(buffer == "5");

      expect(glz::read_json(oint, "null") == glz::error_code::none);
      expect(!bool(oint));
      buffer.clear();
      expect(not glz::write_json(oint, buffer));
      expect(buffer == "null");
   };
   "shared_ptr"_test = [] {
      std::shared_ptr<int> ptr{};
      std::string buffer{};
      expect(not glz::write_json(ptr, buffer));
      expect(buffer == "null");

      expect(glz::read_json(ptr, "5") == glz::error_code::none);
      expect(bool(ptr) && *ptr == 5);
      buffer.clear();
      expect(not glz::write_json(ptr, buffer));
      expect(buffer == "5");

      expect(glz::read_json(ptr, "null") == glz::error_code::none);
      expect(!bool(ptr));
      buffer.clear();
      expect(not glz::write_json(ptr, buffer));
      expect(buffer == "null");
   };
   "unique_ptr"_test = [] {
      std::unique_ptr<int> ptr{};
      std::string buffer{};
      expect(not glz::write_json(ptr, buffer));
      expect(buffer == "null");

      expect(glz::read_json(ptr, "5") == glz::error_code::none);
      expect(bool(ptr) && *ptr == 5);
      buffer.clear();
      expect(not glz::write_json(ptr, buffer));
      expect(buffer == "5");

      expect(glz::read_json(ptr, "null") == glz::error_code::none);
      expect(!bool(ptr));
      buffer.clear();
      expect(not glz::write_json(ptr, buffer));
      expect(buffer == "null");
   };
   "raw_pointer"_test = [] {
      int* ptr = nullptr;
      std::string buffer{};
      expect(not glz::write_json(ptr, buffer));
      expect(buffer == "null");

      int value = 42;
      ptr = &value;
      buffer.clear();
      expect(not glz::write_json(ptr, buffer));
      expect(buffer == "42");

      ptr = nullptr;
      buffer.clear();
      expect(not glz::write_json(ptr, buffer));
      expect(buffer == "null");
   };
   "raw_pointer_in_struct"_test = [] {
      ptr_struct obj;
      std::string buffer{};
      expect(not glz::write_json(obj, buffer));
      expect(buffer == "{}");

      int value = 99;
      obj.val = &value;
      buffer.clear();
      expect(not glz::write_json(obj, buffer));
      expect(buffer == R"({"val":99})");

      obj.val = nullptr;
      buffer.clear();
      expect(not glz::write_json(obj, buffer));
      expect(buffer == "{}");
   };
   "multiple_pointers_in_struct"_test = [] {
      multi_ptr_struct obj;
      std::string buffer{};
      expect(not glz::write_json(obj, buffer));
      expect(buffer == "{}");

      int i = 123;
      double d = 3.14;
      std::string s = "hello";
      obj.ptr1 = &i;
      obj.ptr2 = &d;
      obj.ptr3 = &s;
      buffer.clear();
      expect(not glz::write_json(obj, buffer));
      expect(buffer == R"({"ptr1":123,"ptr2":3.14,"ptr3":"hello"})");

      obj.ptr2 = nullptr;
      buffer.clear();
      expect(not glz::write_json(obj, buffer));
      expect(buffer == R"({"ptr1":123,"ptr3":"hello"})");
   };
   "pointer_skip_null_members_false"_test = [] {
      constexpr auto opts = glz::opts{.skip_null_members = false};
      ptr_opt_struct obj;
      std::string buffer{};

      // Both pointer and optional should write null when skip_null_members = false
      expect(not glz::write<opts>(obj, buffer));
      expect(buffer == R"({"ptr":null,"opt":null,"value":42})");

      // Set values and verify they're written
      int val = 99;
      obj.ptr = &val;
      obj.opt = 88;
      buffer.clear();
      expect(not glz::write<opts>(obj, buffer));
      expect(buffer == R"({"ptr":99,"opt":88,"value":42})");
   };
   "pointer_skip_null_members_true"_test = [] {
      // Default is skip_null_members = true
      ptr_opt_struct obj;
      std::string buffer{};

      // Both pointer and optional should be omitted when null
      expect(not glz::write_json(obj, buffer));
      expect(buffer == R"({"value":42})");

      // Set values and verify they're written
      int val = 99;
      obj.ptr = &val;
      obj.opt = 88;
      buffer.clear();
      expect(not glz::write_json(obj, buffer));
      expect(buffer == R"({"ptr":99,"opt":88,"value":42})");
   };
};

suite enum_types = [] {
   using namespace ut;
   "enum"_test = [] {
      Color color = Color::Red;
      std::string buffer{};
      expect(not glz::write_json(color, buffer));
      expect(buffer == "\"Red\"");

      expect(glz::read_json(color, "\"Green\"") == glz::error_code::none);
      expect(color == Color::Green);
      buffer.clear();
      expect(not glz::write_json(color, buffer));
      expect(buffer == "\"Green\"");
   };

   "invalid enum"_test = [] {
      Color color = Color::Red;
      expect(glz::read_json(color, "\"Silver\"") == glz::error_code::unexpected_enum);
      expect(color == Color::Red);
   };

   "unenumerated enum value write"_test = [] {
      const auto unenumerated = static_cast<Color>(7);
      std::string buffer{};
      expect(glz::write_json(unenumerated, buffer) == glz::error_code::unexpected_enum);

      std::vector<Color> vec{Color::Red, unenumerated};
      expect(glz::write_json(vec, buffer) == glz::error_code::unexpected_enum);

      std::map<Color, int> keys{{unenumerated, 1}};
      expect(glz::write_json(keys, buffer) == glz::error_code::unexpected_enum);

      Thing thing{};
      thing.color = unenumerated;
      expect(glz::write_json(thing, buffer) == glz::error_code::unexpected_enum);

      // meta_keys enum
      expect(glz::write_json(static_cast<Vehicle>(7), buffer) == glz::error_code::unexpected_enum);
   };

   "enum name into bounded buffer"_test = [] {
      std::array<char, 4> buffer{};
      expect(glz::write_json(Color::Green, buffer) == glz::error_code::buffer_overflow);
   };
};

suite user_types = [] {
   using namespace ut;

   "user array"_test = [] {
      V3 v3{9.1, 7.2, 1.9};
      std::string buffer{};
      expect(not glz::write_json(v3, buffer));
      expect(buffer == "[9.1,7.2,1.9]");

      expect(glz::read_json(v3, "[42.1,99.2,55.3]") == glz::error_code::none);
      expect(v3.x == 42.1 && v3.y == 99.2 && v3.z == 55.3);
   };

   "simple user obect"_test = [] {
      sub_thing obj{.a = 77.2, .b = "not a lizard"};
      std::string buffer{};
      expect(not glz::write_json(obj, buffer));
      expect(buffer == "{\"a\":77.2,\"b\":\"not a lizard\"}");

      expect(glz::read_json(obj, "{\"a\":999,\"b\":\"a boat of goldfish\"}") == glz::error_code::none);
      expect(obj.a == 999.0 && obj.b == "a boat of goldfish");

      // Should skip invalid keys
      // glaze::read_json(obj,"{/**/ \"b\":\"fox\", \"c\":7.7/**/, \"d\": {\"a\": \"}\"} //\n   /**/, \"a\":322}");
      expect(glz::read<glz::opts{.comments = true, .error_on_unknown_keys = false}>(
                obj,
                R"({/**/ "b":"fox", "c":7.7/**/, "d": {"a": "}"} //
/**/, "a":322})") == glz::error_code::none);

      // glaze::read_json(obj,"{/**/ \"b\":\"fox\", \"c\":7.7/**/, \"d\": {\"a\": \"}\"} //\n   /**/, \"a\":322}");
      auto ec = glz::read<glz::opts{.comments = true}>(obj,
                                                       R"({/**/ "b":"fox", "c":7.7/**/, "d": {"a": "}"} //
   /**/, "a":322})");
      expect(ec != glz::error_code::none);
      expect(obj.a == 322.0 && obj.b == "fox");
   };

   "complex user obect"_test = [] {
      Thing obj{};
      std::string buffer{};
      expect(not glz::write_json(obj, buffer));
      expect(
         buffer ==
         R"({"thing":{"a":3.14,"b":"stuff"},"thing2array":[{"a":3.14,"b":"stuff","c":999.342494903,"d":1E-12,"e":203082348402.1,"f":89.089,"g":12380.00000013,"h":1000000.000001}],"vec3":[3.14,2.7,6.5],"list":[6,7,8,2],"deque":[9,6.7,3.1],"vector":[[9,6.7,3.1],[3.14,2.7,6.5]],"i":8,"d":2,"b":false,"c":"W","v":{"x":0},"color":"Green","vb":[true,false,false,true,true,true,true],"sptr":{"a":3.14,"b":"stuff"},"array":["as\"df\\ghjkl","pie","42","foo"],"map":{"a":4,"b":12,"f":7},"mapi":{"2":9.63,"5":3.14,"7":7.42},"thing_ptr":{"a":3.14,"b":"stuff"}})")
         << buffer;

      buffer.clear();
      expect(not glz::write<glz::opts{.skip_null_members = false}>(obj, buffer));
      expect(
         buffer ==
         R"({"thing":{"a":3.14,"b":"stuff"},"thing2array":[{"a":3.14,"b":"stuff","c":999.342494903,"d":1E-12,"e":203082348402.1,"f":89.089,"g":12380.00000013,"h":1000000.000001}],"vec3":[3.14,2.7,6.5],"list":[6,7,8,2],"deque":[9,6.7,3.1],"vector":[[9,6.7,3.1],[3.14,2.7,6.5]],"i":8,"d":2,"b":false,"c":"W","v":{"x":0},"color":"Green","vb":[true,false,false,true,true,true,true],"sptr":{"a":3.14,"b":"stuff"},"optional":null,"array":["as\"df\\ghjkl","pie","42","foo"],"map":{"a":4,"b":12,"f":7},"mapi":{"2":9.63,"5":3.14,"7":7.42},"thing_ptr":{"a":3.14,"b":"stuff"}})")
         << buffer;

      expect(glz::read_json(obj, buffer) == glz::error_code::none);

      buffer.clear();
      expect(not glz::write_jsonc(obj, buffer));
      expect(
         buffer ==
         R"({"thing":{"a":3.14,"b":"stuff"},"thing2array":[{"a":3.14,"b":"stuff","c":999.342494903,"d":1E-12,"e":203082348402.1,"f":89.089,"g":12380.00000013,"h":1000000.000001}],"vec3":[3.14,2.7,6.5],"list":[6,7,8,2],"deque":[9,6.7,3.1],"vector":[[9,6.7,3.1],[3.14,2.7,6.5]],"i":8,"d":2,"b":false,"c":"W","v":{"x":0},"color":"Green","vb":[true,false,false,true,true,true,true],"sptr":{"a":3.14,"b":"stuff"},"array":["as\"df\\ghjkl","pie","42","foo"],"map":{"a":4,"b":12,"f":7},"mapi":{"2":9.63,"5":3.14,"7":7.42},"thing_ptr":{"a":3.14,"b":"stuff"}})")
         << buffer;
      expect(glz::read_jsonc(obj, buffer) == glz::error_code::none);
   };

   "complex user obect opts prettify"_test = [] {
      Thing obj{};
      std::string buffer{};
      expect(not glz::write<glz::opts{.prettify = true}>(obj, buffer));
      std::string thing_pretty = R"({
   "thing": {
      "a": 3.14,
      "b": "stuff"
   },
   "thing2array": [
      {
         "a": 3.14,
         "b": "stuff",
         "c": 999.342494903,
         "d": 1E-12,
         "e": 203082348402.1,
         "f": 89.089,
         "g": 12380.00000013,
         "h": 1000000.000001
      }
   ],
   "vec3": [
      3.14,
      2.7,
      6.5
   ],
   "list": [
      6,
      7,
      8,
      2
   ],
   "deque": [
      9,
      6.7,
      3.1
   ],
   "vector": [
      [
         9,
         6.7,
         3.1
      ],
      [
         3.14,
         2.7,
         6.5
      ]
   ],
   "i": 8,
   "d": 2,
   "b": false,
   "c": "W",
   "v": {
      "x": 0
   },
   "color": "Green",
   "vb": [
      true,
      false,
      false,
      true,
      true,
      true,
      true
   ],
   "sptr": {
      "a": 3.14,
      "b": "stuff"
   },
   "array": [
      "as\"df\\ghjkl",
      "pie",
      "42",
      "foo"
   ],
   "map": {
      "a": 4,
      "b": 12,
      "f": 7
   },
   "mapi": {
      "2": 9.63,
      "5": 3.14,
      "7": 7.42
   },
   "thing_ptr": {
      "a": 3.14,
      "b": "stuff"
   }
})";
      expect(thing_pretty == buffer) << buffer;
   };

   "complex user obect opts prettify, new_lines_in_arrays = false"_test = [] {
      Thing obj{};
      std::string buffer{};
      expect(not glz::write<opts_prettify_no_array_newlines{}>(obj, buffer));
      std::string_view thing_pretty = R"({
   "thing": {
      "a": 3.14,
      "b": "stuff"
   },
   "thing2array": [{
      "a": 3.14,
      "b": "stuff",
      "c": 999.342494903,
      "d": 1E-12,
      "e": 203082348402.1,
      "f": 89.089,
      "g": 12380.00000013,
      "h": 1000000.000001
   }],
   "vec3": [3.14, 2.7, 6.5],
   "list": [6, 7, 8, 2],
   "deque": [9, 6.7, 3.1],
   "vector": [[9, 6.7, 3.1], [3.14, 2.7, 6.5]],
   "i": 8,
   "d": 2,
   "b": false,
   "c": "W",
   "v": {
      "x": 0
   },
   "color": "Green",
   "vb": [true, false, false, true, true, true, true],
   "sptr": {
      "a": 3.14,
      "b": "stuff"
   },
   "array": ["as\"df\\ghjkl", "pie", "42", "foo"],
   "map": {
      "a": 4,
      "b": 12,
      "f": 7
   },
   "mapi": {
      "2": 9.63,
      "5": 3.14,
      "7": 7.42
   },
   "thing_ptr": {
      "a": 3.14,
      "b": "stuff"
   }
})";
      expect(thing_pretty == buffer) << buffer;
   };

   "complex user obect prettify_json/minify_json"_test = [] {
      Thing obj{};
      std::string json{};
      expect(not glz::write_json(obj, json));
      std::string buffer{};
      glz::prettify_json(json, buffer);

      std::string thing_pretty = R"({
   "thing": {
      "a": 3.14,
      "b": "stuff"
   },
   "thing2array": [
      {
         "a": 3.14,
         "b": "stuff",
         "c": 999.342494903,
         "d": 1E-12,
         "e": 203082348402.1,
         "f": 89.089,
         "g": 12380.00000013,
         "h": 1000000.000001
      }
   ],
   "vec3": [
      3.14,
      2.7,
      6.5
   ],
   "list": [
      6,
      7,
      8,
      2
   ],
   "deque": [
      9,
      6.7,
      3.1
   ],
   "vector": [
      [
         9,
         6.7,
         3.1
      ],
      [
         3.14,
         2.7,
         6.5
      ]
   ],
   "i": 8,
   "d": 2,
   "b": false,
   "c": "W",
   "v": {
      "x": 0
   },
   "color": "Green",
   "vb": [
      true,
      false,
      false,
      true,
      true,
      true,
      true
   ],
   "sptr": {
      "a": 3.14,
      "b": "stuff"
   },
   "array": [
      "as\"df\\ghjkl",
      "pie",
      "42",
      "foo"
   ],
   "map": {
      "a": 4,
      "b": 12,
      "f": 7
   },
   "mapi": {
      "2": 9.63,
      "5": 3.14,
      "7": 7.42
   },
   "thing_ptr": {
      "a": 3.14,
      "b": "stuff"
   }
})";
      expect(thing_pretty == buffer);

      const auto minified = glz::minify_json(thing_pretty);
      expect(json == minified);
      const auto ec = glz::read<glz::opts{.minified = true}>(obj, minified);
      expect(!ec) << glz::format_error(ec, minified);
   };

   "complex user obect prettify_jsonc/minify_jsonc"_test = [] {
      Thing obj{};
      std::string json{};
      expect(not glz::write_jsonc(obj, json));
      std::string buffer{};
      glz::prettify_jsonc(json, buffer);

      std::string thing_pretty = R"({
   "thing": {
      "a": 3.14,
      "b": "stuff"
   },
   "thing2array": [
      {
         "a": 3.14,
         "b": "stuff",
         "c": 999.342494903,
         "d": 1E-12,
         "e": 203082348402.1,
         "f": 89.089,
         "g": 12380.00000013,
         "h": 1000000.000001
      }
   ],
   "vec3": [
      3.14,
      2.7,
      6.5
   ],
   "list": [
      6,
      7,
      8,
      2
   ],
   "deque": [
      9,
      6.7,
      3.1
   ],
   "vector": [
      [
         9,
         6.7,
         3.1
      ],
      [
         3.14,
         2.7,
         6.5
      ]
   ],
   "i": 8,
   "d": 2,
   "b": false,
   "c": "W",
   "v": {
      "x": 0
   },
   "color": "Green",
   "vb": [
      true,
      false,
      false,
      true,
      true,
      true,
      true
   ],
   "sptr": {
      "a": 3.14,
      "b": "stuff"
   },
   "array": [
      "as\"df\\ghjkl",
      "pie",
      "42",
      "foo"
   ],
   "map": {
      "a": 4,
      "b": 12,
      "f": 7
   },
   "mapi": {
      "2": 9.63,
      "5": 3.14,
      "7": 7.42
   },
   "thing_ptr": {
      "a": 3.14,
      "b": "stuff"
   }
})";

      expect(thing_pretty == buffer);
      expect(!glz::read_jsonc(obj, buffer));
      const auto minified = glz::minify_jsonc(thing_pretty);
      expect(json == minified);
      expect(!glz::read_jsonc(obj, minified));
   };

   "complex user obect roundtrip"_test = [] {
      std::string buffer{};

      Thing obj{};
      obj.thing.a = 5.7;
      obj.thing2array[0].a = 992;
      obj.vec3.x = 1.004;
      obj.list = {9, 3, 7, 4, 2};
      obj.array = {"life", "of", "pi", "!"};
      obj.vector = {{7, 7, 7}, {3, 6, 7}};
      obj.i = 4;
      obj.d = 0.9;
      obj.b = true;
      obj.c = 'L';
      obj.v = std::variant_alternative_t<1, decltype(obj.v)>{};
      obj.color = Color::Blue;
      obj.vb = {false, true, true, false, false, true, true};
      obj.sptr = nullptr;
      obj.optional = {1, 2, 3};
      obj.deque = {0.0, 2.2, 3.9};
      obj.map = {{"a", 7}, {"f", 3}, {"b", 4}};
      obj.mapi = {{5, 5.0}, {7, 7.1}, {2, 2.22222}};

      // glz::write_json(obj, buffer);
      expect(not glz::write<glz::opts{.skip_null_members = false}>(obj, buffer)); // Sets sptr to null

      Thing obj2{};
      expect(glz::read_json(obj2, buffer) == glz::error_code::none);

      expect(obj2.thing.a == 5.7);
      expect(obj2.thing.a == 5.7);
      expect(obj2.thing2array[0].a == 992);
      expect(obj2.vec3.x == 1.004);
      expect(obj2.list == decltype(obj2.list){9, 3, 7, 4, 2});
      expect(obj2.array == decltype(obj2.array){"life", "of", "pi", "!"});
      expect(obj2.vector == decltype(obj2.vector){{7, 7, 7}, {3, 6, 7}});
      expect(obj2.i == 4);
      expect(obj2.d == 0.9);
      expect(obj2.b == true);
      expect(obj2.c == 'L');
      expect(obj2.v.index() == 1);
      expect(obj2.color == Color::Blue);
      expect(obj2.vb == decltype(obj2.vb){false, true, true, false, false, true, true});
      expect(obj2.sptr == nullptr);
      expect(obj2.optional == std::make_optional<V3>(V3{1, 2, 3}));
      expect(obj2.deque == decltype(obj2.deque){0.0, 2.2, 3.9});
      expect(obj2.map == decltype(obj2.map){{"a", 7}, {"f", 3}, {"b", 4}});
      expect(obj2.mapi == decltype(obj2.mapi){{5, 5.0}, {7, 7.1}, {2, 2.22222}});
   };

   "complex user obect member names"_test = [] {
      expect(glz::name_v<glz::detail::member_tuple_t<Thing>> ==
             "glz::tuple<sub_thing,std::array<sub_thing2,1>,V3,std::list<int32_t>,std::deque<double>,std::"
             "vector<V3>,int32_t,double,bool,char,std::variant<var1_t,var2_t>,Color,std::vector<bool>,std::shared_ptr<"
             "sub_thing>,std::optional<V3>,std::array<std::string,4>,std::map<std::string,int32_t>,std::map<int32_t,"
             "double>,sub_thing*>");
   };
};

struct large_length_range_t
{
   int a{};
   int another_integer_value{};

   struct glaze
   {
      using T = large_length_range_t;
      static constexpr auto value = glz::object(&T::a, &T::another_integer_value);
   };
};

suite large_length_range = [] {
   using namespace ut;

   "large_length_range"_test = [] {
      large_length_range_t obj{};
      std::string_view s = R"({"a":55,"another_integer_value":77})";
      expect(!glz::read_json(obj, s));
      expect(obj.a == 55);
      expect(obj.another_integer_value == 77);
   };
};

// Test struct for issue #2124
struct RecursiveNode
{
   std::unordered_map<std::string, RecursiveNode> children;
};

suite json_pointer = [] {
   using namespace ut;

   "seek"_test = [] {
      Thing thing{};
      std::any a{};
      glz::seek([&](auto&& val) { a = val; }, thing, "/thing_ptr/a");
      expect(a.has_value() && std::any_cast<double>(a) == thing.thing_ptr->a);
   };

   "seek lambda"_test = [] {
      Thing thing{};
      std::any b{};
      glz::seek([&](auto&& val) { b = val; }, thing, "/thing/b");
      expect(b.has_value() && std::any_cast<std::string>(b) == thing.thing.b);
   };

   // RFC 6901 section 4: array-index = %x30 / ( %x31-39 *(%x30-39) ), so a leading zero is not a
   // valid index and must not resolve to the element it would name without it.
   "seek rejects leading zero array indices"_test = [] {
      std::vector<std::vector<int>> v{{1, 2, 3}, {4, 5, 6}};

      int found{};
      expect(glz::seek(
         [&](auto&& val) {
            if constexpr (std::same_as<std::remove_cvref_t<decltype(val)>, int>) {
               found = val;
            }
         },
         v, "/1/2"));
      expect(found == 6);

      expect(not glz::seek([](auto&&) {}, v, "/01/2"));
      expect(not glz::seek([](auto&&) {}, v, "/1/02"));
      expect(not glz::seek([](auto&&) {}, v, "/00/0"));

      // The rest of the index grammar, which must keep behaving as it always has
      for (const auto ptr :
           {"/-/0", "/+1/0", "/ 1/0", "/1 /0", "//0", "/~01/0", "/1abc/0", "/99999999999999999999999/0"}) {
         expect(not glz::seek([](auto&&) {}, v, ptr)) << ptr;
      }
   };

   "get_view_json rejects leading zero array indices"_test = [] {
      std::string buffer = R"({"items":[1,2,3,4,5,6,7,8,9,10,11]})";

      auto view = glz::get_view_json<"/items/10">(buffer);
      expect(view.has_value());
      expect(glz::sv{view->data(), view->size()} == "11");

      expect(not glz::get_view_json<"/items/00">(buffer).has_value());
      expect(not glz::get_view_json<"/items/01">(buffer).has_value());
      expect(not glz::get_view_json<"/items/010">(buffer).has_value());

      // The runtime overload follows the same rule
      expect(glz::get_view_json("/items/10", buffer).has_value());
      expect(not glz::get_view_json("/items/00", buffer).has_value());
      expect(not glz::get_view_json("/items/01", buffer).has_value());
      expect(not glz::get_view_json("/items/010", buffer).has_value());
      expect(not glz::get_view_json("/items/99999999999999999999999", buffer).has_value());
   };

   "get"_test = [] {
      Thing thing{};
      expect(thing.thing.a == glz::get<double>(thing, "/thing_ptr/a"));
      expect(&thing.map["f"] == glz::get_if<int>(thing, "/map/f"));
      expect(&thing.vector == glz::get_if<std::vector<V3>>(thing, "/vector"));
      expect(&thing.vector[1] == glz::get_if<V3>(thing, "/vector/1"));
      expect(thing.vector[1].x == glz::get<double>(thing, "/vector/1/0"));
      expect(thing.thing_ptr == glz::get<sub_thing*>(thing, "/thing_ptr"));

      // Invalid lookup
      expect(glz::get<char>(thing, "/thing_ptr/a").has_value() == false);
      expect(glz::get_if<char>(thing, "/thing_ptr/a") == nullptr);
      expect(glz::get<double>(thing, "/thing_ptr/c").has_value() == false);
      expect(glz::get_if<double>(thing, "/thing_ptr/c") == nullptr);

      // Float-keyed maps resolve through the same pointer syntax
      std::map<double, int> double_map{{1.5, 42}, {-2.25, -7}};
      expect(glz::get<int>(double_map, "/1.5").value().get() == 42);
      expect(glz::get<int>(double_map, "/-2.25").value().get() == -7);
      expect(!glz::get<int>(double_map, "/3.5").has_value());

      std::map<float, int> float_map{{0.5f, 3}};
      expect(glz::get<int>(float_map, "/0.5").value().get() == 3);

      // An empty token is not a number, so it names no entry
      std::map<int, int> int_map{{1, 5}};
      expect(glz::get<int>(int_map, "/1").value().get() == 5);
      expect(glz::get<int>(int_map, "/").error().ec == glz::error_code::nonexistent_json_ptr);
      expect(glz::get<int>(double_map, "/").error().ec == glz::error_code::nonexistent_json_ptr);

      // A type mismatch is reported as get_wrong_type, not as a missing path
      auto wrong_type = glz::get<int>(thing, "/thing_ptr/b");
      expect(!wrong_type.has_value());
      expect(wrong_type.error().ec == glz::error_code::get_wrong_type);
   };

   "glz::get rejects a malformed JSON pointer"_test = [] {
      struct pointer_target
      {
         int a{1};
         std::map<std::string, int> m{{"x~y", 3}, {"p/q", 4}};
      };
      pointer_target value{};
      // Without the leading '/', or with an escape other than ~0 and ~1, the pointer is malformed rather than absent.
      for (const std::string_view pointer : {"a", "/a~2b", "/m/x~", "/m/x~y"}) {
         auto ref = glz::get<int>(value, pointer);
         expect(not ref.has_value() && ref.error().ec == glz::error_code::invalid_json_pointer) << pointer;
         auto copy = glz::get_value<int>(value, pointer);
         expect(not copy.has_value() && copy.error() == glz::error_code::invalid_json_pointer) << pointer;
      }
      expect(glz::get<int>(value, "/m/x~0y").value().get() == 3);
      expect(glz::get<int>(value, "/m/p~1q").value().get() == 4);
      expect(glz::get<int>(value, "/missing").error().ec == glz::error_code::nonexistent_json_ptr);
   };

   "set"_test = [] {
      Thing thing{};
      glz::set(thing, "/thing_ptr/a", 42.0);
      glz::set(thing, "/thing_ptr/b", "Value was set.");
      expect(thing.thing_ptr->a == 42.0);
      expect(thing.thing_ptr->b == "Value was set.");
   };

   /*"set tuplet"_test = [] {
      auto tuple = glz::tuplet::make_tuple(3, 2.7, std::string("curry"));
      glz::set(tuple, "/0", 5);
      glz::set(tuple, "/1", 42.0);
      glz::set(tuple, "/2", "fish");
      expect(glz::get<0>(tuple) == 5.0);
      expect(glz::get<1>(tuple) == 42.0);
      expect(glz::get<2>(tuple) == "fish");
   };*/

   "set tuple"_test = [] {
      auto tuple = std::make_tuple(3, 2.7, std::string("curry"));
      glz::set(tuple, "/0", 5);
      glz::set(tuple, "/1", 42.0);
      glz::set(tuple, "/2", "fish");
      expect(std::get<0>(tuple) == 5.0);
      expect(std::get<1>(tuple) == 42.0);
      expect(std::get<2>(tuple) == "fish");
   };

   "read_as_json"_test = [] {
      Thing thing{};
      glz::read_as_json(thing, "/vec3", "[7.6, 1292.1, 0.333]");
      expect(thing.vec3.x == 7.6 && thing.vec3.y == 1292.1 && thing.vec3.z == 0.333);

      glz::read_as_json(thing, "/vec3/2", "999.9");
      expect(thing.vec3.z == 999.9);
   };

   "valid"_test = [] {
      // Compile time JSON Pointer syntax validation
      static_assert(glz::valid<Thing, "/thing_ptr/a", double>());
      static_assert(glz::valid<Thing, "/thing_ptr/a", int>() == false);
      static_assert(glz::valid<Thing, "/thing_ptr/b">());
      static_assert(glz::valid<Thing, "/thing_ptr/z">() == false);

      static_assert(glz::valid<Thing, "/vec3/2", double>());
      static_assert(glz::valid<Thing, "/vec3/3", double>() == false);
      // RFC 6901 section 4 forbids leading zeros in an array index
      static_assert(glz::valid<Thing, "/vec3/02", double>() == false);
      static_assert(glz::valid<Thing, "/vector/01", V3>() == false);

      static_assert(glz::valid<Thing, "/map/f", int>());
      static_assert(glz::valid<Thing, "/vector", std::vector<V3>>());
      static_assert(glz::valid<Thing, "/vector/1", V3>());
      static_assert(glz::valid<Thing, "/vector/1/0", double>());
   };

   "id bug"_test = [] {
      std::string json = R"({
        "data": [
            {
                "id": 44
            },
            {
                "id": 88
            },
        ]
    })";

      auto maybe_id = glz::get_sv_json<"/data/1/id">(json);
      expect(maybe_id.has_value());
      expect(maybe_id.value() == "88") << maybe_id.value();
   };

   "seek_nonexistent_key_in_map"_test = [] {
      // Test for issue #2124: seek should not modify the map when key doesn't exist
      RecursiveNode root;
      bool found = glz::seek([](auto&) {}, root, "/children/does_not_exist/children/does_not_exist_as_well");

      expect(found == false) << "seek should return false for non-existent path";
      expect(root.children.empty()) << "seek should not modify the map";
   };
};

suite early_end = [] {
   using namespace ut;

   "should error"_test = [] {
      std::string_view buffer =
         R"({"thing":{"a":3.14/*Test comment 1*/,"b":"stuff"/*Test comment 2*/},"thing2array":[{"a":3.14/*Test comment 1*/,"b":"stuff"/*Test comment 2*/,"c":999.342494903,"d":1e-12,"e":203082348402.1,"f":89.089,"g":12380.00000013,)";

      glz::generic json{};
      static constexpr glz::opts options{.comments = true};
      expect(glz::read<options>(json, buffer));
   };

   "early_end comments"_test = [] {
      trace.begin("early_end");

      static constexpr glz::opts options{.comments = true};
      Thing obj{};
      glz::generic json{};
      glz::skip skip_me{};
      std::string buffer_data =
         R"({"thing":{"a":3.14/*Test comment 1*/,"b":"stuff"/*Test comment 2*/},"thing2array":[{"a":3.14/*Test comment 1*/,"b":"stuff"/*Test comment 2*/,"c":999.342494903,"d":1e-12,"e":203082348402.1,"f":89.089,"g":12380.00000013,"h":1000000.000001}],"vec3":[3.14,2.7,6.5],"list":[6,7,8,2],"deque":[9,6.7,3.1],"vector":[[9,6.7,3.1],[3.14,2.7,6.5]],"i":8,"d":2/*double is the best type*/,"b":false,"c":"W","vb":[true,false,false,true,true,true,true],"sptr":{"a":3.14/*Test comment 1*/,"b":"stuff"/*Test comment 2*/},"optional":null,"array":["as\"df\\ghjkl","pie","42","foo"],"map":{"a":4,"b":12,"f":7},"mapi":{"2":9.63,"5":3.14,"7":7.42},"thing_ptr":{"a":3.14/*Test comment 1*/,"b":"stuff"/*Test comment 2*/}})";
      std::string_view buffer = buffer_data;

      while (buffer.size() > 0) {
         buffer_data.pop_back();
         buffer = buffer_data;
         // This is mainly to check if all our end checks are in place.
         auto ec = glz::read<options>(obj, buffer);
         expect(ec);
         expect(ec.count <= buffer.size());
         ec = glz::read<options>(json, buffer);
         expect(ec);
         expect(ec.count <= buffer.size());
         ec = glz::read<options>(skip_me, buffer);
         expect(ec);
         expect(ec.count <= buffer.size());
      }
   };

   "early_end"_test = [] {
      Thing obj{};
      glz::generic json{};
      glz::skip skip_me{};
      std::string buffer_data =
         R"({"thing":{"a":3.14,"b":"stuff"},"thing2array":[{"a":3.14,"b":"stuff","c":999.342494903,"d":1e-12,"e":203082348402.1,"f":89.089,"g":12380.00000013,"h":1000000.000001}],"vec3":[3.14,2.7,6.5],"list":[6,7,8,2],"deque":[9,6.7,3.1],"vector":[[9,6.7,3.1],[3.14,2.7,6.5]],"i":8,"d":2,"b":false,"c":"W","vb":[true,false,false,true,true,true,true],"sptr":{"a":3.14,"b":"stuff"},"optional":null,"array":["as\"df\\ghjkl","pie","42","foo"],"map":{"a":4,"b":12,"f":7},"mapi":{"2":9.63,"5":3.14,"7":7.42},"thing_ptr":{"a":3.14,"b":"stuff"}})";
      std::string_view buffer = buffer_data;
      while (buffer.size() > 0) {
         buffer_data.pop_back();
         buffer = buffer_data;
         // This is mainly to check if all our end checks are in place.
         auto ec = glz::read_json(obj, buffer);
         expect(ec);
         expect(ec.count <= buffer.size());
         ec = glz::read_json(json, buffer);
         expect(ec);
         expect(ec.count <= buffer.size());
         ec = glz::read_json(skip_me, buffer);
         expect(ec);
         expect(ec.count <= buffer.size());
      }
   };

   "early_end !null terminated"_test = [] {
      static constexpr glz::opts options{.null_terminated = false};

      Thing obj{};
      glz::generic json{};
      glz::skip skip_me{};
      std::string_view buffer_data =
         R"({"thing":{"a":3.14,"b":"stuff"},"thing2array":[{"a":3.14,"b":"stuff","c":999.342494903,"d":1e-12,"e":203082348402.1,"f":89.089,"g":12380.00000013,"h":1000000.000001}],"vec3":[3.14,2.7,6.5],"list":[6,7,8,2],"deque":[9,6.7,3.1],"vector":[[9,6.7,3.1],[3.14,2.7,6.5]],"i":8,"d":2,"b":false,"c":"W","vb":[true,false,false,true,true,true,true],"sptr":{"a":3.14,"b":"stuff"},"optional":null,"array":["as\"df\\ghjkl","pie","42","foo"],"map":{"a":4,"b":12,"f":7},"mapi":{"2":9.63,"5":3.14,"7":7.42},"thing_ptr":{"a":3.14,"b":"stuff"}})";
      std::vector<char> temp{buffer_data.begin(), buffer_data.end()};
      std::string_view buffer{temp.data(), temp.data() + temp.size()};
      while (buffer.size() > 0) {
         temp.pop_back();
         buffer = {temp.data(), temp.data() + temp.size()};
         // This is mainly to check if all our end checks are in place.
         auto ec = glz::read<options>(obj, buffer);
         expect(ec);
         expect(ec.count <= buffer.size());
         ec = glz::read<options>(json, buffer);
         expect(ec);
         expect(ec.count <= buffer.size());
         ec = glz::read<options>(skip_me, buffer);
         expect(ec);
         expect(ec.count <= buffer.size());
      }
   };

   "early_end !null terminated minified"_test = [] {
      static constexpr glz::opts options{.null_terminated = false, .minified = true};

      Thing obj{};
      glz::generic json{};
      glz::skip skip_me{};
      std::string_view buffer_data =
         R"({"thing":{"a":3.14,"b":"stuff"},"thing2array":[{"a":3.14,"b":"stuff","c":999.342494903,"d":1e-12,"e":203082348402.1,"f":89.089,"g":12380.00000013,"h":1000000.000001}],"vec3":[3.14,2.7,6.5],"list":[6,7,8,2],"deque":[9,6.7,3.1],"vector":[[9,6.7,3.1],[3.14,2.7,6.5]],"i":8,"d":2,"b":false,"c":"W","vb":[true,false,false,true,true,true,true],"sptr":{"a":3.14,"b":"stuff"},"optional":null,"array":["as\"df\\ghjkl","pie","42","foo"],"map":{"a":4,"b":12,"f":7},"mapi":{"2":9.63,"5":3.14,"7":7.42},"thing_ptr":{"a":3.14,"b":"stuff"}})";
      std::vector<char> temp{buffer_data.begin(), buffer_data.end()};
      std::string_view buffer{temp.data(), temp.data() + temp.size()};

      // The complete, untruncated document must still parse successfully. skip_ws now returns
      // end_reached when it == end, and finalize_read_context clears that at depth 0, so a full
      // document is unaffected. The truncation loop below pops the last byte before its first
      // read, so it never exercises the complete document; pin that guarantee here.
      {
         Thing full_obj{};
         auto ec = glz::read<options>(full_obj, buffer);
         expect(not ec) << glz::format_error(ec, buffer);
         expect(ec.count == buffer.size());
         glz::generic full_json{};
         ec = glz::read<options>(full_json, buffer);
         expect(not ec) << glz::format_error(ec, buffer);
         expect(ec.count == buffer.size());
         glz::skip full_skip{};
         ec = glz::read<options>(full_skip, buffer);
         expect(not ec) << glz::format_error(ec, buffer);
         expect(ec.count == buffer.size());
      }

      while (buffer.size() > 0) {
         temp.pop_back();
         buffer = {temp.data(), temp.data() + temp.size()};
         // In minified mode skip_ws is a no-op, so the readers must still bound every read here.
         auto ec = glz::read<options>(obj, buffer);
         expect(ec);
         expect(ec.count <= buffer.size());
         ec = glz::read<options>(json, buffer);
         expect(ec);
         expect(ec.count <= buffer.size());
         ec = glz::read<options>(skip_me, buffer);
         expect(ec);
         expect(ec.count <= buffer.size());
      }
   };

   trace.end("early_end");
};

// Bounds hardening for value scanners that do not route through skip_ws. On a non-null-terminated
// buffer there is no trailing '\0' sentinel, so each scanner below must respect end explicitly.
// Built under ASAN in CI, these cases catch reads past an exact-size buffer.
suite non_null_terminated_scanner_bounds = [] {
   "nnt skip_number (raw_json) stays in bounds"_test = [] {
      static constexpr glz::opts options{.null_terminated = false};
      // Bare numbers that end exactly at the buffer end must parse without reading past it.
      for (const std::string_view num : {"12345", "0", "3.14", "1e-12", "2.5E+9"}) {
         std::vector<char> buf{num.begin(), num.end()};
         const std::string_view view{buf.data(), buf.data() + buf.size()};
         glz::raw_json value{};
         const auto ec = glz::read<options>(value, view);
         expect(not ec) << glz::format_error(ec, view);
         expect(value.str == num);
      }
   };

   "nnt number_of_array_elements stays in bounds"_test = [] {
      static constexpr glz::opts options{.null_terminated = false};
      // std::forward_list routes through the element pre-scan; truncated arrays must error rather
      // than read past the end.
      for (const std::string_view s : {"[1,2,3,4,5", "[1,2,", "[1", "["}) {
         std::vector<char> buf{s.begin(), s.end()};
         const std::string_view view{buf.data(), buf.data() + buf.size()};
         std::forward_list<int> value{};
         const auto ec = glz::read<options>(value, view);
         expect(ec);
         expect(ec.count <= view.size());
      }
      // A complete array still parses.
      const std::string_view complete = "[1,2,3,4,5]";
      std::vector<char> buf{complete.begin(), complete.end()};
      const std::string_view view{buf.data(), buf.data() + buf.size()};
      std::forward_list<int> value{};
      const auto ec = glz::read<options>(value, view);
      expect(not ec) << glz::format_error(ec, view);
      expect(value == (std::forward_list<int>{1, 2, 3, 4, 5}));
   };

   "nnt validated number skip stays in bounds"_test = [] {
      static constexpr glz::opts options{.null_terminated = false};
      // The JSON-pointer path validates the located number; incomplete numbers must be rejected
      // without scanning past the end, and complete numbers must still resolve.
      const auto resolves = [](std::string_view s) {
         std::vector<char> buf{s.begin(), s.end()};
         return glz::get_view_json<"/x", options>(std::string_view{buf.data(), buf.data() + buf.size()}).has_value();
      };
      expect(not resolves(R"({"x":-)"));
      expect(not resolves(R"({"x":1e)"));
      expect(not resolves(R"({"x":1.)"));
      expect(not resolves(R"({"x":1.5e)"));
      expect(not resolves(R"({"x":1.5e+)"));
      expect(resolves(R"({"x":0)"));
      expect(resolves(R"({"x":12345)"));
      expect(resolves(R"({"x":12345})"));
   };

   "nnt validated string skip stays in bounds"_test = [] {
      static constexpr glz::opts options{.null_terminated = false};
      // The validating skip path (here via a JSON pointer) must not scan past the end of an
      // unterminated string value or a string truncated mid-escape.
      const auto resolves = [](std::string_view s) {
         std::vector<char> buf{s.begin(), s.end()};
         return glz::get_view_json<"/x", options>(std::string_view{buf.data(), buf.data() + buf.size()}).has_value();
      };
      expect(not resolves(R"({"x":"abcdef)")); // no closing quote
      expect(not resolves(R"({"x":"ab\)")); // trailing backslash at the end
      expect(not resolves(R"({"x":"ab\u12)")); // truncated unicode escape
      expect(resolves(R"({"x":"abc"})")); // complete string resolves
   };

   "nnt ndjson newline scan stays in bounds"_test = [] {
      // Under null_terminated = false the record values use the end-bounded number parser and the
      // inter-record newline scan is bounded too, so records with or without a trailing newline
      // (and with '\r\n' line endings) stay inside the buffer.
      static constexpr glz::opts options{.format = glz::NDJSON, .null_terminated = false};
      const auto read_vec = [](std::string_view s) {
         std::vector<char> buf{s.begin(), s.end()};
         std::vector<int> value{};
         const auto ec = glz::read<options>(value, std::string_view{buf.data(), buf.data() + buf.size()});
         return std::pair{ec, value};
      };
      {
         auto [ec, v] = read_vec("1");
         expect(not ec);
         expect(v == std::vector<int>{1});
      }
      {
         auto [ec, v] = read_vec("1\n2\n");
         expect(not ec);
         expect(v == std::vector<int>{1, 2});
      }
      {
         auto [ec, v] = read_vec("1\n2");
         expect(not ec);
         expect(v == std::vector<int>{1, 2});
      }
      {
         auto [ec, v] = read_vec("1\r\n2\r\n");
         expect(not ec);
         expect(v == std::vector<int>{1, 2});
      }
   };

   "nnt json-pointer seek over non-matching keys stays in bounds"_test = [] {
      static constexpr glz::opts options{.null_terminated = false};
      // The seek loop skips over non-target members and then tests for the ',' separator. When the
      // document is truncated right after a skipped value the iterator sits at the end, so that test
      // must be bounded rather than reading one past the buffer.
      const auto resolves = [](std::string_view s) {
         std::vector<char> buf{s.begin(), s.end()};
         return glz::get_view_json<"/y", options>(std::string_view{buf.data(), buf.data() + buf.size()}).has_value();
      };
      expect(not resolves(R"({"x":1)")); // number value, truncated before the separator
      expect(not resolves(R"({"x":true)")); // literal value
      expect(not resolves(R"({"x":"ab")")); // string value
      expect(not resolves(R"({"x":[1,2])")); // array value
      expect(not resolves(R"({"x":{"z":1})")); // nested object value
      expect(resolves(R"({"x":1,"y":2})")); // a later key still resolves

      const auto resolves_index = [](std::string_view s) {
         std::vector<char> buf{s.begin(), s.end()};
         return glz::get_view_json<"/1", options>(std::string_view{buf.data(), buf.data() + buf.size()}).has_value();
      };
      expect(not resolves_index(R"([10)")); // truncated before the indexed element
      expect(resolves_index(R"([10,20])")); // complete array resolves
   };

   "nnt char scalar escape stays in bounds"_test = [] {
      static constexpr glz::opts options{.null_terminated = false};
      // The char reader consumes the backslash before reading the escaped char. A value truncated
      // right after the backslash leaves the iterator at the end, so that read must be bounded
      // rather than reading one past the buffer.
      const auto read_char = [](std::string_view s) {
         std::vector<char> buf{s.begin(), s.end()};
         char value{};
         return glz::read<options>(value, std::string_view{buf.data(), buf.data() + buf.size()});
      };
      expect(read_char(R"("\)")); // trailing backslash at the end
      expect(read_char(R"("a)")); // unterminated single char
      // Complete char values still parse.
      const auto value_of = [](std::string_view s) {
         std::vector<char> buf{s.begin(), s.end()};
         char value{};
         const auto ec = glz::read<options>(value, std::string_view{buf.data(), buf.data() + buf.size()});
         expect(not ec);
         return value;
      };
      expect(value_of(R"("a")") == 'a');
      expect(value_of(R"("\n")") == '\n');
      expect(value_of(R"("\\")") == '\\');
      expect(value_of(R"("")") == '\0');
   };

   "get_view_json derives bounds from a resizable buffer"_test = [] {
      // glz::read reads a std::vector<char> with bounds whatever null_terminated says, because the
      // vector keeps no terminator of its own. The JSON pointer seeks derive the same options from
      // the buffer, so with the default options a truncated document must fail without scanning
      // past the end of the vector.
      const std::vector<char> truncated{'{', '"', 'a', '"', ':'};
      expect(not glz::get_view_json<"/a">(truncated).has_value());
      expect(not glz::get_view_json("/a", truncated).has_value());
      expect(not glz::get_as_json<int, "/a">(truncated).has_value());

      // A complete document in a vector still resolves.
      const std::string_view complete = R"({"a":12,"b":3})";
      const std::vector<char> buf{complete.begin(), complete.end()};
      const auto view = glz::get_view_json<"/b">(buf);
      expect(view.has_value());
      expect(std::string_view{view->data(), view->size()} == "3");
      const auto runtime_view = glz::get_view_json("/a", buf);
      expect(runtime_view.has_value());
      expect(std::string_view{runtime_view->data(), runtime_view->size()} == "12");
      const auto value = glz::get_as_json<int, "/a">(buf);
      expect(value.has_value());
      expect(*value == 12);
   };

   "compile-time json pointer that does not resolve is an error"_test = [] {
      // An index into a scalar names nothing. The runtime seek reports it, and the compile-time
      // seek must too rather than returning an empty view with a null data().
      const std::string scalar = R"({"a":5})";
      expect(glz::get_view_json<"/a/0">(scalar).error().ec == glz::error_code::syntax_error);
      expect(glz::get_view_json("/a/0", scalar).error().ec == glz::error_code::syntax_error);
      expect(not glz::get_view_json<"/a/1">(std::string{R"({"a":"text"})"}).has_value());
      expect(not glz::get_sv_json<"/a/0">(scalar).has_value());

      // An object that ends after a ',' without the key.
      const std::string trailing = R"({"b":1,)";
      expect(glz::get_view_json<"/a">(trailing).error().ec == glz::error_code::unexpected_end);
      expect(not glz::get_view_json("/a", trailing).has_value());

      // The same document in a vector ends the seek before the next token, without reading past it.
      const std::vector<char> truncated{'{', '"', 'b', '"', ':', '1', ','};
      expect(not glz::get_view_json<"/a/0">(truncated).has_value());

      // write_at reports the error and leaves the buffer alone.
      std::string doc = R"({"a":5})";
      expect(glz::write_at<"/a/0">("1", doc).ec == glz::error_code::syntax_error);
      expect(doc == R"({"a":5})");

      // Pointers that resolve are unchanged.
      const std::string nested = R"({"a":[1,{"b":2}]})";
      const auto view = glz::get_view_json<"/a/1/b">(nested);
      expect(view.has_value());
      expect(std::string_view{view->data(), view->size()} == "2");
   };
};

suite minified_custom_object = [] {
   using namespace ut;

   "minified_custom_object"_test = [] {
      Thing obj{};
      std::string buffer = glz::write_json(obj).value_or("error");
      std::string prettified = glz::prettify_json(buffer);
      std::string minified = glz::minify_json(prettified);
      expect(!glz::read_json(obj, minified));
      expect(buffer == minified);
   };

   "minified compile time option"_test = [] {
      Thing obj{};
      std::string buffer = glz::write_json(obj).value_or("error");
      std::string prettified = glz::prettify_json(buffer);
      std::string minified = glz::minify_json(prettified);
      expect(!glz::read<glz::opts{.minified = true}>(obj, minified));
      expect(buffer == minified);
   };
};

suite prettified_custom_object = [] {
   using namespace ut;

   "prettified_custom_object"_test = [] {
      Thing obj{};
      std::string buffer = glz::write_json(obj).value_or("error");
      buffer = glz::prettify_json(buffer);
      expect(glz::read_json(obj, buffer) == glz::error_code::none);
   };
};

suite bench = [] {
   using namespace ut;
   "bench"_test = [] {
      trace.begin("bench");
      std::cout << "\nPerformance regresion test: \n";
#ifdef NDEBUG
      size_t repeat = 100000;
#else
      size_t repeat = 1000;
#endif
      Thing thing{};

      std::string buffer;
      expect(not glz::write_json(thing, buffer));

      trace.begin("write_bench", "JSON writing benchmark");
      auto tstart = std::chrono::high_resolution_clock::now();
      for (size_t i{}; i < repeat; ++i) {
         buffer.clear();
         if (glz::write_json(thing, buffer)) {
            expect(false) << "write_json failed";
            break;
         }
      }
      auto tend = std::chrono::high_resolution_clock::now();
      trace.end("write_bench");
      auto duration = std::chrono::duration_cast<std::chrono::duration<double>>(tend - tstart).count();
      auto mbytes_per_sec = repeat * buffer.size() / (duration * 1048576);
      std::cout << "write_json size: " << buffer.size() << " bytes\n";
      std::cout << "write_json: " << duration << " s, " << mbytes_per_sec << " MB/s"
                << "\n";

      trace.begin("read_bench");
      tstart = std::chrono::high_resolution_clock::now();
      for (size_t i{}; i < repeat; ++i) {
         auto ec = glz::read_json(thing, buffer);
         if (ec != glz::error_code::none) {
            expect(false) << "read_json failed: " << glz::format_error(ec, buffer);
            break;
         }
      }
      tend = std::chrono::high_resolution_clock::now();
      trace.end("read_bench", "JSON reading benchmark");
      duration = std::chrono::duration_cast<std::chrono::duration<double>>(tend - tstart).count();
      mbytes_per_sec = repeat * buffer.size() / (duration * 1048576);
      std::cout << "read_json: " << duration << " s, " << mbytes_per_sec << " MB/s"
                << "\n";

      trace.begin("json_ptr_bench");
      tstart = std::chrono::high_resolution_clock::now();
      for (size_t i{}; i < repeat; ++i) {
         std::ignore = glz::get<std::string>(thing, "/thing_ptr/b");
      }
      tend = std::chrono::high_resolution_clock::now();
      trace.end("json_ptr_bench", "JSON pointer benchmark");
      duration = std::chrono::duration_cast<std::chrono::duration<double>>(tend - tstart).count();
      std::cout << "get: " << duration << " s, " << (repeat / duration) << " gets/s"
                << "\n\n";
      trace.end("bench");
   };
};

struct v3
{
   double x{}, y{}, z{};

   auto operator<=>(const v3&) const = default;
};

struct oob
{
   v3 v{};
   int n{};
};

template <>
struct glz::meta<v3>
{
   static constexpr std::string_view name = "v3";
   static constexpr auto value = array(&v3::x, &v3::y, &v3::z);
};

static_assert(glz::is_specialization_v<std::decay_t<decltype(glz::meta<v3>::value)>, glz::detail::Array>, "");

template <>
struct glz::meta<oob>
{
   static constexpr std::string_view name = "oob";
   static constexpr auto value = object("v", &oob::v, "n", &oob::n);
};

template <typename Pair_key, typename Pair_value>
struct Read_pair_test_case
{
   Pair_key expected_key{};
   Pair_value expected_value{};
   std::string_view input_json{};
};
template <typename Pair_key, typename Pair_value>
Read_pair_test_case(Pair_key, Pair_value, std::string_view) -> Read_pair_test_case<Pair_key, Pair_value>;

suite read_tests = [] {
   using namespace ut;

   "string read"_test = [] {
      std::string s{"3958713"};
      int i{};
      expect(glz::read_json(i, s) == glz::error_code::none);
      expect(i == 3958713);

      s.clear();
      s = R"({"v":[0.1, 0.2, 0.3]})";
      oob obj{};
      expect(glz::read_json(obj, s) == glz::error_code::none);
      expect(obj.v == v3{0.1, 0.2, 0.3});
   };

   "Read floating point types"_test = [] {
      {
         std::string s = "0.96875";
         float f{};
         expect(glz::read_json(f, s) == glz::error_code::none);
         expect(f == 0.96875f);
      }
      {
         std::string s = "0.96875";
         double f{};
         expect(glz::read_json(f, s) == glz::error_code::none);
         expect(f == 0.96875);
      }
      {
         std::string str = "0.96875";
         std::vector<char> s(str.begin(), str.end());
         s.emplace_back('\0'); // null terminate buffer
         double f{};
         expect(glz::read_json(f, s) == glz::error_code::none);
         expect(f == 0.96875);
      }
   };

   "Read integral types"_test = [] {
      {
         std::string s = "true";
         bool v{};
         expect(glz::read_json(v, s) == glz::error_code::none);
         expect(v);
      }
      {
         std::string s = "1";
         short v{};
         expect(glz::read_json(v, s) == glz::error_code::none);
         expect(v == 1);
      }
      {
         std::string s = "1";
         int v{};
         expect(glz::read_json(v, s) == glz::error_code::none);
         expect(v == 1);
      }
      {
         std::string s = "1";
         long v{};
         expect(glz::read_json(v, s) == glz::error_code::none);
         expect(v == 1);
      }
      {
         std::string s = "1";
         long long v{};
         expect(glz::read_json(v, s) == glz::error_code::none);
         expect(v == 1);
      }
      {
         std::string s = "1";
         unsigned short v{};
         expect(glz::read_json(v, s) == glz::error_code::none);
         expect(v == 1);
      }
      {
         std::string s = "1";
         unsigned int v{};
         expect(glz::read_json(v, s) == glz::error_code::none);
         expect(v == 1);
      }
      {
         std::string s = "1";
         unsigned long v{};
         expect(glz::read_json(v, s) == glz::error_code::none);
         expect(v == 1);
      }
      {
         std::string s = "1";
         unsigned long long v{};
         expect(glz::read_json(v, s) == glz::error_code::none);
         expect(v == 1);
      }
   };

   "comments"_test = [] {
      {
         std::string b = "1/*a comment*/00";
         int a{};
         expect(glz::read_jsonc(a, b) == glz::error_code::none);
         expect(a == 1);
      }
      {
         std::string b = R"([100, // a comment
20])";
         std::vector<int> a{};
         expect(glz::read_jsonc(a, b) == glz::error_code::none);
         expect(a[0] == 100);
         expect(a[1] == 20);
      }
      {
         std::string json = R"({
    // Comment 1
    "array_1": [],
    // Comment 2
    "array_2": []
})";
         jsonc_comment_config cfg{};
         expect(glz::read_jsonc(cfg, json) == glz::error_code::none);
         expect(cfg.array_1.empty());
         expect(cfg.array_2.empty());
      }
   };

   "Failed character read"_test = [] {
      std::string err;
      {
         char b;
         expect(glz::read_json(b, err) != glz::error_code::none);
      }
   };

   "Read array type"_test = [] {
      std::string in = "    [ 3.25 , 1.125 , 3.0625 ]   ";
      v3 v{};
      expect(glz::read_json(v, in) == glz::error_code::none);

      expect(v.x == 3.25);
      expect(v.y == 1.125);
      expect(v.z == 3.0625);
   };

   "Read partial array type"_test = [] {
      // partial reading of fixed sized arrays
      {
         std::string in = "    [ 3.25 , 3.125 ]   ";
         [[maybe_unused]] v3 v{};
         expect(glz::read_json(v, in) == glz::error_code::none);

         expect(v.x == 3.25);
         expect(v.y == 3.125);
         expect(v.z == 0.0);
      }
   };

   "Read object type"_test = [] {
      std::string in = R"(    { "v" :  [ 3.25 , 1.125 , 3.0625 ]   , "n" : 5 } )";
      oob oob{};
      expect(glz::read_json(oob, in) == glz::error_code::none);

      expect(oob.v.x == 3.25);
      expect(oob.v.y == 1.125);
      expect(oob.v.z == 3.0625);
      expect(oob.n == 5);
   };

   "Read partial object type"_test = [] {
      std::string in = R"(    { "v" :  [ 3.25 , null , 3.0625 ]   , "n" : null } )";
      oob oob{};

      expect(glz::read_json(oob, in) != glz::error_code::none);
   };

   "Reversed object"_test = [] {
      std::string in = R"(    {  "n" : 5   ,  "v" :  [ 3.25 , 1.125 , 3.0625 ] } )";
      oob oob{};
      expect(glz::read_json(oob, in) == glz::error_code::none);

      expect(oob.v.x == 3.25);
      expect(oob.v.y == 1.125);
      expect(oob.v.z == 3.0625);
      expect(oob.n == 5);
   };

   "Read list"_test = [] {
      std::string in = "[1, 2, 3, 4]";
      std::list<int> l, lr{1, 2, 3, 4};
      expect(glz::read_json(l, in) == glz::error_code::none);

      expect(l == lr);
   };

   "Read forward list"_test = [] {
      std::string in = "[1, 2, 3, 4]";
      std::forward_list<int> l, lr{1, 2, 3, 4};
      expect(glz::read_json(l, in) == glz::error_code::none);

      expect(l == lr);
   };

   "Read deque"_test = [] {
      {
         std::string in = "[1, 2, 3, 4]";
         std::deque<int> l, lr{1, 2, 3, 4};
         expect(glz::read_json(l, in) == glz::error_code::none);

         expect(l == lr);
      }
      {
         std::string in = "[1, 2, 3, 4]";
         std::deque<int> l{8, 9}, lr{1, 2, 3, 4};
         expect(glz::read_json(l, in) == glz::error_code::none);

         expect(l == lr);
      }
   };

   "Read into returned data"_test = [] {
      const std::string s = "[1, 2, 3, 4, 5, 6]";
      const std::vector<int> v{1, 2, 3, 4, 5, 6};
      std::vector<int> vr;
      expect(glz::read_json(vr, s) == glz::error_code::none);
      expect(vr == v);
   };

   "Read array"_test = [] {
      {
         std::string in = R"(    [1, 5, 232, 75, 123, 54, 89] )";
         std::array<int, 7> v1{}, v2{99}, v3{99, 99, 99, 99, 99}, vr{1, 5, 232, 75, 123, 54, 89};
         expect(glz::read_json(v1, in) == glz::error_code::none);
         expect(glz::read_json(v2, in) == glz::error_code::none);
         expect(glz::read_json(v3, in) == glz::error_code::none);
         expect(v1 == vr);
         expect(v2 == vr);
         expect(v3 == vr);
      }
   };

   "Read vector"_test = [] {
      {
         std::string in = R"(    [1, 5, 232, 75, 123, 54, 89] )";
         std::vector<int> v, vr{1, 5, 232, 75, 123, 54, 89};
         expect(glz::read_json(v, in) == glz::error_code::none);

         expect(v == vr);
      }
      {
         std::string in = R"([true, false, true, false])";
         std::vector<bool> v, vr{true, false, true, false};
         expect(glz::read_json(v, in) == glz::error_code::none);

         expect(v == vr);
      }
      {
         std::string in = R"(    [1, 5, 232, 75, 123, 54, 89] )";
         std::vector<int> v{1, 2, 3, 4}, vr{1, 5, 232, 75, 123, 54, 89};
         expect(glz::read_json(v, in) == glz::error_code::none);

         expect(v == vr);
      }
      {
         std::string in = R"(    [1, 5, 232, 75, 123, 54, 89] )";
         std::vector<int> v{1, 2, 3, 4, 5, 6, 7, 8, 9, 10}, vr{1, 5, 232, 75, 123, 54, 89};
         expect(glz::read_json(v, in) == glz::error_code::none);

         expect(v == vr);
      }
   };

   "Read partial vector"_test = [] {
      std::string in = R"(    [1, 5, 232, 75, null, 54, 89] )";
      std::vector<int> v, vr{1, 5, 232, 75, 0, 54, 89};

      expect(glz::read_json(v, in) != glz::error_code::none);
   };

   "Read pair"_test = [] {
      auto tester = [](const auto& test_case) {
         const std::pair expected{test_case.expected_key, test_case.expected_value};
         std::remove_cv_t<decltype(expected)> parsed{};
         const auto err = glz::read_json(parsed, test_case.input_json);
         expect(err == glz::error_code::none) << glz::format_error(err, test_case.input_json);
         expect(parsed == expected) << glz::write_json(parsed).value_or("error");
      };

      std::tuple tests{
         Read_pair_test_case{1, 2, R"({"1":2})"},
         Read_pair_test_case{std::string{"key"}, 2, R"({"key":2})"},
         Read_pair_test_case{std::string{"key"}, std::string{"value"}, R"({"key":"value"})"},
         Read_pair_test_case{std::array{1, 2, 3}, std::array{4, 5, 6}, R"({"[1,2,3]":[4,5,6]})"},
      };

      glz::for_each_apply(tester, tests);
   };

   "Read map"_test = [] {
      constexpr std::string_view in = R"(   { "as" : 1, "so" : 2, "make" : 3 } )";
      {
         std::map<std::string, int> v, vr{{"as", 1}, {"so", 2}, {"make", 3}};
         expect(glz::read_json(v, in) == glz::error_code::none);
         const bool equal = (v == vr);
         expect(equal);
      }
      {
         std::map<std::string, int> v{{"as", -1}, {"make", 10000}}, vr{{"as", 1}, {"so", 2}, {"make", 3}};
         expect(glz::read_json(v, in) == glz::error_code::none);
         const bool equal = (v == vr);
         expect(equal);
      }
      {
         std::map<std::string_view, int> v, vr{{"as", 1}, {"so", 2}, {"make", 3}};
         expect(glz::read_json(v, in) == glz::error_code::none);
         const bool equal = (v == vr);
         expect(equal);
      }
      {
         std::map<std::string_view, int> v{{"as", -1}, {"make", 10000}}, vr{{"as", 1}, {"so", 2}, {"make", 3}};
         expect(glz::read_json(v, in) == glz::error_code::none);
         const bool equal = (v == vr);
         expect(equal);
      }
      {
         // allow unknown keys
         std::map<std::string_view, int> v{{"as", -1}, {"make", 10000}}, vr{{"as", 1}, {"so", 2}, {"make", 3}};
         const auto err = glz::read<glz::opts{.error_on_unknown_keys = false}>(v, in);
         expect(err == glz::error_code::none);
         const bool equal = (v == vr);
         expect(equal);
      }
   };

   "Read partial map"_test = [] {
      std::string in = R"(   { "as" : 1, "so" : null, "make" : 3 } )";
      std::map<std::string, int> v, vr{{"as", 1}, {"so", 0}, {"make", 3}};

      expect(glz::read_json(v, in) != glz::error_code::none);
   };

   "Read boolean"_test = [] {
      {
         std::string in = R"(true)";
         bool res{};
         expect(glz::read_json(res, in) == glz::error_code::none);

         expect(res == true);
      }
      {
         std::string in = R"(false)";
         bool res{true};
         expect(glz::read_json(res, in) == glz::error_code::none);

         expect(res == false);
      }
      {
         std::string in = R"(null)";
         bool res{false};

         expect(glz::read_json(res, in) != glz::error_code::none);
      }
   };

   "Read integer"_test = [] {
      {
         std::string in = R"(-1224125asdasf)";
         int res{};
         expect(glz::read_json(res, in) == glz::error_code::none);
         expect(res == -1224125);
      }
      {
         std::string in = R"(null)";
         int res{};
         expect(glz::read_json(res, in) == glz::error_code::parse_number_failure);
      }
      {
         auto in = R"(1.000000000000000000000000000000001)";
         uint64_t res{};
         expect(glz::read_json(res, in) == glz::error_code::parse_number_failure);
      }
      {
         auto in = R"(1.99999999999999999999999999)";
         uint64_t res{};
         expect(glz::read_json(res, in) == glz::error_code::parse_number_failure);
      }
      {
         auto in = R"(122.2345678910)";
         uint64_t res{};
         expect(glz::read_json(res, in) == glz::error_code::parse_number_failure);
      }
      {
         auto in = R"(100000.300e7)";
         uint64_t res{};
         expect(glz::read_json(res, in) == glz::error_code::parse_number_failure);
      }
      {
         auto in = R"(1002.34e+9)";
         uint64_t res{};
         expect(glz::read_json(res, in) == glz::error_code::parse_number_failure);
      }
      {
         std::mt19937_64 gen{std::random_device{}()};
         std::uniform_real_distribution<double> dist{-1.0e9, 1.0e9};
         std::string buffer{};
         for (size_t i = 0; i < 1000; ++i) {
            const auto f = dist(gen);
            expect(not glz::write_json(f, buffer));

            // Check if 'f' is exactly an integer
            const bool is_integer = (std::floor(f) == f);

            int64_t integer{};
            if (is_integer) {
               auto ec = glz::read_json(integer, buffer);
               expect(!ec); // Expect no error when reading as integer
               expect(integer == int64_t(f));
            }
            else {
               auto ec = glz::read_json(integer, buffer);
               expect(ec); // Expect an error when reading a non-integer as integer
            }
         }
      }
   };

   "Read double"_test = [] {
      {
         std::string in = R"(0.072265625flkka)";
         double res{};
         expect(glz::read_json(res, in) == glz::error_code::none);
         expect(res == 0.072265625);
      }
      {
         std::string in = R"(1e5das)";
         double res{};
         expect(glz::read_json(res, in) == glz::error_code::none);
         expect(res == 1e5);
      }
      {
         std::string in = R"(-0)";
         double res{};
         expect(glz::read_json(res, in) == glz::error_code::none);
         expect(res == -0.0);
      }
      {
         std::string in = R"(0e5)";
         double res{};
         expect(glz::read_json(res, in) == glz::error_code::none);
         expect(res == 0.0);
      }
      {
         std::string in = R"(0)";
         double res{};
         expect(glz::read_json(res, in) == glz::error_code::none);
         expect(res == 0.0);
      }
      {
         std::string in = R"(11)";
         double res{};
         expect(glz::read_json(res, in) == glz::error_code::none);
         expect(res == 11.0);
      }
      {
         std::string in = R"(0a)";
         double res{};
         expect(glz::read_json(res, in) == glz::error_code::none);
         expect(res == 0.0);
      }
      {
         std::string in = R"(11.0)";
         double res{};
         expect(glz::read_json(res, in) == glz::error_code::none);
         expect(res == 11.0);
      }
      {
         std::string in = R"(11e5)";
         double res{};
         expect(glz::read_json(res, in) == glz::error_code::none);
         expect(res == 11.0e5);
      }
      {
         std::string res = R"(success)";
         double d{};
         expect(glz::read_json(d, res) != glz::error_code::none);
      }
      {
         std::string res = R"(-success)";
         double d{};
         expect(glz::read_json(d, res) != glz::error_code::none);
      }
      {
         std::string res = R"(1.a)";
         double d{};
         expect(glz::read_json(d, res) != glz::error_code::none);
      }
      {
         std::string res = R"()";
         double d{};
         expect(glz::read_json(d, res) != glz::error_code::none);
      }
      {
         std::string res = R"(-)";
         double d{};
         expect(glz::read_json(d, res) != glz::error_code::none);
      }
      {
         std::string res = R"(1.)";
         double d{};
         expect(glz::read_json(d, res) != glz::error_code::none);
      }
      {
         // An exponent marker needs at least one digit after it
         std::string res = R"(1.0e)";
         double d{};
         expect(glz::read_json(d, res) == glz::error_code::parse_number_failure);
      }
      {
         std::string res = R"(1.0e-)";
         double d{};
         expect(glz::read_json(d, res) == glz::error_code::parse_number_failure);
      }
   };

   "random doubles"_test = [] {
      std::mt19937_64 g{std::random_device{}()};
      std::uniform_real_distribution<double> dist{};

      std::string buffer{};
      for (size_t i = 0; i < 1000; ++i) {
         double x = dist(g);
         expect(not glz::write_json(x, buffer));
         expect(not glz::read_json(x, buffer));
      }
   };

   "Read string"_test = [] {
      std::string in_nothrow = R"("asljl{}121231212441[]123::,,;,;,,::,Q~123\\a13dqwdwqwq")";
      std::string res{};

      expect(glz::read_json(res, in_nothrow) == glz::error_code::none);
      expect(res == "asljl{}121231212441[]123::,,;,;,,::,Q~123\\a13dqwdwqwq");

      std::string in_throw = R"("asljl{}121231212441[]123::,,;,;,,::,Q~123\a13dqwdwqwq")";
      res.clear();

      expect(glz::read_json(res, in_throw) != glz::error_code::none);
   };

   "Nested array"_test = [] {
      std::vector<v3> v;
      std::string buf = R"([[1.000000,0.000000,3.000000],[2.000000,0.000000,0.000000]])";

      expect(glz::read_json(v, buf) == glz::error_code::none);
      expect(v[0].x == 1.0);
      expect(v[0].z == 3.0);
      expect(v[1].x == 2.0);
   };

   "Nested map"_test = [] {
      std::map<std::string, v3> m;
      std::string buf = R"({"1":[4.000000,0.000000,0.000000],"2":[5.000000,0.000000,0.000000]})";

      expect(glz::read_json(m, buf) == glz::error_code::none);
      expect(m["1"].x == 4.0);
      expect(m["2"].x == 5.0);
   };

   "Nested map 2"_test = [] {
      std::map<std::string, std::vector<double>> m;
      std::string buf = R"({"1":[4.000000,0.000000,0.000000],"2":[5.000000,0.000000,0.000000,4.000000]})";

      expect(glz::read_json(m, buf) == glz::error_code::none);
      expect(m["1"][0] == 4.0);
      expect(m["2"][0] == 5.0);
      expect(m["2"][3] == 4.0);
   };

   "Integer keyed map"_test = [] {
      std::map<int, std::vector<double>> m;
      std::string buf = R"({"1":[4.000000,0.000000,0.000000],"2":[5.000000,0.000000,0.000000,4.000000]})";

      expect(glz::read_json(m, buf) == glz::error_code::none);
      expect(m[1][0] == 4.0);
      expect(m[2][0] == 5.0);
      expect(m[2][3] == 4.0);
   };
};

using Geodetic = v3;

struct ThreeODetic
{
   Geodetic g1{};
   int x1;
};

struct NineODetic
{
   ThreeODetic t1{};
   Geodetic g1;
};

struct Named
{
   std::string name;
   NineODetic value;
};

template <>
struct glz::meta<ThreeODetic>
{
   static constexpr std::string_view name = "ThreeODetic";
   using t = ThreeODetic;
   static constexpr auto value = array("geo", &t::g1, "int", &t::x1);
};

template <>
struct glz::meta<NineODetic>
{
   static constexpr std::string_view name = "NineODetic";
   using n = NineODetic;
   static constexpr auto value = array(&n::t1, &n::g1);
};

template <>
struct glz::meta<Named>
{
   static constexpr std::string_view name = "Named";
   using n = Named;
   static constexpr auto value = glz::object("name", &n::name, "value", &n::value);
};

struct EmptyArray
{};

template <>
struct glz::meta<EmptyArray>
{
   static constexpr std::string_view name = "EmptyArray";
   static constexpr auto value = array();
};

struct EmptyObject
{};

//* Empty object not allowed
template <>
struct glz::meta<EmptyObject>
{
   static constexpr std::string_view name = "EmptyObject";
   static constexpr auto value = object();
};

struct json_module_id
{
   uint64_t value{};

   auto operator<=>(const json_module_id&) const = default;
};

struct json_cast_module_id
{
   uint64_t value{};

   auto operator<=>(const json_cast_module_id&) const = default;
};

template <>
struct glz::meta<json_module_id>
{
   static constexpr auto value = &json_module_id::value;
};

template <>
struct glz::meta<json_cast_module_id>
{
   static constexpr auto value = glz::cast<&json_cast_module_id::value, uint64_t>;
};

template <>
struct std::hash<json_module_id>
{
   size_t operator()(const json_module_id& id) const noexcept { return std::hash<uint64_t>{}(id.value); }
};

template <>
struct std::hash<json_cast_module_id>
{
   size_t operator()(const json_cast_module_id& id) const noexcept { return std::hash<uint64_t>{}(id.value); }
};

suite strong_id_json_tests = [] {
   "map json_module_id"_test = [] {
      const std::map<json_module_id, std::string> src{{json_module_id{42}, "life"}, {json_module_id{9001}, "power"}};

      auto encoded = glz::write_json(src);
      expect(encoded.has_value());
      expect(*encoded == R"({"42":"life","9001":"power"})");

      std::map<json_module_id, std::string> dst{};
      expect(!glz::read_json(dst, *encoded));
      expect(dst == src);
   };

   "unordered_map json_module_id"_test = [] {
      const std::unordered_map<json_module_id, int> src{
         {json_module_id{1}, 7}, {json_module_id{2}, 11}, {json_module_id{99}, -4}};

      auto encoded = glz::write_json(src);
      expect(encoded.has_value());

      std::unordered_map<json_module_id, int> dst{};
      expect(!glz::read_json(dst, *encoded));
      expect(dst == src);
   };

   "map json_cast_module_id"_test = [] {
      const std::map<json_cast_module_id, int> src{{json_cast_module_id{3}, 9}, {json_cast_module_id{5}, 25}};

      auto encoded = glz::write_json(src);
      expect(encoded.has_value());
      expect(*encoded == R"({"3":9,"5":25})");

      std::map<json_cast_module_id, int> dst{};
      expect(!glz::read_json(dst, *encoded));
      expect(dst == src);
   };
};

template <typename Pair_key, typename Pair_value>
struct Write_pair_test_case
{
   Pair_key key;
   Pair_value value;
   std::string_view expected_json;
};
template <typename Pair_key, typename Pair_value>
Write_pair_test_case(Pair_key, Pair_value, std::string_view) -> Write_pair_test_case<Pair_key, Pair_value>;

suite write_tests = [] {
   using namespace ut;

   "Write floating point types"_test = [] {
      {
         std::string s;
         float f{0.96875f};
         expect(not glz::write_json(f, s));
         expect(s == "0.96875") << s;
      }
      {
         std::string s;
         double f{0.96875};
         expect(not glz::write_json(f, s));
         expect(s == "0.96875") << s;
      }
   };

   "Write integral types"_test = [] {
      {
         std::string s;
         bool v{1};
         expect(not glz::write_json(v, s));
         expect(s == "true");
      }
      //* Two test below fail, unless changed to the following:
      {
         std::string s;
         char v{'a'};
         expect(not glz::write_json(v, s));
         // Is this what we want instead?
         expect(s == R"("a")"); // std::to_string(static_cast<int>('a')));
      }
      {
         std::string s;
         short v{1};
         expect(not glz::write_json(v, s));
         expect(s == "1");
      }
      {
         std::string s;
         int v{1};
         expect(not glz::write_json(v, s));
         expect(s == "1");
      }
      {
         std::string s;
         long v{1};
         expect(not glz::write_json(v, s));
         expect(s == "1");
      }
      {
         std::string s;
         long long v{-193582804324766};
         expect(not glz::write_json(v, s));
         expect(s == "-193582804324766");
      }
      {
         std::string s;
         unsigned short v{1};
         expect(not glz::write_json(v, s));
         expect(s == "1");
      }
      {
         std::string s;
         unsigned int v{1};
         expect(not glz::write_json(v, s));
         expect(s == "1");
      }
      {
         std::string s;
         unsigned long v{1};
         expect(not glz::write_json(v, s));
         expect(s == "1");
      }
      {
         std::string s;
         unsigned long long v{193582804324766};
         expect(not glz::write_json(v, s));
         expect(s == "193582804324766");
      }
   };

   "Write variant"_test = [] {
      std::variant<int, double, Geodetic> var;

      var = 1;
      std::string ibuf{};
      expect(not glz::write_json(var, ibuf));
      expect(ibuf == R"(1)");

      var = 2.2;
      std::string dbuf{};
      expect(not glz::write_json(var, dbuf));
      expect(dbuf == R"(2.2)");

      var = Geodetic{1.0, 2.0, 5.0};
      std::string gbuf{};
      expect(not glz::write_json(var, gbuf));
      expect(gbuf == R"([1,2,5])") << gbuf;
   };

   "Write empty array structure"_test = [] {
      EmptyArray e;
      std::string buf;
      expect(not glz::write_json(e, buf));
      expect(buf == R"([])");
   };

   "Read empty array structure"_test = [] {
      EmptyArray e;
      expect(glz::read_json(e, "[]") == glz::error_code::none);
      expect(glz::read_json(e, " [   ] ") == glz::error_code::none);
      expect(glz::read_json(e, "[1,2,3]") == glz::error_code::expected_bracket);
   };

   //* Empty object not allowed
   "Write empty object structure"_test = [] {
      EmptyObject e;
      std::string buf;
      expect(not glz::write_json(e, buf));
      expect(buf == R"({})");
   };

   "Read empty object structure"_test = [] {
      EmptyObject e;
      static_assert(glz::glaze_object_t<EmptyObject>);
      expect(glz::read_json(e, "{}") == glz::error_code::none);
      expect(glz::read_json(e, " {    } ") == glz::error_code::none);
      expect(glz::read_json(e, "{ \"reject\": 44 }") == glz::error_code::unknown_key);
      expect(glz::read<glz::opts{.error_on_unknown_keys = false}>(e, "{ \"skipped\": 44 }") == glz::error_code::none);
   };

   "Write c-string"_test = [] {
      const char* const c = "aasdf";
      std::string buf;
      expect(not glz::write_json(c, buf));
      expect(buf == R"("aasdf")");
   };

   "Write constant double"_test = [] {
      const double d = 6.125;
      std::string buf;
      expect(not glz::write_json(d, buf));
      expect(buf == R"(6.125)");
   };

   "Write constant bool"_test = [] {
      const bool b = true;
      std::string buf;
      expect(not glz::write_json(b, buf));
      expect(buf == R"(true)");
   };

   "Write constant int"_test = [] {
      const int i = 505;
      std::string buf;
      expect(not glz::write_json(i, buf));
      expect(buf == R"(505)");
   };

   "Write vector"_test = [] {
      {
         std::vector<double> v{1.1, 2.2, 3.3, 4.4};
         std::string s;
         expect(not glz::write_json(v, s));

         expect(s == "[1.1,2.2,3.3,4.4]");
      }
      {
         std::vector<bool> v{true, false, true, false};
         std::string s;
         expect(not glz::write_json(v, s));

         expect(s == "[true,false,true,false]");
      }
   };

   "Write list"_test = [] {
      std::string in, inr = "[1,2,3,4]";
      std::list<int> l{1, 2, 3, 4};
      expect(not glz::write_json(l, in));

      expect(in == inr);
   };

   "Write forward list"_test = [] {
      std::string in, inr = "[1,2,3,4]";
      std::forward_list<int> l{1, 2, 3, 4};
      expect(not glz::write_json(l, in));

      expect(in == inr);
   };

   "Write deque"_test = [] {
      std::string in, inr = "[1,2,3,4]";
      std::deque<int> l{1, 2, 3, 4};
      expect(not glz::write_json(l, in));

      expect(in == inr);
   };

   "Write array"_test = [] {
      std::string s;
      std::array<double, 4> v{1.1, 2.2, 3.3, 4.4};
      expect(not glz::write_json(v, s));
      expect(s == "[1.1,2.2,3.3,4.4]");
   };

   "Write array-like input range"_test = [] {
#ifdef __cpp_lib_ranges
      "sized range"_test = [] { expect(glz::write_json(std::views::iota(0, 3)) == glz::sv{R"([0,1,2])"}); };

      "unsized range"_test = [] {
         auto unsized_range = std::views::iota(0, 5) //
                              | std::views::filter([](const auto i) { return i % 2 == 0; });
         static_assert(!std::ranges::sized_range<decltype(unsized_range)>);
         expect(glz::write_json(unsized_range) == glz::sv{"[0,2,4]"});
      };

      "uncommon range"_test = [] {
         auto uncommon_range = std::views::iota(0) //
                               | std::views::take(5) //
                               | std::views::filter([](const auto i) { return i % 2 == 0; });
         static_assert(!std::ranges::common_range<decltype(uncommon_range)>);
         expect(glz::write_json(uncommon_range) == glz::sv{"[0,2,4]"});
      };
#endif

      "initializer list"_test = [] {
         auto init_list = {0, 1, 2};
         expect(glz::write_json(init_list) == glz::sv{R"([0,1,2])"});
      };
   };

   "Write map"_test = [] {
      std::string s;
      const std::map<std::string, double> m{{"a", 2.2}, {"b", 11.111}, {"c", 211.2}};
      expect(not glz::write_json(m, s));
      expect(s == R"({"a":2.2,"b":11.111,"c":211.2})");

      const std::map<std::string, std::optional<double>> nullable{
         {"a", std::nullopt}, {"b", 13.4}, {"c", std::nullopt}, {"d", 211.2}, {"e", std::nullopt}};
      expect(not glz::write_json(nullable, s));
      expect(s == glz::sv{R"({"b":13.4,"d":211.2})"});
   };

   "Write pair"_test = [] {
      auto tester = [](const auto& test_case) {
         const std::pair value{test_case.key, test_case.value};
         expect(glz::write_json(value) == test_case.expected_json);
      };

      std::tuple tests{
         Write_pair_test_case{"key", "value", R"({"key":"value"})"},
         Write_pair_test_case{0, "value", R"({"0":"value"})"},
         Write_pair_test_case{0.78, std::array{1, 2, 3}, R"({"0.78":[1,2,3]})"},
         Write_pair_test_case{"k", glz::obj{"in1", 1, "in2", "v"}, R"({"k":{"in1":1,"in2":"v"}})"},
         Write_pair_test_case{std::array{1, 2}, 99, R"({"[1,2]":99})"},
         Write_pair_test_case{std::array{"one", "two"}, 99, R"({"[\"one\",\"two\"]":99})"},
         Write_pair_test_case{"knot", std::nullopt, "{}"}, // nullopt_t, not std::optional
         Write_pair_test_case{"kmaybe", std::optional<int>{}, "{}"},
      };

      glz::for_each_apply(tester, tests);
   };

#ifdef __cpp_lib_ranges
   "Write map-like input range"_test = [] {
      "input range of pairs"_test = [] {
         auto num_view =
            std::views::iota(-2, 3) | std::views::transform([](const auto i) { return std::pair(i, i * i); });
         expect(glz::write_json(num_view) == glz::sv{R"({"-2":4,"-1":1,"0":0,"1":1,"2":4})"});

         auto str_view = std::views::iota(-2, 3) |
                         std::views::transform([](const auto i) { return std::pair(i, std::to_string(i * i)); });
         expect(glz::write_json(str_view) == glz::sv{R"({"-2":"4","-1":"1","0":"0","1":"1","2":"4"})"});
      };

      "unsized range of pairs"_test = [] {
         auto base_rng = std::views::iota(-2, 3) | std::views::filter([](const auto i) { return i < 0; });

         auto num_view = base_rng | std::views::transform([](const auto i) { return std::pair(i, i * i); });
         static_assert(!std::ranges::sized_range<decltype(num_view)>);
         expect(glz::write_json(num_view) == glz::sv{R"({"-2":4,"-1":1})"});

         auto str_view =
            base_rng | std::views::transform([](const auto i) { return std::pair(i, std::to_string(i * i)); });
         static_assert(!std::ranges::sized_range<decltype(str_view)>);
         expect(glz::write_json(str_view) == glz::sv{R"({"-2":"4","-1":"1"})"});
      };

      "initializer list w/ ranges"_test = [] {
         auto remap_user_port = [](const auto port) { return port + 1024; };
         auto user_ports = {std::pair("tcp", std::views::iota(80, 83) | std::views::transform(remap_user_port)),
                            std::pair("udp", std::views::iota(21, 25) | std::views::transform(remap_user_port))};
         expect(glz::write_json(user_ports) == glz::sv{R"({"tcp":[1104,1105,1106],"udp":[1045,1046,1047,1048]})"});
      };

      "single pair view"_test = [] {
         const auto single_pair = std::ranges::single_view{std::pair{false, true}};
         expect(glz::write_json(single_pair) == glz::sv{R"({"false":true})"});
      };
   };
#endif

   "Write integer map"_test = [] {
      std::map<int, double> m{{3, 2.2}, {5, 211.2}, {7, 11.111}};
      std::string s;
      expect(not glz::write_json(m, s));

      expect(s == R"({"3":2.2,"5":211.2,"7":11.111})");
   };

   "Write object"_test = [] {
      ThreeODetic t{};

      std::string s;
      s.reserve(1000);
      expect(not glz::write_json(t, s));
      expect(s == R"(["geo",[0,0,0],"int",0])") << s;

      Named n{"Hello, world!", {{{21, 15, 13}, 0}, {0}}};
      expect(not glz::write_json(n, s));

      expect(s == R"({"name":"Hello, world!","value":[["geo",[21,15,13],"int",0],[0,0,0]]})") << s;
   };

   "Write boolean"_test = [] {
      {
         bool b = true;
         std::string s;
         expect(not glz::write_json(b, s));

         expect(s == R"(true)");
      }
      {
         bool b = false;
         std::string s;
         expect(not glz::write_json(b, s));

         expect(s == R"(false)");
      }
   };

   "Hello World"_test = [] {
      std::unordered_map<std::string, std::string> m;
      m["Hello"] = "World";
      std::string buf;
      expect(not glz::write_json(m, buf));

      expect(buf == R"({"Hello":"World"})");
   };

   "Number"_test = [] {
      std::unordered_map<std::string, double> x;
      x["number"] = 5.55;

      std::string jx;
      expect(not glz::write_json(x, jx));

      expect(jx == R"({"number":5.55})");
   };

   "Nested array"_test = [] {
      std::vector<Geodetic> v(2);
      std::string buf;

      expect(not glz::write_json(v, buf));
      expect(buf == R"([[0,0,0],[0,0,0]])");
   };

   "Nested map"_test = [] {
      std::map<std::string, Geodetic> m;
      m["1"];
      m["2"];
      std::string buf;

      expect(not glz::write_json(m, buf));
      expect(buf == R"({"1":[0,0,0],"2":[0,0,0]})");
   };

   "Nested map 2"_test = [] {
      std::map<std::string, std::vector<double>> m;
      m["1"] = {4.0, 0.0, 0.0};
      m["2"] = {5.0, 0.0, 0.0, 4.0};
      std::string buf;

      expect(not glz::write_json(m, buf));
      expect(buf == R"({"1":[4,0,0],"2":[5,0,0,4]})");
   };
};

struct error_comma_obj
{
   struct error_comma_data
   {
      std::string instId;
   };

   std::string code;
   std::string msg;
   std::vector<error_comma_data> data;
};

suite error_outputs = [] {
   "invalid character"_test = [] {
      std::string s = R"({"Hello":"World"x, "color": "red"})";
      std::map<std::string, std::string> m;
      auto pe = glz::read_json(m, s);
      expect(pe != glz::error_code::none);
      auto err = glz::format_error(pe, s);
      expect(err == "1:17: expected_comma\n   {\"Hello\":\"World\"x, \"color\": \"red\"}\n                   ^") << err;
   };

   "invalid character with tabs in json"_test = [] {
      std::string s = R"({"Hello":	"World"x, "color": 	"red"})";
      std::map<std::string, std::string> m;
      auto pe = glz::read_json(m, s);
      expect(pe != glz::error_code::none);
      auto err = glz::format_error(pe, s);
      expect(err == "1:18: expected_comma\n   {\"Hello\": \"World\"x, \"color\":  \"red\"}\n                    ^")
         << err;
   };

   "extra comma"_test = [] {
      std::string s = R"({
      "code": "0",
      "msg": "",
      "data": [ {
          "instId": "USDT"
        },
        {
          "instId": "BTC"
        },
     ]
  })";
      auto ex = glz::read_json<error_comma_obj>(s);
      expect(!ex.has_value());
      auto err = glz::format_error(ex.error(), s);
      expect(err == "10:6: expected_brace\n        ]\n        ^") << err;
   };

   "error at the end of the input"_test = [] {
      // A truncated document fails at the end of the buffer, where there is no character to
      // point at. The message should still show the line where the input stops.
      std::string s = R"({"Hello":"World")";
      std::map<std::string, std::string> m;
      auto pe = glz::read_json(m, s);
      expect(pe.count == s.size());
      auto err = glz::format_error(pe, s);
      // The error code depends on GLZ_NULL_TERMINATED, so only the location is checked.
      expect(err.starts_with("1:17: ")) << err;
      expect(err.ends_with("\n   {\"Hello\":\"World\"\n                   ^")) << err;
   };

   "error at the end of the input with trailing whitespace"_test = [] {
      std::string s = "{\n  \"a\": [1, 2],\n  \"b\": [3, 4\n\n";
      std::map<std::string, std::vector<int>> m;
      auto pe = glz::read_json(m, s);
      expect(pe.count == s.size());
      auto err = glz::format_error(pe, s);
      // The caret goes after the last character of the last line with content. The error code
      // depends on GLZ_NULL_TERMINATED, so only the location is checked.
      expect(err.starts_with("3:13: ")) << err;
      expect(err.ends_with("\n     \"b\": [3, 4\n               ^")) << err;
   };

   "error at a newline"_test = [] {
      // The context is only the line with the error, not the line after it.
      std::string s = "{\"a\": 1\n\"b\": 2}";
      auto err = glz::format_error(glz::error_ctx{7, glz::error_code::expected_comma}, s);
      expect(err == "1:8: expected_comma\n   {\"a\": 1\n          ^") << err;
   };

   "error at the end of an input that is only whitespace"_test = [] {
      std::string s = " \n\t\n";
      auto err = glz::format_error(glz::error_ctx{s.size(), glz::error_code::unexpected_end}, s);
      expect(err == "index 4: unexpected_end") << err;
   };

   "error at the end of a CRLF line"_test = [] {
      // The carriage return of a CRLF line ending is shown as a space.
      std::string s = "{\r\n  \"b\": [3, 4\r\n";
      std::map<std::string, std::vector<int>> m;
      auto pe = glz::read_json(m, s);
      expect(pe.count == s.size());
      auto err = glz::format_error(pe, s);
      // The error code depends on GLZ_NULL_TERMINATED, so only the location is checked.
      expect(err.starts_with("2:13: ")) << err;
      expect(err.ends_with("\n     \"b\": [3, 4 \n               ^")) << err;
   };

   "error with CR line endings"_test = [] {
      // Lone carriage returns do not end a line, and are shown as spaces so they cannot move the
      // terminal's cursor.
      std::string s = "a\rbb\rccc\r";
      auto err = glz::format_error(glz::error_ctx{s.size(), glz::error_code::unexpected_end}, s);
      expect(err == "1:9: unexpected_end\n   a bb ccc \n           ^") << err;
   };

   "error on an empty line"_test = [] {
      // An empty line has an empty context, but the error still has a line and column.
      std::string s = "a\n\nb";
      auto err = glz::format_error(glz::error_ctx{2, glz::error_code::syntax_error}, s);
      expect(err == "2:1: syntax_error\n   \n   ^") << err;
      s = "\nabc";
      err = glz::format_error(glz::error_ctx{0, glz::error_code::syntax_error}, s);
      expect(err == "1:1: syntax_error\n   \n   ^") << err;
   };

   "control character at the error is shown as a space"_test = [] {
      // A raw control character in a string is the error itself, so the line keeps its context.
      std::string s = "{\"a\":\"x\x01y\"}";
      std::map<std::string, std::string> m;
      auto pe = glz::read_json(m, s);
      expect(pe.count == 7);
      auto err = glz::format_error(pe, s);
      expect(err.starts_with("1:8: ")) << err;
      expect(err.ends_with("\n   {\"a\":\"x y\"}\n          ^")) << err;
   };

   "error in a binary buffer reports only the index"_test = [] {
      // Binary input held in a std::string has no lines to show, and printing it would write raw
      // bytes to the terminal.
      const std::string s{
         "\x03\x08\x04"
         "a\x01\x00\x00",
         7};
      auto err = glz::format_error(glz::error_ctx{s.size(), glz::error_code::unexpected_end}, s);
      expect(err == "index 7: unexpected_end") << err;
      err = glz::format_error(glz::error_ctx{3, glz::error_code::syntax_error}, s);
      expect(err == "index 3: syntax_error") << err;
   };
};

suite json_pointer_validation_tests = [] {
   "pointers without a leading slash are rejected"_test = [] {
      std::string doc = R"({"0":42,"action":[1]})";
      expect(glz::get_view_json("0", doc).error().ec == glz::error_code::invalid_json_pointer);
      expect(glz::get_view_json("action", doc).error().ec == glz::error_code::invalid_json_pointer);

      std::string number = "42";
      expect(glz::write_at("0", "99", number).ec == glz::error_code::invalid_json_pointer);
      expect(number == "42");
   };

   "bad escapes are rejected"_test = [] {
      std::string doc = R"({"a":1,"a~2b":2,"b":3})";
      expect(glz::get_view_json("/a~2b", doc).error().ec == glz::error_code::invalid_json_pointer);
      expect(glz::get_view_json("/b~", doc).error().ec == glz::error_code::invalid_json_pointer);

      std::string out = doc;
      expect(glz::write_at("/a~2b", "0", out).ec == glz::error_code::invalid_json_pointer);
      expect(out == doc);

      // The valid escapes still resolve.
      expect(glz::get_view_json("/a~1b", std::string{R"({"a/b":7})"}).has_value());
      expect(glz::get_view_json("/a~0b", std::string{R"({"a~b":8})"}).has_value());
   };
};

suite json_reader_strictness_tests = [] {
   "skip_value rejects a leading delimiter"_test = [] {
      struct lax_struct
      {
         int a{};
         int b{};
      };
      constexpr auto lax = glz::opts{.error_on_unknown_keys = false};
      constexpr auto lax_comments = glz::opts{.comments = true, .error_on_unknown_keys = false};

      for (const char* doc : {R"({"a":1,"z":})", R"({"a":1,"z":,"b":2})"}) {
         lax_struct value{};
         expect(glz::read<lax>(value, std::string(doc)).ec == glz::error_code::syntax_error) << doc;
         expect(glz::read<lax_comments>(value, std::string(doc)).ec == glz::error_code::syntax_error) << doc;
      }

      std::vector<glz::skip> skips{};
      expect(glz::read_json(skips, std::string("[,]")).ec == glz::error_code::syntax_error);
      expect(glz::read<lax_comments>(skips, std::string("[,]")).ec == glz::error_code::syntax_error);

      // A real value after an unknown key still skips cleanly.
      lax_struct control{};
      expect(not glz::read<lax>(control, std::string(R"({"a":1,"z":7})")));
      expect(not glz::read<lax_comments>(control, std::string(R"({"a":1,"z":/*note*/7})")));
   };

   "truncated input reports unexpected_end"_test = [] {
      constexpr auto terminated = glz::opts{};
      constexpr auto bounded = glz::opts{.null_terminated = false};

      for (const char* doc : {"[", "[1", "[1,", "[1,2", "[1,2,", "[1,2,3"}) {
         std::vector<int> terminated_value{};
         expect(glz::read<terminated>(terminated_value, std::string(doc)).ec == glz::error_code::unexpected_end) << doc;
         std::vector<int> bounded_value{};
         expect(glz::read<bounded>(bounded_value, std::string(doc)).ec == glz::error_code::unexpected_end) << doc;
      }

      struct two_members
      {
         int a{};
         int b{};
      };
      for (const char* doc : {R"({"a":1)", R"({"a":1,"b":2)", R"({"a":1,)"}) {
         two_members value{};
         expect(glz::read<terminated>(value, std::string(doc)).ec == glz::error_code::unexpected_end) << doc;
      }
   };

   "truncated fixed-size values report unexpected_end"_test = [] {
      const auto rejects = [](const auto& initial, const char* doc, const glz::error_code expected) {
         constexpr auto terminated = glz::opts{};
         constexpr auto bounded = glz::opts{.null_terminated = false};
         auto terminated_value = initial;
         expect(glz::read<terminated>(terminated_value, std::string(doc)).ec == expected) << doc;
         auto bounded_value = initial;
         expect(glz::read<bounded>(bounded_value, std::string(doc)).ec == expected) << doc;
      };

      for (const char* doc : {"[1", "[1,2"}) {
         rejects(std::array<int, 2>{}, doc, glz::error_code::unexpected_end);
         rejects(std::tuple<int, int>{}, doc, glz::error_code::unexpected_end);
         rejects(std::complex<double>{}, doc, glz::error_code::unexpected_end);
         rejects(std::vector<int>{7, 8, 9}, doc, glz::error_code::unexpected_end);
      }
      rejects(std::pair<std::string, int>{}, R"({"a":1)", glz::error_code::unexpected_end);

      // A wrong character is still reported as such
      rejects(std::array<int, 2>{}, "[1 2]", glz::error_code::expected_bracket);
      rejects(std::tuple<int, int>{}, "[1,2}", glz::error_code::expected_bracket);
      rejects(std::pair<std::string, int>{}, R"({"a":1])", glz::error_code::expected_brace);
   };

   "array<char, N> accepts exactly N characters"_test = [] {
      std::array<char, 8> source{'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'};
      std::string json{};
      expect(not glz::write_json(source, json));
      expect(json == R"("abcdefgh")") << json;

      std::array<char, 8> destination{};
      expect(not glz::read_json(destination, json));
      expect(destination == source);

      expect(glz::read_json(destination, std::string{R"("abcdefghi")"}).ec == glz::error_code::unexpected_end);

      // A shorter string zero-fills the rest, as the binary formats do
      expect(not glz::read_json(destination, std::string{R"("xy")"}));
      expect(destination == std::array<char, 8>{'x', 'y'});
   };
};

int main()
{
   trace.end("json_test");
   const auto ec = glz::write_file_json(trace, "json_test.trace.json", std::string{});
   if (ec) {
      std::cerr << "trace output failed\n";
   }

   return 0;
}
