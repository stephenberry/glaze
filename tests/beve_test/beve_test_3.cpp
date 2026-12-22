// Glaze Library
// For the license information refer to glaze.hpp

#include "beve_test_common.hpp"

// ============ beve_size tests ============

suite beve_size_tests = [] {
   "beve_size primitive types"_test = [] {
      // Booleans: 1 byte tag
      expect(glz::beve_size(true) == size_t(1));
      expect(glz::beve_size(false) == size_t(1));

      // Numbers: 1 byte tag + sizeof(type)
      expect(glz::beve_size(int8_t{42}) == 1 + sizeof(int8_t));
      expect(glz::beve_size(uint8_t{42}) == 1 + sizeof(uint8_t));
      expect(glz::beve_size(int16_t{42}) == 1 + sizeof(int16_t));
      expect(glz::beve_size(uint16_t{42}) == 1 + sizeof(uint16_t));
      expect(glz::beve_size(int32_t{42}) == 1 + sizeof(int32_t));
      expect(glz::beve_size(uint32_t{42}) == 1 + sizeof(uint32_t));
      expect(glz::beve_size(int64_t{42}) == 1 + sizeof(int64_t));
      expect(glz::beve_size(uint64_t{42}) == 1 + sizeof(uint64_t));
      expect(glz::beve_size(float{3.14f}) == 1 + sizeof(float));
      expect(glz::beve_size(double{3.14}) == 1 + sizeof(double));
   };

   "beve_size matches actual size for primitives"_test = [] {
      auto verify = [](auto value) {
         const size_t predicted = glz::beve_size(value);
         auto buffer = glz::write_beve(value).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(true);
      verify(false);
      verify(int8_t{-128});
      verify(uint8_t{255});
      verify(int16_t{-32768});
      verify(uint16_t{65535});
      verify(int32_t{-2147483648});
      verify(uint32_t{4294967295});
      verify(int64_t{-9223372036854775807LL});
      verify(uint64_t{18446744073709551615ULL});
      verify(float{3.14159f});
      verify(double{2.718281828459045});
   };

   "beve_size strings"_test = [] {
      // Empty string: 1 byte tag + 1 byte compressed_int(0)
      expect(glz::beve_size(std::string{}) == size_t(2));

      // Short string (< 64 chars): 1 byte tag + 1 byte length + n chars
      std::string hello = "Hello";
      expect(glz::beve_size(hello) == size_t(1 + 1 + hello.size()));

      // Verify against actual serialization
      auto buffer = glz::write_beve(hello).value();
      expect(glz::beve_size(hello) == buffer.size());
   };

   "beve_size string length encoding"_test = [] {
      auto verify_string = [](size_t len) {
         std::string s(len, 'x');
         const size_t predicted = glz::beve_size(s);
         auto buffer = glz::write_beve(s).value();
         expect(predicted == buffer.size())
            << "Length " << len << ": Predicted " << predicted << ", Actual " << buffer.size();
      };

      // Test compressed int boundaries
      verify_string(0); // empty
      verify_string(1); // minimal
      verify_string(63); // max 1-byte compressed int
      verify_string(64); // min 2-byte compressed int
      verify_string(100);
      verify_string(16383); // max 2-byte compressed int
      verify_string(16384); // min 4-byte compressed int
   };

   "beve_size vectors"_test = [] {
      auto verify = [](auto vec) {
         const size_t predicted = glz::beve_size(vec);
         auto buffer = glz::write_beve(vec).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::vector<int>{});
      verify(std::vector<int>{1, 2, 3, 4, 5});
      verify(std::vector<double>{1.1, 2.2, 3.3});
      verify(std::vector<std::string>{"hello", "world"});
      verify(std::vector<bool>{true, false, true, true, false});
   };

   "beve_size arrays"_test = [] {
      auto verify = [](auto arr) {
         const size_t predicted = glz::beve_size(arr);
         auto buffer = glz::write_beve(arr).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::array<int, 5>{1, 2, 3, 4, 5});
      verify(std::array<double, 3>{1.1, 2.2, 3.3});
      verify(std::array<std::string, 2>{"hello", "world"});
   };

   "beve_size maps"_test = [] {
      auto verify = [](auto map) {
         const size_t predicted = glz::beve_size(map);
         auto buffer = glz::write_beve(map).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::map<std::string, int>{});
      verify(std::map<std::string, int>{{"a", 1}, {"b", 2}, {"c", 3}});
      verify(std::map<int, double>{{1, 1.1}, {2, 2.2}});
      verify(std::unordered_map<std::string, std::string>{{"key1", "value1"}, {"key2", "value2"}});
   };

   "beve_size my_struct"_test = [] {
      my_struct obj{};
      const size_t predicted = glz::beve_size(obj);
      auto buffer = glz::write_beve(obj).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size Thing (complex nested struct)"_test = [] {
      Thing obj{};
      const size_t predicted = glz::beve_size(obj);
      auto buffer = glz::write_beve(obj).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size nested containers"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      // Vector of vectors
      verify(std::vector<std::vector<int>>{{1, 2}, {3, 4, 5}, {6}});

      // Map of vectors
      verify(std::map<std::string, std::vector<int>>{{"a", {1, 2, 3}}, {"b", {4, 5}}});

      // Vector of maps
      verify(std::vector<std::map<std::string, int>>{{{"x", 1}}, {{"y", 2}, {"z", 3}}});
   };

   "beve_size optional"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::optional<int>{});
      verify(std::optional<int>{42});
      verify(std::optional<std::string>{"hello"});
      verify(std::optional<std::vector<int>>{{1, 2, 3}});
   };

   "beve_size variant"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      using Var = std::variant<int, double, std::string>;
      verify(Var{42});
      verify(Var{3.14});
      verify(Var{"hello"});
   };

   "beve_size tuple"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::tuple<int>{42});
      verify(std::tuple<int, double, std::string>{42, 3.14, "hello"});
      verify(std::make_tuple(1, 2.0, std::vector<int>{1, 2, 3}));
   };

   "beve_size pair"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::pair<int, double>{42, 3.14});
      verify(std::pair<std::string, std::vector<int>>{"key", {1, 2, 3}});
   };

   "beve_size enum"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(Color::Red);
      verify(Color::Green);
      verify(Color::Blue);
   };

   "beve_size complex numbers"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::complex<float>{1.0f, 2.0f});
      verify(std::complex<double>{3.14, 2.718});
   };

   "beve_size shared_ptr"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::shared_ptr<int>{});
      verify(std::make_shared<int>(42));
      verify(std::make_shared<std::string>("hello"));
   };

   "beve_size unique_ptr"_test = [] {
      auto verify = [](auto&& val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      std::unique_ptr<int> null_ptr;
      verify(null_ptr);
      verify(std::make_unique<int>(42));
      verify(std::make_unique<std::string>("hello"));
   };

   "beve_size_untagged"_test = [] {
      my_struct obj{};
      const size_t predicted = glz::beve_size_untagged(obj);
      auto buffer = glz::write_beve_untagged(obj).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size deeply nested containers"_test = [] {
      // Test with deeply nested container structures
      std::map<std::string, std::vector<std::map<std::string, std::vector<int>>>> deeply_nested;
      deeply_nested["level1"] = {{{"a", {1, 2, 3}}, {"b", {4, 5}}},
                                 {{"c", {6, 7, 8, 9}}, {"d", {10}}, {"e", {11, 12}}}};

      const size_t predicted = glz::beve_size(deeply_nested);
      auto buffer = glz::write_beve(deeply_nested).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size deque"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::deque<int>{1, 2, 3, 4, 5});
      verify(std::deque<std::string>{"a", "b", "c"});
   };

   "beve_size list"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::list<int>{1, 2, 3, 4, 5});
      verify(std::list<double>{1.1, 2.2, 3.3});
   };

   "beve_size set"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::set<int>{1, 2, 3, 4, 5});
      verify(std::set<std::string>{"a", "b", "c"});
   };

   "beve_size bitset"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::bitset<8>{0b10101010});
      verify(std::bitset<16>{0xABCD});
      verify(std::bitset<64>{0xDEADBEEFCAFEBABE});
   };

   "beve_size glaze_array_t (V3)"_test = [] {
      // V3 is defined with glz::meta using array()
      V3 vec{1.0, 2.0, 3.0};
      const size_t predicted = glz::beve_size(vec);
      auto buffer = glz::write_beve(vec).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size glaze_value_t (ModuleID)"_test = [] {
      // ModuleID wraps a uint64_t via glaze value wrapper
      ModuleID id{42};
      const size_t predicted = glz::beve_size(id);
      auto buffer = glz::write_beve(id).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size sub_thing with lambda accessor"_test = [] {
      // sub_thing has a lambda accessor in its meta
      sub_thing st{};
      const size_t predicted = glz::beve_size(st);
      auto buffer = glz::write_beve(st).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size sub_thing2 with file_include"_test = [] {
      // sub_thing2 has file_include in its meta which should serialize as empty string
      sub_thing2 st2{};
      const size_t predicted = glz::beve_size(st2);
      auto buffer = glz::write_beve(st2).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size glz::obj inline object"_test = [] {
      auto obj = glz::obj{"name", "test", "value", 42, "data", std::vector<int>{1, 2, 3}};
      const size_t predicted = glz::beve_size(obj);
      auto buffer = glz::write_beve(obj).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size raw_json"_test = [] {
      // raw_json wraps a string
      glz::raw_json rj{R"({"key": "value"})"};
      const size_t predicted = glz::beve_size(rj);
      auto buffer = glz::write_beve(rj).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size span"_test = [] {
      std::vector<int> vec{1, 2, 3, 4, 5};
      std::span<int> sp{vec};
      const size_t predicted = glz::beve_size(sp);
      auto buffer = glz::write_beve(sp).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size const char*"_test = [] {
      const char* str = "hello world";
      const size_t predicted = glz::beve_size(str);
      auto buffer = glz::write_beve(str).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size nullptr const char*"_test = [] {
      const char* str = nullptr;
      const size_t predicted = glz::beve_size(str);
      auto buffer = glz::write_beve(str).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size C-style array"_test = [] {
      int arr[5] = {1, 2, 3, 4, 5};
      const size_t predicted = glz::beve_size(arr);
      auto buffer = glz::write_beve(arr).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size vector of complex"_test = [] {
      std::vector<std::complex<double>> vec{{1.0, 2.0}, {3.0, 4.0}, {5.0, 6.0}};
      const size_t predicted = glz::beve_size(vec);
      auto buffer = glz::write_beve(vec).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size vector of variant"_test = [] {
      using Var = std::variant<int, std::string, double>;
      std::vector<Var> vec{42, "hello", 3.14, "world", 100};
      const size_t predicted = glz::beve_size(vec);
      auto buffer = glz::write_beve(vec).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size nested optional"_test = [] {
      std::optional<std::optional<int>> nested_null;
      const size_t predicted1 = glz::beve_size(nested_null);
      auto buffer1 = glz::write_beve(nested_null).value();
      expect(predicted1 == buffer1.size()) << "Null nested: Predicted " << predicted1 << ", Actual " << buffer1.size();

      std::optional<std::optional<int>> nested_inner_null = std::optional<int>{};
      const size_t predicted2 = glz::beve_size(nested_inner_null);
      auto buffer2 = glz::write_beve(nested_inner_null).value();
      expect(predicted2 == buffer2.size()) << "Inner null: Predicted " << predicted2 << ", Actual " << buffer2.size();

      std::optional<std::optional<int>> nested_value = std::optional<int>{42};
      const size_t predicted3 = glz::beve_size(nested_value);
      auto buffer3 = glz::write_beve(nested_value).value();
      expect(predicted3 == buffer3.size()) << "Has value: Predicted " << predicted3 << ", Actual " << buffer3.size();
   };

   "beve_size map with int keys"_test = [] {
      std::map<int32_t, std::string> map{{1, "one"}, {2, "two"}, {-5, "negative five"}};
      const size_t predicted = glz::beve_size(map);
      auto buffer = glz::write_beve(map).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size map with uint64 keys"_test = [] {
      std::map<uint64_t, double> map{{1ULL, 1.1}, {1000000000000ULL, 2.2}};
      const size_t predicted = glz::beve_size(map);
      auto buffer = glz::write_beve(map).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size vector of pairs (concatenate)"_test = [] {
      // Test with concatenate option which affects how vector<pair> is serialized
      constexpr beve_concat_opts beve_concat{{glz::BEVE}};
      std::vector<std::pair<std::string, int>> vec{{"a", 1}, {"b", 2}, {"c", 3}};

      // Calculate size with concatenate option
      const size_t predicted =
         glz::calculate_size<glz::BEVE, std::remove_cvref_t<decltype(vec)>>::template op<beve_concat>(vec);
      std::string buffer;
      expect(not glz::write<beve_concat>(vec, buffer));
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size char type"_test = [] {
      char c = 'A';
      const size_t predicted = glz::beve_size(c);
      auto buffer = glz::write_beve(c).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size compressed_int_size helper"_test = [] {
      // Test the helper function directly
      expect(glz::compressed_int_size(0) == size_t(1));
      expect(glz::compressed_int_size(63) == size_t(1));
      expect(glz::compressed_int_size(64) == size_t(2));
      expect(glz::compressed_int_size(16383) == size_t(2));
      expect(glz::compressed_int_size(16384) == size_t(4));
      expect(glz::compressed_int_size(1073741823) == size_t(4));
      expect(glz::compressed_int_size(1073741824) == size_t(8));

      // Compile-time version
      static_assert(glz::compressed_int_size<0>() == 1);
      static_assert(glz::compressed_int_size<63>() == 1);
      static_assert(glz::compressed_int_size<64>() == 2);
      static_assert(glz::compressed_int_size<16383>() == 2);
      static_assert(glz::compressed_int_size<16384>() == 4);
      static_assert(glz::compressed_int_size<1073741823>() == 4);
      static_assert(glz::compressed_int_size<1073741824>() == 8);
   };

   "beve_size large vector 4-byte compressed int"_test = [] {
      // Test a vector with > 16383 elements to trigger 4-byte compressed int for count
      std::vector<uint8_t> large_vec(20000, 42);
      const size_t predicted = glz::beve_size(large_vec);
      auto buffer = glz::write_beve(large_vec).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
   };

   "beve_size empty containers"_test = [] {
      auto verify = [](auto val) {
         const size_t predicted = glz::beve_size(val);
         auto buffer = glz::write_beve(val).value();
         expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();
      };

      verify(std::vector<int>{});
      verify(std::map<std::string, int>{});
      verify(std::list<double>{});
      verify(std::deque<std::string>{});
      verify(std::set<int>{});
      verify(std::unordered_map<std::string, int>{});
   };

   "beve_size structs with skip_null_members"_test = [] {
      // Thing has optional members - when null and skip_null_members is true,
      // the size should reflect fewer members
      Thing obj{};
      obj.optional = std::nullopt; // ensure optional is null
      obj.sptr = nullptr; // null shared_ptr

      const size_t predicted = glz::beve_size(obj);
      auto buffer = glz::write_beve(obj).value();
      expect(predicted == buffer.size()) << "Predicted: " << predicted << ", Actual: " << buffer.size();

      // Now with values
      obj.optional = V3{1.0, 2.0, 3.0};
      obj.sptr = std::make_shared<sub_thing>();

      const size_t predicted2 = glz::beve_size(obj);
      auto buffer2 = glz::write_beve(obj).value();
      expect(predicted2 == buffer2.size())
         << "With values - Predicted: " << predicted2 << ", Actual " << buffer2.size();
   };
};

// ============ beve_peek_header tests ============

