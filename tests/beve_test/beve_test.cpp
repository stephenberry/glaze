// Glaze Library
// For the license information refer to glaze.hpp

#include "beve_test_common.hpp"

inline glz::trace trace{};

struct CastModuleID
{
   uint64_t value{};

   auto operator<=>(const CastModuleID&) const = default;
};

template <>
struct glz::meta<CastModuleID>
{
   static constexpr auto value = glz::cast<&CastModuleID::value, uint64_t>;
};

// Keys whose glz::meta value is another meta-wrapped type: the key resolves through every wrapper
// level (including a glz::cast at the innermost level) to its integer.
struct NestedModuleID
{
   ModuleID inner{};

   auto operator<=>(const NestedModuleID&) const = default;
};

template <>
struct glz::meta<NestedModuleID>
{
   static constexpr auto value = &NestedModuleID::inner;
};

template <>
struct std::hash<NestedModuleID>
{
   size_t operator()(const NestedModuleID& id) const noexcept { return std::hash<ModuleID>{}(id.inner); }
};

struct NestedCastModuleID
{
   CastModuleID inner{};

   auto operator<=>(const NestedCastModuleID&) const = default;
};

template <>
struct glz::meta<NestedCastModuleID>
{
   static constexpr auto value = &NestedCastModuleID::inner;
};

struct SignedID
{
   int32_t value{};

   auto operator<=>(const SignedID&) const = default;
};

template <>
struct glz::meta<SignedID>
{
   static constexpr auto value = &SignedID::value;
};

struct NestedSignedID
{
   SignedID inner{};

   auto operator<=>(const NestedSignedID&) const = default;
};

template <>
struct glz::meta<NestedSignedID>
{
   static constexpr auto value = &NestedSignedID::inner;
};

static_assert(glz::beve_key_traits<NestedModuleID>::header == glz::beve_key_traits<uint64_t>::header);
static_assert(glz::beve_key_traits<NestedCastModuleID>::header == glz::beve_key_traits<uint64_t>::header);
static_assert(glz::beve_key_traits<NestedSignedID>::header == glz::beve_key_traits<int32_t>::header);

template <>
struct std::hash<CastModuleID>
{
   size_t operator()(const CastModuleID& id) const noexcept { return std::hash<uint64_t>{}(id.value); }
};

template <>
struct std::hash<NestedCastModuleID>
{
   size_t operator()(const NestedCastModuleID& id) const noexcept { return std::hash<CastModuleID>{}(id.inner); }
};

namespace
{
   template <class ID>
   constexpr ID make_id(const uint64_t value)
   {
      return ID{value};
   }

   template <class ID>
   void verify_map_roundtrip()
   {
      const std::map<ID, std::string> src{{make_id<ID>(42), "life"}, {make_id<ID>(9001), "power"}};

      std::string buffer{};
      expect(not glz::write_beve(src, buffer));

      expect(static_cast<uint8_t>(buffer[0]) == glz::beve_key_traits<ID>::header);

      std::map<ID, std::string> dst{};
      expect(!glz::read_beve(dst, buffer));
      expect(dst == src);

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"({"42":"life","9001":"power"})") << json;
   }

   template <class ID>
   void verify_unordered_map_roundtrip()
   {
      const std::unordered_map<ID, int> src{
         {make_id<ID>(1), 7},
         {make_id<ID>(2), 11},
         {make_id<ID>(99), -4},
      };

      std::string buffer{};
      expect(not glz::write_beve(src, buffer));

      std::unordered_map<ID, int> dst{};
      expect(!glz::read_beve(dst, buffer));
      expect(dst == src);

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));

      std::map<std::string, int> decoded{};
      expect(!glz::read_json(decoded, json));
      expect(decoded == std::map<std::string, int>{{"1", 7}, {"2", 11}, {"99", -4}});
   }

   template <class ID>
   void verify_no_header_raw_bytes()
   {
      ID id{0x1122334455667788ULL};

      std::string buffer{};
      size_t ix{};
      glz::context ctx{};

      glz::serialize<glz::BEVE>::no_header<glz::opts{}>(id, ctx, buffer, ix);

      expect(ix == sizeof(uint64_t));
      expect(buffer.size() >= ix);

      uint64_t raw{};
      std::memcpy(&raw, buffer.data(), sizeof(raw));
      // BEVE uses little-endian wire format, so on big-endian systems
      // the memcpy'd value needs to be byteswapped to match the original
      if constexpr (std::endian::native == std::endian::big) {
         raw = std::byteswap(raw);
      }
      expect(raw == id.value);
   }

   template <class ID>
   void verify_vector_pair_roundtrip()
   {
      constexpr beve_concat_opts beve_concat{{glz::BEVE}};
      const std::vector<std::pair<ID, int>> src{{make_id<ID>(5), 13}, {make_id<ID>(7), 17}};

      std::string buffer{};
      expect(not glz::write<beve_concat>(src, buffer));

      std::vector<std::pair<ID, int>> dst{};
      expect(!glz::read<beve_concat>(dst, buffer));
      expect(dst == src);

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"({"5":13,"7":17})") << json;
   }
}

static_assert(glz::write_supported<my_struct, glz::BEVE>);
static_assert(glz::read_supported<my_struct, glz::BEVE>);

// Custom nullable type for testing nullable_value_t support
struct custom_nullable_value
{
   std::optional<double> val{};

   bool has_value() const { return val.has_value(); }

   double& value() { return *val; }

   const double& value() const { return *val; }

   void emplace() { val.emplace(); }

   void reset() { val.reset(); }
};

struct nullable_value_test_struct
{
   custom_nullable_value x{};
   int y = 42;
};

// Test struct for issue #1326
struct test_skip
{
   std::optional<char> o_;
};

// Test structs for nested skip_null_members
struct inner_skip_struct
{
   std::optional<int> inner_opt1{};
   int inner_value = 100;
   std::optional<double> inner_opt2{};
};

struct outer_skip_struct
{
   std::optional<std::string> outer_opt1{};
   inner_skip_struct nested{};
   int outer_value = 200;
   std::optional<bool> outer_opt2{};
};

struct beve_glaze_value_nullable_field
{
   std::optional<int> my_val;
   struct glaze
   {
      static constexpr auto value{&beve_glaze_value_nullable_field::my_val};
   };
};

struct beve_glaze_value_nullable_obj
{
   beve_glaze_value_nullable_field field_name{};
   std::string required_field{};
};

void write_tests()
{
   using namespace ut;

   "round_trip"_test = [] {
      {
         std::string s;
         float f{0.96875f};
         auto start = f;
         s.resize(sizeof(float));
         std::memcpy(s.data(), &f, sizeof(float));
         std::memcpy(&f, s.data(), sizeof(float));
         expect(start == f);
      }
   };

   "bool"_test = [] {
      {
         bool b = true;
         std::string out;
         expect(not glz::write_beve(b, out));
         bool b2{};
         expect(!glz::read_beve(b2, out));
         expect(b == b2);
      }
   };

   "float"_test = [] {
      {
         float f = 1.5f;
         std::string out;
         expect(not glz::write_beve(f, out));
         float f2{};
         expect(!glz::read_beve(f2, out));
         expect(f == f2);
      }
   };

   "string"_test = [] {
      {
         std::string s = "Hello World";
         std::string out;
         expect(not glz::write_beve(s, out));
         std::string s2{};
         expect(!glz::read_beve(s2, out));
         expect(s == s2);
      }
   };

   "array"_test = [] {
      {
         std::array<float, 3> arr = {1.2f, 3434.343f, 0.f};
         std::string out;
         expect(not glz::write_beve(arr, out));
         std::array<float, 3> arr2{};
         expect(!glz::read_beve(arr2, out));
         expect(arr == arr2);
      }
   };

   "vector"_test = [] {
      {
         std::vector<float> v = {1.2f, 3434.343f, 0.f};
         std::string out;
         expect(not glz::write_beve(v, out));
         std::vector<float> v2;
         expect(!glz::read_beve(v2, out));
         expect(v == v2);
      }
   };

   "my_struct"_test = [] {
      my_struct s{};
      s.i = 5;
      s.hello = "Wow!";
      std::string out;
      expect(not glz::write_beve(s, out));
      my_struct s2{};
      expect(!glz::read_beve(s2, out));
      expect(s.i == s2.i);
      expect(s.hello == s2.hello);
   };

   "nullable"_test = [] {
      std::string out;

      std::optional<int> op_int{};
      expect(not glz::write_beve(op_int, out));

      std::optional<int> new_op{};
      expect(!glz::read_beve(new_op, out));

      expect(op_int == new_op);

      op_int = 10;
      out.clear();

      expect(not glz::write_beve(op_int, out));
      expect(!glz::read_beve(new_op, out));

      expect(op_int == new_op);

      out.clear();

      std::shared_ptr<float> sh_float = std::make_shared<float>(5.55f);
      expect(not glz::write_beve(sh_float, out));

      std::shared_ptr<float> out_flt;
      expect(!glz::read_beve(out_flt, out));

      expect(*sh_float == *out_flt);

      out.clear();

      std::unique_ptr<double> uni_dbl = std::make_unique<double>(5.55);
      expect(not glz::write_beve(uni_dbl, out));

      std::shared_ptr<double> out_dbl;
      expect(!glz::read_beve(out_dbl, out));

      expect(*uni_dbl == *out_dbl);
   };

   "nullable_value_t"_test = [] {
      std::string out;

      // Test with value
      nullable_value_test_struct obj{};
      obj.x.val = 3.14;
      expect(not glz::write_beve(obj, out));

      nullable_value_test_struct obj2{};
      expect(!glz::read_beve(obj2, out));
      expect(obj2.x.has_value());
      expect(obj2.x.value() == 3.14);
      expect(obj2.y == 42);

      // Test with null (using skip_null_members = false to ensure null is written)
      out.clear();
      obj.x.val = {};
      expect(not glz::write<glz::opts{.format = glz::BEVE, .skip_null_members = false}>(obj, out));

      nullable_value_test_struct obj3{};
      obj3.x.val = 99.9; // Set a value to ensure it gets reset
      expect(!glz::read_beve(obj3, out));
      expect(!obj3.x.has_value());
      expect(obj3.y == 42);

      // Test standalone nullable_value_t
      out.clear();
      custom_nullable_value standalone{};
      standalone.val = 2.71;
      expect(not glz::write_beve(standalone, out));

      custom_nullable_value standalone2{};
      expect(!glz::read_beve(standalone2, out));
      expect(standalone2.has_value());
      expect(standalone2.value() == 2.71);

      // Test standalone null
      out.clear();
      standalone.val = {};
      expect(not glz::write_beve(standalone, out));

      standalone2.val = 1.0; // Set a value to ensure it gets reset
      expect(!glz::read_beve(standalone2, out));
      expect(!standalone2.has_value());
   };

   // Test for issue #1326: BEVE should skip null members like JSON does
   "issue_1326_skip_null_members"_test = [] {
      std::vector<test_skip> a{{}, {}};
      std::string json_buffer;
      std::vector<char> beve_buffer;

      auto json_err = glz::write_json(a, json_buffer);
      auto beve_err = glz::write_beve(a, beve_buffer);
      expect(!json_err && !beve_err);

      std::array<test_skip, 2> b{{{false}, {true}}};
      auto beve_b{b};

      auto json_err2 = glz::read_json(b, json_buffer);
      auto beve_err2 = glz::read_beve(beve_b, beve_buffer);
      expect(!json_err2 && !beve_err2);

      // Both should handle empty optionals the same way
      expect(b[0].o_ == beve_b[0].o_);
   };

   "nested_skip_null_members"_test = [] {
      std::string json_buffer;
      std::vector<char> beve_buffer;

      // Test 1: All optionals are null (should skip all of them)
      {
         outer_skip_struct obj1{};
         // All optionals are already std::nullopt by default

         auto json_err = glz::write_json(obj1, json_buffer);
         auto beve_err = glz::write_beve(obj1, beve_buffer);
         expect(!json_err && !beve_err);

         // Initialize with sentinel values to verify they DON'T change (proving skipping worked)
         outer_skip_struct json_obj1{};
         json_obj1.outer_opt1 = "should_not_change";
         json_obj1.outer_opt2 = true;
         json_obj1.nested.inner_opt1 = 9999;
         json_obj1.nested.inner_opt2 = 99.99;

         outer_skip_struct beve_obj1{};
         beve_obj1.outer_opt1 = "should_not_change";
         beve_obj1.outer_opt2 = true;
         beve_obj1.nested.inner_opt1 = 9999;
         beve_obj1.nested.inner_opt2 = 99.99;

         auto json_err2 = glz::read_json(json_obj1, json_buffer);
         auto beve_err2 = glz::read_beve(beve_obj1, beve_buffer);
         expect(!json_err2 && !beve_err2);

         // Verify both formats skip null members the same way - sentinel values should remain
         expect(json_obj1.outer_opt1 == beve_obj1.outer_opt1);
         expect(json_obj1.outer_opt1.value() == "should_not_change");
         expect(json_obj1.outer_opt2 == beve_obj1.outer_opt2);
         expect(json_obj1.outer_opt2.value() == true);
         expect(json_obj1.nested.inner_opt1 == beve_obj1.nested.inner_opt1);
         expect(json_obj1.nested.inner_opt1.value() == 9999);
         expect(json_obj1.nested.inner_opt2 == beve_obj1.nested.inner_opt2);
         expect(json_obj1.nested.inner_opt2.value() == 99.99);

         // Non-optional values should have been updated
         expect(json_obj1.outer_value == 200);
         expect(beve_obj1.outer_value == 200);
         expect(json_obj1.nested.inner_value == 100);
         expect(beve_obj1.nested.inner_value == 100);
      }

      // Test 2: Some optionals have values in both inner and outer
      {
         json_buffer.clear();
         beve_buffer.clear();

         outer_skip_struct obj2{};
         obj2.outer_opt1 = "outer_string";
         obj2.nested.inner_opt1 = 42;
         // outer_opt2 and inner_opt2 remain null (will be skipped)

         auto json_err = glz::write_json(obj2, json_buffer);
         auto beve_err = glz::write_beve(obj2, beve_buffer);
         expect(!json_err && !beve_err);

         // Initialize all optionals with sentinel values
         outer_skip_struct json_obj2{};
         json_obj2.outer_opt1 = "will_be_replaced";
         json_obj2.outer_opt2 = false; // Sentinel - should not change
         json_obj2.nested.inner_opt1 = 7777;
         json_obj2.nested.inner_opt2 = 77.77; // Sentinel - should not change

         outer_skip_struct beve_obj2{};
         beve_obj2.outer_opt1 = "will_be_replaced";
         beve_obj2.outer_opt2 = false; // Sentinel - should not change
         beve_obj2.nested.inner_opt1 = 7777;
         beve_obj2.nested.inner_opt2 = 77.77; // Sentinel - should not change

         auto json_err2 = glz::read_json(json_obj2, json_buffer);
         auto beve_err2 = glz::read_beve(beve_obj2, beve_buffer);
         expect(!json_err2 && !beve_err2);

         // Verify written values were updated
         expect(json_obj2.outer_opt1 == beve_obj2.outer_opt1);
         expect(json_obj2.outer_opt1.value() == "outer_string");
         expect(json_obj2.nested.inner_opt1 == beve_obj2.nested.inner_opt1);
         expect(json_obj2.nested.inner_opt1.value() == 42);

         // Verify null fields were skipped - sentinel values should remain
         expect(json_obj2.outer_opt2 == beve_obj2.outer_opt2);
         expect(json_obj2.outer_opt2.value() == false);
         expect(json_obj2.nested.inner_opt2 == beve_obj2.nested.inner_opt2);
         expect(json_obj2.nested.inner_opt2.value() == 77.77);
      }

      // Test 3: All optionals have values
      {
         json_buffer.clear();
         beve_buffer.clear();

         outer_skip_struct obj3{};
         obj3.outer_opt1 = "test";
         obj3.outer_opt2 = true;
         obj3.nested.inner_opt1 = 999;
         obj3.nested.inner_opt2 = 3.14159;

         auto json_err = glz::write_json(obj3, json_buffer);
         auto beve_err = glz::write_beve(obj3, beve_buffer);
         expect(!json_err && !beve_err);

         // Initialize with different sentinel values - all should be replaced
         outer_skip_struct json_obj3{};
         json_obj3.outer_opt1 = "sentinel1";
         json_obj3.outer_opt2 = false;
         json_obj3.nested.inner_opt1 = 5555;
         json_obj3.nested.inner_opt2 = 55.55;

         outer_skip_struct beve_obj3{};
         beve_obj3.outer_opt1 = "sentinel1";
         beve_obj3.outer_opt2 = false;
         beve_obj3.nested.inner_opt1 = 5555;
         beve_obj3.nested.inner_opt2 = 55.55;

         auto json_err2 = glz::read_json(json_obj3, json_buffer);
         auto beve_err2 = glz::read_beve(beve_obj3, beve_buffer);
         expect(!json_err2 && !beve_err2);

         // Verify all values were replaced with the serialized values
         expect(json_obj3.outer_opt1 == beve_obj3.outer_opt1);
         expect(json_obj3.outer_opt1.value() == "test");
         expect(json_obj3.outer_opt2 == beve_obj3.outer_opt2);
         expect(json_obj3.outer_opt2.value() == true);
         expect(json_obj3.nested.inner_opt1 == beve_obj3.nested.inner_opt1);
         expect(json_obj3.nested.inner_opt1.value() == 999);
         expect(json_obj3.nested.inner_opt2 == beve_obj3.nested.inner_opt2);
         expect(json_obj3.nested.inner_opt2.value() == 3.14159);
      }
   };

   "glaze_value_t nullable skip_null_members beve round-trip"_test = [] {
      // Null field should be skipped in BEVE output, then read back as default
      beve_glaze_value_nullable_obj obj{};
      obj.required_field = "hello";

      std::vector<char> buffer;
      auto write_err = glz::write_beve(obj, buffer);
      expect(!write_err);

      beve_glaze_value_nullable_obj obj2{};
      auto read_err = glz::read_beve(obj2, buffer);
      expect(!read_err);
      expect(!obj2.field_name.my_val.has_value());
      expect(obj2.required_field == "hello");

      // With value present
      obj.field_name.my_val = 42;
      buffer.clear();
      write_err = glz::write_beve(obj, buffer);
      expect(!write_err);

      read_err = glz::read_beve(obj2, buffer);
      expect(!read_err);
      expect(obj2.field_name.my_val.has_value());
      expect(obj2.field_name.my_val.value() == 42);
   };

   "map"_test = [] {
      std::string out;

      std::map<std::string, int> str_map{{"a", 1}, {"b", 10}, {"c", 100}, {"d", 1000}};

      expect(not glz::write_beve(str_map, out));

      std::map<std::string, int> str_read;

      expect(!glz::read_beve(str_read, out));

      for (auto& item : str_map) {
         expect(str_read[item.first] == item.second);
      }

      out.clear();

      std::map<int, double> dbl_map{{1, 5.55}, {3, 7.34}, {8, 44.332}, {0, 0.000}};
      expect(not glz::write_beve(dbl_map, out));

      std::map<int, double> dbl_read{};
      expect(!glz::read_beve(dbl_read, out));

      for (auto& item : dbl_map) {
         expect(dbl_read[item.first] == item.second);
      }
   };

   "map_skips_empty_optional_by_default"_test = [] {
      std::map<std::string, std::optional<int>> in{{"a", 1}, {"b", std::nullopt}, {"c", 3}};
      std::string buf;
      expect(not glz::write_beve(in, buf));
      std::map<std::string, std::optional<int>> out{};
      expect(not glz::read_beve(out, buf));
      expect(out.size() == 2);
      expect(out.count("b") == 0);
      expect(out.at("a").value() == 1);
      expect(out.at("c").value() == 3);
   };

   "map_preserves_nulls_when_skip_disabled"_test = [] {
      constexpr auto preserve = glz::opts{.format = glz::BEVE, .skip_null_members = false};
      std::map<std::string, std::optional<int>> in{{"a", 1}, {"b", std::nullopt}};
      std::string buf;
      expect(not glz::write<preserve>(in, buf));
      std::map<std::string, std::optional<int>> out{};
      expect(not glz::read<preserve>(out, buf));
      expect(out.size() == 2);
      expect(out.at("a").value() == 1);
      expect(!out.at("b").has_value());
   };

   "enum"_test = [] {
      Color color = Color::Green;
      std::string buffer{};
      expect(not glz::write_beve(color, buffer));

      Color color_read = Color::Red;
      expect(!glz::read_beve(color_read, buffer));
      expect(color == color_read);
   };

   "complex user obect"_test = [] {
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

      expect(not glz::write<glz::opts{.format = glz::BEVE, .skip_null_members = false}>(obj, buffer));

      Thing obj2{};
      expect(!glz::read_beve(obj2, buffer));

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
}

struct aligned_test_obj
{
   std::string name;
   std::vector<double> data;
};

struct aligned_test_obj1
{
   std::vector<float> data;
   int value;
};

struct aligned_test_obj2
{
   int value;
};

// Write-side structs (owning)
struct owning_span_data
{
   std::string name;
   std::vector<double> values;
};

struct owning_multi_span_data
{
   std::vector<float> positions;
   std::vector<int32_t> indices;
   int count;
};

// Read-side structs with zero-copy span members
struct span_data
{
   std::string name;
   std::span<const double> values;
};

struct multi_span_data
{
   std::span<const float> positions;
   std::span<const int32_t> indices;
   int count;
};

template <>
struct glz::meta<span_data>
{
   using T = span_data;
   static constexpr auto value = object(&T::name, &T::values);
};

template <>
struct glz::meta<multi_span_data>
{
   using T = multi_span_data;
   static constexpr auto value = object(&T::positions, &T::indices, &T::count);
};

template <>
struct glz::meta<owning_span_data>
{
   using T = owning_span_data;
   static constexpr auto value = object(&T::name, &T::values);
};

template <>
struct glz::meta<owning_multi_span_data>
{
   using T = owning_multi_span_data;
   static constexpr auto value = object(&T::positions, &T::indices, &T::count);
};

void aligned_typed_array_tests()
{
   using namespace ut;

   "aligned float64 roundtrip"_test = [] {
      std::vector<double> v = {1.0, 2.0, 3.0};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      // Verify the aligned header byte is present
      expect(uint8_t(out[0]) == glz::tag::aligned_typed_array);

      std::vector<double> v2;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(v2, out));
      expect(v == v2);
   };

   "aligned float32 roundtrip"_test = [] {
      std::vector<float> v = {1.5f, 2.5f, 3.5f, 4.5f};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      expect(uint8_t(out[0]) == glz::tag::aligned_typed_array);

      std::vector<float> v2;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(v2, out));
      expect(v == v2);
   };

   "aligned int32 roundtrip"_test = [] {
      std::vector<int32_t> v = {10, 20, 30, 40, 50};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      expect(uint8_t(out[0]) == glz::tag::aligned_typed_array);

      std::vector<int32_t> v2;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(v2, out));
      expect(v == v2);
   };

   "aligned uint64 roundtrip"_test = [] {
      std::vector<uint64_t> v = {100, 200, 300};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      expect(uint8_t(out[0]) == glz::tag::aligned_typed_array);

      std::vector<uint64_t> v2;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(v2, out));
      expect(v == v2);
   };

   "aligned int16 roundtrip"_test = [] {
      std::vector<int16_t> v = {-1, 0, 1, 2, 3};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      expect(uint8_t(out[0]) == glz::tag::aligned_typed_array);

      std::vector<int16_t> v2;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(v2, out));
      expect(v == v2);
   };

   "aligned single-byte types use standard format"_test = [] {
      // Single-byte types should not use aligned format (no alignment benefit)
      std::vector<uint8_t> v = {1, 2, 3, 4, 5};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      // Should use standard typed array, not aligned
      expect(uint8_t(out[0]) != glz::tag::aligned_typed_array);

      std::vector<uint8_t> v2;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(v2, out));
      expect(v == v2);
   };

   "aligned data alignment verification"_test = [] {
      // Verify that the data payload actually starts at an aligned offset
      std::vector<double> v = {1.0, 2.0, 3.0};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      // Parse the header manually to find data offset
      // Byte 0: aligned header (0x5C)
      // Byte 1: numeric header (float64 typed array)
      // Byte 2: SIZE (compressed int for 3 elements = 0x0C, 1 byte)
      // Byte 3: PADDING_LENGTH (4)
      // Byte 4-7: padding (4 bytes)
      // Byte 8: DATA starts (aligned to 8)

      expect(uint8_t(out[0]) == glz::tag::aligned_typed_array);

      // offset_after_padding_length = 4, alignment = 8
      // padding = (8 - 4 % 8) % 8 = 4
      expect(uint8_t(out[3]) == uint8_t(4)); // padding length byte

      const size_t expected_data_offset = 8; // 4 + 4 = 8
      expect(expected_data_offset % 8 == size_t(0)); // data is 8-byte aligned

      // Verify total size: 1 + 1 + 1 + 1 + 4 + 3*8 = 32
      expect(out.size() == size_t(32));
   };

   "aligned empty array roundtrip"_test = [] {
      std::vector<double> v;
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      std::vector<double> v2 = {1.0}; // non-empty to verify it gets cleared
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(v2, out));
      expect(v2.empty());
   };

   "aligned std::array roundtrip"_test = [] {
      std::array<double, 4> arr = {1.1, 2.2, 3.3, 4.4};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(arr, out));

      expect(uint8_t(out[0]) == glz::tag::aligned_typed_array);

      std::array<double, 4> arr2{};
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(arr2, out));
      expect(arr == arr2);
   };

   "aligned nested in object"_test = [] {
      // Test aligned arrays as values inside an object
      aligned_test_obj obj{"test", {1.0, 2.0, 3.0, 4.0}};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(obj, out));

      aligned_test_obj obj2;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(obj2, out));
      expect(obj.name == obj2.name);
      expect(obj.data == obj2.data);
   };

   "aligned beve_to_json"_test = [] {
      std::vector<double> v = {1.0, 2.0, 3.0};
      std::string beve;
      expect(not glz::write<aligned_beve_opts>(v, beve));

      std::string json;
      auto ec = glz::beve_to_json(beve, json);
      expect(!ec);
      expect(json == "[1,2,3]");
   };

   "aligned skip value"_test = [] {
      // Create an aligned typed array and verify we can skip it during object parsing
      aligned_test_obj1 obj1{{1.0f, 2.0f, 3.0f}, 42};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(obj1, out));

      // Read into a struct that doesn't have the 'data' field - it should be skipped
      aligned_test_obj2 obj2{};
      expect(!glz::read<glz::opts{.format = glz::BEVE, .error_on_unknown_keys = false}>(obj2, out));
      expect(obj2.value == 42);
   };

   "aligned peek header"_test = [] {
      std::vector<double> v = {1.0, 2.0, 3.0};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      auto result = glz::beve_peek_header(out);
      expect(result.has_value());
      if (result) {
         expect(result->type == glz::tag::typed_array);
         expect(result->count == size_t(3));
      }
   };

   "aligned large array compressed int 2-byte"_test = [] {
      // >63 elements forces 2-byte compressed int encoding
      std::vector<double> v(100);
      for (size_t i = 0; i < v.size(); ++i) {
         v[i] = static_cast<double>(i);
      }
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      std::vector<double> v2;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(v2, out));
      expect(v == v2);
   };

   "aligned large array compressed int 4-byte"_test = [] {
      // >16383 elements forces 4-byte compressed int encoding
      std::vector<float> v(20000);
      for (size_t i = 0; i < v.size(); ++i) {
         v[i] = static_cast<float>(i);
      }
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      std::vector<float> v2;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(v2, out));
      expect(v == v2);
   };

   "aligned allow_conversions float32 to double"_test = [] {
      // Write as aligned float32, read into vector<double> with conversions
      std::vector<float> v = {1.0f, 2.0f, 3.0f};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      struct convert_opts : glz::opts
      {
         bool allow_conversions = true;
      };
      std::vector<double> v2;
      expect(!glz::read<convert_opts{glz::opts{.format = glz::BEVE}}>(v2, out));
      expect(v2.size() == size_t(3));
      expect(v2[0] == 1.0);
      expect(v2[1] == 2.0);
      expect(v2[2] == 3.0);
   };

   "aligned variant containing array"_test = [] {
      using V = std::variant<int, std::vector<double>>;
      V v = std::vector<double>{1.0, 2.0, 3.0};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(v, out));

      V v2;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(v2, out));
      expect(std::holds_alternative<std::vector<double>>(v2));
      expect(std::get<std::vector<double>>(v2) == std::vector<double>{1.0, 2.0, 3.0});
   };

   "aligned map values"_test = [] {
      std::map<std::string, std::vector<double>> m;
      m["a"] = {1.0, 2.0};
      m["b"] = {3.0, 4.0, 5.0};
      std::string out;
      expect(not glz::write<aligned_beve_opts>(m, out));

      std::map<std::string, std::vector<double>> m2;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(m2, out));
      expect(m == m2);
   };

   "zero-copy span<const uint8_t> standard typed array"_test = [] {
      std::vector<uint8_t> v = {1, 2, 3, 4, 5};
      std::string beve;
      expect(not glz::write_beve(v, beve)); // standard typed array, no alignment

      std::span<const uint8_t> span;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(span, beve));
      expect(span.size() == size_t(5));
      expect(span[0] == uint8_t(1));
      expect(span[4] == uint8_t(5));

      // Verify zero-copy
      expect(reinterpret_cast<const char*>(span.data()) >= beve.data());
      expect(reinterpret_cast<const char*>(span.data()) < beve.data() + beve.size());
   };

   "zero-copy span<const int8_t> standard typed array"_test = [] {
      std::vector<int8_t> v = {-1, 0, 1, 2, 3};
      std::string beve;
      expect(not glz::write_beve(v, beve));

      std::span<const int8_t> span;
      expect(!glz::read<glz::opts{.format = glz::BEVE}>(span, beve));
      expect(span.size() == size_t(5));
      expect(span[0] == int8_t(-1));
      expect(span[4] == int8_t(3));
   };

   // Zero-copy span tests for multi-byte types require little-endian (BEVE wire format is little-endian)
   if constexpr (std::endian::native == std::endian::little) {
      "zero-copy span<const double>"_test = [] {
         std::vector<double> v = {1.0, 2.0, 3.0, 4.0};
         std::string beve;
         expect(not glz::write<aligned_beve_opts>(v, beve));

         std::span<const double> span;
         expect(!glz::read<glz::opts{.format = glz::BEVE}>(span, beve));
         expect(span.size() == size_t(4));
         expect(span[0] == 1.0);
         expect(span[1] == 2.0);
         expect(span[2] == 3.0);
         expect(span[3] == 4.0);

         // Verify zero-copy: span points into the original buffer
         expect(reinterpret_cast<const char*>(span.data()) >= beve.data());
         expect(reinterpret_cast<const char*>(span.data()) < beve.data() + beve.size());

         // Verify alignment
         expect(reinterpret_cast<uintptr_t>(span.data()) % alignof(double) == uintptr_t(0));
      };

      "zero-copy span<const float>"_test = [] {
         std::vector<float> v = {1.5f, 2.5f, 3.5f};
         std::string beve;
         expect(not glz::write<aligned_beve_opts>(v, beve));

         std::span<const float> span;
         expect(!glz::read<glz::opts{.format = glz::BEVE}>(span, beve));
         expect(span.size() == size_t(3));
         expect(span[0] == 1.5f);
         expect(span[1] == 2.5f);
         expect(span[2] == 3.5f);

         expect(reinterpret_cast<uintptr_t>(span.data()) % alignof(float) == uintptr_t(0));
      };

      "zero-copy span<const int32_t>"_test = [] {
         std::vector<int32_t> v = {-10, 0, 10, 20, 30};
         std::string beve;
         expect(not glz::write<aligned_beve_opts>(v, beve));

         std::span<const int32_t> span;
         expect(!glz::read<glz::opts{.format = glz::BEVE}>(span, beve));
         expect(span.size() == size_t(5));
         expect(span[0] == -10);
         expect(span[4] == 30);

         expect(reinterpret_cast<uintptr_t>(span.data()) % alignof(int32_t) == uintptr_t(0));
      };

      "zero-copy span<const uint64_t>"_test = [] {
         std::vector<uint64_t> v = {100, 200, 300};
         std::string beve;
         expect(not glz::write<aligned_beve_opts>(v, beve));

         std::span<const uint64_t> span;
         expect(!glz::read<glz::opts{.format = glz::BEVE}>(span, beve));
         expect(span.size() == size_t(3));
         expect(span[0] == uint64_t(100));
         expect(span[1] == uint64_t(200));
         expect(span[2] == uint64_t(300));

         expect(reinterpret_cast<uintptr_t>(span.data()) % alignof(uint64_t) == uintptr_t(0));
      };

      "zero-copy rejects non-aligned buffer"_test = [] {
         // Write a standard (non-aligned) typed array
         std::vector<double> v = {1.0, 2.0};
         std::string beve;
         expect(not glz::write_beve(v, beve));

         // span<const T> read should reject it (not an aligned typed array)
         std::span<const double> span;
         auto ec = glz::read<glz::opts{.format = glz::BEVE}>(span, beve);
         expect(bool(ec));
      };

      "zero-copy rejects type mismatch"_test = [] {
         std::vector<float> v = {1.0f, 2.0f};
         std::string beve;
         expect(not glz::write<aligned_beve_opts>(v, beve));

         // Try to read as double — should fail (type mismatch)
         std::span<const double> span;
         auto ec = glz::read<glz::opts{.format = glz::BEVE}>(span, beve);
         expect(bool(ec));
      };

      "zero-copy empty array"_test = [] {
         std::vector<double> v;
         std::string beve;
         expect(not glz::write<aligned_beve_opts>(v, beve));

         std::span<const double> span;
         expect(!glz::read<glz::opts{.format = glz::BEVE}>(span, beve));
         expect(span.empty());
      };

      "zero-copy struct with span member"_test = [] {
         // Write with owning struct
         owning_span_data src{"hello", {1.0, 2.0, 3.0, 4.0}};
         std::string beve;
         expect(not glz::write<aligned_beve_opts>(src, beve));

         // Read into struct with span<const double> — zero copy for the array
         span_data dst{};
         expect(!glz::read<glz::opts{.format = glz::BEVE}>(dst, beve));

         expect(dst.name == "hello");
         expect(dst.values.size() == size_t(4));
         expect(dst.values[0] == 1.0);
         expect(dst.values[1] == 2.0);
         expect(dst.values[2] == 3.0);
         expect(dst.values[3] == 4.0);

         // Verify zero-copy: span points into the beve buffer
         const auto* buf_start = beve.data();
         const auto* buf_end = beve.data() + beve.size();
         const auto* span_bytes = reinterpret_cast<const char*>(dst.values.data());
         expect(span_bytes >= buf_start);
         expect(span_bytes < buf_end);

         // Verify alignment
         expect(reinterpret_cast<uintptr_t>(dst.values.data()) % alignof(double) == uintptr_t(0));
      };

      "zero-copy struct with multiple span members"_test = [] {
         owning_multi_span_data src{{1.0f, 2.0f, 3.0f}, {10, 20, 30, 40}, 7};
         std::string beve;
         expect(not glz::write<aligned_beve_opts>(src, beve));

         multi_span_data dst{};
         expect(!glz::read<glz::opts{.format = glz::BEVE}>(dst, beve));

         expect(dst.positions.size() == size_t(3));
         expect(dst.positions[0] == 1.0f);
         expect(dst.positions[2] == 3.0f);

         expect(dst.indices.size() == size_t(4));
         expect(dst.indices[0] == 10);
         expect(dst.indices[3] == 40);

         expect(dst.count == 7);

         // Both spans point into the buffer
         const auto* buf_start = beve.data();
         const auto* buf_end = beve.data() + beve.size();
         expect(reinterpret_cast<const char*>(dst.positions.data()) >= buf_start);
         expect(reinterpret_cast<const char*>(dst.positions.data()) < buf_end);
         expect(reinterpret_cast<const char*>(dst.indices.data()) >= buf_start);
         expect(reinterpret_cast<const char*>(dst.indices.data()) < buf_end);

         // Both are aligned
         expect(reinterpret_cast<uintptr_t>(dst.positions.data()) % alignof(float) == uintptr_t(0));
         expect(reinterpret_cast<uintptr_t>(dst.indices.data()) % alignof(int32_t) == uintptr_t(0));
      };

   } // if constexpr little-endian
}