suite beve_peek_header_tests = [] {
   "beve_peek_header empty buffer"_test = [] {
      std::string buffer{};
      auto result = glz::beve_peek_header(buffer);
      expect(!result.has_value());
      expect(result.error().ec == glz::error_code::unexpected_end);
   };

   "beve_peek_header null value"_test = [] {
      std::nullptr_t null_val{};
      auto buffer = glz::write_beve(null_val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::null);
      expect(result->count == 0u);
      expect(result->header_size == 1u);
   };

   "beve_peek_header boolean"_test = [] {
      bool val = true;
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::null); // boolean shares null base type
      expect(result->count == 1u);
      expect(result->header_size == 1u);
   };

   "beve_peek_header number"_test = [] {
      int32_t val = 42;
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::number);
      expect(result->count == 1u);
      expect(result->header_size == 1u);
   };

   "beve_peek_header string"_test = [] {
      std::string val = "hello";
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::string);
      expect(result->count == 5u); // string length
      expect(result->header_size == 2u); // tag + 1-byte compressed int for length 5
   };

   "beve_peek_header long string"_test = [] {
      std::string val(100, 'x'); // 100 character string
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::string);
      expect(result->count == 100u);
      expect(result->header_size == 3u); // tag + 2-byte compressed int for length 100
   };

   "beve_peek_header vector"_test = [] {
      std::vector<int> val{1, 2, 3, 4, 5};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::typed_array);
      expect(result->count == 5u);
      expect(result->header_size == 2u); // tag + 1-byte compressed int
   };

   "beve_peek_header large vector"_test = [] {
      std::vector<int> val(1000);
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::typed_array);
      expect(result->count == 1000u);
      expect(result->header_size == 3u); // tag + 2-byte compressed int
   };

   "beve_peek_header object"_test = [] {
      my_struct val{};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::object);
      // my_struct has 5 members in its glz::meta (i, d, hello, arr, include); the
      // include field is filtered by always_skipped, so the wire count is 4.
      expect(result->count == 4u);
   };

   "beve_peek_header map"_test = [] {
      std::map<std::string, int> val{{"a", 1}, {"b", 2}, {"c", 3}};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::object);
      expect(result->count == 3u);
   };

   "beve_peek_header generic array"_test = [] {
      std::tuple<int, std::string, double> val{42, "hello", 3.14};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::generic_array);
      expect(result->count == 3u);
   };

   "beve_peek_header variant"_test = [] {
      // Version 2: an untagged variant is written as its active alternative's ordinary value, so the
      // header is that value's header (here a string), not the deprecated type-tag extension.
      std::variant<int, std::string> val = std::string("test");
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::string);
      expect(result->count == 4u); // "test"
      expect(result->header_size == 2u);
   };

   "beve_peek_header variant index 0"_test = [] {
      std::variant<int, std::string> val = 42;
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::number); // int alternative written as an ordinary number
      expect(result->count == 1u);
   };

   "beve_peek_header complex number"_test = [] {
      std::complex<double> val{3.14, 2.71};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::extensions);
      expect(result->ext_type == glz::extension::complex);
      expect(result->count == 2u); // real + imag parts
      expect(result->header_size == 2u); // tag + complex_header
   };

   "beve_peek_header complex array"_test = [] {
      std::vector<std::complex<float>> val{{1.0f, 2.0f}, {3.0f, 4.0f}, {5.0f, 6.0f}};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::extensions);
      expect(result->ext_type == glz::extension::complex);
      expect(result->count == 3u); // 3 complex elements
      expect(result->header_size == 3u); // tag + complex_header + 1-byte count
   };

   "beve_peek_header roundtrip with preallocation"_test = [] {
      // Demonstrate the use case: peek to get size, preallocate, then read
      std::vector<double> original{1.1, 2.2, 3.3, 4.4, 5.5};
      auto buffer = glz::write_beve(original).value();

      // Peek to get element count
      auto header = glz::beve_peek_header(buffer);
      expect(header.has_value());
      expect(header->count == 5u);

      // Now we know we need to allocate for 5 elements
      std::vector<double> result;
      result.reserve(header->count); // pre-allocate based on peeked size

      expect(!glz::read_beve(result, buffer));
      expect(result == original);
   };

   "beve_peek_header with raw pointer"_test = [] {
      std::vector<int> val{1, 2, 3};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer.data(), buffer.size());
      expect(result.has_value());
      expect(result->type == glz::tag::typed_array);
      expect(result->count == 3u);
   };

   "beve_peek_header truncated buffer"_test = [] {
      std::vector<int> val(100);
      auto buffer = glz::write_beve(val).value();

      // Truncate to just the tag byte - should fail since we need the compressed int
      std::string truncated(buffer.begin(), buffer.begin() + 1);
      auto result = glz::beve_peek_header(truncated);
      expect(!result.has_value());
      expect(result.error().ec == glz::error_code::unexpected_end);
   };

   // ---- Additional coverage tests ----

   "beve_peek_header different numeric types"_test = [] {
      // Test various numeric types to verify tag parsing
      {
         double val = 3.14159;
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->type == glz::tag::number);
         expect(result->count == 1u);
         expect(result->header_size == 1u);
      }
      {
         float val = 2.5f;
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->type == glz::tag::number);
      }
      {
         uint64_t val = 12345678901234ULL;
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->type == glz::tag::number);
      }
      {
         int8_t val = -42;
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->type == glz::tag::number);
      }
   };

   "beve_peek_header empty containers"_test = [] {
      {
         std::vector<int> val{};
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->type == glz::tag::typed_array);
         expect(result->count == 0u);
      }
      {
         std::string val{};
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->type == glz::tag::string);
         expect(result->count == 0u);
      }
      {
         std::map<std::string, int> val{};
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->type == glz::tag::object);
         expect(result->count == 0u);
      }
   };

   "beve_peek_header compressed int boundaries"_test = [] {
      // Test compressed int encoding boundaries
      // 1-byte max: 63 elements
      {
         std::vector<uint8_t> val(63);
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->count == 63u);
         expect(result->header_size == 2u); // tag + 1-byte compressed int
      }
      // 2-byte min: 64 elements
      {
         std::vector<uint8_t> val(64);
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->count == 64u);
         expect(result->header_size == 3u); // tag + 2-byte compressed int
      }
      // 2-byte max: 16383 elements
      {
         std::vector<uint8_t> val(16383);
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->count == 16383u);
         expect(result->header_size == 3u); // tag + 2-byte compressed int
      }
      // 4-byte min: 16384 elements
      {
         std::vector<uint8_t> val(16384);
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->count == 16384u);
         expect(result->header_size == 5u); // tag + 4-byte compressed int
      }
   };

   "beve_peek_header boolean values"_test = [] {
      {
         bool val = true;
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->type == glz::tag::null); // booleans share null base type
         expect(result->count == 1u);
      }
      {
         bool val = false;
         auto buffer = glz::write_beve(val).value();
         auto result = glz::beve_peek_header(buffer);
         expect(result.has_value());
         expect(result->type == glz::tag::null);
         expect(result->count == 1u);
      }
   };

   "beve_peek_header bool vector"_test = [] {
      std::vector<bool> val{true, false, true, true, false};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::typed_array);
      expect(result->count == 5u);
   };

   "beve_peek_header string vector"_test = [] {
      std::vector<std::string> val{"hello", "world", "test"};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::typed_array);
      expect(result->count == 3u);
   };

   "beve_peek_header complex float"_test = [] {
      std::complex<float> val{1.5f, 2.5f};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::extensions);
      expect(result->ext_type == glz::extension::complex);
      expect(result->count == 2u);
      expect(result->header_size == 2u);
   };

   "beve_peek_header large complex array"_test = [] {
      std::vector<std::complex<double>> val(100);
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::extensions);
      expect(result->ext_type == glz::extension::complex);
      expect(result->count == 100u);
      expect(result->header_size == 4u); // tag + complex_header + 2-byte count
   };

   "beve_peek_header variant with many alternatives"_test = [] {
      std::variant<int, double, std::string, bool, float> val = 3.14; // double alternative
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::number); // written as an ordinary number
      expect(result->count == 1u);
   };

   "beve_peek_header nested tuple"_test = [] {
      std::tuple<int, std::tuple<double, std::string>, bool> val{42, {3.14, "test"}, true};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::generic_array);
      expect(result->count == 3u); // outer tuple has 3 elements
   };

   "beve_peek_header pair"_test = [] {
      std::pair<std::string, int> val{"key", 42};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      // pairs serialize as objects with 1 key-value pair
      expect(result->type == glz::tag::object);
      expect(result->count == 1u);
   };

   "beve_peek_header optional with value"_test = [] {
      std::optional<int> val = 42;
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      // optional with value serializes as the contained type
      expect(result->type == glz::tag::number);
   };

   "beve_peek_header optional null"_test = [] {
      std::optional<int> val = std::nullopt;
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::null);
      expect(result->count == 0u);
   };

   "beve_peek_header array fixed size"_test = [] {
      std::array<int, 5> val{1, 2, 3, 4, 5};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());
      expect(result->type == glz::tag::typed_array);
      expect(result->count == 5u);
   };

   "beve_peek_header header_size consistency"_test = [] {
      // Verify header_size allows correct seeking past header
      std::vector<double> val{1.1, 2.2, 3.3};
      auto buffer = glz::write_beve(val).value();

      auto result = glz::beve_peek_header(buffer);
      expect(result.has_value());

      // After header comes the data: 3 doubles = 24 bytes
      size_t expected_data_size = 3 * sizeof(double);
      expect(buffer.size() == result->header_size + expected_data_size);
   };

   "beve_peek_header error on truncated string header"_test = [] {
      std::string val = "hello";
      auto buffer = glz::write_beve(val).value();

      // Truncate to just the tag byte
      std::string truncated(buffer.begin(), buffer.begin() + 1);
      auto result = glz::beve_peek_header(truncated);
      expect(!result.has_value());
      expect(result.error().ec == glz::error_code::unexpected_end);
   };

   "beve_peek_header error on truncated complex header"_test = [] {
      std::complex<double> val{1.0, 2.0};
      auto buffer = glz::write_beve(val).value();

      // Truncate to just the extension tag byte
      std::string truncated(buffer.begin(), buffer.begin() + 1);
      auto result = glz::beve_peek_header(truncated);
      expect(!result.has_value());
      expect(result.error().ec == glz::error_code::unexpected_end);
   };

   "beve_peek_header error on truncated variant header"_test = [] {
      std::variant<int, std::string> val = std::string("test");
      auto buffer = glz::write_beve(val).value();

      // Truncate to just the extension tag byte
      std::string truncated(buffer.begin(), buffer.begin() + 1);
      auto result = glz::beve_peek_header(truncated);
      expect(!result.has_value());
      expect(result.error().ec == glz::error_code::unexpected_end);
   };
};

// ============ beve_peek_header_at tests ============

suite beve_peek_header_at_tests = [] {
   "beve_peek_header_at basic offset"_test = [] {
      // Create two concatenated BEVE values
      int32_t val1 = 42;
      std::string val2 = "hello";

      auto buffer1 = glz::write_beve(val1).value();
      auto buffer2 = glz::write_beve(val2).value();

      // Concatenate them
      std::string combined = buffer1 + buffer2;

      // Peek at first value (offset 0)
      auto result1 = glz::beve_peek_header_at(combined, 0);
      expect(result1.has_value());
      expect(result1->type == glz::tag::number);
      expect(result1->count == 1u);

      // Peek at second value (offset = size of first)
      size_t offset = buffer1.size();
      auto result2 = glz::beve_peek_header_at(combined, offset);
      expect(result2.has_value());
      expect(result2->type == glz::tag::string);
      expect(result2->count == 5u); // "hello" has 5 characters
   };

   "beve_peek_header_at concatenated vectors"_test = [] {
      std::vector<int> vec1{1, 2, 3};
      std::vector<double> vec2{1.1, 2.2, 3.3, 4.4};

      auto buffer1 = glz::write_beve(vec1).value();
      auto buffer2 = glz::write_beve(vec2).value();

      std::string combined = buffer1 + buffer2;

      // Peek at first vector
      auto result1 = glz::beve_peek_header_at(combined, 0);
      expect(result1.has_value());
      expect(result1->type == glz::tag::typed_array);
      expect(result1->count == 3u);

      // Peek at second vector
      auto result2 = glz::beve_peek_header_at(combined, buffer1.size());
      expect(result2.has_value());
      expect(result2->type == glz::tag::typed_array);
      expect(result2->count == 4u);
   };

   "beve_peek_header_at offset past end"_test = [] {
      std::vector<int> val{1, 2, 3};
      auto buffer = glz::write_beve(val).value();

      // Offset equals buffer size - should fail
      auto result = glz::beve_peek_header_at(buffer, buffer.size());
      expect(!result.has_value());
      expect(result.error().ec == glz::error_code::unexpected_end);

      // Offset past buffer size - should fail
      auto result2 = glz::beve_peek_header_at(buffer, buffer.size() + 10);
      expect(!result2.has_value());
      expect(result2.error().ec == glz::error_code::unexpected_end);
   };

   "beve_peek_header_at zero offset same as beve_peek_header"_test = [] {
      std::map<std::string, int> val{{"a", 1}, {"b", 2}};
      auto buffer = glz::write_beve(val).value();

      auto result_at = glz::beve_peek_header_at(buffer, 0);
      auto result_no_offset = glz::beve_peek_header(buffer);

      expect(result_at.has_value());
      expect(result_no_offset.has_value());
      expect(result_at->type == result_no_offset->type);
      expect(result_at->count == result_no_offset->count);
      expect(result_at->header_size == result_no_offset->header_size);
   };

   "beve_peek_header_at raw pointer overload"_test = [] {
      int32_t val1 = 100;
      std::string val2 = "test";

      auto buffer1 = glz::write_beve(val1).value();
      auto buffer2 = glz::write_beve(val2).value();

      std::string combined = buffer1 + buffer2;

      // Use raw pointer overload
      auto result = glz::beve_peek_header_at(combined.data(), combined.size(), buffer1.size());
      expect(result.has_value());
      expect(result->type == glz::tag::string);
      expect(result->count == 4u); // "test" has 4 characters
   };

   "beve_peek_header_at raw pointer offset past end"_test = [] {
      std::string buffer = "test";
      auto result = glz::beve_peek_header_at(buffer.data(), buffer.size(), buffer.size());
      expect(!result.has_value());
      expect(result.error().ec == glz::error_code::unexpected_end);
   };

   "beve_peek_header_at iterate concatenated data"_test = [] {
      // Demonstrate iterating through concatenated BEVE values
      std::vector<int> vec{1, 2, 3, 4, 5};
      std::string str = "hello world";
      double num = 3.14159;

      auto buffer1 = glz::write_beve(vec).value();
      auto buffer2 = glz::write_beve(str).value();
      auto buffer3 = glz::write_beve(num).value();

      std::string combined = buffer1 + buffer2 + buffer3;

      size_t offset = 0;

      // First value: vector
      auto header1 = glz::beve_peek_header_at(combined, offset);
      expect(header1.has_value());
      expect(header1->type == glz::tag::typed_array);
      expect(header1->count == 5u);
      offset += buffer1.size();

      // Second value: string
      auto header2 = glz::beve_peek_header_at(combined, offset);
      expect(header2.has_value());
      expect(header2->type == glz::tag::string);
      expect(header2->count == 11u); // "hello world"
      offset += buffer2.size();

      // Third value: number
      auto header3 = glz::beve_peek_header_at(combined, offset);
      expect(header3.has_value());
      expect(header3->type == glz::tag::number);
      expect(header3->count == 1u);
   };

   "beve_peek_header_at with variant at offset"_test = [] {
      int32_t val1 = 42;
      std::variant<int, std::string> val2 = std::string("variant");

      auto buffer1 = glz::write_beve(val1).value();
      auto buffer2 = glz::write_beve(val2).value();

      std::string combined = buffer1 + buffer2;

      auto result = glz::beve_peek_header_at(combined, buffer1.size());
      expect(result.has_value());
      expect(result->type == glz::tag::string); // untagged variant written as its string alternative
      expect(result->count == 7u); // "variant"
   };

   "beve_peek_header_at with complex at offset"_test = [] {
      std::string val1 = "prefix";
      std::complex<double> val2{3.14, 2.71};

      auto buffer1 = glz::write_beve(val1).value();
      auto buffer2 = glz::write_beve(val2).value();

      std::string combined = buffer1 + buffer2;

      auto result = glz::beve_peek_header_at(combined, buffer1.size());
      expect(result.has_value());
      expect(result->type == glz::tag::extensions);
      expect(result->ext_type == glz::extension::complex);
      expect(result->count == 2u); // real + imag
   };

   "beve_peek_header_at truncated at offset"_test = [] {
      // Create a combined buffer where the second value is truncated
      int32_t val1 = 42;
      std::vector<int> val2(100); // Needs multi-byte count encoding

      auto buffer1 = glz::write_beve(val1).value();
      auto buffer2 = glz::write_beve(val2).value();

      // Combine, but truncate buffer2 to just the tag
      std::string combined = buffer1;
      combined += buffer2.substr(0, 1);

      auto result = glz::beve_peek_header_at(combined, buffer1.size());
      expect(!result.has_value());
      expect(result.error().ec == glz::error_code::unexpected_end);
   };
};