void bench()
{
   using namespace ut;
   "bench"_test = [] {
      trace.begin("bench");
      std::cout << "\nPerformance regression test: \n";
#ifdef NDEBUG
      size_t repeat = 100000;
#else
      size_t repeat = 1000;
#endif
      Thing thing{};

      std::string buffer;
      // std::string buffer;

      auto tstart = std::chrono::high_resolution_clock::now();
      for (size_t i{}; i < repeat; ++i) {
         buffer.clear();
         expect(not glz::write_beve(thing, buffer));
      }
      auto tend = std::chrono::high_resolution_clock::now();
      auto duration = std::chrono::duration_cast<std::chrono::duration<double>>(tend - tstart).count();
      auto mbytes_per_sec = repeat * buffer.size() / (duration * 1048576);
      std::cout << "to_beve size: " << buffer.size() << " bytes\n";
      std::cout << "to_beve: " << duration << " s, " << mbytes_per_sec << " MB/s"
                << "\n";

      tstart = std::chrono::high_resolution_clock::now();
      for (size_t i{}; i < repeat; ++i) {
         expect(!glz::read_beve(thing, buffer));
      }
      tend = std::chrono::high_resolution_clock::now();
      duration = std::chrono::duration_cast<std::chrono::duration<double>>(tend - tstart).count();
      mbytes_per_sec = repeat * buffer.size() / (duration * 1048576);
      std::cout << "from_beve: " << duration << " s, " << mbytes_per_sec << " MB/s"
                << "\n";
      trace.end("bench");
   };
}

suite beve_helpers = [] {
   "beve_helpers"_test = [] {
      my_struct v{22, 5.76, "ufo", {9, 5, 1}};

      std::string b;

      b = glz::write_beve(v).value_or("error");

      auto res = glz::read_beve<my_struct>(b);
      expect(bool(res));
      auto v2 = *res;

      expect(v2.i == 22);
      expect(v2.d == 5.76);
      expect(v2.hello == "ufo");
      expect(v2.arr == std::array<uint64_t, 3>{9, 5, 1});
   };
};

struct sub_t
{
   double x = 400.0;
   double y = 200.0;
};

template <>
struct glz::meta<sub_t>
{
   static constexpr std::string_view name = "sub";
   using T = sub_t;
   static constexpr auto value = object("x", &T::x, "y", &T::y);
};

struct some_struct
{
   int i = 287;
   double d = 3.14;
   Color c = Color::Red;
   std::string hello = "Hello World";
   std::array<uint64_t, 3> arr = {1, 2, 3};
   sub_t sub{};
   std::map<std::string, int> map{};
};

template <>
struct glz::meta<some_struct>
{
   static constexpr std::string_view name = "some_struct";
   using T = some_struct;
   static constexpr auto value = object(
      //"i", [](auto&& v) -> auto& { return v.i; },  //
      "i", &T::i, "d", &T::d, //
      "c", &T::c, "hello", &T::hello, //
      "arr", &T::arr, //
      "sub", &T::sub, //
      "map", &T::map //
   );
};

void test_partial()
{
   expect(glz::name_v<glz::detail::member_tuple_t<some_struct>> ==
          R"(glz::tuple<int32_t,double,Color,std::string,std::array<uint64_t,3>,sub,std::map<std::string,int32_t>>)");

   some_struct s{};
   some_struct s2{};
   std::string buffer = R"({"i":2,"map":{"fish":5,"cake":2,"bear":3}})";
   expect(glz::read_json(s, buffer) == false);

   std::string out;
   static constexpr auto partial = glz::json_ptrs("/i", "/d", "/hello", "/sub/x", "/sub/y", "/map/fish", "/map/bear");

   static constexpr auto sorted = glz::sort_json_ptrs(partial);

   static constexpr auto groups = glz::group_json_ptrs<sorted>();

   static constexpr auto N = glz::tuple_size_v<decltype(groups)>;
   glz::for_each<N>([&]<auto I>() {
      const auto group = glz::get<I>(groups);
      std::cout << glz::get<0>(group) << ": ";
      for (auto& rest : glz::get<1>(group)) {
         std::cout << rest << ", ";
      }
      std::cout << '\n';
   });

   expect(!glz::write_beve<partial>(s, out));

   s2.i = 5;
   s2.hello = "text";
   s2.d = 5.5;
   s2.sub.x = 0.0;
   s2.sub.y = 20;
   expect(!glz::read_beve(s2, out));

   expect(s2.i == 2);
   expect(s2.d == 3.14);
   expect(s2.hello == "Hello World");
   expect(s2.sub.x == 400.0);
   expect(s2.sub.y == 200.0);
}

struct includer_struct
{
   std::string str = "Hello";
   int i = 55;
   bool j{false};
};

template <>
struct glz::meta<includer_struct>
{
   using T = includer_struct;
   static constexpr auto value = object("include", glz::file_include{}, "str", &T::str, "i", &T::i, "j", &T::j);
};

static_assert(glz::is_includer<glz::includer<includer_struct>>);

void file_include_test()
{
   includer_struct obj{};

   expect(glz::write_file_beve(obj, "../alabastar.beve", std::string{}) == glz::error_code::none);

   obj.str = "";
   obj.i = 0;
   obj.j = true;

   expect(glz::read_file_beve(obj, "../alabastar.beve", std::string{}) == glz::error_code::none);

   expect(obj.str == "Hello") << obj.str;
   expect(obj.i == 55) << obj.i;
   expect(obj.j == false) << obj.j;
}

void container_types()
{
   using namespace ut;
   "vector int roundtrip"_test = [] {
      std::vector<int> vec(100);
      for (auto& item : vec) item = rand();
      std::string buffer{};
      std::vector<int> vec2{};
      expect(not glz::write_beve(vec, buffer));
      expect(!glz::read_beve(vec2, buffer));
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
      expect(not glz::write_beve(vec, buffer));
      expect(!glz::read_beve(vec2, buffer));
      expect(vec == vec2);
   };
   "vector double roundtrip"_test = [] {
      std::vector<double> vec(100);
      for (auto& item : vec) item = rand() / (1.0 + rand());
      std::string buffer{};
      std::vector<double> vec2{};
      expect(not glz::write_beve(vec, buffer));
      expect(!glz::read_beve(vec2, buffer));
      expect(vec == vec2);
   };
   "vector bool roundtrip"_test = [] {
      std::vector<bool> vec(100);
      for (auto&& item : vec) item = rand() / (1.0 + rand()) > 0.5;
      std::string buffer{};
      std::vector<bool> vec2{};
      expect(not glz::write_beve(vec, buffer));
      expect(!glz::read_beve(vec2, buffer));
      expect(vec == vec2);
   };
   "vector bool LSB-first spec compliance"_test = [] {
      // BEVE spec: bits are packed per byte in LSB-first order.
      // bit 0 (least-significant) corresponds to the lowest array index for that byte.
      // [true, false, true] -> 0b00000101 = 0x05
      {
         std::vector<bool> vec{true, false, true};
         std::string buffer{};
         expect(not glz::write_beve(vec, buffer));
         // buffer[0] = header, buffer[1] = compressed size (3 << 2 = 12)
         expect(buffer.size() == 3u);
         expect(uint8_t(buffer[2]) == 0x05u);
      }
      // [true] -> 0b00000001 = 0x01
      {
         std::vector<bool> vec{true};
         std::string buffer{};
         expect(not glz::write_beve(vec, buffer));
         expect(buffer.size() == 3u);
         expect(uint8_t(buffer[2]) == 0x01u);
      }
      // [false, true] -> 0b00000010 = 0x02
      {
         std::vector<bool> vec{false, true};
         std::string buffer{};
         expect(not glz::write_beve(vec, buffer));
         expect(buffer.size() == 3u);
         expect(uint8_t(buffer[2]) == 0x02u);
      }
      // 8 bools: [true, false, true, true, false, true, false, true] -> 0b10101101 = 0xAD
      {
         std::vector<bool> vec{true, false, true, true, false, true, false, true};
         std::string buffer{};
         expect(not glz::write_beve(vec, buffer));
         expect(buffer.size() == 3u);
         expect(uint8_t(buffer[2]) == 0xADu);
      }
      // 9 bools span two bytes: [true, true, true, true, true, true, true, true, true]
      // byte 0: 0b11111111 = 0xFF, byte 1: 0b00000001 = 0x01
      {
         std::vector<bool> vec{true, true, true, true, true, true, true, true, true};
         std::string buffer{};
         expect(not glz::write_beve(vec, buffer));
         expect(buffer.size() == 4u);
         expect(uint8_t(buffer[2]) == 0xFFu);
         expect(uint8_t(buffer[3]) == 0x01u);
      }
      // Verify read also decodes LSB-first correctly
      {
         std::vector<bool> vec{true, false, true, true, false};
         std::string buffer{};
         expect(not glz::write_beve(vec, buffer));
         std::vector<bool> vec2{};
         expect(not glz::read_beve(vec2, buffer));
         expect(vec2.size() == 5u);
         expect(vec2[0] == true);
         expect(vec2[1] == false);
         expect(vec2[2] == true);
         expect(vec2[3] == true);
         expect(vec2[4] == false);
      }
      // Empty vector
      {
         std::vector<bool> vec{};
         std::string buffer{};
         expect(not glz::write_beve(vec, buffer));
         expect(buffer.size() == 2u); // header + compressed size (0)
         std::vector<bool> vec2{};
         expect(not glz::read_beve(vec2, buffer));
         expect(vec2.empty());
      }
   };
   "set<bool> read via set-type reader path"_test = [] {
      // std::set<bool> uses the emplaceable (non-resizable) reader path.
      // Write with vector, read into set to exercise that code path.
      {
         std::vector<bool> vec{true, false};
         std::string buffer{};
         expect(not glz::write_beve(vec, buffer));
         std::set<bool> s{};
         expect(not glz::read_beve(s, buffer));
         expect(s.size() == 2u);
         expect(s.contains(true));
         expect(s.contains(false));
      }
      {
         std::vector<bool> vec{true};
         std::string buffer{};
         expect(not glz::write_beve(vec, buffer));
         std::set<bool> s{};
         expect(not glz::read_beve(s, buffer));
         expect(s.size() == 1u);
         expect(s.contains(true));
      }
      {
         std::vector<bool> vec{false};
         std::string buffer{};
         expect(not glz::write_beve(vec, buffer));
         std::set<bool> s{};
         expect(not glz::read_beve(s, buffer));
         expect(s.size() == 1u);
         expect(s.contains(false));
      }
      // Empty
      {
         std::vector<bool> vec{};
         std::string buffer{};
         expect(not glz::write_beve(vec, buffer));
         std::set<bool> s{};
         expect(not glz::read_beve(s, buffer));
         expect(s.empty());
      }
      // Multiple values: set deduplicates, but reader must still parse all bytes
      {
         std::vector<bool> vec{true, false, true, true, false, true, false, true, true};
         std::string buffer{};
         expect(not glz::write_beve(vec, buffer));
         std::set<bool> s{};
         expect(not glz::read_beve(s, buffer));
         expect(s.size() == 2u);
         expect(s.contains(true));
         expect(s.contains(false));
      }
   };
   "deque roundtrip"_test = [] {
      std::vector<int> deq(100);
      for (auto& item : deq) item = rand();
      std::string buffer{};
      std::vector<int> deq2{};
      expect(not glz::write_beve(deq, buffer));
      expect(!glz::read_beve(deq2, buffer));
      expect(deq == deq2);
   };
   "list roundtrip"_test = [] {
      std::list<int> lis(100);
      for (auto& item : lis) item = rand();
      std::string buffer{};
      std::list<int> lis2{};
      expect(not glz::write_beve(lis, buffer));
      expect(!glz::read_beve(lis2, buffer));
      expect(lis == lis2);
   };
   "map string keys roundtrip"_test = [] {
      std::map<std::string, int> map1;
      std::string str{"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"};
      std::mt19937 g{};
      for (auto i = 0; i < 20; ++i) {
         std::shuffle(str.begin(), str.end(), g);
         map1[str] = rand();
      }
      std::string buffer{};
      std::map<std::string, int> map2{};
      expect(not glz::write_beve(map1, buffer));
      expect(!glz::read_beve(map2, buffer));
      for (auto& it : map1) {
         expect(map2[it.first] == it.second);
      }
   };
   "map int keys roundtrip"_test = [] {
      std::map<int, int> map1;
      for (auto i = 0; i < 20; ++i) {
         map1[rand()] = rand();
      }
      std::string buffer{};
      std::map<int, int> map2{};
      expect(not glz::write_beve(map1, buffer));
      expect(!glz::read_beve(map2, buffer));
      for (auto& it : map1) {
         expect(map2[it.first] == it.second);
      }
   };
   "unordered_map int keys roundtrip"_test = [] {
      std::unordered_map<int, int> map1;
      for (auto i = 0; i < 20; ++i) {
         map1[rand()] = rand();
      }
      std::string buffer{};
      std::unordered_map<int, int> map2{};
      expect(not glz::write_beve(map1, buffer));
      expect(!glz::read_beve(map2, buffer));
      for (auto& it : map1) {
         expect(map2[it.first] == it.second);
      }
   };
   "tuple roundtrip"_test = [] {
      auto tuple1 = std::make_tuple(3, 2.7, std::string("curry"));
      decltype(tuple1) tuple2{};
      std::string buffer{};
      expect(not glz::write_beve(tuple1, buffer));
      expect(!glz::read_beve(tuple2, buffer));
      expect(tuple1 == tuple2);
   };
   "pair roundtrip"_test = [] {
      auto pair = std::make_pair(std::string("water"), 5.2);
      decltype(pair) pair2{};
      std::string buffer{};
      expect(not glz::write_beve(pair, buffer));
      expect(!glz::read_beve(pair2, buffer));
      expect(pair == pair2);
   };
}