suite expected_tests = [] {
   "expected<void, int>"_test = [] {
      std::expected<void, int> obj{};
      std::string s{};
      expect(not glz::write_beve(obj, s));

      std::expected<void, int> obj2{};
      expect(!glz::read_beve(obj2, s));
      expect(bool(obj2));

      obj = std::unexpected(42);
      expect(not glz::write_beve(obj, s));

      obj2.emplace();
      expect(!glz::read_beve(obj2, s));
      expect(!obj2);
      expect(obj2.error() == 42);
   };

   "expected<std::string, int>"_test = [] {
      std::expected<std::string, int> obj{"hello"};
      std::string s{};
      expect(not glz::write_beve(obj, s));

      std::expected<std::string, int> obj2{};
      expect(!glz::read_beve(obj2, s));
      expect(bool(obj2));
      expect(obj2.value() == "hello");

      obj = std::unexpected(42);
      expect(not glz::write_beve(obj, s));

      obj2.emplace();
      expect(!glz::read_beve(obj2, s));
      expect(!obj2);
      expect(obj2.error() == 42);
   };
};

// Test for https://github.com/stephenberry/glaze/issues/2422
// BEVE skip of variant-encoded values when error_on_unknown_keys is false
struct OldDiag
{
   std::string rule_id{};
   std::variant<std::monostate, std::string, int> args{};
   std::string severity{};
};

struct NewDiag
{
   std::string rule_id{};
   std::string message{};
   std::string severity{};
};

suite beve_skip_variant_suite = [] {
   "skip variant string when key removed"_test = [] {
      OldDiag old_diag{.rule_id = "RULE_001", .args = std::string{"field overlap"}, .severity = "error"};
      std::string buffer{};
      expect(not glz::write_beve(old_diag, buffer));

      NewDiag new_diag{};
      constexpr glz::opts opts = {.format = glz::BEVE, .error_on_unknown_keys = false};
      auto ec = glz::read<opts>(new_diag, buffer);
      expect(!ec) << glz::format_error(ec, buffer);
      expect(new_diag.rule_id == "RULE_001");
      expect(new_diag.severity == "error");
      expect(new_diag.message.empty());
   };

   "skip variant monostate when key removed"_test = [] {
      OldDiag old_diag{.rule_id = "R2", .args = std::monostate{}, .severity = "warn"};
      std::string buffer{};
      expect(not glz::write_beve(old_diag, buffer));

      NewDiag new_diag{};
      constexpr glz::opts opts = {.format = glz::BEVE, .error_on_unknown_keys = false};
      auto ec = glz::read<opts>(new_diag, buffer);
      expect(!ec) << glz::format_error(ec, buffer);
      expect(new_diag.rule_id == "R2");
      expect(new_diag.severity == "warn");
   };

   "skip variant int when key removed"_test = [] {
      OldDiag old_diag{.rule_id = "R3", .args = 42, .severity = "info"};
      std::string buffer{};
      expect(not glz::write_beve(old_diag, buffer));

      NewDiag new_diag{};
      constexpr glz::opts opts = {.format = glz::BEVE, .error_on_unknown_keys = false};
      auto ec = glz::read<opts>(new_diag, buffer);
      expect(!ec) << glz::format_error(ec, buffer);
      expect(new_diag.rule_id == "R3");
      expect(new_diag.severity == "info");
   };
};

// Test BEVE skip of complex extension types when error_on_unknown_keys is false
struct WithComplex
{
   int id{};
   std::complex<double> value{};
   std::string name{};
};

struct WithComplexFloat
{
   int id{};
   std::complex<float> value{};
   std::string name{};
};

struct WithComplexArray
{
   int id{};
   std::vector<std::complex<double>> values{};
   std::string name{};
};

struct WithComplexFloatArray
{
   int id{};
   std::vector<std::complex<float>> values{};
   std::string name{};
};

struct SkipSimple
{
   int id{};
   std::string name{};
};

suite beve_skip_complex_suite = [] {
   "skip complex<double> when key removed"_test = [] {
      WithComplex src{.id = 1, .value = {3.14, 2.71}, .name = "test"};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));

      SkipSimple dst{};
      constexpr glz::opts opts = {.format = glz::BEVE, .error_on_unknown_keys = false};
      auto ec = glz::read<opts>(dst, buffer);
      expect(!ec) << glz::format_error(ec, buffer);
      expect(dst.id == 1);
      expect(dst.name == "test");
   };

   "skip complex<float> when key removed"_test = [] {
      WithComplexFloat src{.id = 2, .value = {1.0f, 0.5f}, .name = "float"};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));

      SkipSimple dst{};
      constexpr glz::opts opts = {.format = glz::BEVE, .error_on_unknown_keys = false};
      auto ec = glz::read<opts>(dst, buffer);
      expect(!ec) << glz::format_error(ec, buffer);
      expect(dst.id == 2);
      expect(dst.name == "float");
   };

   "skip vector<complex<double>> when key removed"_test = [] {
      WithComplexArray src{.id = 3, .values = {{1.0, 2.0}, {3.0, 4.0}, {5.0, 6.0}}, .name = "array"};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));

      SkipSimple dst{};
      constexpr glz::opts opts = {.format = glz::BEVE, .error_on_unknown_keys = false};
      auto ec = glz::read<opts>(dst, buffer);
      expect(!ec) << glz::format_error(ec, buffer);
      expect(dst.id == 3);
      expect(dst.name == "array");
   };

   "skip vector<complex<float>> when key removed"_test = [] {
      WithComplexFloatArray src{.id = 4, .values = {{1.0f, 2.0f}}, .name = "farray"};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));

      SkipSimple dst{};
      constexpr glz::opts opts = {.format = glz::BEVE, .error_on_unknown_keys = false};
      auto ec = glz::read<opts>(dst, buffer);
      expect(!ec) << glz::format_error(ec, buffer);
      expect(dst.id == 4);
      expect(dst.name == "farray");
   };

   "skip empty vector<complex<double>> when key removed"_test = [] {
      WithComplexArray src{.id = 5, .values = {}, .name = "empty"};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));

      SkipSimple dst{};
      constexpr glz::opts opts = {.format = glz::BEVE, .error_on_unknown_keys = false};
      auto ec = glz::read<opts>(dst, buffer);
      expect(!ec) << glz::format_error(ec, buffer);
      expect(dst.id == 5);
      expect(dst.name == "empty");
   };
};

// Issue #2539: types opted out of serialization via meta::value = glz::skip{}
// must round-trip correctly in BEVE, both keyed and structs_as_arrays.
namespace beve_skip_marker_tests
{
   struct marker
   {
      struct glaze
      {
         static constexpr auto value = glz::skip{};
      };
   };

   struct settings
   {
      marker m1{};
      bool active{true};
      int count{42};
      marker m2{};
      std::string name{"hello"};
   };
}

template <>
struct glz::meta<beve_skip_marker_tests::settings>
{
   using T = beve_skip_marker_tests::settings;
   static constexpr auto value =
      object("m1", &T::m1, "active", &T::active, "count", &T::count, "m2", &T::m2, "name", &T::name);
};

suite beve_skip_marker_suite = [] {
   using namespace beve_skip_marker_tests;

   "beve skip-marker keyed roundtrip"_test = [] {
      settings original{.active = false, .count = 7, .name = "world"};
      auto encoded = glz::write_beve(original);
      expect(encoded.has_value());

      settings decoded{};
      auto ec = glz::read_beve(decoded, *encoded);
      expect(!ec);
      expect(decoded.active == false);
      expect(decoded.count == 7);
      expect(decoded.name == "world");
   };

   "beve skip-marker untagged (structs_as_arrays) roundtrip"_test = [] {
      settings original{.active = false, .count = 7, .name = "world"};
      auto encoded = glz::write_beve_untagged(original);
      expect(encoded.has_value());

      settings decoded{};
      auto ec = glz::read_beve_untagged(decoded, *encoded);
      expect(!ec);
      expect(decoded.active == false);
      expect(decoded.count == 7);
      expect(decoded.name == "world");
   };
};

// A std::variant whose own meta opts into custom_read/custom_write (with full from/to
// specializations) must not be ambiguous with the built-in BEVE variant handlers.
// Parity with the JSON fix in #2591.
struct beve_fc_a
{};
struct beve_fc_b
{};
using beve_fc_variant = std::variant<beve_fc_a, beve_fc_b>;

template <>
struct glz::meta<beve_fc_variant>
{
   static constexpr auto custom_read = true;
   static constexpr auto custom_write = true;
};

template <uint32_t Format>
struct glz::from<Format, beve_fc_variant>
{
   template <auto Opts>
   static void op(beve_fc_variant&, glz::is_context auto&&, auto&&, auto&&)
   {}
};

template <uint32_t Format>
struct glz::to<Format, beve_fc_variant>
{
   template <auto Opts>
   static void op(auto&&, glz::is_context auto&& ctx, auto&&... args)
   {
      glz::serialize<Format>::template op<Opts>(42, ctx, args...);
   }
};

suite beve_fully_custom_variant_tests = [] {
   "fully custom variant specialization is unambiguous"_test = [] {
      beve_fc_variant v{};
      std::string s{};
      expect(not glz::write_beve(v, s));
      beve_fc_variant r{};
      expect(not glz::read_beve(r, s));
   };
};

struct beve_fixed_args_cmd
{
   std::array<std::string, 2> args{};
   std::string role = "user";
};

struct beve_dynamic_args_cmd
{
   std::vector<std::string> args{};
   std::string role{};
};

struct beve_fixed_point
{
   int x{};
};

struct beve_fixed_wide_cmd
{
   std::array<int32_t, 2> values{};
   int16_t tail{};
};

struct beve_dynamic_narrow_cmd
{
   std::vector<int16_t> values{};
   int16_t tail{};
};

suite beve_fixed_array_bounds_tests = [] {
   "beve fixed array rejects oversized complex typed array"_test = [] {
      std::vector<std::complex<double>> src(8, std::complex<double>{1.0, 2.0});
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      std::array<std::complex<double>, 2> dst{};
      expect(bool(glz::read_beve(dst, buffer)));
   };

   "beve fixed array rejects oversized bool typed array"_test = [] {
      std::vector<bool> src(64, true);
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      std::array<bool, 2> dst{};
      expect(bool(glz::read_beve(dst, buffer)));
   };

   "beve fixed bool array supports partial reads"_test = [] {
      std::vector<bool> src{true, false, true, true, false, true, false, false};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      std::array<bool, 2> dst{};
      constexpr glz::opts partial{.format = glz::BEVE, .partial_read = true};
      expect(not glz::read<partial>(dst, buffer));
      expect(dst == std::array{true, false});
   };

   "beve fixed array exact-size typed arrays round trip"_test = [] {
      {
         std::array<std::complex<double>, 3> src{{{1, 2}, {3, 4}, {5, 6}}};
         std::string buffer{};
         expect(not glz::write_beve(src, buffer));
         std::array<std::complex<double>, 3> dst{};
         expect(not glz::read_beve(dst, buffer));
         expect(src == dst);
      }
      {
         std::array<bool, 5> src{true, false, true, true, false};
         std::string buffer{};
         expect(not glz::write_beve(src, buffer));
         std::array<bool, 5> dst{};
         expect(not glz::read_beve(dst, buffer));
         expect(src == dst);
      }
   };

   "beve fixed array rejects oversized string typed array"_test = [] {
      std::vector<std::string> src{"a", "b", "c"};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      std::array<std::string, 2> dst{};
      expect(glz::read_beve(dst, buffer).ec == glz::error_code::syntax_error);
   };

   "beve fixed array rejects oversized generic array"_test = [] {
      std::vector<beve_fixed_point> src{{1}, {2}};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      std::array<beve_fixed_point, 1> dst{};
      expect(glz::read_beve(dst, buffer).ec == glz::error_code::syntax_error);
   };

   "beve fixed string array does not read a surplus element as the next key"_test = [] {
      // args declares three strings and the third one spells the next key, so the bytes after it
      // read as a value for "role" if the reader stops after two elements
      beve_dynamic_args_cmd src{{"x", "y", "role"}, "admin"};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      const auto pos = buffer.rfind(std::string("\x10role", 5));
      expect(pos != std::string::npos);
      buffer.erase(pos, 5);

      beve_fixed_args_cmd dst{};
      expect(glz::read<glz::opts{.format = glz::BEVE, .null_terminated = false}>(dst, std::string_view{buffer}));
      expect(dst.role == "user");
   };

   "beve fixed arrays read only the elements on the wire"_test = [] {
      {
         beve_dynamic_args_cmd src{{"guest"}, "user"};
         std::string buffer{};
         expect(not glz::write_beve(src, buffer));
         beve_fixed_args_cmd dst{};
         expect(not glz::read_beve(dst, buffer));
         expect(dst.args[0] == "guest");
         expect(dst.args[1].empty());
         expect(dst.role == "user");
      }
      {
         beve_dynamic_narrow_cmd src{{7}, 9};
         std::string buffer{};
         expect(not glz::write_beve(src, buffer));
         beve_fixed_wide_cmd dst{};
         expect(not glz::read_beve(dst, buffer));
         expect(dst.values == std::array<int32_t, 2>{7, 0});
         expect(dst.tail == 9);
      }
      {
         std::vector<beve_fixed_point> src{{5}};
         std::string buffer{};
         expect(not glz::write_beve(src, buffer));
         std::array<beve_fixed_point, 2> dst{};
         expect(not glz::read_beve(dst, buffer));
         expect(dst[0].x == 5);
         expect(dst[1].x == 0);
      }
   };
};

// Regression coverage for https://github.com/stephenberry/glaze/issues/2647
// std::byte ranges must serialize as a compact u8 typed array (identical to uint8_t),
// not an inflated generic array, and fixed std::array<char, N> must round trip.
struct byte_packet_t
{
   std::vector<std::byte> payload{};
   int id{};
};