struct value_t
{
   int x{};
};

template <>
struct glz::meta<value_t>
{
   using T = value_t;
   static constexpr auto value{&T::x};
};

struct lambda_value_t
{
   int x{};
};

template <>
struct glz::meta<lambda_value_t>
{
   static constexpr auto value = [](auto&& self) -> auto& { return self.x; };
};

suite value_test = [] {
   "value"_test = [] {
      std::string s{};

      value_t v{};
      v.x = 5;
      expect(not glz::write_beve(v, s));
      v.x = 0;

      expect(!glz::read_beve(v, s));
      expect(v.x == 5);
   };

   "lambda value"_test = [] {
      std::string s{};

      lambda_value_t v{};
      v.x = 5;
      expect(not glz::write_beve(v, s));
      v.x = 0;

      expect(!glz::read_beve(v, s));
      expect(v.x == 5);
   };
};

struct TestMsg
{
   uint64_t id{};
   std::string val{};
};

template <>
struct glz::meta<TestMsg>
{
   static constexpr std::string_view name = "TestMsg";
   using T = TestMsg;
   static constexpr auto value = object("id", &T::id, "val", &T::val);
};

suite byte_buffer = [] {
   "std::byte buffer"_test = [] {
      TestMsg msg{};
      msg.id = 5;
      msg.val = "hello";
      std::vector<std::byte> buffer{};
      expect(not glz::write_beve(msg, buffer));

      buffer.emplace_back(static_cast<std::byte>('\0'));

      msg.id = 0;
      msg.val = "";

      expect(!glz::read_beve(msg, buffer));
      expect(msg.id == 5);
      expect(msg.val == "hello");
   };

   "uint8_t buffer"_test = [] {
      TestMsg msg{};
      msg.id = 5;
      msg.val = "hello";
      std::vector<uint8_t> buffer{};
      expect(not glz::write_beve(msg, buffer));

      buffer.emplace_back('\0');

      msg.id = 0;
      msg.val = "";

      expect(!glz::read_beve(msg, buffer));
      expect(msg.id == 5);
      expect(msg.val == "hello");
   };

   "std::string buffer"_test = [] {
      TestMsg msg{};
      msg.id = 5;
      msg.val = "hello";
      std::string buffer{};
      expect(not glz::write_beve(msg, buffer));

      msg.id = 0;
      msg.val = "";

      expect(!glz::read_beve(msg, buffer));
      expect(msg.id == 5);
      expect(msg.val == "hello");
   };

   "char8_t buffer"_test = [] {
      TestMsg msg{};
      msg.id = 5;
      msg.val = "hello";
      std::vector<char8_t> buffer{};
      expect(not glz::write_beve(msg, buffer));

      buffer.emplace_back('\0');

      msg.id = 0;
      msg.val = "";

      expect(!glz::read_beve(msg, buffer));
      expect(msg.id == 5);
      expect(msg.val == "hello");
   };
};

struct flags_t
{
   bool x{true};
   bool y{};
   bool z{true};
};

template <>
struct glz::meta<flags_t>
{
   using T = flags_t;
   static constexpr auto value = flags("x", &T::x, "y", &T::y, "z", &T::z);
};

suite flag_test = [] {
   "flags"_test = [] {
      flags_t s{};

      std::string b{};
      expect(not glz::write_beve(s, b));

      s.x = false;
      s.z = false;

      expect(!glz::read_beve(s, b));

      expect(s.x);
      expect(s.z);
   };
};

struct falcon0
{
   double d{};
};

template <>
struct glz::meta<falcon0>
{
   using T = falcon0;
   static constexpr auto value = object("d", &T::d);
};

struct falcon1
{
   int i{};
   double d{};
};

template <>
struct glz::meta<falcon1>
{
   using T = falcon1;
   static constexpr auto value = object("i", &T::i, "d", &T::d);
};

suite falcon_test = [] {
   "partial read"_test = [] {
      falcon0 f0{3.14};
      std::string s;
      expect(not glz::write_beve(f0, s));

      falcon1 f1{};
      expect(!glz::read_beve(f1, s));
      expect(f1.d == 3.14);
   };
};

suite complex_test = [] {
   "std::complex"_test = [] {
      std::complex<double> c{1.0, 0.5};
      std::string s{};
      expect(not glz::write_beve(c, s));

      c = {0.0, 0.0};
      expect(!glz::read_beve(c, s));
      expect(c.real() == 1.0);
      expect(c.imag() == 0.5);
   };

   "std::vector<std::complex<double>>"_test = [] {
      std::vector<std::complex<double>> vc = {{1.0, 0.5}, {2.0, 1.0}, {3.0, 1.5}};
      std::string s{};
      expect(not glz::write_beve(vc, s));

      vc.clear();
      expect(!glz::read_beve(vc, s));
      expect(vc[0] == std::complex{1.0, 0.5});
      expect(vc[1] == std::complex{2.0, 1.0});
      expect(vc[2] == std::complex{3.0, 1.5});
   };

   "std::vector<std::complex<float>>"_test = [] {
      std::vector<std::complex<float>> vc = {{1.0f, 0.5f}, {2.0f, 1.0f}, {3.0f, 1.5f}};
      std::string s{};
      expect(not glz::write_beve(vc, s));

      vc.clear();
      expect(!glz::read_beve(vc, s));
      expect(vc[0] == std::complex{1.0f, 0.5f});
      expect(vc[1] == std::complex{2.0f, 1.0f});
      expect(vc[2] == std::complex{3.0f, 1.5f});
   };
};

struct skipper
{
   int a = 4;
   std::string s = "Aha!";
};

template <>
struct glz::meta<skipper>
{
   using T = skipper;
   static constexpr auto value = object("a", &T::a, "pi", skip{}, "s", &T::s);
};

struct full
{
   int a = 10;
   double pi = 3.14;
   std::string s = "full";
};

template <>
struct glz::meta<full>
{
   using T = full;
   static constexpr auto value = object("a", &T::a, "pi", &T::pi, "s", &T::s);
};

struct nothing
{
   int a{};

   struct glaze
   {
      static constexpr auto value = glz::object("a", &nothing::a);
   };
};

struct parse_skipped_t
{
   int a{};
   double skipped_on_parse{};
   std::string s{};
};

template <>
struct glz::meta<parse_skipped_t>
{
   static constexpr bool skip(const std::string_view key, const meta_context& ctx)
   {
      return key == "skipped_on_parse" && ctx.op == operation::parse;
   }
};

suite skip_test = [] {
   "skip"_test = [] {
      full f{};
      std::string s{};
      expect(not glz::write_beve(f, s));

      skipper obj{};
      expect(!glz::read_beve(obj, s));
      expect(obj.a == 10);
      expect(obj.s == "full");
   };

   "no error on unknown keys"_test = [] {
      full f{};
      std::string s{};
      expect(not glz::write_beve(f, s));

      nothing obj{};
      expect(!glz::read<glz::opts{.format = glz::BEVE, .error_on_unknown_keys = false}>(obj, s));
   };

   // A skip() that only fires on parse excludes nothing from serialization, so the object writes all
   // three members and the member count in the header has to say three. The count and the members
   // themselves are decided by separate code, and this is what catches them disagreeing.
   //
   // The read then consumes the skipped member's value without assigning it.
   "a parse-only meta::skip writes every member"_test = [] {
      parse_skipped_t obj{7, 2.5, "written"};
      std::string s{};
      expect(not glz::write_beve(obj, s));

      parse_skipped_t restored{};
      expect(!glz::read_beve(restored, s));
      expect(restored.a == 7);
      expect(restored.skipped_on_parse == 0.0);
      expect(restored.s == "written");
   };
};

suite set_tests = [] {
   "unordered_set<string>"_test = [] {
      std::unordered_set<std::string> set{"one", "two", "three"};

      std::string s{};
      expect(not glz::write_beve(set, s));

      set.clear();

      expect(!glz::read_beve(set, s));
      expect(set.contains("one"));
      expect(set.contains("two"));
      expect(set.contains("three"));
   };

   "unordered_set<uint32_t>"_test = [] {
      std::unordered_set<uint32_t> set{0, 1, 2};

      std::string s{};
      expect(not glz::write_beve(set, s));

      set.clear();

      expect(!glz::read_beve(set, s));
      expect(set.contains(0));
      expect(set.contains(1));
      expect(set.contains(2));
   };

   "set<string>"_test = [] {
      std::set<std::string> set{"one", "two", "three"};

      std::string s{};
      expect(not glz::write_beve(set, s));

      set.clear();

      expect(!glz::read_beve(set, s));
      expect(set.contains("one"));
      expect(set.contains("two"));
      expect(set.contains("three"));
   };

   "set<uint32_t>"_test = [] {
      std::set<uint32_t> set{0, 1, 2};

      std::string s{};
      expect(not glz::write_beve(set, s));

      set.clear();

      expect(!glz::read_beve(set, s));
      expect(set.contains(0));
      expect(set.contains(1));
      expect(set.contains(2));
   };
};