suite beve_byte_and_char_array_tests = [] {
   "std::vector<std::byte> uses compact u8 typed array"_test = [] {
      std::vector<std::byte> src{std::byte{0}, std::byte{1}, std::byte{0x7f}, std::byte{0xff}};
      std::string byte_buffer{};
      expect(not glz::write_beve(src, byte_buffer));

      // Wire format must be byte-for-byte identical to the equivalent uint8_t vector.
      std::vector<uint8_t> u8{0, 1, 0x7f, 0xff};
      std::string u8_buffer{};
      expect(not glz::write_beve(u8, u8_buffer));
      expect(byte_buffer == u8_buffer);

      // Compact: tag + compressed size + N data bytes (no per-element headers).
      expect(byte_buffer.size() == 2 + src.size());

      std::vector<std::byte> dst{};
      expect(not glz::read_beve(dst, byte_buffer));
      expect(dst == src);
   };

   "std::byte and uint8_t are cross-readable"_test = [] {
      std::vector<std::byte> src{std::byte{10}, std::byte{20}, std::byte{30}};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));

      std::vector<uint8_t> as_u8{};
      expect(not glz::read_beve(as_u8, buffer));
      expect(as_u8 == (std::vector<uint8_t>{10, 20, 30}));

      std::vector<uint8_t> u8{1, 2, 3};
      std::string u8_buffer{};
      expect(not glz::write_beve(u8, u8_buffer));
      std::vector<std::byte> as_byte{};
      expect(not glz::read_beve(as_byte, u8_buffer));
      expect(as_byte == (std::vector<std::byte>{std::byte{1}, std::byte{2}, std::byte{3}}));
   };

   "std::array<std::byte, N> round trips"_test = [] {
      std::array<std::byte, 4> src{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      expect(buffer.size() == 2 + src.size());
      std::array<std::byte, 4> dst{};
      expect(not glz::read_beve(dst, buffer));
      expect(dst == src);
   };

   "empty std::vector<std::byte> round trips"_test = [] {
      std::vector<std::byte> src{};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      std::vector<std::byte> dst{std::byte{9}};
      expect(not glz::read_beve(dst, buffer));
      expect(dst.empty());
   };

   "std::deque<std::byte> (non-contiguous) round trips"_test = [] {
      std::deque<std::byte> src{std::byte{7}, std::byte{8}, std::byte{9}};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      std::deque<std::byte> dst{};
      expect(not glz::read_beve(dst, buffer));
      expect(dst == src);
   };

   "std::byte vector renders to JSON as numbers"_test = [] {
      std::vector<std::byte> src{std::byte{1}, std::byte{200}};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      std::string json{};
      expect(not glz::beve_to_json(buffer, json));
      expect(json == "[1,200]");
   };

   "std::byte members inside a reflected struct"_test = [] {
      byte_packet_t src{};
      src.payload = {std::byte{0xDE}, std::byte{0xAD}, std::byte{0xBE}, std::byte{0xEF}};
      src.id = 42;
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      byte_packet_t dst{};
      expect(not glz::read_beve(dst, buffer));
      expect(dst.payload == src.payload);
      expect(dst.id == src.id);
   };

   "std::array<char, N> round trips (full)"_test = [] {
      std::array<char, 16> src{};
      const std::string_view text = "hello world";
      std::memcpy(src.data(), text.data(), text.size());
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      std::array<char, 16> dst{};
      for (auto& c : dst) c = 'x';
      expect(not glz::read_beve(dst, buffer));
      expect(dst == src);
   };

   "std::array<char, N> zero-fills when payload is shorter"_test = [] {
      std::string src = "abc";
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      std::array<char, 8> dst{};
      for (auto& c : dst) c = 'Z';
      expect(not glz::read_beve(dst, buffer));
      expect(std::string_view(dst.data(), 3) == "abc");
      for (size_t i = 3; i < dst.size(); ++i) {
         expect(dst[i] == '\0');
      }
   };

   "std::array<char, N> rejects an oversized payload"_test = [] {
      std::string src = "0123456789";
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));
      std::array<char, 4> dst{};
      expect(bool(glz::read_beve(dst, buffer)));
   };

   "untagged std::byte and char array round trip"_test = [] {
      std::tuple<std::vector<std::byte>, std::array<char, 8>> src{{std::byte{5}, std::byte{6}}, {}};
      std::memcpy(std::get<1>(src).data(), "hi", 2);
      std::string buffer{};
      expect(not glz::write_beve_untagged(src, buffer));
      std::tuple<std::vector<std::byte>, std::array<char, 8>> dst{};
      expect(not glz::read_beve_untagged(dst, buffer));
      expect(std::get<0>(dst) == std::get<0>(src));
      expect(std::get<1>(dst) == std::get<1>(src));
   };
};

struct beve_durations_s
{
   std::chrono::milliseconds ms{};
   std::chrono::seconds s{};
   std::chrono::duration<double, std::milli> dms{};
   bool operator==(const beve_durations_s&) const = default;
};

suite beve_chrono_duration_tests = [] {
   "duration roundtrip"_test = [] {
      using namespace std::chrono;
      auto check = [](auto v) {
         std::string buffer{};
         expect(not glz::write_beve(v, buffer));
         decltype(v) decoded{};
         expect(not glz::read_beve(decoded, buffer));
         expect(decoded == v);
      };
      check(seconds{3600});
      check(milliseconds{12345});
      check(seconds{-42});
      check(nanoseconds{987654321});
      check(duration<double, std::milli>{123.5});
      check(duration<int64_t, std::ratio<1, 60>>{90});
   };

   // A duration must serialize byte-for-byte like its underlying rep so a shared
   // meta schema can target JSON and BEVE interchangeably (issue #2671).
   "duration matches rep encoding"_test = [] {
      const std::chrono::milliseconds d{123456};
      const int64_t raw = d.count();
      std::string a{}, b{};
      expect(not glz::write_beve(d, a));
      expect(not glz::write_beve(raw, b));
      expect(a == b);
   };

   "duration in struct"_test = [] {
      beve_durations_s original{std::chrono::milliseconds{7}, std::chrono::seconds{8},
                                std::chrono::duration<double, std::milli>{9.5}};
      std::string buffer{};
      expect(not glz::write_beve(original, buffer));
      beve_durations_s decoded{};
      expect(not glz::read_beve(decoded, buffer));
      expect(decoded == original);
   };

   // Duration map/pair keys must use a numeric key header (matching the bare-count
   // key bytes), so the buffer is self-consistent and round-trips. A regression here
   // previously produced a string-key header over numeric key bytes.
   "duration map and pair keys"_test = [] {
      using namespace std::chrono;
      std::map<seconds, int> m{{seconds{1}, 10}, {seconds{5}, 50}, {seconds{-3}, -30}};
      std::string buffer{};
      expect(not glz::write_beve(m, buffer));
      std::map<seconds, int> decoded{};
      expect(not glz::read_beve(decoded, buffer));
      expect(decoded == m);

      // Identical encoding to the equivalent rep-keyed map.
      std::map<int64_t, int> raw{{1, 10}, {5, 50}, {-3, -30}};
      std::string rawbuffer{};
      expect(not glz::write_beve(raw, rawbuffer));
      expect(buffer == rawbuffer);

      std::pair<milliseconds, int> p{milliseconds{7}, 99};
      std::string pbuffer{};
      expect(not glz::write_beve(p, pbuffer));
      std::pair<milliseconds, int> pdecoded{};
      expect(not glz::read_beve(pdecoded, pbuffer));
      expect(pdecoded == p);
   };

   // A range of durations packs into a numeric typed array of the rep, byte-identical to a
   // range of the rep itself (not an inflated generic array with a tag per element).
   "duration ranges pack as typed arrays"_test = [] {
      using namespace std::chrono;
      {
         std::vector<seconds> v{seconds{1}, seconds{2}, seconds{-3}, seconds{1000000}};
         std::string buffer{};
         expect(not glz::write_beve(v, buffer));
         std::vector<seconds> decoded{};
         expect(not glz::read_beve(decoded, buffer));
         expect(decoded == v);

         std::vector<int64_t> rep{1, 2, -3, 1000000};
         std::string repbuffer{};
         expect(not glz::write_beve(rep, repbuffer));
         expect(buffer == repbuffer); // packed, byte-identical to vector<rep>
      }
      {
         std::vector<duration<double, std::milli>> v{duration<double, std::milli>{1.5},
                                                     duration<double, std::milli>{2.5}};
         std::string buffer{};
         expect(not glz::write_beve(v, buffer));
         std::vector<duration<double, std::milli>> decoded{};
         expect(not glz::read_beve(decoded, buffer));
         expect(decoded == v);

         std::vector<double> rep{1.5, 2.5};
         std::string repbuffer{};
         expect(not glz::write_beve(rep, repbuffer));
         expect(buffer == repbuffer);
      }
      {
         std::array<seconds, 3> v{seconds{1}, seconds{2}, seconds{3}};
         std::string buffer{};
         expect(not glz::write_beve(v, buffer));
         std::array<seconds, 3> decoded{};
         expect(not glz::read_beve(decoded, buffer));
         expect(decoded == v);
      }
      {
         using sc = steady_clock;
         std::vector<sc::time_point> v{sc::time_point{sc::duration{5}}, sc::time_point{sc::duration{99}}};
         std::string buffer{};
         expect(not glz::write_beve(v, buffer));
         std::vector<sc::time_point> decoded{};
         expect(not glz::read_beve(decoded, buffer));
         expect(decoded == v);

         std::vector<sc::duration::rep> rep{5, 99};
         std::string repbuffer{};
         expect(not glz::write_beve(rep, repbuffer));
         expect(buffer == repbuffer);
      }
   };

   // beve_size must agree with the packed typed-array writer for chrono scalars and ranges.
   "duration beve_size matches written size"_test = [] {
      using namespace std::chrono;
      {
         milliseconds d{12345};
         std::string b{};
         expect(not glz::write_beve(d, b));
         expect(glz::beve_size(d) == b.size());
      }
      {
         std::vector<seconds> v{seconds{1}, seconds{2}, seconds{-3}};
         std::string b{};
         expect(not glz::write_beve(v, b));
         expect(glz::beve_size(v) == b.size());
      }
      {
         using sc = steady_clock;
         const sc::time_point tp{sc::duration{77}};
         std::string b{};
         expect(not glz::write_beve(tp, b));
         expect(glz::beve_size(tp) == b.size());
      }
   };

   // A steady_clock time_point key must encode as a numeric key (like a duration key), not a
   // string-key object over numeric bytes.
   "count time_point map and pair keys"_test = [] {
      using sc = std::chrono::steady_clock;
      std::map<sc::time_point, int> m{{sc::time_point{sc::duration{1}}, 10}, {sc::time_point{sc::duration{5}}, 50}};
      std::string buffer{};
      expect(not glz::write_beve(m, buffer));
      std::map<sc::time_point, int> decoded{};
      expect(not glz::read_beve(decoded, buffer));
      expect(decoded == m);

      std::map<sc::duration::rep, int> raw{{1, 10}, {5, 50}};
      std::string rawbuffer{};
      expect(not glz::write_beve(raw, rawbuffer));
      expect(buffer == rawbuffer);

      std::pair<sc::time_point, int> p{sc::time_point{sc::duration{7}}, 99};
      std::string pbuffer{};
      expect(not glz::write_beve(p, pbuffer));
      std::pair<sc::time_point, int> pdecoded{};
      expect(not glz::read_beve(pdecoded, pbuffer));
      expect(pdecoded == p);
   };

   // A std::span<const duration> can read a packed aligned typed array zero-copy (the view
   // points into the buffer, which is bit-identical to a span of the rep). Like every other
   // multi-byte zero-copy span read, this requires a little-endian host because the view
   // aliases the little-endian wire bytes directly.
   if constexpr (std::endian::native == std::endian::little) {
      "duration span zero-copy read"_test = [] {
         using namespace std::chrono;
         std::vector<milliseconds> src{milliseconds{10}, milliseconds{20}, milliseconds{30}};
         std::string buffer{};
         expect(not glz::write<aligned_beve_opts>(src, buffer));
         std::span<const milliseconds> sp{};
         expect(not glz::read<aligned_beve_opts>(sp, buffer));
         expect(sp.size() == 3);
         expect(sp[0] == milliseconds{10});
         expect(sp[2] == milliseconds{30});
      };
   }
};

struct beve_shrink_opts : glz::opts
{
   bool shrink_to_fit = true;
};

// shrink_to_fit() is a non-binding request, so track the call rather than the capacity
struct shrink_counting_string : std::string
{
   using std::string::basic_string;
   size_t shrink_calls{};
   void shrink_to_fit()
   {
      ++shrink_calls;
      std::string::shrink_to_fit();
   }
};

suite beve_shrink_to_fit_tests = [] {
   "string elements are shrunk, not the container"_test = [] {
      const std::vector<std::string> src{"a", "b", "c"};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));

      // each element starts long, so resizing it down leaves excess capacity to reclaim
      std::vector<shrink_counting_string> dst(3, shrink_counting_string(256, 'x'));
      expect(not glz::read<beve_shrink_opts{{.format = glz::BEVE}}>(dst, buffer));

      expect(dst.size() == 3);
      for (size_t i = 0; i < dst.size(); ++i) {
         expect(dst[i] == src[i]);
         expect(dst[i].shrink_calls == 1);
      }
   };

   // the outer container is not resizable, so shrinking it was never guarded
   "fixed size string containers still compile"_test = [] {
      const std::array<std::string, 3> src{"a", "b", "c"};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));

      std::array<std::string, 3> dst{};
      expect(not glz::read<beve_shrink_opts{{.format = glz::BEVE}}>(dst, buffer));
      expect(dst == src);
   };

   // std::list is resizable but has no shrink_to_fit member
   "containers without shrink_to_fit still compile"_test = [] {
      const std::vector<int> src{1, 2, 3};
      std::string buffer{};
      expect(not glz::write_beve(src, buffer));

      std::list<int> dst{9, 9, 9, 9};
      expect(not glz::read<beve_shrink_opts{{.format = glz::BEVE}}>(dst, buffer));
      expect(dst == (std::list<int>{1, 2, 3}));
   };
};

// -------------------------------------------------------------------------------------------------
// Variant tagging representation. The shape is fixed per variant, and BEVE agrees with JSON on it
// byte for byte after transcoding -- that equivalence is what most of these assert.
// -------------------------------------------------------------------------------------------------

namespace beve_tagging_repr
{
   struct circle
   {
      double radius{};
   };
   using mixed = std::variant<circle, std::vector<double>, std::map<std::string, int>, int, std::monostate>;

   using same_shape = std::variant<std::vector<double>, std::deque<double>>;

   struct put
   {
      int x{};
   };
   struct del
   {
      std::string id{};
   };
   using with_none = std::variant<put, del, std::monostate>;

   struct adj_a
   {
      int a{};
   };
   struct adj_b
   {
      int b{};
   };
   using integral_ids = std::variant<adj_a, adj_b>;

   using smart_v = std::variant<std::unique_ptr<circle>, del>;

   // Fewer ids than alternatives: an unrecognized id selects the first unlabeled one. Both
   // alternatives share a field name so either can read the payload, isolating the id rule from
   // whether the content happens to fit.
   struct few_labeled
   {
      int n{};
   };
   struct few_default
   {
      int n{};
   };
   using few_ids = std::variant<few_labeled, few_default>;
}

template <>
struct glz::meta<beve_tagging_repr::few_ids>
{
   static constexpr std::string_view tag = "t";
   static constexpr std::string_view content = "c";
   static constexpr std::array<std::string_view, 1> ids{"lab"};
};

template <>
struct glz::meta<beve_tagging_repr::smart_v>
{
   static constexpr std::string_view tag = "k";
   static constexpr std::string_view content = "c";
   static constexpr std::array<std::string_view, 2> ids{"circle", "del"};
};

template <>
struct glz::meta<beve_tagging_repr::mixed>
{
   static constexpr std::string_view tag = "type";
   static constexpr std::string_view content = "value";
   static constexpr std::array<std::string_view, 5> ids{"circle", "vec", "map", "num", "none"};
};

template <>
struct glz::meta<beve_tagging_repr::same_shape>
{
   static constexpr std::string_view tag = "type";
   static constexpr std::string_view content = "value";
   static constexpr std::array<std::string_view, 2> ids{"vec", "deq"};
};