suite bitset = [] {
   "bitset"_test = [] {
      std::bitset<8> b = 0b10101010;

      std::string s{};
      expect(not glz::write_beve(b, s));

      b.reset();
      expect(!glz::read_beve(b, s));
      expect(b == 0b10101010);
   };

   "bitset16"_test = [] {
      std::bitset<16> b = 0b10010010'00000010;

      std::string s{};
      expect(not glz::write_beve(b, s));

      b.reset();
      expect(!glz::read_beve(b, s));
      expect(b == 0b10010010'00000010);
   };
};

suite array_bool_tests = [] {
   "array_bool_13"_test = [] {
      std::array<bool, 13> arr = {true, false, true, true, false, false, true, false, true, false, true, true, false};

      std::string s{};
      expect(not glz::write_beve(arr, s));

      std::array<bool, 13> arr2{};
      expect(!glz::read_beve(arr2, s));
      expect(arr == arr2);
   };

   "array_bool_8"_test = [] {
      std::array<bool, 8> arr = {true, false, true, false, true, false, true, false};

      std::string s{};
      expect(not glz::write_beve(arr, s));

      std::array<bool, 8> arr2{};
      expect(!glz::read_beve(arr2, s));
      expect(arr == arr2);
   };

   "array_bool_1"_test = [] {
      std::array<bool, 1> arr = {true};

      std::string s{};
      expect(not glz::write_beve(arr, s));

      std::array<bool, 1> arr2{};
      expect(!glz::read_beve(arr2, s));
      expect(arr == arr2);
   };
};

struct nested_bool_array
{
   int id{};
   std::array<bool, 13> flags{};
   std::string name{};

   bool operator==(const nested_bool_array&) const = default;
};

suite nested_array_bool_tests = [] {
   "nested_array_bool"_test = [] {
      nested_bool_array obj{
         42, {true, false, true, true, false, false, true, false, true, false, true, true, false}, "test"};

      std::string s{};
      expect(not glz::write_beve(obj, s));

      nested_bool_array obj2{};
      expect(!glz::read_beve(obj2, s));
      expect(obj == obj2);
   };
};

struct key_reflection
{
   int i = 287;
   double d = 3.14;
   std::string hello = "Hello World";
   std::array<uint64_t, 3> arr = {1, 2, 3};
};

template <>
struct glz::meta<key_reflection>
{
   static constexpr std::string_view name = "key_reflection";
   using T = key_reflection;
   static constexpr auto value = object(&T::i, //
                                        &T::d, //
                                        &T::hello, //
                                        &T::arr //
   );
};

suite key_reflection_tests = [] {
   "reflect keys from glz::meta"_test = [] {
      std::string s;
      key_reflection obj{};
      expect(not glz::write_beve(obj, s));

      obj.i = 0;
      obj.d = 0;
      obj.hello = "";
      obj.arr = {};
      expect(!glz::read_beve(obj, s));

      expect(obj.i == 287);
      expect(obj.d == 3.14);
      expect(obj.hello == "Hello World");
      expect(obj.arr == std::array<uint64_t, 3>{1, 2, 3});
   };
};

struct header_t
{
   bool valid{};
   std::string description{};

   struct glaze
   {
      using T = header_t;
      static constexpr auto value = glz::object(&T::valid, &T::description);
   };
};

struct signal_t
{
   header_t header{};
   std::vector<double> v_f64;
   std::vector<uint8_t> v_u8;

   struct glaze
   {
      using T = signal_t;
      static constexpr auto value = glz::object(&T::header, &T::v_f64, &T::v_u8);
   };
};

suite signal_tests = [] {
   "signal"_test = [] {
      std::string s;
      signal_t obj{{true, "header description"}, {1.0, 2.0}, {1, 2, 3, 4, 5}};
      expect(not glz::write_beve(obj, s));

      obj = {};
      expect(!glz::read_beve(obj, s));

      expect(obj.header.valid == true);
      expect(obj.header.description == "header description");
      expect(obj.v_f64 == std::vector{1.0, 2.0});
      expect(obj.v_u8 == std::vector<uint8_t>{1, 2, 3, 4, 5});
   };
};

suite vector_tests = [] {
   "std::vector<uint8_t>"_test = [] {
      auto scoped = trace.scope("test std::vector<uint8_t>");
      std::string s;
      static constexpr auto n = 10000;
      std::vector<uint8_t> v(n);

      std::mt19937_64 gen{};

      for (auto i = 0; i < n; ++i) {
         v[i] = uint8_t(std::uniform_int_distribution<uint16_t>{0, 255}(gen));
      }

      auto copy = v;

      expect(not glz::write_beve(v, s));

      v.clear();

      expect(!glz::read_beve(v, s));

      expect(v == copy);
   };

   "std::vector<uint16_t>"_test = [] {
      auto scoped = trace.scope("test std::vector<uint16_t>");
      std::string s;
      static constexpr auto n = 10000;
      std::vector<uint16_t> v(n);

      std::mt19937_64 gen{};

      for (auto i = 0; i < n; ++i) {
         v[i] = std::uniform_int_distribution<uint16_t>{(std::numeric_limits<uint16_t>::min)(),
                                                        (std::numeric_limits<uint16_t>::max)()}(gen);
      }

      auto copy = v;

      expect(not glz::write_beve(v, s));

      v.clear();

      expect(!glz::read_beve(v, s));

      expect(v == copy);
   };

   "std::vector<float>"_test = [] {
      auto scoped = trace.async_scope("test std::vector<float>");
      std::string s;
      static constexpr auto n = 10000;
      std::vector<float> v(n);

      std::mt19937_64 gen{};

      for (auto i = 0; i < n; ++i) {
         v[i] = std::uniform_real_distribution<float>{(std::numeric_limits<float>::min)(),
                                                      (std::numeric_limits<float>::max)()}(gen);
      }

      auto copy = v;

      expect(not glz::write_beve(v, s));

      v.clear();

      expect(!glz::read_beve(v, s));

      expect(v == copy);
   };

   "std::vector<double>"_test = [] {
      auto scoped = trace.async_scope("test std::vector<double>");
      std::string s;
      static constexpr auto n = 10000;
      std::vector<double> v(n);

      std::mt19937_64 gen{};

      for (auto i = 0; i < n; ++i) {
         v[i] = std::uniform_real_distribution<double>{(std::numeric_limits<double>::min)(),
                                                       (std::numeric_limits<double>::max)()}(gen);
      }

      auto copy = v;

      expect(not glz::write_beve(v, s));

      v.clear();

      expect(!glz::read_beve(v, s));

      expect(v == copy);
   };
};

suite file_write_read_tests = [] {
   "file_write_read"_test = [] {
      std::string s;
      static constexpr auto n = 10000;
      std::vector<uint8_t> v(n);

      std::mt19937_64 gen{};

      for (auto i = 0; i < n; ++i) {
         v[i] = uint8_t(std::uniform_int_distribution<uint16_t>{0, 255}(gen));
      }

      auto copy = v;

      expect(!glz::write_file_beve(v, "file_read_write.beve", s));

      v.clear();

      expect(!glz::read_file_beve(v, "file_read_write.beve", s));

      expect(v == copy);
   };
};

struct something_t
{
   std::vector<double> data;

   struct glaze
   {
      using T = something_t;
      static constexpr auto value = glz::object(&T::data);
   };
};

suite glz_obj_tests = [] {
   "glz::obj"_test = [] {
      std::string s;
      std::vector<double> data;
      expect(not glz::write_beve(glz::obj{"data", data}, s));

      something_t obj;
      expect(!glz::read_beve(obj, s));
      expect(obj.data == data);
   };

   // Every string-like key is written under the object's string-key header. (Other keys are rejected at
   // compile time; see tests/beve_obj_key_rejection.)
   "glz::obj string key kinds"_test = [] {
      const std::string owned = "owned";
      const std::string_view view = "view";
      const char* pointer = "pointer";
      const auto value = glz::obj{"literal", 1, owned, 2, view, 3, pointer, 4};

      std::string s;
      expect(not glz::write_beve(value, s));
      expect(glz::beve_size(value) == s.size());

      std::string json;
      expect(not glz::beve_to_json(s, json));
      expect(json == R"({"literal":1,"owned":2,"view":3,"pointer":4})") << json;

      std::map<std::string, int> read{};
      expect(not glz::read_beve(read, s));
      expect(read == std::map<std::string, int>{{"literal", 1}, {"owned", 2}, {"view", 3}, {"pointer", 4}});
   };

   "glz::obj_copy string key kinds"_test = [] {
      const auto value = glz::obj_copy{"literal", 1, std::string{"owned"}, 2, std::string_view{"view"}, 3};

      std::string s;
      expect(not glz::write_beve(value, s));
      expect(glz::beve_size(value) == s.size());

      std::string json;
      expect(not glz::beve_to_json(s, json));
      expect(json == R"({"literal":1,"owned":2,"view":3})") << json;
   };

   "glz::obj nested"_test = [] {
      std::string s;
      expect(not glz::write_beve(glz::obj{"outer", glz::obj{"inner", true}, "n", 5}, s));

      std::string json;
      expect(not glz::beve_to_json(s, json));
      expect(json == R"({"outer":{"inner":true},"n":5})") << json;
   };
};

struct reflectable_t
{
   int x{1};
   int y{2};
   int z{3};

   constexpr bool operator==(const reflectable_t&) const noexcept = default;
};

static_assert(glz::reflectable<reflectable_t>);

suite reflection_test = [] {
   "reflectable_t"_test = [] {
      std::string s;
      reflectable_t obj{};
      expect(not glz::write_beve(obj, s));

      reflectable_t compare{};
      expect(!glz::read_beve(compare, s));
      expect(compare == obj);
   };
};

struct my_example
{
   int i = 287;
   double d = 3.14;
   std::string hello = "Hello World";
   std::array<uint64_t, 3> arr = {1, 2, 3};
   std::map<std::string, int> map{{"one", 1}, {"two", 2}};

   bool operator==(const my_example& other) const noexcept = default;
};

suite example_reflection_test = [] {
   "example_reflection"_test = [] {
      std::string s;
      my_example obj{};
      expect(not glz::write_beve(obj, s));

      my_example compare{};
      compare.i = 0;
      compare.d = 0.0;
      compare.hello = "";
      compare.arr = {0, 0, 0};
      compare.map.clear();
      expect(!glz::read_beve(compare, s));
      expect(compare == obj);
   };
};

struct untagged_bounds_inner
{
   int x{};
   struct glaze
   {
      using T = untagged_bounds_inner;
      static constexpr auto value = glz::object("x", &T::x);
   };
};

struct untagged_bounds_outer
{
   untagged_bounds_inner a{};
   struct glaze
   {
      using T = untagged_bounds_outer;
      static constexpr auto value = glz::object("a", &T::a);
   };
};

suite example_reflection_without_keys_test = [] {
   "example_reflection_without_keys"_test = [] {
      std::string without_keys;
      my_example obj{.i = 55, .d = 3.14, .hello = "happy"};
      constexpr auto options = glz::opt_true<glz::opts{.format = glz::BEVE}, glz::structs_as_arrays_opt_tag{}>;
      expect(not glz::write<options>(obj, without_keys));

      std::string with_keys;
      expect(not glz::write_beve(obj, with_keys));

      expect(without_keys.find("hello") == std::string::npos);
      expect(with_keys.find("hello") != std::string::npos);
      expect(without_keys != with_keys);

      obj = {};
      expect(!glz::read<options>(obj, without_keys));

      expect(obj.i == 55);
      expect(obj.d == 3.14);
      expect(obj.hello == "happy");
   };

   "example_reflection_without_keys_function_wrappers"_test = [] {
      std::string without_keys;
      my_example obj{.i = 55, .d = 3.14, .hello = "happy"};
      expect(not glz::write_beve_untagged(obj, without_keys));

      std::string with_keys;
      expect(not glz::write_beve(obj, with_keys));

      expect(without_keys.find("hello") == std::string::npos);
      expect(with_keys.find("hello") != std::string::npos);
      expect(without_keys != with_keys);

      obj = {};
      expect(!glz::read_beve_untagged(obj, without_keys));

      expect(obj.i == 55);
      expect(obj.d == 3.14);
      expect(obj.hello == "happy");
   };

   "read_beve_untagged"_test = [] {
      my_example obj{.i = 42, .d = 2.718, .hello = "world"};
      auto encoded = glz::write_beve_untagged(obj);
      expect(encoded.has_value());

      my_example decoded{};
      auto ec = glz::read_beve_untagged(decoded, *encoded);
      expect(!ec);

      expect(decoded.i == 42);
      expect(decoded.d == 2.718);
      expect(decoded.hello == "world");
   };

   "read_beve_untagged truncated nested struct"_test = [] {
      untagged_bounds_outer obj{};
      obj.a.x = 7;
      auto encoded = glz::write_beve_untagged(obj);
      expect(encoded.has_value());

      // Keep only the outer generic_array header (tag + compressed count) so the
      // nested struct member begins exactly at end-of-input. Read through an
      // exact-size, non-padded string_view so an over-read lands past the buffer.
      std::vector<char> truncated(encoded->begin(), encoded->begin() + 2);
      std::string_view buffer{truncated.data(), truncated.size()};

      untagged_bounds_outer decoded{};
      auto ec = glz::read_beve_untagged(decoded, buffer);
      expect(bool(ec));
   };
};

suite my_struct_without_keys_test = [] {
   "my_struct_without_keys"_test = [] {
      std::string without_keys;
      my_struct obj{.i = 55, .d = 3.14, .hello = "happy"};
      constexpr auto options = glz::opt_true<glz::opts{.format = glz::BEVE}, glz::structs_as_arrays_opt_tag{}>;
      expect(not glz::write<options>(obj, without_keys));

      std::string with_keys;
      expect(not glz::write_beve(obj, with_keys));

      expect(without_keys.find("hello") == std::string::npos);
      expect(with_keys.find("hello") != std::string::npos);
      expect(without_keys != with_keys);

      obj = {};
      expect(!glz::read<options>(obj, without_keys));

      expect(obj.i == 55);
      expect(obj.d == 3.14);
      expect(obj.hello == "happy");
   };
};

namespace variants
{
   struct A
   {
      uint8_t a{};

      auto operator<=>(const A&) const = default;
   };

   struct A1
   {
      std::map<uint8_t, uint64_t> a{};

      auto operator<=>(const A1&) const = default;
   };

   struct B
   {
      uint8_t b{};
      A1 a{};

      auto operator<=>(const B&) const = default;
   };

   struct C
   {
      bool is_a{};
      std::map<uint8_t, std::variant<A, B>> a{};
   };

   class D
   {
     public:
      C c{};
   };

   suite variants = [] {
      "variants"_test = [] {
         std::vector<uint8_t> out;
         D d{};
         expect(not glz::write<glz::opt_true<glz::opts{.format = glz::BEVE}, glz::structs_as_arrays_opt_tag{}>>(
            d, out)); // testing compilation
      };

      "legacy out-of-range variant index is rejected"_test = [] {
         // Version 1 encoded a variant as the type-tag extension (0x0E) followed by a positional
         // index. Version 2 no longer emits this, but the retained legacy read path must still
         // reject an out-of-range index.
         using V = std::variant<int32_t, double>;
         std::string legacy{};
         legacy.push_back(static_cast<char>(0x0E)); // tag::extensions | variant subtype
         legacy.push_back(static_cast<char>(7 << 2)); // compressed index 7, past the two alternatives
         V in{};
         expect(glz::read_beve(in, legacy).ec == glz::error_code::no_matching_variant_type);
      };
   };
}

struct empty_t
{
   struct glaze
   {
      using T = empty_t;
      static constexpr auto value = glz::object();
   };
};

suite empty_object_test = [] {
   "empty_object"_test = [] {
      std::string s;
      empty_t empty{};
      expect(not glz::write_beve(empty, s));

      empty_t obj;
      expect(!glz::read_beve(obj, s));
   };
};

enum class sub : uint8_t { START, END, UPDATE_ITEM, UPDATE_PRICE };

struct A
{
   sub b;

   struct glaze
   {
      using T = A;
      static constexpr auto value = glz::object("b", &T::b);
   };
};

suite sub_enum = [] {
   "sub_enum"_test = [] {
      A obj{.b = sub::END};
      std::string s{};
      expect(not glz::write_beve(obj, s));

      obj = {};
      expect(!glz::read_beve(obj, s));
      expect(obj.b == sub::END);
   };
};

suite glz_text_tests = [] {
   "glz_text"_test = [] {
      glz::text text = "Hello World";
      std::string out{};
      expect(not glz::write_beve(text, out));

      text.str.clear();
      expect(!glz::read_beve(text, out));
      expect(text.str == "Hello World");
   };
};

suite beve_custom_key_tests = [] {
   "map ModuleID"_test = [] { verify_map_roundtrip<ModuleID>(); };
   "map CastModuleID"_test = [] { verify_map_roundtrip<CastModuleID>(); };

   "unordered_map ModuleID"_test = [] { verify_unordered_map_roundtrip<ModuleID>(); };
   "unordered_map CastModuleID"_test = [] { verify_unordered_map_roundtrip<CastModuleID>(); };

   "no_header ModuleID"_test = [] { verify_no_header_raw_bytes<ModuleID>(); };
   "no_header CastModuleID"_test = [] { verify_no_header_raw_bytes<CastModuleID>(); };

   "vector pair ModuleID"_test = [] { verify_vector_pair_roundtrip<ModuleID>(); };
   "vector pair CastModuleID"_test = [] { verify_vector_pair_roundtrip<CastModuleID>(); };

   // A key whose glz::meta value is itself meta-wrapped resolves through every level to the integer.
   "map NestedModuleID"_test = [] { verify_map_roundtrip<NestedModuleID>(); };
   "map NestedCastModuleID"_test = [] { verify_map_roundtrip<NestedCastModuleID>(); };

   "unordered_map NestedModuleID"_test = [] { verify_unordered_map_roundtrip<NestedModuleID>(); };
   "unordered_map NestedCastModuleID"_test = [] { verify_unordered_map_roundtrip<NestedCastModuleID>(); };

   "vector pair NestedModuleID"_test = [] { verify_vector_pair_roundtrip<NestedModuleID>(); };
   "vector pair NestedCastModuleID"_test = [] { verify_vector_pair_roundtrip<NestedCastModuleID>(); };

   "map NestedSignedID"_test = [] {
      const std::map<NestedSignedID, int> src{{NestedSignedID{{-5}}, 1}, {NestedSignedID{{7}}, 2}};

      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      expect(static_cast<uint8_t>(buffer[0]) == 0x4B); // object with 4-byte signed integer keys

      std::map<NestedSignedID, int> dst{};
      expect(!glz::read_beve(dst, buffer));
      expect(dst == src);

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"({"-5":1,"7":2})") << json;
   };

   // An enum key encodes as its underlying integer, under the same integer key header. (Floating-point
   // and bool keys, which have no BEVE key type, are rejected at compile time: see beve_key_rejection.)
   "map enum key"_test = [] {
      const std::map<sub, int> src{{sub::END, 1}, {sub::UPDATE_PRICE, 3}};

      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      expect(static_cast<uint8_t>(buffer[0]) == 0x13); // object with 1-byte unsigned integer keys

      std::map<sub, int> dst{};
      expect(!glz::read_beve(dst, buffer));
      expect(dst == src);

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"({"1":1,"3":3})") << json;
   };
};

// A key that is neither a string nor an integer cannot be a BEVE object key, so the container is
// given its own to/from specializations (the pattern documented in docs/binary.md).
struct CompositeKey
{
   int id{};
   std::string name{};
   bool operator==(const CompositeKey&) const = default;
};

template <>
struct std::hash<CompositeKey>
{
   size_t operator()(const CompositeKey& k) const noexcept
   {
      return std::hash<int>{}(k.id) ^ (std::hash<std::string>{}(k.name) << 1);
   }
};

using composite_key_map = std::unordered_map<CompositeKey, int>;

struct CompositeKeyEntry
{
   CompositeKey key{};
   int value{};
};

static_assert(!glz::beve_headerless_writable<CompositeKey>);

template <>
struct glz::to<glz::BEVE, composite_key_map>
{
   template <auto Opts>
   static void op(const composite_key_map& value, is_context auto&& ctx, auto&& b, auto& ix)
   {
      std::vector<CompositeKeyEntry> entries{};
      entries.reserve(value.size());
      for (const auto& [k, v] : value) {
         entries.push_back({k, v});
      }
      serialize<BEVE>::op<Opts>(entries, ctx, b, ix);
   }
};

template <>
struct glz::from<glz::BEVE, composite_key_map>
{
   template <auto Opts>
   static void op(composite_key_map& value, is_context auto&& ctx, auto&& it, auto end)
   {
      std::vector<CompositeKeyEntry> entries{};
      parse<BEVE>::op<Opts>(entries, ctx, it, end);
      if (bool(ctx.error)) {
         return;
      }
      value.clear();
      for (auto& e : entries) {
         value.emplace(std::move(e.key), e.value);
      }
   }
};

suite beve_composite_key_tests = [] {
   "composite key map via container specialization"_test = [] {
      const composite_key_map src{{{1, "one"}, 1}, {{2, "two"}, 2}};

      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      composite_key_map dst{};
      expect(!glz::read_beve(dst, buffer));
      expect(dst == src);

      buffer.clear();
      expect(not glz::write_beve_untagged(src, buffer));
      dst.clear();
      expect(!glz::read_beve_untagged(dst, buffer));
      expect(dst == src);
   };
};

suite beve_to_json_tests = [] {
   "beve_to_json bool"_test = [] {
      bool b = true;
      std::string buffer{};
      expect(not glz::write_beve(b, buffer));

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"(true)");
   };

   "beve_to_json float"_test = [] {
      float v = 3.14f;
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"(3.14)") << json;
      float res{};
      expect(!glz::read_json(res, json));
      expect(v == res);
   };

   "beve_to_json string"_test = [] {
      std::string v = "Hello World";
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"("Hello World")") << json;
   };

   "beve_to_json rejects control characters by default"_test = [] {
      // A control byte is legal in a BEVE string but cannot be written as JSON without \uXXXX.
      // The default refuses it rather than emitting bytes that will not re-parse, so the caller
      // gets a signal instead of a malformed document.
      std::map<std::string, std::string> v = {{std::string("k\001"), std::string("a\001b")}};
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(glz::beve_to_json(buffer, json).ec == glz::error_code::invalid_control_character);
   };

   "beve_to_json escapes control characters when asked"_test = [] {
      // escape_control_characters opts into carrying them across. Covers a value and a map key.
      std::map<std::string, std::string> v = {{std::string("k\001"), std::string("a\001b")}};
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json<beve_escape_opts{}>(buffer, json));
      expect(json == "{\"k\\u0001\":\"a\\u0001b\"}") << json;
      std::map<std::string, std::string> round_trip{};
      expect(!glz::read_json(round_trip, json)) << json;
      expect(round_trip == v);
   };

   "beve_to_json passes through control characters that have a short escape"_test = [] {
      // The default refuses only control characters with no two-character JSON escape. Backspace,
      // tab, newline, form feed and carriage return have one, so they keep converting normally.
      // The reject sits in the else of the escape table lookup and cannot see them. The long
      // value puts the run past the scalar tail and into the writer's block scan, which rejects
      // at a separate site.
      const std::string shorts = "\b\t\n\f\r";
      std::map<std::string, std::string> v = {{"k" + shorts, shorts},
                                              {"long", std::string(64, 'a') + shorts + std::string(64, 'b')}};
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json(buffer, json)) << json;
      expect(json.find("\\b\\t\\n\\f\\r") != std::string::npos) << json;
      expect(json.find_first_of(shorts) == std::string::npos) << json;

      std::map<std::string, std::string> round_trip{};
      expect(!glz::read_json(round_trip, json)) << json;
      expect(round_trip == v);
   };

   "beve_to_json std::map"_test = [] {
      std::map<std::string, int> v = {{"first", 1}, {"second", 2}, {"third", 3}};
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"({"first":1,"second":2,"third":3})") << json;

      expect(!glz::beve_to_json<glz::opts{.prettify = true}>(buffer, json));
      expect(json == //
             R"({
   "first": 1,
   "second": 2,
   "third": 3
})") << json;
   };

   "beve_to_json std::vector<int32_t>"_test = [] {
      std::vector<int32_t> v = {1, 2, 3, 4, 5};
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"([1,2,3,4,5])") << json;
   };

   "beve_to_json std::vector<double>"_test = [] {
      std::vector<double> v = {1.0, 2.0, 3.0, 4.0, 5.0};
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"([1,2,3,4,5])") << json;
   };

   "beve_to_json std::vector<bool>"_test = [] {
      for (const std::vector<bool>& v :
           {std::vector<bool>{}, std::vector<bool>{true, false, true},
            std::vector<bool>{true, false, false, true, false, false, true, false, true}}) {
         std::string buffer{};
         expect(not glz::write_beve(v, buffer));

         std::string json{};
         expect(!glz::beve_to_json(buffer, json));
         expect(json == glz::write_json(v).value()) << json;
      }

      std::string json{};
      // three bools with a set padding bit
      expect(glz::beve_to_json(std::string{"\x1c\x0c\x0d"}, json).ec == glz::error_code::syntax_error);
      // nine bools need two bytes
      expect(glz::beve_to_json(std::string{"\x1c\x24\xff"}, json).ec == glz::error_code::unexpected_end);
   };

   "beve_to_json std::vector<std::string>"_test = [] {
      std::vector<std::string> v = {"one", "two", "three"};
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"(["one","two","three"])") << json;
   };

   "beve_to_json std::tuple<int, std::string>"_test = [] {
      std::tuple<int, std::string> v = {99, "spiders"};
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"([99,"spiders"])") << json;
   };

   // An empty buffer holds no value, and no value is not a JSON document. The conversion used to
   // report success while producing nothing.
   "beve_to_json requires a value"_test = [] {
      std::string json{};
      expect(glz::beve_to_json(std::string_view{}, json).ec == glz::error_code::unexpected_end);
   };

   // Several values in one buffer convert to one JSON document per line. A delimiter tag writes
   // that newline; without one the converter writes it, rather than running the two documents
   // together into text that is no longer JSON.
   "beve_to_json separates several values"_test = [] {
      std::string delimited{};
      expect(not glz::write_beve_append(1, delimited));
      expect(not glz::write_beve_append_with_delimiter(2, delimited));

      std::string json{};
      expect(not glz::beve_to_json(delimited, json));
      expect(json == "1\n2") << json;

      std::string concatenated{};
      expect(not glz::write_beve_append(1, concatenated));
      expect(not glz::write_beve_append(2, concatenated));

      expect(not glz::beve_to_json(concatenated, json));
      expect(json == "1\n2") << json;
   };

   // dump() does not bounds check a buffer it cannot grow, so the converter reserves every write.
   "beve_to_json fixed buffer"_test = [] {
      std::vector<std::vector<int>> v{{}, {}};
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::array<char, 64> room{};
      const auto ec = glz::beve_to_json(buffer, room);
      expect(not ec);
      // count carries the written length, which a fixed-size buffer has no other way to learn
      expect(std::string_view{room.data(), ec.count} == "[[],[]]");

      // Nested arrays write nothing but structural characters, the writes that used to go
      // unchecked, so they overflow a small buffer without ever reaching a value writer.
      std::array<char, 2> cramped{};
      expect(glz::beve_to_json(buffer, cramped).ec == glz::error_code::buffer_overflow);
   };

   "beve_to_json std::variant<int, std::string>"_test = [] {
      std::variant<int, std::string> v = 99;
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"(99)") << json;
   };

   "beve_to_json std::variant<int, std::string> prettify"_test = [] {
      std::variant<int, std::string> v = 99;
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json<glz::opts{.prettify = true}>(buffer, json));
      expect(json == //
             R"(99)")
         << json;
   };

   "beve_to_json std::complex<float>"_test = [] {
      std::complex<float> v{1.f, 2.f};
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"([1,2])") << json;
   };

   "beve_to_json std::vector<std::complex<float>>"_test = [] {
      std::vector<std::complex<float>> v{{1.f, 2.f}, {2.f, 3.f}};
      std::string buffer{};
      expect(not glz::write_beve(v, buffer));

      std::string json{};
      expect(!glz::beve_to_json(buffer, json));
      expect(json == R"([[1,2],[2,3]])") << json;
   };
};