template <>
struct glz::meta<beve_tagging_repr::with_none>
{
   static constexpr std::string_view tag = "type";
   static constexpr std::array<std::string_view, 3> ids{"PUT", "DELETE", "NONE"};
};

template <>
struct glz::meta<beve_tagging_repr::integral_ids>
{
   static constexpr std::string_view tag = "t";
   static constexpr std::string_view content = "c";
   static constexpr std::array<int, 2> ids{7, 9};
};

// Writes, sizes, reads, and transcodes one value, asserting BEVE and JSON describe it identically.
template <class V>
void tagging_round_trip(V value, std::string_view expected_json)
{
   auto json = glz::write_json(value);
   expect(json.has_value());
   expect(*json == expected_json) << *json;

   auto beve = glz::write_beve(value);
   expect(beve.has_value());
   expect(glz::beve_size(value) == beve->size());

   std::string transcoded{};
   expect(not glz::beve_to_json(*beve, transcoded));
   expect(transcoded == *json) << transcoded;

   V out{};
   const auto ec = glz::read_beve(out, *beve);
   expect(not ec);
   expect(out.index() == value.index());
}

suite beve_variant_tagging_representation = [] {
   using namespace beve_tagging_repr;

   "adjacent tagging carries every alternative shape through BEVE"_test = [] {
      tagging_round_trip(mixed{circle{5}}, R"({"type":"circle","value":{"radius":5}})");
      tagging_round_trip(mixed{std::vector<double>{1, 2}}, R"({"type":"vec","value":[1,2]})");
      tagging_round_trip(mixed{std::map<std::string, int>{{"k", 1}}}, R"({"type":"map","value":{"k":1}})");
      tagging_round_trip(mixed{42}, R"({"type":"num","value":42})");
      tagging_round_trip(mixed{std::monostate{}}, R"({"type":"none","value":null})");
   };

   "adjacent tagging separates alternatives that share a wire shape"_test = [] {
      // Under internal tagging both alternatives encode as a bare typed array and the read returns
      // the first one with no error. The discriminator is what makes this recoverable.
      same_shape in{std::deque<double>{1, 2, 3}};
      auto beve = glz::write_beve(in);
      expect(beve.has_value());
      same_shape out{};
      expect(not glz::read_beve(out, *beve));
      expect(out.index() == 1);
      expect(std::get<1>(out) == std::deque<double>{1, 2, 3});
   };

   "adjacent tagging round-trips integral ids"_test = [] {
      tagging_round_trip(integral_ids{adj_b{5}}, R"({"t":9,"c":{"b":5}})");
   };

   "adjacent tagging rejects a malformed object"_test = [] {
      same_shape out{};
      // A bare array is not the adjacent shape.
      auto bare = glz::write_beve(std::vector<double>{1, 2});
      expect(bool(glz::read_beve(out, *bare)));

      // An id naming no alternative is an error, not a guess.
      auto ok = glz::write_beve(same_shape{std::deque<double>{1}});
      auto corrupted = *ok;
      const auto pos = corrupted.find("deq");
      expect(pos != std::string::npos);
      corrupted[pos] = 'z';
      expect(bool(glz::read_beve(out, corrupted)));
   };

   "a unit alternative is written as the discriminator alone"_test = [] {
      tagging_round_trip(with_none{std::monostate{}}, R"({"type":"NONE"})");
      tagging_round_trip(with_none{del{"abc"}}, R"({"type":"DELETE","id":"abc"})");
   };

   "a bare null still reads as the unit alternative"_test = [] {
      // Data written before the unit alternative carried a discriminator must keep parsing.
      const std::string null_value(1, char(glz::tag::null));
      with_none out{put{1}};
      expect(not glz::read_beve(out, null_value));
      expect(out.index() == 2);
   };

   "the adjacent reader accepts either key order and rejects a malformed body"_test = [] {
      // The writer always emits the discriminator first, so the reader's second pass is only
      // exercised by data from elsewhere. Build the reversed and malformed forms by hand.
      // `parts` is a flat key, value, key, value ... sequence; the header counts pairs.
      const auto obj = [](std::initializer_list<std::string> parts) {
         std::string s(1, char(glz::tag::object));
         s += char((parts.size() / 2) << 2);
         for (const auto& p : parts) s += p;
         return s;
      };
      const auto key = [](std::string_view k) { return std::string(1, char(k.size() << 2)) + std::string{k}; };
      const auto str = [](std::string_view v) {
         return std::string(1, char(glz::tag::string)) + std::string(1, char(v.size() << 2)) + std::string{v};
      };
      const auto vec = [] { return glz::write_beve(std::vector<double>{1.5, 2.5}).value(); };

      { // content before tag
         same_shape out{};
         expect(not glz::read_beve(out, obj({key("value"), vec(), key("type"), str("deq")})));
         expect(out.index() == 1);
         expect(std::get<1>(out) == std::deque<double>{1.5, 2.5});
      }
      { // an extra key is rejected under default options and skipped when tolerated
         const auto extra = obj({key("type"), str("deq"), key("value"), vec(), key("junk"), str("x")});
         same_shape strict{};
         expect(bool(glz::read_beve(strict, extra)));
         same_shape lax{};
         expect(not glz::read<glz::opts{.format = glz::BEVE, .error_on_unknown_keys = false}>(lax, extra));
         expect(lax.index() == 1);
      }
      { // missing content, and missing discriminator
         same_shape out{};
         expect(bool(glz::read_beve(out, obj({key("type"), str("deq")}))));
         expect(bool(glz::read_beve(out, obj({key("value"), vec()}))));
      }
   };

   "an unrecognized id falls back to the unlabeled alternative in both adjacent forms"_test = [] {
      // The id is a headered string value, [tag::string][len][bytes]; rewriting its bytes in place
      // keeps the rest of the buffer valid.
      const std::string labeled_id{char(glz::tag::string), char(3 << 2), 'l', 'a', 'b'};

      { // keyed
         auto ok = glz::write_beve(few_ids{few_labeled{5}});
         expect(ok.has_value());
         auto unknown = *ok;
         const auto pos = unknown.find(labeled_id);
         expect(pos != std::string::npos);
         unknown.replace(pos + 2, 3, "zzz");

         few_ids out{};
         expect(not glz::read_beve(out, unknown));
         expect(out.index() == 1); // the unlabeled default, not an error
         expect(std::get<1>(out).n == 5);
      }
      { // positional, through the [id, value] projection
         auto ok = glz::write_beve_untagged(few_ids{few_labeled{5}});
         expect(ok.has_value());
         auto unknown = *ok;
         const auto pos = unknown.find(labeled_id);
         expect(pos != std::string::npos);
         unknown.replace(pos + 2, 3, "zzz");

         few_ids out{};
         expect(not glz::read_beve_untagged(out, unknown));
         expect(out.index() == 1);
         expect(std::get<1>(out).n == 5);
      }
   };

   "adjacent tagging carries smart-pointer alternatives"_test = [] {
      // variant_alternative_object_t maps memory objects through to the pointee; adjacent tagging
      // nests them rather than merging, so the pointee's own object is untouched.
      tagging_round_trip(smart_v{std::make_unique<circle>(circle{2})}, R"({"k":"circle","c":{"radius":2}})");
      tagging_round_trip(smart_v{del{"z"}}, R"({"k":"del","c":{"id":"z"}})");
   };
};

namespace beve_depth
{
   struct alt_a
   {
      int a{};
   };
   struct alt_b
   {
      int b{};
   };
   using two_object_v = std::variant<alt_a, alt_b>;

   struct one_field
   {
      int a{};
   };

   // Recursive types: input alone decides how deep the reader descends.
   struct list_node
   {
      std::unique_ptr<list_node> next{};
      int n{};
   };
   struct tree_node
   {
      std::vector<tree_node> children{};
   };

   // { "zz": [[[[ ... ]]]] } -- two bytes per nesting level, and "zz" belongs to no alternative, so a
   // variant's key scan skips the whole nest and a lax struct read skips it as an unknown key.
   inline std::string nested_arrays(size_t levels)
   {
      std::string b;
      b.push_back(char(glz::tag::object));
      b.push_back(char(1 << 2)); // one key
      b.push_back(char(2 << 2)); // key length
      b += "zz";
      for (size_t i = 0; i < levels; ++i) {
         b.push_back(char(glz::tag::generic_array));
         b.push_back(char(1 << 2)); // one element
      }
      b.push_back(char(glz::tag::null));
      return b;
   }

   inline std::string nested_list(size_t levels)
   {
      list_node root{};
      auto* cur = &root;
      for (size_t i = 0; i < levels; ++i) {
         cur->next = std::make_unique<list_node>();
         cur = cur->next.get();
      }
      return glz::write_beve(root).value();
   }

   inline std::string nested_tree(size_t levels)
   {
      tree_node root{};
      auto* cur = &root;
      for (size_t i = 0; i < levels; ++i) {
         cur->children.emplace_back();
         cur = &cur->children.front();
      }
      return glz::write_beve(root).value();
   }

   // Two object alternatives with identical key sets, so deduction never narrows to one candidate
   // and resolution has to try them. Recursive, so the retries nest.
   struct amb_node_a;
   struct amb_node_b;
   struct amb_leaf
   {
      int v{};
   };
   using amb_v = std::variant<amb_leaf, std::shared_ptr<amb_node_a>, std::shared_ptr<amb_node_b>>;
   struct amb_node_a
   {
      amb_v child{};
      int n{};
   };
   struct amb_node_b
   {
      amb_v child{};
      int n{};
   };

   inline std::string ambiguous_nest(size_t levels)
   {
      amb_v v{amb_leaf{1}};
      const auto leaf = glz::write_beve(v).value();
      for (size_t i = 0; i < levels; ++i) {
         auto n = std::make_shared<amb_node_b>();
         n->child = std::move(v);
         n->n = int(i);
         v = std::move(n);
      }
      auto buffer = glz::write_beve(v).value();
      // Rename the innermost leaf's only key so the bottom of the nest fails with unknown_key. The
      // leaf is found by its whole encoding rather than by its key's byte: an enclosing node's "n"
      // value is a byte too, and n = 118 is a 'v'.
      const auto at = buffer.find(leaf);
      if (at == std::string::npos || buffer.find(leaf, at + 1) != std::string::npos) {
         std::abort(); // the nest must contain the leaf exactly once
      }
      buffer[at + leaf.find('v')] = 'q';
      return buffer;
   }
}

suite beve_recursion_depth_limit = [] {
   using namespace beve_depth;

   "a hostile nest of arrays is rejected rather than overflowing the stack"_test = [] {
      // Two bytes per level: 200k levels is 400 KB of input against a default 8 MB stack (1 MB on
      // Windows). The read must stop at max_recursive_depth_limit instead of recursing to a crash.
      const auto buffer = nested_arrays(200'000);

      two_object_v variant_out{};
      expect(glz::read_beve(variant_out, buffer) == glz::error_code::exceeded_max_recursive_depth);

      // error_on_unknown_keys off is what lets a plain struct reach the same skip path.
      constexpr glz::opts lax{.format = glz::BEVE, .error_on_unknown_keys = false};
      one_field struct_out{};
      expect(glz::read<lax>(struct_out, buffer) == glz::error_code::exceeded_max_recursive_depth);

      // The transcoder has always been guarded; the reader now agrees with it.
      std::string json{};
      expect(glz::beve_to_json(buffer, json) == glz::error_code::exceeded_max_recursive_depth);
   };

   "the limit binds the typed readers, not just skipping"_test = [] {
      // A recursive struct nests once per input object, so the object reader has to count the levels
      // itself -- nothing is skipped along the way.
      list_node shallow_out{};
      expect(not glz::read_beve(shallow_out, nested_list(100))) << "a list within the limit must read";

      list_node deep_out{};
      expect(glz::read_beve(deep_out, nested_list(glz::max_recursive_depth_limit + 50)) ==
             glz::error_code::exceeded_max_recursive_depth);
   };

   "nested generic arrays are bounded for typed containers too"_test = [] {
      // Each tree_node level is two wire levels, the object and the array its member holds, so the
      // limit is reached at half the struct depth. That is the accounting the JSON reader uses.
      tree_node shallow_out{};
      expect(not glz::read_beve(shallow_out, nested_tree(100)));

      tree_node deep_out{};
      expect(glz::read_beve(deep_out, nested_tree(glz::max_recursive_depth_limit)) ==
             glz::error_code::exceeded_max_recursive_depth);
   };

   "an over-nested buffer is reported as such, not as a failed variant match"_test = [] {
      // Every alternative of a variant (glz::generic among them) fails on input this deep, and the
      // depth is the honest diagnosis, so it has to survive the resolution loop rather than be
      // reported as no_matching_variant_type.
      std::string nest;
      for (size_t i = 0; i < glz::max_recursive_depth_limit + 50; ++i) {
         nest.push_back(char(glz::tag::generic_array));
         nest.push_back(char(1 << 2));
      }
      nest.push_back(char(glz::tag::null));

      glz::generic out{};
      expect(glz::read_beve(out, nest) == glz::error_code::exceeded_max_recursive_depth);
   };

   "beve_to_json binds at the same level as the readers"_test = [] {
      // Only containers take a level, so a scalar fits inside the deepest container the limit allows.
      constexpr auto limit = glz::max_recursive_depth_limit;
      const auto build = [](size_t levels, std::string_view innermost) {
         std::string b;
         for (size_t i = 0; i < levels; ++i) {
            b.push_back(char(glz::tag::generic_array));
            b.push_back(char(1 << 2)); // one element
         }
         b += innermost;
         return b;
      };
      const std::string one{char(glz::tag::u8), char(1)};
      const std::string empty{char(glz::tag::generic_array), char(0)};

      glz::generic out{};
      std::string json{};
      expect(not glz::read_beve(out, build(limit, one)));
      expect(not glz::beve_to_json(build(limit, one), json));
      expect(json == std::string(limit, '[') + "1" + std::string(limit, ']'));
      expect(not glz::beve_to_json(build(limit - 1, empty), json));

      expect(glz::read_beve(out, build(limit, empty)) == glz::error_code::exceeded_max_recursive_depth);
      expect(glz::beve_to_json(build(limit, empty), json) == glz::error_code::exceeded_max_recursive_depth);
   };

   "an ambiguous nest cannot multiply the work of resolving it"_test = [] {
      // Resolution is speculative: an alternative is parsed to find out whether it fits, and a
      // rejected one is rewound and the next tried. Nest that and the re-parses multiply -- measured
      // at ~4.3x per level, so 189 bytes took 55 seconds and 256 levels would never return. The
      // speculation budget caps the total re-parsed bytes, so the cost stops growing with depth;
      // see speculation_guard.hpp for what is timed.
      glz_test::expect_bounded_by_speculation_budget(
         ambiguous_nest,
         [](const std::string& buffer, glz::context& ctx) {
            amb_v out{};
            return glz::read<glz::opts{.format = glz::BEVE}>(out, buffer, ctx);
         },
         glz::error_code::unknown_key, 4, 16, 64);
   };

   "the budget does not penalise many variants side by side"_test = [] {
      // The bound is on re-parsed bytes relative to the input, so width costs the same per element
      // however wide the document is: each element rejects the first alternative once.
      std::string buffer = "[";
      for (size_t i = 0; i < 50'000; ++i) {
         if (i) buffer += ',';
         buffer += R"({"b":1})";
      }
      buffer += "]";

      std::vector<std::variant<beve_depth::alt_a, beve_depth::alt_b>> out{};
      const auto ec = glz::read_json(out, buffer); // JSON: same resolution machinery, readable inline
      expect(not ec) << glz::format_error(ec, buffer);
      expect(out.size() == 50'000);
   };

   "a bogus element count cannot spin a set read"_test = [] {
      // The count is attacker controlled and capped only at 2^48; without a bound against the
      // remaining input the loop errors on every element and keeps going for hours.
      std::string buffer;
      buffer.push_back(char(glz::tag::generic_array));
      const uint64_t count = (uint64_t{1} << 48) - 1;
      const uint64_t compressed = (count << 2) | 0b11; // 8 byte compressed count
      for (int i = 0; i < 8; ++i) {
         buffer.push_back(char(uint8_t(compressed >> (8 * i))));
      }

      std::set<std::vector<int>> out{};
      expect(glz::read_beve(out, buffer) == glz::error_code::invalid_length);
   };
};

suite beve_context_reuse = [] {
   "a context reused after a failed read still reads"_test = [] {
      static constexpr glz::opts options{.format = glz::BEVE};
      const std::map<std::string, std::vector<std::vector<int>>> value{{"a", {{1, 2}, {3, 4}}}, {"b", {{5}}}};
      std::string good{};
      expect(not glz::write_beve(value, good));
      const std::string bad = good.substr(0, good.size() / 2);

      glz::context ctx{};
      std::map<std::string, std::vector<std::vector<int>>> first{};
      expect(bool(glz::read<options>(first, bad, ctx)));
      expect(ctx.depth == 0u) << ctx.depth;

      std::map<std::string, std::vector<std::vector<int>>> second{};
      const auto ec = glz::read<options>(second, good, ctx);
      expect(ec == glz::error_code::none) << glz::format_error(ec, good);
      expect(second == value);
   };
};

// Regression coverage for GitHub issue #2854: the BEVE readers each carry their own emptiness
// check, so the shared fix in core/read.hpp proves nothing about them.
template <class Buffer>
concept appendable_with_delimiter = requires(Buffer& buffer) { glz::write_beve_append_with_delimiter(1, buffer); };

suite contiguous_buffer_without_empty = [] {
   "read_beve round trip"_test = [] {
      test_buffers::qt_style_buffer buffer{};
      expect(not glz::write_beve(std::vector<int>{1, 2, 3}, buffer));

      std::vector<int> value{};
      expect(not glz::read_beve(value, buffer));
      expect(value == std::vector<int>{1, 2, 3});
   };

   "read_beve_delimited"_test = [] {
      std::string written{};
      expect(not glz::write_beve_delimited(std::vector<int>{4, 5, 6}, written));

      test_buffers::qt_style_buffer buffer{};
      buffer.assign(written);

      std::vector<int> values{};
      expect(not glz::read_beve_delimited(values, buffer));
      expect(values == std::vector<int>{4, 5, 6});
   };

   "read_beve_delimited on an empty buffer"_test = [] {
      test_buffers::qt_style_buffer buffer{};
      std::vector<int> values{1, 2};
      expect(not glz::read_beve_delimited(values, buffer));
      expect(values.empty());
   };

   "lazy_beve"_test = [] {
      // read_only_buffer, not qt_style_buffer: lazy_beve used to index the buffer directly, and a
      // fixture with operator[] would compile either way and prove nothing.
      std::string written{};
      expect(not glz::write_beve(std::vector<int>{7, 8}, written));

      const test_buffers::read_only_buffer buffer{written};
      expect(glz::lazy_beve(buffer).has_value());

      const test_buffers::read_only_buffer empty{};
      expect(not glz::lazy_beve(empty).has_value());
   };

   "append a delimiter to a buffer without push_back"_test = [] {
      // qt_style_buffer has no push_back, which is what the delimiter write used to require.
      // Appending also needs a buffer that can grow, so a fixed-size one is rejected at the call
      // site rather than inside the body.
      static_assert(appendable_with_delimiter<std::string>);
      static_assert(not appendable_with_delimiter<std::array<char, 64>>);

      test_buffers::qt_style_buffer buffer{};
      expect(not glz::write_beve(1, buffer));
      expect(not glz::write_beve_append_with_delimiter(2, buffer));

      std::vector<int> values{};
      expect(not glz::read_beve_delimited(values, buffer));
      expect(values == std::vector<int>{1, 2});
   };
};

namespace beve_complex_subtypes
{
   // Offset of the COMPLEX HEADER: the byte after the first complex extension tag (0x1E)
   inline size_t complex_header_offset(const std::string& buffer)
   {
      const auto pos = buffer.find(char(glz::tag::extensions | 0b00011'000));
      expect(pos != std::string::npos && pos + 1 < buffer.size()) << "no complex value in buffer";
      return pos == std::string::npos ? 0 : pos + 1;
   }

   // Rewrites the sub-type bits (0-2) of the first COMPLEX HEADER in the buffer
   inline void set_complex_subtype(std::string& buffer, uint8_t subtype)
   {
      auto& header = buffer[complex_header_offset(buffer)];
      header = char((uint8_t(header) & ~glz::extension::complex_subtype_mask) | subtype);
   }

   constexpr glz::opts skip_unknown{.format = glz::BEVE, .error_on_unknown_keys = false};

   // examples/aligned_complex_float64_array.beve from the BEVE specification repository:
   // [1.0 + 2.0i, 3.0 + 4.0i] as an aligned complex array (complex sub-type 2) at the start of a message
   // Functions rather than globals: suite bodies run during static initialization, before a dynamically
   // initialized inline variable is guaranteed to be constructed (MSVC ABI)
   inline std::string golden_aligned_complex()
   {
      return std::string{
         "\x1E\x62\x5C\x64\x10\x02\x00\x00"
         "\x00\x00\x00\x00\x00\x00\xF0\x3F"
         "\x00\x00\x00\x00\x00\x00\x00\x40"
         "\x00\x00\x00\x00\x00\x00\x08\x40"
         "\x00\x00\x00\x00\x00\x00\x10\x40",
         40};
   }

   inline std::vector<std::complex<double>> golden_values() { return {{1.0, 2.0}, {3.0, 4.0}}; }

   // Numerical type (bits 3-4) and BYTE COUNT (bits 5-7) shared by the COMPLEX HEADER and numeric headers
   template <class X>
   constexpr uint8_t numeric_bits = uint8_t(
      (std::floating_point<X> ? 0 : (std::is_signed_v<X> ? 0b000'01'000 : 0b000'10'000)) | (glz::byte_count<X> << 5));

   inline void append_compressed(std::string& out, size_t n)
   {
      expect(n < 16384);
      if (n < 64) {
         out.push_back(char(n << 2));
      }
      else {
         const auto v = uint16_t((n << 2) | 1);
         out.push_back(char(v & 0xFF));
         out.push_back(char(v >> 8));
      }
   }

   template <class X>
   void append_le(std::string& out, X x)
   {
      if constexpr (std::endian::native == std::endian::big) {
         glz::byteswap_le(x);
      }
      char bytes[sizeof(X)];
      std::memcpy(bytes, &x, sizeof(X));
      out.append(bytes, sizeof(X));
   }

   // Hand-encodes an aligned complex array (complex sub-type 2) as a writer placing it `offset` bytes into a
   // message would. Padding bytes default to 0xAA, since decoders must ignore their contents.
   template <class X>
   std::string encode_aligned_complex(const std::vector<std::complex<X>>& values, size_t offset = 0,
                                      char padding_byte = char(0xAA))
   {
      std::string out{};
      out.push_back(char(glz::tag::extensions | 0b00011'000));
      out.push_back(char(numeric_bits<X> | glz::extension::complex_aligned_array));
      out.push_back(char(glz::tag::aligned_typed_array));
      out.push_back(char(numeric_bits<X> | glz::tag::typed_array));
      append_compressed(out, 2 * values.size());
      const size_t padding = (sizeof(X) - (offset + out.size() + 1) % sizeof(X)) % sizeof(X);
      out.push_back(char(padding));
      out.append(padding, padding_byte);
      for (const auto& c : values) {
         append_le(out, c.real());
         append_le(out, c.imag());
      }
      return out;
   }

   // Replaces the first complex value in `buffer`, a complex array of `n` elements with components of type X
   // written as sub-type 1, with `replacement`
   template <class X>
   void replace_complex_array(std::string& buffer, size_t n, const std::string& replacement)
   {
      const size_t start = complex_header_offset(buffer) - 1;
      const size_t old_length = 2 + (n < 64 ? 1 : 2) + n * 2 * sizeof(X);
      buffer.replace(start, old_length, replacement);
   }

   // A struct with a complex array member, encoded with `member` (the bytes of a complex value) in its place
   inline std::string struct_with_complex_member(const std::string& member)
   {
      std::string buffer{};
      expect(not glz::write_beve(WithComplexArray{.id = 7, .values = {{1.0, 2.0}}, .name = "after"}, buffer));
      replace_complex_array<double>(buffer, 1, member);
      return buffer;
   }

   template <class X>
   std::vector<std::complex<X>> sample_values()
   {
      if constexpr (std::floating_point<X>) {
         return {{X(1.5), X(-2.25)}, {X(3), X(4)}, {X(-0.5), X(1000)}};
      }
      else if constexpr (std::is_signed_v<X>) {
         return {{X(-1), X(2)}, {std::numeric_limits<X>::min(), std::numeric_limits<X>::max()}, {X(0), X(-7)}};
      }
      else {
         return {{X(1), X(2)}, {X(0), std::numeric_limits<X>::max()}, {X(9), X(0)}};
      }
   }

   // Calls f.template operator()<X>() for every component type BEVE writes complex values with
   void for_each_component_type(auto&& f)
   {
      f.template operator()<float>();
      f.template operator()<double>();
      f.template operator()<int8_t>();
      f.template operator()<int16_t>();
      f.template operator()<int32_t>();
      f.template operator()<int64_t>();
      f.template operator()<uint8_t>();
      f.template operator()<uint16_t>();
      f.template operator()<uint32_t>();
      f.template operator()<uint64_t>();
   }

   // A leading string of adjustable length moves the complex array to any offset in the message
   template <class X>
   struct prefixed_complex
   {
      std::string prefix{};
      std::vector<std::complex<X>> values{};

      bool operator==(const prefixed_complex&) const = default;
   };

   struct complex_span_view
   {
      int id{};
      std::span<const std::complex<double>> values{};
      std::string name{};
   };

   struct complex_float_span_view
   {
      int id{};
      std::span<const std::complex<float>> values{};
      std::string name{};
   };
}

suite beve_complex_subtype_tests = [] {
   using namespace beve_complex_subtypes;

   "undefined complex sub-types are rejected by every reader"_test = [] {
      for (uint8_t subtype = 3; subtype <= 7; ++subtype) {
         std::string array_buffer{};
         expect(not glz::write_beve(std::vector<std::complex<double>>{{1.0, 2.0}, {3.0, 4.0}}, array_buffer));
         set_complex_subtype(array_buffer, subtype);

         std::vector<std::complex<double>> values{};
         expect(glz::read_beve(values, array_buffer).ec == glz::error_code::syntax_error) << int(subtype);

         std::string json{};
         expect(glz::beve_to_json(array_buffer, json).ec == glz::error_code::syntax_error) << int(subtype);

         const auto header = glz::beve_peek_header(array_buffer);
         expect(not header.has_value()) << int(subtype);
         if (not header) {
            expect(header.error().ec == glz::error_code::syntax_error);
            expect(header.error().count == 1u);
         }

         std::string number_buffer{};
         expect(not glz::write_beve(std::complex<double>{1.0, 2.0}, number_buffer));
         set_complex_subtype(number_buffer, subtype);
         std::complex<double> number{};
         expect(glz::read_beve(number, number_buffer).ec == glz::error_code::syntax_error) << int(subtype);

         // Skipping an unknown member cannot find the end of a value whose layout is undefined
         std::string struct_buffer{};
         expect(not glz::write_beve(WithComplexArray{.id = 7, .values = {{1.0, 2.0}}, .name = "after"}, struct_buffer));
         set_complex_subtype(struct_buffer, subtype);
         SkipSimple dst{};
         expect(glz::read<skip_unknown>(dst, struct_buffer).ec == glz::error_code::syntax_error) << int(subtype);
      }
   };

   "the hand encoder reproduces the golden file"_test = [] {
      expect(encode_aligned_complex(golden_values(), 0, '\0') == golden_aligned_complex());
   };

   "the golden aligned complex array decodes"_test = [] {
      std::vector<std::complex<double>> values{};
      expect(not glz::read_beve(values, golden_aligned_complex()));
      expect(values == golden_values());

      std::array<std::complex<double>, 2> fixed{};
      expect(not glz::read_beve(fixed, golden_aligned_complex()));
      expect(fixed[0] == golden_values()[0] && fixed[1] == golden_values()[1]);

      std::deque<std::complex<double>> deque{};
      expect(not glz::read_beve(deque, golden_aligned_complex()));
      expect(std::ranges::equal(deque, golden_values()));

      std::string json{};
      expect(not glz::beve_to_json(golden_aligned_complex(), json));
      expect(json == "[[1,2],[3,4]]") << json;

      const auto header = glz::beve_peek_header(golden_aligned_complex());
      expect(header.has_value());
      if (header) {
         expect(header->type == glz::tag::extensions);
         expect(header->ext_type == glz::extension::complex);
         expect(header->count == 2u); // complex elements, not the 4 components
         expect(header->header_size == 6u); // tag, complex, aligned and numeric headers, SIZE, PADDING_LENGTH
      }
   };

   "aligned complex arrays read at every padding length"_test = [] {
      for_each_component_type([]<class X>() {
         const auto values = sample_values<X>();
         std::string unaligned{};
         expect(not glz::write_beve(values, unaligned));
         std::string expected_json{};
         expect(not glz::beve_to_json(unaligned, expected_json));

         // Each offset gives a distinct padding length, from 0 to sizeof(X) - 1
         for (size_t offset = 0; offset < sizeof(X); ++offset) {
            const auto buffer = encode_aligned_complex(values, offset);
            expect(uint8_t(buffer[5]) == (sizeof(X) - (offset + 6) % sizeof(X)) % sizeof(X));

            std::vector<std::complex<X>> decoded{};
            expect(not glz::read_beve(decoded, buffer)) << sizeof(X) << offset;
            expect(decoded == values);

            std::array<std::complex<X>, 3> fixed{};
            expect(not glz::read_beve(fixed, buffer));
            expect(std::ranges::equal(fixed, values));

            std::string json{};
            expect(not glz::beve_to_json(buffer, json));
            expect(json == expected_json) << json;

            const auto header = glz::beve_peek_header(buffer);
            expect(header.has_value() && header->count == 3u && header->header_size == 6u);
         }

         const auto empty = encode_aligned_complex(std::vector<std::complex<X>>{});
         std::vector<std::complex<X>> decoded{{X(1), X(1)}};
         expect(not glz::read_beve(decoded, empty));
         expect(decoded.empty());
         std::string json{};
         expect(not glz::beve_to_json(empty, json));
         expect(json == "[]") << json;
         const auto header = glz::beve_peek_header(empty);
         expect(header.has_value() && header->count == 0u);
      });
   };

   "skipping an aligned complex member resumes exactly after it"_test = [] {
      // Before complex sub-types were fully decoded, skip treated sub-type 2 as a single complex number and
      // resumed parsing in the middle of the payload.
      for (const auto& values : {golden_values(), std::vector<std::complex<double>>{},
                                 std::vector<std::complex<double>>(70, std::complex<double>{-1.0, 0.5})}) {
         std::string buffer{};
         expect(not glz::write_beve(WithComplexArray{.id = 7, .values = values, .name = "after"}, buffer));
         const size_t start = complex_header_offset(buffer) - 1;
         replace_complex_array<double>(buffer, values.size(), encode_aligned_complex(values, start));

         WithComplexArray full{};
         expect(not glz::read_beve(full, buffer));
         expect(full.id == 7 && full.values == values && full.name == "after");

         SkipSimple skipped{};
         const auto ec = glz::read<skip_unknown>(skipped, buffer);
         expect(not ec) << glz::format_error(ec, buffer);
         expect(skipped.id == 7 && skipped.name == "after");

         std::string json{};
         expect(not glz::beve_to_json(buffer, json));
         std::string expected_json{};
         expect(not glz::write_json(full, expected_json));
         expect(json == expected_json) << json;

         auto doc = glz::lazy_beve(buffer);
         expect(doc.has_value());
         if (doc) {
            expect((*doc)["name"].get<std::string>().value_or("") == "after");
         }
      }
   };

   "aligned complex arrays reject malformed nested values"_test = [] {
      auto patched = [](size_t index, char byte) {
         auto buffer = golden_aligned_complex();
         buffer[index] = byte;
         return buffer;
      };

      auto expect_rejected = [](const std::string& buffer, glz::error_code expected, const char* what) {
         std::vector<std::complex<double>> values{};
         const auto read_ec = glz::read_beve(values, buffer).ec;
         expect(read_ec == expected) << what << ": read_beve gave " << int(read_ec);

         std::string json{};
         const auto json_ec = glz::beve_to_json(buffer, json).ec;
         expect(json_ec == expected) << what << ": beve_to_json gave " << int(json_ec);

         // As an unknown struct member, which is skipped
         SkipSimple skipped{};
         const auto skip_ec = glz::read<skip_unknown>(skipped, struct_with_complex_member(buffer)).ec;
         expect(skip_ec == expected) << what << ": skip gave " << int(skip_ec);
      };

      // The nested value must be an aligned typed array: here it is a plain float64 typed array of 4 components
      const std::string unaligned = std::string{"\x1E\x62\x64\x10", 4} + golden_aligned_complex().substr(8);
      expect_rejected(unaligned, glz::error_code::syntax_error, "unaligned nested typed array");

      // The nested numeric header must match the complex header's numerical type and byte count
      expect_rejected(patched(3, '\x44'), glz::error_code::syntax_error, "float32 nested in float64 complex");
      expect_rejected(patched(3, '\x6C'), glz::error_code::syntax_error, "int64 nested in float64 complex");
      expect_rejected(patched(3, '\x7C'), glz::error_code::syntax_error, "non-numeric nested header");

      // The component count must be even
      expect_rejected(patched(4, '\x0C'), glz::error_code::syntax_error, "odd component count");

      // Padding is at most alignment - 1 bytes
      expect_rejected(patched(5, '\x08'), glz::error_code::syntax_error, "oversized padding length");

      // A mismatched numeric header is rejected before its declared size is trusted
      std::string oversized{"\x1E\x62\x5C\x44", 4};
      append_le(oversized, uint64_t((uint64_t(1) << 40) << 2 | 3));
      oversized.push_back('\x00');
      expect_rejected(oversized, glz::error_code::syntax_error, "mismatched header with huge size");

      // With matching headers, a declared size larger than the buffer is reported before allocating. A 4-byte
      // SIZE, which every platform decodes
      std::string huge{"\x1E\x62\x5C\x64", 4};
      append_le(huge, uint32_t((uint32_t(1) << 28) << 2 | 2));
      huge.push_back('\x00');
      expect_rejected(huge, glz::error_code::unexpected_end, "huge size");

      // An 8-byte SIZE is out of bounds on 64-bit, and not supported on 32-bit, which cannot address it
      oversized[3] = '\x64';
      expect_rejected(
         oversized,
         sizeof(size_t) > sizeof(uint32_t) ? glz::error_code::unexpected_end : glz::error_code::invalid_length,
         "huge 8-byte size");

      // Truncated anywhere after the complex header. A struct member cut short is followed by the rest of the
      // struct, so for skipping the struct buffer itself ends inside the member.
      const auto struct_buffer = struct_with_complex_member(golden_aligned_complex());
      const size_t member_start = complex_header_offset(struct_buffer) - 1;
      for (size_t length = 2; length < golden_aligned_complex().size(); ++length) {
         const auto truncated = golden_aligned_complex().substr(0, length);
         std::vector<std::complex<double>> values{};
         expect(glz::read_beve(values, truncated).ec == glz::error_code::unexpected_end) << length;
         std::string json{};
         expect(glz::beve_to_json(truncated, json).ec == glz::error_code::unexpected_end) << length;
         SkipSimple skipped{};
         expect(glz::read<skip_unknown>(skipped, struct_buffer.substr(0, member_start + length)).ec ==
                glz::error_code::unexpected_end)
            << length;
      }

      auto peek_error = [](const std::string& buffer) {
         const auto header = glz::beve_peek_header(buffer);
         return header ? glz::error_ctx{} : header.error();
      };
      expect(peek_error(unaligned).ec == glz::error_code::syntax_error && peek_error(unaligned).count == 2u);
      expect(peek_error(patched(3, '\x44')).ec == glz::error_code::syntax_error);
      expect(peek_error(patched(3, '\x44')).count == 3u);
      expect(peek_error(patched(4, '\x0C')).ec == glz::error_code::syntax_error);
      expect(peek_error(patched(4, '\x0C')).count == 4u);
      for (size_t length = 2; length < 6; ++length) {
         expect(peek_error(golden_aligned_complex().substr(0, length)).ec == glz::error_code::unexpected_end);
      }

      // A single complex value cannot be read from an array
      std::complex<double> number{};
      expect(glz::read_beve(number, golden_aligned_complex()).ec == glz::error_code::syntax_error);
   };

   if constexpr (std::endian::native == std::endian::little) {
      "zero-copy span<const std::complex<double>> from an aligned complex array"_test = [] {
         alignas(8) std::array<char, 40> storage{};
         std::memcpy(storage.data(), golden_aligned_complex().data(), storage.size());
         const std::string_view buffer{storage.data(), storage.size()};

         std::span<const std::complex<double>> view{};
         expect(not glz::read_beve(view, buffer));
         expect(view.size() == 2u);
         expect(std::ranges::equal(view, golden_values()));
         expect(reinterpret_cast<const char*>(view.data()) == storage.data() + 8);

         // A span with a static extent has no empty state, so it starts out viewing placeholder storage
         const std::array<std::complex<double>, 3> placeholder{};
         std::span<const std::complex<double>, 2> fixed_view{placeholder.data(), 2};
         expect(not glz::read_beve(fixed_view, buffer));
         expect(fixed_view.data() == view.data());

         std::span<const std::complex<double>, 3> wrong_extent{placeholder};
         expect(glz::read_beve(wrong_extent, buffer).ec == glz::error_code::syntax_error);

         std::span<const std::complex<float>> wrong_type{};
         expect(glz::read_beve(wrong_type, buffer).ec == glz::error_code::syntax_error);

         // An unaligned complex array gives no alignment guarantee, so it cannot back a multi-byte span
         std::string unaligned{};
         expect(not glz::write_beve(golden_values(), unaligned));
         expect(glz::read_beve(view, unaligned).ec == glz::error_code::syntax_error);
      };

      "zero-copy complex span as a struct member"_test = [] {
         std::string buffer{};
         const std::vector<std::complex<double>> values(8, std::complex<double>{0.25, -4.0});
         expect(not glz::write_beve(WithComplexArray{.id = 3, .values = values, .name = "view"}, buffer));
         const size_t start = complex_header_offset(buffer) - 1;
         replace_complex_array<double>(buffer, values.size(), encode_aligned_complex(values, start));

         complex_span_view view{};
         expect(not glz::read_beve(view, buffer));
         expect(view.id == 3 && view.name == "view");
         expect(std::ranges::equal(view.values, values));
         const auto* bytes = reinterpret_cast<const char*>(view.values.data());
         expect(bytes > buffer.data() && bytes < buffer.data() + buffer.size());
         expect(reinterpret_cast<uintptr_t>(view.values.data()) % alignof(std::complex<double>) == 0u);
      };
   }

   "zero-copy single-byte complex spans accept either array sub-type"_test = [] {
      const std::vector<std::complex<int8_t>> values{{-1, 2}, {3, -4}};

      std::string unaligned{};
      expect(not glz::write_beve(values, unaligned));
      std::span<const std::complex<int8_t>> view{};
      expect(not glz::read_beve(view, unaligned));
      expect(std::ranges::equal(view, values));

      const auto aligned = encode_aligned_complex(values);
      expect(not glz::read_beve(view, aligned));
      expect(std::ranges::equal(view, values));
      expect(reinterpret_cast<const char*>(view.data()) == aligned.data() + 6);
   };

   "aligned writing reproduces the golden file"_test = [] {
      std::string buffer{};
      expect(not glz::write<aligned_beve_opts>(golden_values(), buffer));
      expect(buffer == golden_aligned_complex());
      expect(glz::beve_size<aligned_beve_opts>(golden_values()) == golden_aligned_complex().size());
   };

   "aligned complex arrays round trip at every padding length"_test = [] {
      for_each_component_type([]<class X>() {
         if constexpr (sizeof(X) > 1) {
            const auto sample = sample_values<X>();
            // 40 elements are 80 components, which need a two-byte SIZE where the element count needs one
            for (const size_t n : {size_t(0), size_t(3), size_t(40)}) {
               std::vector<std::complex<X>> values{};
               for (size_t i = 0; i < n; ++i) {
                  values.push_back(sample[i % sample.size()]);
               }

               std::set<size_t> paddings{};
               for (size_t prefix_length = 0; prefix_length < 2 * sizeof(X); ++prefix_length) {
                  const prefixed_complex<X> src{std::string(prefix_length, 'p'), values};
                  std::string buffer{};
                  expect(not glz::write<aligned_beve_opts>(src, buffer));
                  expect(glz::beve_size<aligned_beve_opts>(src) == buffer.size());

                  const size_t header = complex_header_offset(buffer);
                  expect(uint8_t(buffer[header]) == (numeric_bits<X> | glz::extension::complex_aligned_array));
                  const size_t padding_index = header + 3 + (2 * n < 64 ? 1 : 2);
                  const size_t padding = uint8_t(buffer[padding_index]);
                  paddings.insert(padding);
                  // DATA is aligned relative to the start of the message
                  expect((padding_index + 1 + padding) % sizeof(X) == 0u);

                  prefixed_complex<X> dst{};
                  expect(not glz::read_beve(dst, buffer));
                  expect(dst == src);

                  // Alignment is a storage property: the JSON matches the unaligned encoding
                  std::string unaligned{};
                  expect(not glz::write_beve(src, unaligned));
                  std::string json{};
                  std::string expected_json{};
                  expect(not glz::beve_to_json(buffer, json));
                  expect(not glz::beve_to_json(unaligned, expected_json));
                  expect(json == expected_json) << json;

                  SkipSimple skipped{};
                  expect(not glz::read<skip_unknown>(skipped, buffer));
               }
               expect(paddings.size() == sizeof(X)) << "every padding length is exercised";
            }
         }
      });
   };

   "aligned mode writes single-byte complex components as a complex array"_test = [] {
      auto check = []<class X>() {
         const auto values = sample_values<X>();
         std::string aligned{};
         expect(not glz::write<aligned_beve_opts>(values, aligned));
         std::string unaligned{};
         expect(not glz::write_beve(values, unaligned));
         expect(aligned == unaligned);
         expect(uint8_t(aligned[1]) == (numeric_bits<X> | glz::extension::complex_array));
         expect(glz::beve_size<aligned_beve_opts>(values) == aligned.size());
      };
      check.template operator()<int8_t>();
      check.template operator()<uint8_t>();
   };

   "non-aligned mode writes complex arrays unchanged"_test = [] {
      std::string buffer{};
      expect(not glz::write_beve(golden_values(), buffer));
      expect(uint8_t(buffer[1]) == (numeric_bits<double> | glz::extension::complex_array));
      expect(buffer.size() == 2u + 1u + 32u);
      expect(glz::beve_size(golden_values()) == buffer.size());
   };

   "aligned writing of fixed-size and non-contiguous complex containers"_test = [] {
      const std::array<std::complex<float>, 3> fixed{{{1.f, 2.f}, {3.f, 4.f}, {5.f, 6.f}}};
      std::string buffer{};
      expect(not glz::write<aligned_beve_opts>(fixed, buffer));
      expect(uint8_t(buffer[1]) == (numeric_bits<float> | glz::extension::complex_aligned_array));
      expect(glz::beve_size<aligned_beve_opts>(fixed) == buffer.size());
      std::array<std::complex<float>, 3> fixed_read{};
      expect(not glz::read_beve(fixed_read, buffer));
      expect(fixed_read == fixed);

      const auto values = golden_values();
      const std::deque<std::complex<double>> deque(values.begin(), values.end());
      expect(not glz::write<aligned_beve_opts>(deque, buffer));
      expect(buffer == golden_aligned_complex());
      expect(glz::beve_size<aligned_beve_opts>(deque) == buffer.size());
   };

   if constexpr (std::endian::native == std::endian::little) {
      "zero-copy complex span from the aligned writer"_test = [] {
         const std::vector<std::complex<float>> values(10, std::complex<float>{0.5f, -1.5f});
         std::string buffer{};
         expect(
            not glz::write<aligned_beve_opts>(WithComplexFloatArray{.id = 9, .values = values, .name = "f"}, buffer));

         complex_float_span_view dst{};
         expect(not glz::read_beve(dst, buffer));
         expect(dst.id == 9 && dst.name == "f");
         expect(std::ranges::equal(dst.values, values));
         const auto* bytes = reinterpret_cast<const char*>(dst.values.data());
         expect(bytes > buffer.data() && bytes < buffer.data() + buffer.size());
         expect(reinterpret_cast<uintptr_t>(dst.values.data()) % alignof(std::complex<float>) == 0u);
      };
   }

   "beve_to_json keeps the numerical type of integer complex values"_test = [] {
      std::string json{};

      std::string buffer{};
      expect(not glz::write_beve(std::complex<int32_t>{-1, 2}, buffer));
      expect(not glz::beve_to_json(buffer, json));
      expect(json == "[-1,2]") << json;

      expect(not glz::write_beve(std::vector<std::complex<uint16_t>>{{1, 2}, {65535, 4}}, buffer));
      expect(not glz::beve_to_json(buffer, json));
      expect(json == "[[1,2],[65535,4]]") << json;

      expect(not glz::write_beve(std::vector<std::complex<int8_t>>{{-128, 127}}, buffer));
      expect(not glz::beve_to_json(buffer, json));
      expect(json == "[[-128,127]]") << json;
   };
};

namespace beve_packed_bools
{
   struct bits8_then_int
   {
      std::bitset<8> bits{};
      int after{};
   };

   struct bits16_then_int
   {
      std::bitset<16> bits{};
      int after{};
   };

   struct bits5_then_int
   {
      std::bitset<5> bits{};
      int after{};
   };
}

suite beve_packed_bool_tests = [] {
   using namespace beve_packed_bools;

   "writers zero the padding bits of packed booleans"_test = [] {
      for (size_t n = 1; n <= 17; ++n) {
         std::string buffer{};
         expect(not glz::write_beve(std::vector<bool>(n, true), buffer));
         const auto last = uint8_t(buffer.back());
         expect(glz::packed_bool_padding_is_zero(last, n)) << n;
         expect(last == (n % 8 == 0 ? 0xFF : (1u << (n % 8)) - 1)) << n;
      }

      std::string buffer{};
      expect(not glz::write_beve(std::bitset<13>{}.set(), buffer));
      expect(uint8_t(buffer.back()) == 0b0001'1111);
      expect(not glz::write_beve(
         std::array<bool, 13>{true, true, true, true, true, true, true, true, true, true, true, true, true}, buffer));
      expect(uint8_t(buffer.back()) == 0b0001'1111);
   };

   "packed boolean padding bits must be zero"_test = [] {
      // [true, false, true] packs to 0b101; bit 7 is padding
      std::string buffer{};
      expect(not glz::write_beve(std::vector<bool>{true, false, true}, buffer));
      expect(uint8_t(buffer.back()) == 0b101);
      buffer.back() = char(0b1000'0101);

      std::vector<bool> vec{};
      expect(glz::read_beve(vec, buffer).ec == glz::error_code::syntax_error);
      std::array<bool, 3> arr{};
      expect(glz::read_beve(arr, buffer).ec == glz::error_code::syntax_error);
      std::set<bool> set{};
      expect(glz::read_beve(set, buffer).ec == glz::error_code::syntax_error);
      std::bitset<3> bits{};
      expect(glz::read_beve(bits, buffer).ec == glz::error_code::syntax_error);

      // Skipping validates the padding too
      std::string struct_buffer{};
      const skip_typed_array_tests::WithBoolArray with_flags{42, {true, false, true}, "name"};
      expect(not glz::write_beve(with_flags, struct_buffer));
      const auto pos = struct_buffer.find(std::string_view{"\x1C\x0C\x05", 3});
      expect(pos != std::string::npos);
      if (pos != std::string::npos) {
         struct_buffer[pos + 2] = char(0b1000'0101);
         skip_typed_array_tests::WithoutBoolArray dst{};
         constexpr glz::opts opts{.format = glz::BEVE, .error_on_unknown_keys = false};
         expect(glz::read<opts>(dst, struct_buffer).ec == glz::error_code::syntax_error);
      }

      // With a multiple of 8 elements, every bit is data
      expect(not glz::write_beve(std::vector<bool>(8, false), buffer));
      buffer.back() = char(0xFF);
      expect(not glz::read_beve(vec, buffer));
      expect(vec == std::vector<bool>(8, true));
   };

   "bitset reads consume exactly the wire count"_test = [] {
      // A shorter array sets the leading bits and leaves the rest unchanged, as for other fixed-size containers
      std::string buffer{};
      expect(not glz::write_beve(bits8_then_int{0b1010'0101, 42}, buffer));
      bits16_then_int wide{std::bitset<16>{0xFF00}, 0};
      expect(not glz::read_beve(wide, buffer));
      expect(wide.bits == std::bitset<16>{0xFFA5});
      expect(wide.after == 42);

      // A longer array than the bitset holds is rejected
      expect(not glz::write_beve(bits16_then_int{0xFFFF, 7}, buffer));
      bits8_then_int narrow{};
      expect(glz::read_beve(narrow, buffer).ec == glz::error_code::syntax_error);

      // ... even when the extra elements share the bitset's last byte
      expect(not glz::write_beve(bits8_then_int{0xFF, 7}, buffer));
      bits5_then_int five{};
      expect(glz::read_beve(five, buffer).ec == glz::error_code::syntax_error);

      // ... and when they spill one bit into a word the bitset does not have
      expect(not glz::write_beve(std::bitset<65>{}.set(), buffer));
      std::bitset<64> sixty_four{};
      expect(glz::read_beve(sixty_four, buffer).ec == glz::error_code::syntax_error);
      expect(sixty_four.none());
      expect(not glz::write_beve(std::bitset<64>{}.set(), buffer));
      expect(not glz::read_beve(sixty_four, buffer));
      expect(sixty_four.all());

      // A declared count the buffer cannot hold
      expect(not glz::write_beve(std::bitset<16>{0xFFFF}, buffer));
      buffer.pop_back();
      std::bitset<16> truncated{};
      expect(glz::read_beve(truncated, buffer).ec == glz::error_code::unexpected_end);
   };
};

struct self_constrained_login
{
   std::string username{};
   std::string password{};
   std::string confirm_password{};
};

template <>
struct glz::meta<self_constrained_login>
{
   using T = self_constrained_login;
   static constexpr auto matching = [](const T& v) {
      return v.password.size() >= 12 && v.password == v.confirm_password;
   };
   static constexpr auto value = object(&T::username, &T::password, &T::confirm_password);
   static constexpr auto self_constraint = glz::self_constraint<matching, "Passwords must match and be 12+ characters">;
};

struct self_constrained_signup
{
   int id{};
   self_constrained_login login{};
};

suite beve_self_constraint_tests = [] {
   "self_constraint rejects an object that violates it"_test = [] {
      const self_constrained_login weak{"eve", "short", "other"};
      std::string buffer{};
      expect(not glz::write_beve(weak, buffer));
      self_constrained_login out{};
      const auto ec = glz::read_beve(out, buffer);
      expect(ec == glz::error_code::constraint_violated);
      expect(ec.custom_error_message == "Passwords must match and be 12+ characters");
   };

   "self_constraint is checked on a nested object"_test = [] {
      const self_constrained_signup weak{7, {"eve", "short", "other"}};
      std::string buffer{};
      expect(not glz::write_beve(weak, buffer));
      self_constrained_signup out{};
      expect(glz::read_beve(out, buffer) == glz::error_code::constraint_violated);
   };

   "self_constraint accepts an object that satisfies it"_test = [] {
      const self_constrained_signup ok{7, {"alice", "correct horse battery", "correct horse battery"}};
      std::string buffer{};
      expect(not glz::write_beve(ok, buffer));
      self_constrained_signup out{};
      expect(not glz::read_beve(out, buffer));
      expect(out.id == 7);
      expect(out.login.password == ok.login.password);
   };
};

// Arrays whose elements have a typed-array form also read the generic-array form
// (https://github.com/stephenberry/glaze/issues/3120)
// A tuple is written as a generic array of individually tagged values
template <class... Ts>
std::string write_generic_array(const std::tuple<Ts...>& tuple)
{
   std::string buffer{};
   expect(not glz::write_beve(tuple, buffer));
   expect(uint8_t(buffer[0]) == glz::tag::generic_array);
   return buffer;
}

suite generic_array_into_typed_array_elements = [] {
   "empty generic array"_test = [] {
      const std::string empty("\x05\x00", 2);

      std::vector<double> d{1.0, 2.0};
      expect(not glz::read_beve(d, empty));
      expect(d.empty());

      std::vector<std::complex<double>> c{{1.0, 2.0}};
      expect(not glz::read_beve(c, empty));
      expect(c.empty());

      std::vector<bool> b{true};
      expect(not glz::read_beve(b, empty));
      expect(b.empty());

      std::vector<std::string> s{"x"};
      expect(not glz::read_beve(s, empty));
      expect(s.empty());

      std::set<int32_t> set{1};
      expect(not glz::read_beve(set, empty));
      expect(set.empty());
   };

   "numbers"_test = [] {
      std::vector<double> v{};
      expect(not glz::read_beve(v, write_generic_array(std::tuple{1.5, -2.25})));
      expect(v == std::vector<double>{1.5, -2.25});

      std::array<int32_t, 2> a{};
      expect(not glz::read_beve(a, write_generic_array(std::tuple{int32_t{7}, int32_t{-8}})));
      expect(a == std::array<int32_t, 2>{7, -8});

      std::set<uint16_t> set{};
      expect(not glz::read_beve(set, write_generic_array(std::tuple{uint16_t{3}, uint16_t{1}})));
      expect(set == std::set<uint16_t>{1, 3});
   };

   "complex"_test = [] {
      std::vector<std::complex<double>> v{};
      expect(not glz::read_beve(
         v, write_generic_array(std::tuple{std::complex<double>{1.0, -1.0}, std::complex<double>{0.5, 2.0}})));
      expect(v == std::vector<std::complex<double>>{{1.0, -1.0}, {0.5, 2.0}});
   };

   "booleans and strings"_test = [] {
      std::vector<bool> b{};
      expect(not glz::read_beve(b, write_generic_array(std::tuple{true, false, true})));
      expect(b == std::vector<bool>{true, false, true});

      std::vector<std::string> s{};
      expect(not glz::read_beve(s, write_generic_array(std::tuple{std::string{"ab"}, std::string{""}})));
      expect(s == std::vector<std::string>{"ab", ""});

      std::set<std::string> set{};
      expect(not glz::read_beve(set, write_generic_array(std::tuple{std::string{"b"}, std::string{"a"}})));
      expect(set == std::set<std::string>{"a", "b"});
   };

   "elements must match the element type"_test = [] {
      std::vector<double> v{};
      expect(glz::read_beve(v, write_generic_array(std::tuple{1.5, std::string{"x"}})) ==
             glz::error_code::syntax_error);

      std::vector<std::string> s{};
      expect(bool(glz::read_beve(s, write_generic_array(std::tuple{std::string{"x"}, 1.5}))));
   };

   "fixed-size array rejects too many elements"_test = [] {
      std::array<double, 1> a{};
      expect(bool(glz::read_beve(a, write_generic_array(std::tuple{1.0, 2.0}))));
   };
};

namespace beve_3158
{
   struct nullable_wrap
   {
      std::optional<int> v{};
   };

   struct glaze_val_holder
   {
      int a = 1;
      nullable_wrap empty{};
      nullable_wrap filled{42};
   };

   struct custom_holder
   {
      int raw = 5;
      std::optional<int> opt_raw{};
      int get_raw() const { return raw * 2; }
      void set_raw(int v) { raw = v / 2; }
      std::optional<int> get_opt() const { return opt_raw; }
      void set_opt(std::optional<int> v) { opt_raw = v; }
   };
}

template <>
struct glz::meta<beve_3158::nullable_wrap>
{
   static constexpr auto value = &beve_3158::nullable_wrap::v;
};

template <>
struct glz::meta<beve_3158::custom_holder>
{
   using T = beve_3158::custom_holder;
   static constexpr auto value =
      object("raw", custom<&T::set_raw, &T::get_raw>, "opt", custom<&T::set_opt, &T::get_opt>);
};

suite beve_3158_tests = [] {
   "beve_size matches write_beve for nullable maps, glaze_value, and custom fields"_test = [] {
      {
         std::map<std::string, std::optional<int>> m{{"a", 1}, {"b", std::nullopt}, {"c", 3}};
         std::string buf{};
         expect(not glz::write_beve(m, buf));
         expect(glz::beve_size(m) == buf.size());

         constexpr glz::opts keep_nulls{.format = glz::BEVE, .skip_null_members = false};
         buf.clear();
         expect(not glz::write<keep_nulls>(m, buf));
         expect(glz::beve_size<keep_nulls>(m) == buf.size());
      }

      {
         beve_3158::glaze_val_holder h{};
         std::string buf{};
         expect(not glz::write_beve(h, buf));
         expect(glz::beve_size(h) == buf.size());

         constexpr glz::opts keep_nulls{.format = glz::BEVE, .skip_null_members = false};
         buf.clear();
         expect(not glz::write<keep_nulls>(h, buf));
         expect(glz::beve_size<keep_nulls>(h) == buf.size());
      }

      {
         beve_3158::custom_holder h{};
         std::string buf{};
         expect(not glz::write_beve(h, buf));
         expect(glz::beve_size(h) == buf.size());

         h.opt_raw = 7;
         buf.clear();
         expect(not glz::write_beve(h, buf));
         expect(glz::beve_size(h) == buf.size());

         buf.clear();
         expect(not glz::write_beve_untagged(h, buf));
         expect(glz::beve_size_untagged(h) == buf.size());
      }

      {
         std::vector<int> v{1, 2, 3, 4};
         const size_t sz = glz::beve_size(v);
         std::vector<char> padded(sz + glz::write_padding_bytes);
         std::span<char> sp{padded.data(), padded.size()};
         const auto ec = glz::write_beve(v, sp);
         expect(not ec);
         expect(ec.count == sz);
      }
   };

   "vector and set of string_view and fixed char arrays round-trip in BEVE"_test = [] {
      {
         std::vector<std::string_view> orig{"hi", "", "glaze"};
         std::string buf{};
         expect(not glz::write_beve(orig, buf));
         std::vector<std::string_view> rt{};
         expect(not glz::read_beve(rt, buf));
         expect(rt == orig);
      }

      {
         std::vector<std::array<char, 4>> orig{{'a', 'b', 'c', 'd'}, {'x', 'y', '\0', '\0'}};
         std::string buf{};
         expect(not glz::write_beve(orig, buf));
         std::vector<std::array<char, 4>> rt{};
         expect(not glz::read_beve(rt, buf));
         expect(rt == orig);

         // Oversized string element is rejected instead of overflowing the fixed char array
         std::vector<std::string> too_long{"12345"};
         buf.clear();
         expect(not glz::write_beve(too_long, buf));
         std::vector<std::array<char, 4>> bad{};
         expect(glz::read_beve(bad, buf).ec == glz::error_code::syntax_error);
      }

      {
         std::set<std::string_view> orig{"alpha", "beta"};
         std::string buf{};
         expect(not glz::write_beve(orig, buf));
         std::set<std::string_view> rt{};
         expect(not glz::read_beve(rt, buf));
         expect(rt == orig);
      }

      {
         std::set<std::array<char, 4>> orig{{'a', 'b', '\0', '\0'}, {'c', 'd', 'e', 'f'}};
         std::string buf{};
         expect(not glz::write_beve(orig, buf));
         std::set<std::array<char, 4>> rt{};
         expect(not glz::read_beve(rt, buf));
         expect(rt == orig);
      }
   };

   // Zero-copy spans of multi-byte types require a little-endian host, because they alias the little-endian
   // wire bytes directly.
   if constexpr (std::endian::native == std::endian::little) {
      "zero-copy span rejects unaligned buffer bases"_test = [] {
         struct aligned_beve_opts : glz::opts
         {
            bool aligned_arrays = true;
         };
         constexpr aligned_beve_opts aligned_opts{{.format = glz::BEVE}};

         {
            std::vector<uint64_t> data{1, 2, 3, 4};
            std::string buf{};
            expect(not glz::write<aligned_opts>(data, buf));

            // Aligned buffer succeeds (dynamic and fixed extent)
            std::vector<char> aligned_storage(buf.size());
            std::memcpy(aligned_storage.data(), buf.data(), buf.size());
            std::span<const uint64_t> ok_dyn{};
            expect(not glz::read_beve(ok_dyn, aligned_storage));
            expect(ok_dyn.size() == 4 && ok_dyn[3] == 4);

            std::span<const uint64_t, 4> ok_fix{data.data(), 4};
            expect(not glz::read_beve(ok_fix, aligned_storage));
            expect(ok_fix[0] == 1 && ok_fix[3] == 4);

            // Shifted by 1 byte breaks uint64_t alignment and must error instead of UB
            std::vector<char> shifted(buf.size() + 1);
            std::memcpy(shifted.data() + 1, buf.data(), buf.size());
            std::string_view unaligned_view{shifted.data() + 1, buf.size()};
            std::span<const uint64_t> bad_sp{};
            expect(glz::read_beve(bad_sp, unaligned_view).ec == glz::error_code::constraint_violated);
         }

         {
            std::vector<std::complex<double>> data{{1.0, 2.0}, {3.0, 4.0}};
            std::string buf{};
            expect(not glz::write<aligned_opts>(data, buf));

            std::vector<char> shifted(buf.size() + 1);
            std::memcpy(shifted.data() + 1, buf.data(), buf.size());
            std::string_view unaligned_view{shifted.data() + 1, buf.size()};
            std::span<const std::complex<double>> bad_sp{};
            expect(glz::read_beve(bad_sp, unaligned_view).ec == glz::error_code::constraint_violated);
         }

         {
            // Empty aligned array from an unaligned buffer returns an empty span cleanly
            std::vector<uint64_t> empty_data{};
            std::string buf{};
            expect(not glz::write<aligned_opts>(empty_data, buf));
            std::vector<char> shifted(buf.size() + 1);
            std::memcpy(shifted.data() + 1, buf.data(), buf.size());
            std::string_view unaligned_view{shifted.data() + 1, buf.size()};
            std::span<const uint64_t> empty_sp{};
            expect(not glz::read_beve(empty_sp, unaligned_view));
            expect(empty_sp.empty());
         }
      };
   } // if constexpr little-endian
};