suite merge_tests = [] {
   "merge"_test = [] {
      my_struct v{};

      const auto bin = glz::write_beve(glz::merge{glz::obj{"a", v}, glz::obj{"c", "d"}}).value_or("error");

      std::string json{};
      expect(!glz::beve_to_json(bin, json));
      expect(json == R"({"a":{"i":287,"d":3.14,"hello":"Hello World","arr":[1,2,3]},"c":"d"})") << json;
   };
};

struct path_test_struct
{
   uint32_t i{0};
   std::filesystem::path p{"./my_path"};
};

template <>
struct glz::meta<path_test_struct>
{
   using T = path_test_struct;
   static constexpr auto value = object(&T::i, &T::p);
};

suite filesystem_tests = [] {
   "std::filesystem::path"_test = [] {
      std::filesystem::path p{"./my_path"};
      std::string buffer = glz::write_beve(p).value_or("error");

      p = "./bogus";
      expect(!glz::read_beve(p, buffer));
      expect(p.string() == "./my_path");
   };

   "path_test_struct"_test = [] {
      path_test_struct obj{};
      std::string buffer = glz::write_beve(obj).value_or("error");

      obj.p.clear();
      expect(!glz::read_beve(obj, buffer));
      expect(obj.p == "./my_path");
   };

   "non-ASCII path round-trips as UTF-8"_test = [] {
      const std::filesystem::path latin1{u8"C:/Z\u00FCrich.txt"};
      const auto latin1_buffer = glz::write_beve(latin1).value_or("error");
      expect(latin1_buffer.find("\xC3\xBC") != std::string::npos);

      std::filesystem::path latin1_out{};
      expect(!glz::read_beve(latin1_out, latin1_buffer));
      expect(latin1_out == latin1);

      const std::filesystem::path supplementary{u8"C:/\U0001F600.txt"};
      const auto supplementary_buffer = glz::write_beve(supplementary).value_or("error");

      std::filesystem::path supplementary_out{};
      expect(!glz::read_beve(supplementary_out, supplementary_buffer));
      expect(supplementary_out == supplementary);
   };

#ifdef _WIN32
   "invalid UTF-8 paths report invalid_utf8"_test = [] {
      const auto make_unpaired = [](wchar_t surrogate) {
         return std::filesystem::path{std::wstring{L"C:/bad_"} + surrogate};
      };

      const auto high = glz::write_beve(make_unpaired(wchar_t(0xD800)));
      expect(!high.has_value());
      expect(high.error().ec == glz::error_code::invalid_utf8);

      const auto low = glz::write_beve(make_unpaired(wchar_t(0xDC00)));
      expect(!low.has_value());
      expect(low.error().ec == glz::error_code::invalid_utf8);

      // the BEVE reader takes the string payload straight from the wire, so the path assignment is
      // the only thing standing between malformed input and a path built from it
      const auto malformed = glz::write_beve(std::string{"C:/\xFF.txt"}).value_or("error");
      std::filesystem::path out{};
      expect(glz::read_beve(out, malformed) == glz::error_code::invalid_utf8);
   };
#endif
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
      expect(not glz::write_beve(arr, s));
      std::memset(arr, 0, 4 * sizeof(uint32_t));
      expect(arr[0] == 0);
      expect(!glz::read_beve(arr, s));
      expect(arr[0] == 1);
      expect(arr[1] == 2);
      expect(arr[2] == 3);
      expect(arr[3] == 4);
   };

   "const double c array"_test = [] {
      const double arr[4] = {1.1, 2.2, 3.3, 4.4};
      std::string s{};
      expect(not glz::write_beve(arr, s));
   };

   "double c array"_test = [] {
      double arr[4] = {1.1, 2.2, 3.3, 4.4};
      std::string s{};
      expect(not glz::write_beve(arr, s));
      std::memset(arr, 0, 4 * sizeof(double));
      expect(arr[0] == 0.0);
      expect(!glz::read_beve(arr, s));
      expect(arr[0] == 1.1);
      expect(arr[1] == 2.2);
      expect(arr[2] == 3.3);
      expect(arr[3] == 4.4);
   };

   "struct_c_arrays"_test = [] {
      struct_c_arrays obj{};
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

suite error_outputs = [] {
   "valid"_test = [] {
      std::string v = "Hello World";
      std::vector<std::byte> buffer{};
      expect(not glz::write_beve(v, buffer));
      buffer.emplace_back(std::byte('\0'));
      v.clear();
      auto ec = glz::read_beve(v, buffer);
      expect(ec == glz::error_code::none);
      [[maybe_unused]] auto err = glz::format_error(ec, buffer);
   };

   "invalid"_test = [] {
      std::string v = "Hello World";
      std::string buffer{};
      expect(not glz::write_beve(int{5}, buffer));

      auto ec = glz::read_beve(v, buffer);
      expect(ec != glz::error_code::none);
      buffer.clear();
      [[maybe_unused]] auto err = glz::format_error(ec, buffer);
      expect(err == "index 0: syntax_error") << err;
   };

   "invalid with buffer"_test = [] {
      std::string v = "Hello World";
      std::string buffer{};
      expect(not glz::write_beve(int{5}, buffer));

      auto ec = glz::read_beve(v, buffer);
      expect(ec != glz::error_code::none);
      [[maybe_unused]] auto err = glz::format_error(ec, buffer);
   };

   "truncated buffer reports only the index"_test = [] {
      // BEVE is binary, so a formatted error must not print the buffer as a line of text.
      std::map<std::string, int> value{{"a", 1}, {"b", 2}};
      auto buffer = glz::write_beve(value).value();
      buffer.pop_back();
      auto ec = glz::read_beve(value, buffer);
      expect(ec.ec == glz::error_code::unexpected_end);
      const auto err = glz::format_error(ec, buffer);
      expect(err.starts_with("index ") && err.find('\n') == std::string::npos) << err;
   };
};

struct partial_struct
{
   std::string string{};
   int32_t integer{};
};

struct full_struct
{
   std::string skip_me{};
   std::string string{};
   int32_t integer{};
   std::vector<int> more_data_to_ignore{};
};

struct Header
{
   std::string id{};
   std::string type{};
};

template <>
struct glz::meta<Header>
{
   static constexpr auto partial_read = true;
};

suite read_allocated_tests = [] {
   static constexpr glz::opts partial{.format = glz::BEVE, .partial_read = true};

   "partial_read tuple"_test = [] {
      std::tuple<std::string, int, std::string> input{"hello", 88, "a string we don't care about"};
      auto s = glz::write_beve(input).value_or("error");
      std::tuple<std::string, int> obj{};
      auto ec = glz::read<partial>(obj, s);
      expect(!ec) << glz::format_error(ec, s);
      expect(std::get<0>(obj) == "hello");
      expect(std::get<1>(obj) == 88);
   };

   "partial_read vector<int>"_test = [] {
      std::vector<int> input{1, 2, 3, 4, 5};
      auto s = glz::write_beve(input).value_or("error");
      std::vector<int> v(2);
      expect(!glz::read<partial>(v, s));
      expect(v.size() == 2);
      expect(v[0] == 1);
      expect(v[1] == 2);
   };

   "partial_read vector<string>"_test = [] {
      std::vector<std::string> input{"1", "2", "3", "4", "5"};
      auto s = glz::write_beve(input).value_or("error");
      std::vector<std::string> v(2);
      expect(!glz::read<partial>(v, s));
      expect(v.size() == 2);
      expect(v[0] == "1");
      expect(v[1] == "2");
   };

   "partial_read map"_test = [] {
      std::map<std::string, int> input{{"1", 1}, {"2", 2}, {"3", 3}};
      auto s = glz::write_beve(input).value_or("error");
      std::map<std::string, int> obj{{"2", 0}};
      expect(!glz::read<partial>(obj, s));
      expect(obj.size() == 1);
      expect(obj.at("2") = 2);
   };

   "partial_read partial_struct"_test = [] {
      full_struct input{"garbage", "ha!", 400, {1, 2, 3}};
      auto s = glz::write_beve(input).value_or("error");
      partial_struct obj{};
      expect(!glz::read<glz::opts{.format = glz::BEVE, .error_on_unknown_keys = false, .partial_read = true}>(obj, s));
      expect(obj.string == "ha!");
      expect(obj.integer == 400);
   };

   "partial_read"_test = [] {
      Header input{"51e2affb", "message_type"};
      auto buf = glz::write_beve(input).value_or("error");
      Header h{};
      expect(!glz::read_beve(h, buf));
      expect(h.id == "51e2affb");
      expect(h.type == "message_type");
   };

   "partial read unknown key 2"_test = [] {
      Header input{"51e2affb", "message_type"};
      auto buf = glz::write_beve(input).value_or("error");
      Header h{};
      expect(!glz::read<glz::opts{.format = glz::BEVE, .error_on_unknown_keys = false}>(h, buf));
      expect(h.id == "51e2affb");
      expect(h.type == "message_type");
   };
};

int main()
{
   trace.begin("binary_test");
   write_tests();
   aligned_typed_array_tests();
   bench();
   test_partial();
   file_include_test();
   container_types();

   trace.end("binary_test");
   const auto ec = glz::write_file_json(trace, "binary_test.trace.json", std::string{});
   if (ec) {
      std::cerr << "trace output failed\n";
   }
   return 0;
}
