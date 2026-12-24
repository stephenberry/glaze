// Glaze Library
// For the license information refer to glaze.hpp

#include "json_test_common.hpp"

struct Issue1866
{
   std::string uniqueName;
   std::string name{};
   std::string description{};
   bool codexSecret{};
   std::optional<bool> excludeFromCodex{};
   std::string parentName{};
};

struct study_obj
{
   size_t x{};
   size_t y{};
};

template <>
struct glz::meta<study_obj>
{
   static constexpr std::string_view name = "study_obj";
   using T = study_obj;
   static constexpr auto value = object("x", &T::x, "y", &T::y);
};

struct study_types_obj
{
   int i{};
   bool b{};
   double d{};
   uint8_t u{};
};

suite study_tests = [] {
   "study"_test = [] {
      glz::study::design design;
      design.params = {{.ptr = "/x", .distribution = "linspace", .range = {"0", "1", "10"}}};

      glz::study::full_factorial generator{study_obj{}, design};

      std::vector<size_t> results;
      std::mutex mtx{};
      glz::study::run_study(generator, [&](const auto& point, [[maybe_unused]] const auto job_num) {
         std::unique_lock lock{mtx};
         results.emplace_back(point.value().x);
      });

      std::sort(results.begin(), results.end());

      expect(results[0] == 0);
      expect(results[10] == 10);
   };

   "doe"_test = [] {
      glz::study::design design;
      design.params = {{"/x", "linspace", {"0", "1", "3"}}, {"/y", "linspace", {"0", "1", "2"}}};

      glz::study::full_factorial g{study_obj{}, design};

      std::vector<std::string> results;
      for (size_t i = 0; i < g.size(); ++i) {
         const auto point = g.generate(i).value();
         results.emplace_back(std::to_string(point.x) + "|" + std::to_string(point.y));
      }

      std::sort(results.begin(), results.end());

      std::vector<std::string> results2;
      std::mutex mtx{};
      glz::study::run_study(g, [&](const auto& point, [[maybe_unused]] const auto job_num) {
         std::unique_lock lock{mtx};
         results2.emplace_back(std::to_string(point.value().x) + "|" + std::to_string(point.value().y));
      });

      std::sort(results2.begin(), results2.end());

      expect(results == results2);
   };

   "full_factorial invalid design"_test = [] {
      const auto first_error = [](glz::study::param param) {
         glz::study::design design;
         design.params = {std::move(param)};
         glz::study::full_factorial g{study_obj{}, design};
         expect(not g.done());
         const auto point = g.generate();
         expect(g.done());
         return point ? glz::error_code::none : point.error();
      };

      expect(first_error({"/x", "elements", {}}) == glz::error_code::invalid_distribution_elements);
      expect(first_error({"/x", "elements", {"\"a\""}}) == glz::error_code::parse_number_failure);
      expect(first_error({"/x", "linspace", {"0", "0", "1"}}) == glz::error_code::invalid_distribution_elements);
      expect(first_error({"/x", "linspace", {"1", "1e-20", "2"}}) == glz::error_code::invalid_distribution_elements);
      expect(first_error({"/x", "linspace", {"-1", "3", "1"}}) == glz::error_code::elements_not_convertible_to_design);
      expect(first_error({"/x", "unknown", {"1"}}) == glz::error_code::unknown_distribution);
      expect(first_error({"/missing", "elements", {"1"}}) == glz::error_code::nonexistent_json_ptr);
   };

   "random_doe"_test = [] {
      const auto sample = [](const uint32_t seed) {
         glz::study::design design;
         design.params = {{"/x", "uniform", {"10", "1000000"}}, {"/y", "elements", {"3", "5"}}};
         design.seed = seed;
         design.random_samples = 20;

         glz::study::random_doe g{study_obj{}, design};
         expect(g.size() == 20);

         std::vector<std::pair<size_t, size_t>> results;
         while (not g.done()) {
            const auto point = g.generate();
            expect(point.has_value());
            if (point) {
               expect(point->x >= 10 and point->x <= 1000000);
               expect(point->y == 3 or point->y == 5);
               results.emplace_back(point->x, point->y);
            }
         }
         return results;
      };

      const auto results = sample(7);
      expect(results.size() == 20);
      expect(std::set(results.begin(), results.end()).size() > 10) << "each run draws its own values";
      expect(results == sample(7));
      expect(results != sample(8));
   };

   "random_doe invalid design"_test = [] {
      const auto first_error = [](glz::study::param param) {
         glz::study::design design;
         design.params = {std::move(param)};
         design.random_samples = 2;
         glz::study::random_doe g{study_obj{}, design};
         const auto point = g.generate();
         return point ? glz::error_code::none : point.error();
      };

      expect(first_error({"/x", "elements", {}}) == glz::error_code::invalid_distribution_elements);
      expect(first_error({"/x", "elements", {"\"a\""}}) == glz::error_code::parse_number_failure);
      expect(first_error({"/x", "normal", {"0", "-1"}}) == glz::error_code::invalid_distribution_elements);
      expect(first_error({"/x", "unknown", {"1"}}) == glz::error_code::unknown_distribution);
      expect(first_error({"/missing", "uniform", {"0", "1"}}) == glz::error_code::nonexistent_json_ptr);
      expect(first_error({"/x", "uniform", {"0.2", "0.8"}}) == glz::error_code::invalid_distribution_elements);
   };

   "random_doe reports an invalid design once"_test = [] {
      for (const size_t samples : {0, 1, 20}) {
         glz::study::design design;
         design.params = {{"/missing", "uniform", {"0", "1"}}};
         design.random_samples = samples;
         glz::study::random_doe g{study_obj{}, design};
         g.resample(1.0);

         std::atomic<size_t> errors{};
         glz::study::run_study(g, [&](const auto& point, const auto) { errors += !point; });
         expect(errors == 1u) << samples;
      }
   };

   "random_doe stays within its runs"_test = [] {
      for (const size_t samples : {0, 2}) {
         glz::study::design design;
         design.params = {{"/x", "uniform", {"0", "9"}}};
         design.random_samples = samples;
         glz::study::random_doe g{study_obj{}, design};
         g.resample(2.0); // as many runs as there are
         g.resample(-1.0);
         expect(g.size() == samples);
         while (not g.done()) {
            expect(g.generate().has_value());
         }
         const auto point = g.generate();
         expect(not point.has_value() and point.error() == glz::error_code::array_element_not_found) << samples;
      }
   };

   "random_doe converts draws to the parameter's type"_test = [] {
      // Returns how many of the 6000 runs failed
      const auto run = [](glz::study::param param, auto&& on_point) {
         glz::study::design design;
         design.params = {std::move(param)};
         design.random_samples = 6000;
         glz::study::random_doe g{study_types_obj{}, design};
         size_t errors{};
         while (not g.done()) {
            if (const auto point = g.generate()) {
               on_point(*point);
            }
            else {
               expect(point.error() == glz::error_code::elements_not_convertible_to_design);
               ++errors;
            }
         }
         return errors;
      };

      // Each whole number in the range is equally likely, including both ends
      std::map<int, size_t> ints{};
      expect(run({"/i", "uniform", {"-2.5", "3"}}, [&](auto& point) { ++ints[point.i]; }) == 0u);
      expect(ints.size() == 6u and ints.begin()->first == -2 and ints.rbegin()->first == 3);
      for (const auto& [value, count] : ints) {
         expect(count > 800 and count < 1200) << value << " " << count;
      }

      size_t trues{};
      expect(run({"/b", "uniform", {"0", "1"}}, [&](auto& point) { trues += point.b; }) == 0u);
      expect(trues > 2700 and trues < 3300) << trues;

      size_t fractions{};
      expect(run({"/d", "uniform", {"0", "1"}}, [&](auto& point) { fractions += point.d > 0.0 and point.d < 1.0; }) ==
             0u);
      expect(fractions > 5900) << fractions;

      // Draws that do not fit in the type
      const auto negative = run({"/u", "normal", {"0", "10"}}, [](auto&) {});
      expect(negative > 2400 and negative < 3100) << negative;
      expect(run({"/u", "uniform", {"300", "400"}}, [](auto&) {}) == 6000u);
   };
};

suite thread_pool = [] {
   "thread pool"_test = [] {
      glz::pool pool(2);

      std::atomic<int> x = 0;

      auto f = [&](auto) { ++x; };

      for (auto i = 0; i < 1000; ++i) {
         pool.emplace_back(f);
      }

      pool.wait();

      expect(x == 1000);
   };

   "thread pool no thread number"_test = [] {
      glz::pool pool(4);

      std::atomic<int> x = 0;

      auto f = [&] { ++x; };

      for (auto i = 0; i < 1000; ++i) {
         pool.emplace_back(f);
      }

      pool.wait();

      expect(x == 1000);
   };

   "generate_random_numbers"_test = [] {
      glz::pool pool;

      auto f = [] {
         std::mt19937_64 generator{};
         std::uniform_int_distribution<size_t> dist{0, 100};

         return dist(generator);
      };

      std::vector<std::future<size_t>> numbers;

      for (auto i = 0; i < 1000; ++i) {
         numbers.emplace_back(pool.emplace_back(f));
      }

      pool.wait();

      expect(numbers.size() == 1000);
   };

   "thread pool zero threads fallback"_test = [] {
      glz::pool pool(0);

      std::atomic<int> x = 0;

      for (auto i = 0; i < 1000; ++i) {
         pool.emplace_back([&] { ++x; });
      }

      pool.wait();

      expect(x == 1000);
   };
};

struct local_meta
{
   double x{};
   int y{};

   struct glaze
   {
      static constexpr std::string_view name = "local_meta";
      using T = local_meta;
      static constexpr auto value = glz::object("x", &T::x, //
                                                "y", &T::y);
   };
};

static_assert(glz::glaze_t<local_meta>);
static_assert(glz::glaze_object_t<local_meta>);
static_assert(glz::local_meta_t<local_meta>);

suite local_meta_tests = [] {
   "local_meta"_test = [] {
      std::string out;
      local_meta m{};
      expect(not glz::write_json(m, out));
      expect(out == R"({"x":0,"y":0})");
      expect(glz::named<local_meta> == true);
      expect(glz::name_v<local_meta> == "local_meta");
   };
};

suite raw_json_tests = [] {
   "round_trip_raw_json"_test = [] {
      std::vector<glz::raw_json> v{"0", "1", "2"};
      std::string s;
      expect(not glz::write_json(v, s));
      expect(s == R"([0,1,2])");
      expect(not glz::read_json(v, s));
   };
   "raw_json_view_read"_test = [] {
      std::vector<glz::raw_json_view> v{};
      std::string s = R"([0,1,2])";
      expect(not glz::read_json(v, s));
      expect(v[0].str == "0");
      expect(v[1].str == "1");
      expect(v[2].str == "2");
   };
   "glz::raw_json"_test = [] {
      glz::raw_json v{};
      std::string s = R"(12345678)";
      expect(not glz::read_json(v, s));
      expect(v.str == "12345678");
   };
};

// An empty raw_json carries no JSON document, so the writer stands null in its place. Writing
// nothing produced `{"payload":}` from a member that was simply never filled.
struct raw_json_holder
{
   int id{};
   glz::raw_json payload{};
};

struct raw_json_view_holder
{
   int id{};
   glz::raw_json_view payload{};
};

suite empty_raw_json_tests = [] {
   "empty raw_json member writes null"_test = [] {
      raw_json_holder obj{};
      std::string s{};
      expect(not glz::write_json(obj, s));
      expect(s == R"({"id":0,"payload":null})") << s;
      expect(not glz::validate_json(s)) << s;
   };

   "empty raw_json_view member writes null"_test = [] {
      raw_json_view_holder obj{};
      std::string s{};
      expect(not glz::write_json(obj, s));
      expect(s == R"({"id":0,"payload":null})") << s;
      expect(not glz::validate_json(s)) << s;
   };

   "raw_json cleared after being filled writes null"_test = [] {
      raw_json_holder obj{42, R"({"a":1})"};
      std::string s{};
      expect(not glz::write_json(obj, s));
      expect(s == R"({"id":42,"payload":{"a":1}})") << s;

      obj.payload.str.clear();
      s.clear();
      expect(not glz::write_json(obj, s));
      expect(s == R"({"id":42,"payload":null})") << s;
   };

   "empty raw_json is written as null at the top level"_test = [] {
      expect(glz::write_json(glz::raw_json{}).value() == "null");
      expect(glz::write_json(glz::raw_json_view{}).value() == "null");
   };

   "empty raw_json elements write null"_test = [] {
      std::vector<glz::raw_json> v(3);
      std::string s{};
      expect(not glz::write_json(v, s));
      expect(s == R"([null,null,null])") << s;
   };

   "empty raw_json prettifies as null"_test = [] {
      raw_json_holder obj{};
      std::string s{};
      expect(not glz::write<glz::opts{.prettify = true}>(obj, s));
      expect(s == "{\n   \"id\": 0,\n   \"payload\": null\n}") << s;
   };

   "the null stands only in the output, the member stays empty"_test = [] {
      raw_json_holder obj{};
      expect(obj.payload.str.empty());
      std::string s{};
      expect(not glz::write_json(obj, s));
      expect(obj.payload.str.empty());

      // Reading the written document back fills the member with the literal that was written.
      raw_json_holder read{};
      expect(not glz::read_json(read, s));
      expect(read.payload.str == "null") << read.payload.str;
   };
};

// Test struct for raw_json whitespace issue (GitHub issue)
struct Properties
{
   std::string type;
   std::map<glz::sv, glz::raw_json> properties;
};

template <>
struct glz::meta<Properties>
{
   using T = Properties;
   static constexpr auto value = object("type", &T::type);

   static constexpr auto unknown_write{&T::properties};
   static constexpr auto unknown_read{&T::properties};
};

// Same struct but with generic for comparison
struct PropertiesJsonT
{
   std::string type;
   std::map<glz::sv, glz::generic> properties;
};

template <>
struct glz::meta<PropertiesJsonT>
{
   using T = PropertiesJsonT;
   static constexpr auto value = object("type", &T::type);

   static constexpr auto unknown_write{&T::properties};
   static constexpr auto unknown_read{&T::properties};
};

suite raw_json_whitespace_tests = [] {
   "raw_json_unknown_keys_with_whitespace"_test = [] {
      // Test raw_json with formatted JSON content
      std::string input_json = R"({
                "type": "mytype",
                "ident": {
                    "id": "aaa77fd3-2df3-4366-ae08-183b6233cefd"
                }
            })";

      Properties props;
      glz::context ctx;
      auto ec = glz::read<glz::opts{.error_on_unknown_keys = false}>(props, input_json, ctx);
      expect(not ec) << glz::format_error(ec, input_json);

      // Verify the data was read correctly
      expect(props.type == "mytype");
      expect(props.properties.size() == 1);
      expect(props.properties.contains("ident"));

      // Verify the raw_json content contains the formatted JSON
      auto& ident_raw = props.properties["ident"];
      expect(ident_raw.str.contains("aaa77fd3-2df3-4366-ae08-183b6233cefd"));
      expect(ident_raw.str.contains("id"));

      // Test writing back - this should not truncate
      std::string output_json;
      ec = glz::write_json(props, output_json);
      expect(not ec);

      // Test prettification - the main issue from the bug report
      std::string prettified = glz::prettify_json(output_json);
      expect(prettified.contains("mytype"));
      expect(prettified.contains("ident"));
      expect(prettified.contains("aaa77fd3-2df3-4366-ae08-183b6233cefd"));
      expect(prettified.contains("id"));

      // Ensure prettified output is not truncated (should end with closing brace)
      expect(prettified.back() == '}');

      // The prettified output should be parseable back
      Properties props2;
      ec = glz::read<glz::opts{.error_on_unknown_keys = false}>(props2, prettified);
      expect(not ec) << "Prettified output should be valid JSON";
      expect(props2.type == "mytype");
      expect(props2.properties.size() == 1);
   };

   "raw_json_vs_generic_comparison"_test = [] {
      // Test that both raw_json and generic work correctly with formatted content
      std::string input_json = R"({
                "type": "mytype", 
                "formatted_field": {
                    "nested": {
                        "value": "test"
                    },
                    "array": [1, 2, 3]
                }
            })";

      // Test with raw_json
      Properties props_raw;
      auto ec1 = glz::read<glz::opts{.error_on_unknown_keys = false}>(props_raw, input_json);
      expect(not ec1);

      std::string output_raw;
      ec1 = glz::write_json(props_raw, output_raw);
      expect(not ec1);

      std::string prettified_raw = glz::prettify_json(output_raw);
      expect(prettified_raw.contains("formatted_field"));
      expect(prettified_raw.contains("nested"));
      expect(prettified_raw.back() == '}'); // Should not be truncated

      // Test with generic
      PropertiesJsonT props_jsonf;
      auto ec2 = glz::read<glz::opts{.error_on_unknown_keys = false}>(props_jsonf, input_json);
      expect(not ec2);

      std::string output_jsonf;
      ec2 = glz::write_json(props_jsonf, output_jsonf);
      expect(not ec2);

      std::string prettified_jsonf = glz::prettify_json(output_jsonf);
      expect(prettified_jsonf.contains("formatted_field"));
      expect(prettified_jsonf.contains("nested"));
      expect(prettified_jsonf.back() == '}'); // Should not be truncated

      // Both should produce valid JSON that can be read back
      Properties test_raw;
      PropertiesJsonT test_jsonf;
      expect(not glz::read<glz::opts{.error_on_unknown_keys = false}>(test_raw, prettified_raw));
      expect(not glz::read<glz::opts{.error_on_unknown_keys = false}>(test_jsonf, prettified_jsonf));
   };

   "raw_json_minify_with_whitespace"_test = [] {
      // Test that minification also works correctly with raw_json containing whitespace
      std::string input_json = R"({
                "type": "test",
                "data": {
                    "formatted": "content",
                    "more": {
                        "nested": "values"
                    }
                }
            })";

      Properties props;
      auto ec = glz::read<glz::opts{.error_on_unknown_keys = false}>(props, input_json);
      expect(not ec);

      std::string output_json;
      ec = glz::write_json(props, output_json);
      expect(not ec);

      // Test minification
      std::string minified = glz::minify_json(output_json);
      expect(minified.contains("test"));
      expect(minified.contains("data"));
      expect(minified.contains("formatted"));
      expect(minified.contains("nested"));

      // Minified should be valid JSON
      Properties props_minified;
      ec = glz::read<glz::opts{.error_on_unknown_keys = false}>(props_minified, minified);
      expect(not ec) << "Minified output should be valid JSON";
      expect(props_minified.type == "test");
   };

   "raw_json_whitespace_edge_cases"_test = [] {
      // Test various whitespace scenarios that could cause issues
      std::string input_with_tabs = R"({
	"type": "tab_test",
	"tab_content": {
		"indented": "with_tabs"
	}
})";

      Properties props_tabs;
      auto ec = glz::read<glz::opts{.error_on_unknown_keys = false}>(props_tabs, input_with_tabs);
      expect(not ec);

      std::string output_tabs;
      expect(not glz::write_json(props_tabs, output_tabs));

      std::string prettified_tabs = glz::prettify_json(output_tabs);
      expect(prettified_tabs.contains("tab_content"));
      expect(prettified_tabs.back() == '}');

      // Test with mixed whitespace
      std::string input_mixed = "{\r\n    \"type\": \"mixed\",\n\t\"field\": {\r\n        \"value\": 42\r\n    }\r\n}";

      Properties props_mixed;
      ec = glz::read<glz::opts{.error_on_unknown_keys = false}>(props_mixed, input_mixed);
      expect(not ec);

      std::string output_mixed;
      expect(not glz::write_json(props_mixed, output_mixed));

      std::string prettified_mixed = glz::prettify_json(output_mixed);
      expect(prettified_mixed.contains("field"));
      expect(prettified_mixed.back() == '}');
   };
};

suite json_helpers = [] {
   "json_helpers"_test = [] {
      my_struct v{};
      auto json = glz::write_json(v).value_or("error");
      expect(json == R"({"i":287,"d":3.14,"hello":"Hello World","arr":[1,2,3]})");

      v = glz::read_json<my_struct>(json).value();
   };
};

suite allocated_write = [] {
   "allocated_write"_test = [] {
      my_struct v{};
      std::string s{};
      s.resize(100);
      auto result = glz::write_json(v, s.data());
      expect(!result) << "write should succeed";
      s.resize(result.count);
      expect(s == R"({"i":287,"d":3.14,"hello":"Hello World","arr":[1,2,3]})");
   };
};

suite nan_tests = [] {
   "nan_write_tests"_test = [] {
      double d = NAN;
      std::string s{};
      expect(not glz::write_json(d, s));
      expect(s == "null");

      d = 0.0;
      expect(glz::read_json(d, s));
   };

   "nan_read_tests"_test = [] {
      double d = 0.0;
      std::string s = "null";
      expect(glz::read_json(d, s));

      d = 0.0;
      s = "NaN";
      expect(glz::read_json(d, s));

      d = 0.0;
      s = "nan";
      expect(glz::read_json(d, s));

      std::array<double, 5> d_array{};
      s = "[null, nan, NaN, -nan, 3.14]";
      expect(glz::read_json(d_array, s));
   };
};

struct holder0_t
{
   int i{};
};

template <>
struct glz::meta<holder0_t>
{
   static constexpr std::string_view name = "holder0_t";
   using T = holder0_t;
   static constexpr auto value = object("i", &T::i);
};

struct holder1_t
{
   holder0_t a{};
};

template <>
struct glz::meta<holder1_t>
{
   static constexpr std::string_view name = "holder1_t";
   using T = holder1_t;
   static constexpr auto value = object("a", &T::a);
};

struct holder2_t
{
   std::vector<holder1_t> vec{};
};

template <>
struct glz::meta<holder2_t>
{
   static constexpr std::string_view name = "holder2_t";
   using T = holder2_t;
   static constexpr auto value = object("vec", &T::vec);
};

suite array_of_objects = [] {
   "array_of_objects_tests"_test = [] {
      std::string s = R"({"vec": [{"a": {"i":5}}, {"a":{ "i":2 }}]})";
      holder2_t arr{};
      expect(glz::read_json(arr, s) == glz::error_code::none);
   };
};

struct file_struct
{
   std::string name;
   std::string label;

   struct glaze
   {
      using T = file_struct;
      static constexpr auto value = glz::object("name", &T::name, "label", &T::label);
   };
};

suite read_file_test = [] {
   "read_file valid"_test = [] {
      std::string filename = "../file.json";
      {
         std::ofstream out(filename);
         expect(bool(out));
         if (out) {
            out << R"({
     "name": "my",
     "label": "label"
   })";
         }
      }

      file_struct s;
      std::string buffer{};
      expect(glz::read_file_json(s, filename, buffer) == glz::error_code::none);
   };

   "read_file invalid"_test = [] {
      file_struct s;
      expect(glz::read_file_json(s, "../nonexistent_file.json", std::string{}) != glz::error_code::none);
   };
};

struct includer_struct
{
   glz::file_include include{};
   std::string str = "Hello";
   int i = 55;
};

suite file_include_test = [] {
   "file_include"_test = [] {
      includer_struct obj{};

      expect(glz::write_file_json(obj, "../alabastar.json", std::string{}) == glz::error_code::none);

      obj.str = "";

      std::string s = R"({"include": "../alabastar.json", "i": 100})";
      expect(glz::read_json(obj, s) == glz::error_code::none);

      expect(obj.str == "Hello") << obj.str;
      expect(obj.i == 100) << obj.i;

      obj.str = "";

      std::string buffer{};
      expect(!glz::read_file_json(obj, "../alabastar.json", buffer));
      expect(obj.str == "Hello") << obj.str;
      expect(obj.i == 55) << obj.i;
   };

   "file_include error handling"_test = [] {
      includer_struct obj{};

      auto output = glz::write_json(obj).value_or("error");
      output.erase(0, 1); // create an error

      expect(glz::buffer_to_file(output, "../alabastar.json") == glz::error_code::none);

      obj.str = "";

      std::string s = R"({"include": "../alabastar.json", "i": 100})";
      const auto ec = glz::read_json(obj, s);
      expect(bool(ec));
   };

   "file_include error handling"_test = [] {
      includer_struct obj{};

      auto output = glz::write_json(obj).value_or("error");

      expect(glz::buffer_to_file(output, "../alabastar.json") == glz::error_code::none);

      obj.str = "";

      // make the path incorrect
      std::string s = R"({"include": "../abs.json", "i": 100})";
      const auto ec = glz::read_json(obj, s);
      expect(bool(ec));
   };

   "file_include with comments and key order"_test = [] {
      includer_struct obj{};

      const auto config_buffer = R"(
// testing opening whitespace and comment
)" + glz::write_json(obj).value_or("error");
      expect(glz::buffer_to_file(config_buffer, "./include_comments.jsonc") == glz::error_code::none);

      obj.str = "";
      obj.i = 0;

      std::string_view s = R"(
// testing opening whitespace and comment
{"include": "./include_comments.jsonc", "i": 100})";
      const auto ec = glz::read_jsonc(obj, s);
      expect(ec == glz::error_code::none) << glz::format_error(ec, s);
      expect(obj.str == "Hello") << obj.str;
      expect(obj.i == 100) << obj.i;

      // an include listed last overwrites the keys before it
      s = R"({"i": 100, "include": "./include_comments.jsonc"})";
      expect(!glz::read_jsonc(obj, s));
      expect(obj.str == "Hello") << obj.str;
      expect(obj.i == 55) << obj.i;
   };
};

suite file_include_test_auto = [] {
   "file_include_test_auto"_test = [] {
      includer_struct obj{};

      expect(glz::write_file_json(obj, "./auto.json", std::string{}) == false);

      obj.str = "";

      std::string s = R"({"include": "./auto.json", "i": 100})";
      expect(glz::read_json(obj, s) == glz::error_code::none);

      expect(obj.str == "Hello") << obj.str;
      expect(obj.i == 100) << obj.i;

      obj.str = "";

      expect(!glz::read_file_json(obj, "./auto.json", std::string{}));
      expect(obj.str == "Hello") << obj.str;
      expect(obj.i == 55) << obj.i;
   };

   "file_include restores current_file when the included file fails to parse"_test = [] {
      expect(glz::buffer_to_file(std::string{R"({"str": })"}, "./include_broken.json") == glz::error_code::none);

      includer_struct obj{};
      glz::context ctx{};
      ctx.current_file = "./outer.json";
      std::string s = R"({"include": "./include_broken.json"})";
      expect(glz::read<glz::opts{}>(obj, s, ctx) == glz::error_code::includer_error);
      expect(ctx.current_file == "./outer.json") << ctx.current_file;
   };
};

// Records whether the reader was told its input carries is_padded slack, then reads a string.
struct padded_input_probe
{
   bool padded{};
   std::string str{};
};

template <>
struct glz::from<glz::JSON, padded_input_probe>
{
   template <auto Opts>
   static void op(padded_input_probe& value, is_context auto&& ctx, auto&& it, auto end)
   {
      value.padded = ctx.padded_input;
      parse<JSON>::op<Opts>(value.str, ctx, it, end);
   }
};

struct padded_includer
{
   glz::file_include include{};
   padded_input_probe inner{};
   padded_input_probe outer{};
};

// is_padded is a promise about the caller's buffer. A buffer the library fills itself carries no
// slack, so the promise must not follow the options into a read over it, and the caller's buffer
// must keep it once that read returns.
suite padded_promise_scope_test = [] {
   static constexpr auto padded = glz::is_padded_on<glz::opts{}>();
   const std::string long_string = '"' + std::string(40, 'x') + '"';

   "file_include reads the included file unpadded"_test = [&] {
      expect(glz::buffer_to_file(R"({"inner":)" + long_string + "}", "./padded_include.json") == glz::error_code::none);

      std::string buffer = R"({"include":"./padded_include.json","outer":"y"})";
      const auto size = buffer.size();
      buffer.resize(size + glz::padding_bytes);
      buffer.resize(size);
      const std::string_view document{buffer.data(), size};

      padded_includer obj{};
      const auto ec = glz::read<padded>(obj, document);
      expect(!ec) << glz::format_error(ec, document);
      expect(!obj.inner.padded);
      expect(obj.inner.str.size() == 40);
      expect(obj.outer.padded); // the parse resumes over the caller's padded buffer
      expect(obj.outer.str == "y");

      // A caller parsing directly hands the includer the options unnormalized.
      obj = {};
      glz::context ctx{};
      auto it = document.data();
      glz::parse<glz::JSON>::op<padded>(obj, ctx, it, document.data() + document.size());
      // Without glz::read to settle it, a value that ends with the buffer leaves end_reached.
      expect(ctx.error == glz::error_code::none || ctx.error == glz::error_code::end_reached);
      expect(!obj.inner.padded);
      expect(obj.inner.str.size() == 40);
   };

   "read_directory reads each file unpadded"_test = [] {
      // Lengths across several chunk widths, so some document ends mid chunk wherever its
      // allocation happens to end.
      for (size_t n = 1; n <= 40; ++n) {
         std::filesystem::remove_all("./padded_dir");
         std::filesystem::create_directory("./padded_dir");
         expect(glz::buffer_to_file('"' + std::string(n, 'x') + '"', "./padded_dir/a.json") == glz::error_code::none);

         std::map<std::filesystem::path, padded_input_probe> files{};
         expect(not glz::read_directory<padded>(files, "./padded_dir"));
         expect(files.size() == 1);
         for (const auto& [path, probe] : files) {
            expect(!probe.padded);
            expect(probe.str.size() == n);
         }
      }
   };

   "read_file_json reads the file unpadded"_test = [&] {
      expect(glz::buffer_to_file(long_string, "./padded_file.json") == glz::error_code::none);

      padded_input_probe probe{};
      expect(!glz::read_file_json<padded>(probe, "./padded_file.json", std::string{}));
      expect(!probe.padded);
      expect(probe.str.size() == 40);
   };

   "reading from a generic value is unpadded"_test = [] {
      const glz::generic source = std::string(40, 'x');

      padded_input_probe probe{};
      expect(!glz::read<padded>(probe, source));
      expect(!probe.padded);
      expect(probe.str.size() == 40);
   };
};

struct missing_keys_sub
{
   int a{};
   int b{};
};

struct missing_keys_includer
{
   glz::file_include include{};
   std::string str{};
   int i{};
   missing_keys_sub sub{};
};

struct recursive_includer
{
   glz::file_include include{};
   std::string str{};
   std::unique_ptr<recursive_includer> child{};
};

// An included file fills in part of the object that names it, so with error_on_missing_keys the
// check belongs to the including object, over the union of both documents.
suite file_include_missing_keys_test = [] {
   static constexpr glz::opts strict{.error_on_missing_keys = true};

   "include supplies a missing key"_test = [] {
      expect(glz::buffer_to_file(std::string{R"({"str":"Hello","sub":{"a":1,"b":2}})"}, "./include_fragment.json") ==
             glz::error_code::none);

      missing_keys_includer obj{};
      std::string s = R"({"include": "./include_fragment.json", "i": 100})";
      const auto ec = glz::read<strict>(obj, s);
      expect(!ec) << glz::format_error(ec, s);
      expect(obj.str == "Hello") << obj.str;
      expect(obj.i == 100) << obj.i;
      expect(obj.sub.b == 2);
   };

   "keys absent from both documents still error"_test = [] {
      expect(glz::buffer_to_file(std::string{R"({"str":"Hello","sub":{"a":1,"b":2}})"}, "./include_fragment.json") ==
             glz::error_code::none);

      missing_keys_includer obj{};
      std::string s = R"({"include": "./include_fragment.json"})"; // "i" is in neither document
      expect(glz::read<strict>(obj, s) == glz::error_code::missing_key);
   };

   "objects nested within an include are still checked"_test = [] {
      expect(glz::buffer_to_file(std::string{R"({"str":"Hello","sub":{"a":1}})"}, "./include_partial_sub.json") ==
             glz::error_code::none);

      missing_keys_includer obj{};
      std::string s = R"({"include": "./include_partial_sub.json", "i": 100})";
      expect(glz::read<strict>(obj, s) == glz::error_code::includer_error);
   };

   "unknown keys within an include are still checked"_test = [] {
      expect(glz::buffer_to_file(std::string{R"({"str":"Hello","sub":{"a":1,"b":2},"nope":1})"},
                                 "./include_unknown_key.json") == glz::error_code::none);

      missing_keys_includer obj{};
      std::string s = R"({"include": "./include_unknown_key.json", "i": 100})";
      expect(glz::read<strict>(obj, s) == glz::error_code::includer_error);
   };

   "keys accumulate across nested includes"_test = [] {
      expect(glz::buffer_to_file(std::string{R"({"sub":{"a":1,"b":2}})"}, "./include_inner.json") ==
             glz::error_code::none);
      expect(glz::buffer_to_file(std::string{R"({"include":"./include_inner.json","str":"Hello"})"},
                                 "./include_outer.json") == glz::error_code::none);

      missing_keys_includer obj{};
      std::string s = R"({"include": "./include_outer.json", "i": 100})";
      const auto ec = glz::read<strict>(obj, s);
      expect(!ec) << glz::format_error(ec, s);
      expect(obj.str == "Hello") << obj.str;
      expect(obj.sub.b == 2);
   };

   "a nested value of the same type is checked on its own"_test = [] {
      recursive_includer obj{};
      std::string s = R"({"str": "a", "child": {}})";
      expect(glz::read<strict>(obj, s) == glz::error_code::missing_key);

      std::string t = R"({"child": {"str": "b"}})"; // the child's keys do not satisfy the parent
      expect(glz::read<strict>(obj, t) == glz::error_code::missing_key);
   };
};

struct nested0
{
   includer_struct a{};
   includer_struct b{};
};

template <>
struct glz::meta<nested0>
{
   static constexpr std::string_view name = "nested0";
   using T = nested0;
   static constexpr auto value = object("include", glz::file_include{}, "a", &T::a, "b", &T::b);
};

suite nested_file_include_test = [] {
   "nested_file_include"_test = [] {
      nested0 obj;

      std::string a = R"({"include": "../b/b.json"})";
      {
         std::filesystem::create_directory("a");
         std::ofstream a_file{"./a/a.json"};

         a_file << a;
      }

      {
         std::filesystem::create_directory("b");

         obj.b.i = 13;

         expect(!glz::write_file_json(obj.b, "./b/b.json", std::string{}));
      }

      obj.b.i = 0;

      std::string s = R"({ "a": { "include": "./a/a.json" }, "b": { "include": "./b/b.json" } })";

      const auto ec = glz::read_json(obj, s);
      expect(!ec) << glz::format_error(ec, s);

      expect(obj.a.i == 13);
   };
};

struct shrink_opts : glz::opts
{
   bool shrink_to_fit = true;
};

// std::vector::shrink_to_fit() is a non-binding request, so capacity can't be asserted portably.
// Track the call itself instead, which is what Glaze is responsible for.
struct shrink_counter : std::vector<int>
{
   using std::vector<int>::vector;
   size_t shrink_calls{};
   void shrink_to_fit()
   {
      ++shrink_calls;
      std::vector<int>::shrink_to_fit();
   }
};

const std::vector<int> expected_123{1, 2, 3};

suite shrink_to_fit_tests = [] {
   "growing read shrinks"_test = [] {
      shrink_counter v;
      expect(not glz::read<shrink_opts{}>(v, std::string{"[1,2,3]"}));
      expect(v == expected_123);
      expect(v.shrink_calls == 1);
   };

   "read past existing size shrinks"_test = [] {
      // starts smaller than the buffer, so the overwrite loop falls through into the growing loop
      shrink_counter v{1};
      expect(not glz::read<shrink_opts{}>(v, std::string{"[1,2,3]"}));
      expect(v == expected_123);
      expect(v.shrink_calls == 1);
   };

   "shrinking read shrinks"_test = [] {
      shrink_counter v{1, 2, 3, 4, 5, 6};
      expect(not glz::read<shrink_opts{}>(v, std::string{"[1,2,3]"}));
      expect(v == expected_123);
      expect(v.shrink_calls == 1);
   };

   "empty array shrinks"_test = [] {
      shrink_counter v{1, 2, 3};
      expect(not glz::read<shrink_opts{}>(v, std::string{"[]"}));
      expect(v.empty());
      expect(v.shrink_calls == 1);
   };

   "appended read shrinks"_test = [] {
      struct append_shrink_opts : glz::opts
      {
         bool append_arrays = true;
         bool shrink_to_fit = true;
      };
      shrink_counter v{1};
      expect(not glz::read<append_shrink_opts{}>(v, std::string{"[2,3]"}));
      expect(v == expected_123);
      expect(v.shrink_calls == 1);
   };

   "no shrink by default"_test = [] {
      shrink_counter v{1, 2, 3, 4, 5, 6};
      expect(not glz::read_json(v, std::string{"[1,2,3]"}));
      expect(v == expected_123);
      expect(v.shrink_calls == 0);
   };

   // std::list and std::forward_list are resizable but have no shrink_to_fit member
   "containers without shrink_to_fit still compile"_test = [] {
      std::list<int> l{9, 9, 9, 9};
      expect(not glz::read<shrink_opts{}>(l, std::string{"[1,2,3]"}));
      expect(l == (std::list<int>{1, 2, 3}));

      std::forward_list<int> fl{9, 9, 9, 9};
      expect(not glz::read<shrink_opts{}>(fl, std::string{"[1,2,3]"}));
      expect(fl == (std::forward_list<int>{1, 2, 3}));
   };

   "ndjson shrinking read shrinks"_test = [] {
      shrink_counter v{1, 2, 3, 4, 5, 6};
      expect(not glz::read<shrink_opts{{.format = glz::NDJSON}}>(v, std::string{"1\n2\n3"}));
      expect(v == expected_123);
      expect(v.shrink_calls == 1);
   };

   "ndjson growing read shrinks"_test = [] {
      shrink_counter v;
      expect(not glz::read<shrink_opts{{.format = glz::NDJSON}}>(v, std::string{"1\n2\n3"}));
      expect(v == expected_123);
      expect(v.shrink_calls == 1);
   };

   "ndjson containers without shrink_to_fit still compile"_test = [] {
      std::list<int> l{9, 9, 9, 9};
      expect(not glz::read<shrink_opts{{.format = glz::NDJSON}}>(l, std::string{"1\n2\n3"}));
      expect(l == (std::list<int>{1, 2, 3}));
   };
};

// The string reader pads its destination for a chunked copy, but not when the padding alone would
// make it allocate
suite string_read_capacity_tests = [] {
   "strings that fit the small string buffer stay there"_test = [] {
      const auto sso = std::string{}.capacity();
      for (size_t n = 0; n <= sso; ++n) {
         const std::string text(n, 'a');

         std::string s;
         expect(not glz::read_json(s, "\"" + text + "\""));
         expect(s == text);
         expect(s.capacity() == sso) << "length " << n;

         std::array<std::string, 2> arr{};
         expect(not glz::read_json(arr, "[\"" + text + "\",\"" + text + "\"]"));
         expect(arr[0] == text && arr[1] == text);
         expect(arr[0].capacity() == sso && arr[1].capacity() == sso) << "length " << n;
      }
   };

   "escaped string that fits the small string buffer stays there"_test = [] {
      // What has to fit is the escaped input, which unescaping only shrinks
      const auto sso = std::string{}.capacity();
      if (sso < 10) {
         return; // no small string buffer to fill, as with the pre-C++11 libstdc++ ABI
      }
      const std::string middle(sso - 10, 'a');
      std::string s;
      expect(not glz::read_json(s, R"("\u00e9)" + middle + R"(\n\"")"));
      expect(s == "\xc3\xa9" + middle + "\n\"");
      expect(s.capacity() == sso);
   };

   "reserved capacity is kept"_test = [] {
      std::string s;
      s.reserve(100);
      const auto capacity = s.capacity();
      for (const auto n : {capacity - 7, capacity}) {
         const std::string text(n, 'b');
         expect(not glz::read_json(s, "\"" + text + "\""));
         expect(s == text);
         expect(s.capacity() == capacity) << "length " << n;
      }
   };

   "long escaped string"_test = [] {
      std::string json = "\"";
      std::string expected;
      for (size_t i = 0; i < 40; ++i) {
         json += R"(abc\t\u00e9\\)";
         expected += "abc\t\xc3\xa9\\";
      }
      json += "\"";
      std::string s;
      expect(not glz::read_json(s, json));
      expect(s == expected);
   };
};

suite recorder_test = [] {
   "recorder_to_file"_test = [] {
      glz::recorder<double, float> rec;

      double x = 0.0;
      float y = 0.f;

      rec["x"] = x;
      rec["y"] = y;

      for (int i = 0; i < 100; ++i) {
         x += 1.5;
         y += static_cast<float>(i);
         rec.update();
      }

      std::string s{};
      expect(not glz::write_json(rec, s));

      expect(glz::read_json(rec, s) == glz::error_code::none);

      expect(glz::write_file_json(rec, "recorder_out.json", std::string{}) == glz::error_code::none);
   };
};

suite reference_wrapper_test = [] {
   "reference_wrapper"_test = [] {
      int x = 55;
      std::reference_wrapper<int> ref = x;

      std::string s = glz::write_json(ref).value_or("error");

      expect(s == "55");

      expect(glz::read_json(ref, R"(66)") == glz::error_code::none);
      expect(x == 66);
   };
};

suite small_chars = [] {
   "small_chars"_test = [] {
      uint8_t x = 5;
      std::string s = glz::write_json(x).value_or("error");

      expect(s == "5");

      expect(glz::read_json(x, "10") == glz::error_code::none);
      expect(x == 10);
   };
};

suite ndjson_test = [] {
   "ndjson"_test = [] {
      std::vector<std::string> x = {"Hello", "World", "Ice", "Cream"};
      std::string s = glz::write_ndjson(x).value_or("error");

      expect(s ==
             R"("Hello"
"World"
"Ice"
"Cream")");

      x.clear();

      expect(!glz::read_ndjson(x, s));
      expect(x[0] == "Hello");
      expect(x[1] == "World");
      expect(x[2] == "Ice");
      expect(x[3] == "Cream");
   };

   "ndjson_list"_test = [] {
      std::list<std::string> x = {"Hello", "World", "Ice", "Cream"};
      std::string s = glz::write_ndjson(x).value_or("error");

      expect(s ==
             R"("Hello"
"World"
"Ice"
"Cream")");

      x.clear();

      expect(glz::read_ndjson(x, s) == glz::error_code::none);
      auto it = x.begin();
      expect(*it == "Hello");
      ++it;
      expect(*it == "World");
      ++it;
      expect(*it == "Ice");
      ++it;
      expect(*it == "Cream");
   };

   "ndjson_object"_test = [] {
      std::tuple<my_struct, sub_thing> x{};

      std::string s = glz::write_ndjson(x).value_or("");

      expect(s ==
             R"({"i":287,"d":3.14,"hello":"Hello World","arr":[1,2,3]}
{"a":3.14,"b":"stuff"})");

      auto& first = std::get<0>(x);
      auto& second = std::get<1>(x);

      first.hello.clear();
      first.arr[0] = 0;
      second.a = 0.0;
      second.b.clear();

      expect(glz::read_ndjson(x, s) == glz::error_code::none);

      expect(first.hello == "Hello World");
      expect(first.arr[0] = 1);
      expect(second.a == 3.14);
      expect(second.b == "stuff");
   };

   "ndjson generic"_test = [] {
      std::string buffer = R"({"arr":[1,2,3],"d":3.14,"hello":"Hello World","i":287}
{"a":3.14,"b":"stuff"})";

      std::vector<glz::generic> x{};
      expect(not glz::read_ndjson(x, buffer));

      auto out = glz::write_ndjson(x).value_or("error");
      expect(out == buffer) << out;
   };

   "empty json lines input"_test = [] {
      std::vector<int> foo;
      const auto json = glz::write_ndjson(foo).value();
      expect(json == R"()");
      std::vector<int> v{1, 2, 3};
      expect(not glz::read_ndjson<>(v, json));
      expect(v.size() == 0);
   };

   "empty json lines string_view input"_test = [] {
      // A default constructed std::string_view has a null data(), so there is no '\0' to read
      // at the end of the input. It must read as no records, like an empty std::string.
      std::vector<int> v{1, 2, 3};
      expect(not glz::read_ndjson(v, std::string_view{}));
      expect(v.empty());

      std::array<int, 2> a{7, 8};
      expect(not glz::read_ndjson(a, std::string_view{}));
      expect(a == std::array<int, 2>{7, 8});

      std::tuple<int, std::string> t{5, "x"};
      expect(not glz::read_ndjson(t, std::string_view{}));
      expect(std::get<0>(t) == 5);
      expect(std::get<1>(t) == "x");

      const auto result = glz::read_ndjson<std::vector<int>>(std::string_view{});
      expect(result.has_value());
      expect(result.has_value() && result->empty());
   };

   "ndjson records are separated by a line break"_test = [] {
      const auto read_ints = []<glz::opts Opts>(const std::string& input, const std::vector<int>& expected,
                                                bool valid) {
         std::vector<int> v{};
         const auto ec = glz::read<Opts>(v, input);
         expect(bool(ec) != valid) << input << glz::format_error(ec, input);
         expect(ec == glz::error_code::none || ec == glz::error_code::syntax_error) << input;
         expect(v == expected) << input;
      };
      const auto check = [&](const std::string& input, const std::vector<int>& expected, bool valid) {
         read_ints.operator()<glz::opts{.format = glz::NDJSON}>(input, expected, valid);
         read_ints.operator()<glz::opts{.format = glz::NDJSON, .null_terminated = false}>(input, expected, valid);
      };

      for (const auto valid : {"1\n2", "1\n2\n", "1\r\n2\r\n", "1\n\r\n2", "1 \n2", "1\t\r\n 2", "1\n \n2", " 1\n2"}) {
         check(valid, {1, 2}, true);
      }
      // Whitespace at the end of the input is not a record
      for (const auto trailing : {"1 ", "1\t", "1 \n", "1\n ", "1\n \t\n "}) {
         check(trailing, {1}, true);
      }
      for (const auto empty : {"", " ", "\n", " \r\n "}) {
         check(empty, {}, true);
      }
      for (const auto invalid : {"1 2", "1\t2", "1,2", "1 x", "1\r2", "1\r"}) {
         check(invalid, {1}, false);
      }
      check(std::string("1\0", 2), {1}, false); // a null character does not end the document

      std::vector<std::map<std::string, int>> objects{};
      expect(glz::read_ndjson(objects, std::string{R"({"a":1}{"a":2})"}) == glz::error_code::syntax_error);
      expect(objects.size() == 1);

      std::tuple<int, std::string> tuple{};
      expect(glz::read_ndjson(tuple, std::string{R"(1 "a")"}) == glz::error_code::syntax_error);
      expect(!glz::read_ndjson(tuple, std::string{"1\n\"a\""}));
      expect(tuple == std::tuple{1, std::string{"a"}});
   };

   "ndjson fills a fixed-size array"_test = [] {
      std::array<int, 2> v{};
      for (const auto fits : {"1\n2", "1\n2\n", "1\n2 \n "}) {
         v = {};
         expect(!glz::read_ndjson(v, std::string{fits})) << fits;
         expect(v == std::array{1, 2}) << fits;
      }
      expect(glz::read_ndjson(v, std::string{"1\n2\n3"}) == glz::error_code::exceeded_static_array_size);
      expect(glz::read_ndjson(v, std::string{"1\n2 3"}) == glz::error_code::syntax_error);
   };

   "ndjson with comments"_test = [] {
      static constexpr glz::opts options{.format = glz::NDJSON, .comments = true};
      std::vector<int> v{};
      expect(!glz::read<options>(v, std::string{"// ints\n1 // one\n/* two */ 2 /* 2 */\n// end"}));
      expect(v == std::vector{1, 2});
      // A comment does not separate records
      expect(glz::read<options>(v, std::string{"1 /* and\n */ 2"}) == glz::error_code::syntax_error);
   };
};

suite std_function_handling = [] {
   "std_function"_test = [] {
      int x = 1;
      std::function<void()> increment = [&] { ++x; };
      std::string s{};
      expect(not glz::write_json(increment, s));

      expect(s == R"("std::function<void()>")") << s;

      expect(glz::read_json(increment, s) == glz::error_code::none);
   };
};

struct hide_struct
{
   int i = 287;
   double d = 3.14;
   std::string hello = "Hello World";
};

template <>
struct glz::meta<hide_struct>
{
   static constexpr std::string_view name = "hide_struct";
   using T = hide_struct;
   static constexpr auto value = object("i", &T::i, //
                                        "d", &T::d, //
                                        "hello", hide{&T::hello});
};

suite hide_tests = [] {
   "hide_write"_test = [] {
      hide_struct s{};
      std::string b{};
      expect(not glz::write_json(s, b));

      expect(b == R"({"i":287,"d":3.14})");
   };

   "hide_read"_test = [] {
      std::string b = R"({"i":287,"d":3.14,"hello":"Hello World"})";

      hide_struct s{};

      expect(glz::read_json(s, b) != glz::error_code::none);
   };
};

struct mem_f_struct
{
   int i = 0;
   int& access() { return i; }
};

template <>
struct glz::meta<mem_f_struct>
{
   static constexpr std::string_view name = "mem_f_struct";
   using T = mem_f_struct;
   static constexpr auto value = object("i", &T::i, //
                                        "access", &T::access);
};

suite member_function_tests = [] {
   "member_function2"_test = [] {
      mem_f_struct s{};

      auto i = glz::call<int&>(s, "/access");
      ++i.value();

      expect(s.i == 1);
   };
};

struct dog
{
   int age{};
   void eat() { ++age; };
};

template <>
struct glz::meta<dog>
{
   static constexpr std::string_view name = "dog";
   using T = dog;
   static constexpr auto value = object("age", &T::age, "eat", &T::eat);
};

struct cat
{
   int age{};
   void eat() { ++age; };

   void purr() {}
};

template <>
struct glz::meta<cat>
{
   static constexpr std::string_view name = "cat";
   using T = cat;
   static constexpr auto value = object("age", &T::age, "eat", &T::eat, "purr", &T::purr);
};

struct person
{
   void eat(const std::string&) {};
};

template <>
struct glz::meta<person>
{
   static constexpr std::string_view name = "person";
   static constexpr auto value = object("eat", &person::eat);
};

struct animal
{
   int age{};
   void eat() {}
};

template <>
struct glz::meta<animal>
{
   static constexpr std::string_view name = "animal";
   using T = animal;
   static constexpr auto value = object("age", &T::age, "eat", &T::eat);
};

struct complex_function_call_t
{
   std::string string(const std::string_view s, const int y) { return std::string(s) + ":" + std::to_string(y); }
};

template <>
struct glz::meta<complex_function_call_t>
{
   static constexpr std::string_view name = "complex_function_call_t";
   using T = complex_function_call_t;
   static constexpr auto value = object("string", &T::string);
};

struct string_t
{
   std::string string(const std::string_view, const int) { return ""; }
};

template <>
struct glz::meta<string_t>
{
   static constexpr std::string_view name = "string_t";
   using T = ::string_t;
   static constexpr auto value = object("string", &T::string);
};

static constexpr std::string_view json0 = R"(
{
   "fixed_object": {
      "int_array": [0, 1, 2, 3, 4, 5, 6],
      "float_array": [0.1, 0.2, 0.3, 0.4, 0.5, 0.6],
      "double_array": [3288398.238, 233e22, 289e-1, 0.928759872, 0.22222848, 0.1, 0.2, 0.3, 0.4]
   },
   "fixed_name_object": {
      "name0": "James",
      "name1": "Abraham",
      "name2": "Susan",
      "name3": "Frank",
      "name4": "Alicia"
   },
   "another_object": {
      "string": "here is some text",
      "another_string": "Hello World",
      "boolean": false,
      "nested_object": {
         "v3s": [[0.12345, 0.23456, 0.001345],
                  [0.3894675, 97.39827, 297.92387],
                  [18.18, 87.289, 2988.298]],
         "id": "298728949872"
      }
   },
   "string_array": ["Cat", "Dog", "Elephant", "Tiger"],
   "string": "Hello world",
   "number": 3.14,
   "boolean": true,
   "another_bool": false
}
)";

struct fixed_object_t
{
   std::vector<int> int_array;
   std::vector<float> float_array;
   std::vector<double> double_array;
};

struct fixed_name_object_t
{
   std::string name0{};
   std::string name1{};
   std::string name2{};
   std::string name3{};
   std::string name4{};
};

struct nested_object_t
{
   std::vector<std::array<double, 3>> v3s{};
   std::string id{};
};

struct another_object_t
{
   std::string string{};
   std::string another_string{};
   bool boolean{};
   nested_object_t nested_object{};
};

struct obj_t
{
   fixed_object_t fixed_object{};
   fixed_name_object_t fixed_name_object{};
   another_object_t another_object{};
   std::vector<std::string> string_array{};
   std::string string{};
   double number{};
   bool boolean{};
   bool another_bool{};
};

template <>
struct glz::meta<fixed_object_t>
{
   static constexpr std::string_view name = "fixed_object_t";
   using T = fixed_object_t;
   static constexpr auto value =
      object("int_array", &T::int_array, "float_array", &T::float_array, "double_array", &T::double_array);
};

template <>
struct glz::meta<fixed_name_object_t>
{
   static constexpr std::string_view name = "fixed_name_object_t";
   using T = fixed_name_object_t;
   static constexpr auto value =
      object("name0", &T::name0, "name1", &T::name1, "name2", &T::name2, "name3", &T::name3, "name4", &T::name4);
};

template <>
struct glz::meta<nested_object_t>
{
   static constexpr std::string_view name = "nested_object_t";
   using T = nested_object_t;
   static constexpr auto value = object("v3s", &T::v3s, "id", &T::id);
};

template <>
struct glz::meta<another_object_t>
{
   static constexpr std::string_view name = "another_object_t";
   using T = another_object_t;
   static constexpr auto value = object("string", &T::string, "another_string", &T::another_string, "boolean",
                                        &T::boolean, "nested_object", &T::nested_object);
};

template <>
struct glz::meta<obj_t>
{
   static constexpr std::string_view name = "obj_t";
   using T = obj_t;
   static constexpr auto value =
      object("fixed_object", &T::fixed_object, "fixed_name_object", &T::fixed_name_object, "another_object",
             &T::another_object, "string_array", &T::string_array, "string", &T::string, "number", &T::number,
             "boolean", &T::boolean, "another_bool", &T::another_bool);
};

suite json_performance = [] {
   "json performance"_test = [] {
      std::string buffer{json0};

      obj_t obj{};

      expect(glz::read_json(obj, buffer) == glz::error_code::none);
      buffer.clear();

      expect(not glz::write_json(obj, buffer));

      expect(
         buffer ==
         R"({"fixed_object":{"int_array":[0,1,2,3,4,5,6],"float_array":[0.1,0.2,0.3,0.4,0.5,0.6],"double_array":[3288398.238,2.33E24,28.9,0.928759872,0.22222848,0.1,0.2,0.3,0.4]},"fixed_name_object":{"name0":"James","name1":"Abraham","name2":"Susan","name3":"Frank","name4":"Alicia"},"another_object":{"string":"here is some text","another_string":"Hello World","boolean":false,"nested_object":{"v3s":[[0.12345,0.23456,0.001345],[0.3894675,97.39827,297.92387],[18.18,87.289,2988.298]],"id":"298728949872"}},"string_array":["Cat","Dog","Elephant","Tiger"],"string":"Hello world","number":3.14,"boolean":true,"another_bool":false})")
         << buffer;
   };
};

suite json_schema = [] {
   "json schema"_test = [] {
      Thing obj{};
      std::string schema = glz::write_json_schema<Thing>().value_or("error");
      // Note: Check schema and sample output against a json schema validator like https://www.jsonschemavalidator.net/
      // when you update this string
      expect(
         schema ==
         R"({"type":"object","properties":{"array":{"type":"array","items":{"type":"string"},"maxItems":4},"b":{"type":"boolean"},"c":{"type":"string"},"color":{"type":"string","oneOf":[{"title":"Red","const":"Red"},{"title":"Green","const":"Green"},{"title":"Blue","const":"Blue"}]},"d":{"$ref":"#/$defs/double"},"deque":{"type":"array","items":{"$ref":"#/$defs/double"}},"i":{"$ref":"#/$defs/int32_t"},"list":{"type":"array","items":{"$ref":"#/$defs/int32_t"}},"map":{"type":"object","additionalProperties":{"$ref":"#/$defs/int32_t"}},"mapi":{"type":"object","additionalProperties":{"$ref":"#/$defs/double"}},"optional":{"anyOf":[{"$ref":"#/$defs/V3"},{"type":"null"}]},"sptr":{"anyOf":[{"$ref":"#/$defs/sub_thing"},{"type":"null"}]},"thing":{"$ref":"#/$defs/sub_thing"},"thing2array":{"type":"array","items":{"type":"object","properties":{"a":{"$ref":"#/$defs/double"},"b":{"type":"string"},"c":{"$ref":"#/$defs/double"},"d":{"$ref":"#/$defs/double"},"e":{"$ref":"#/$defs/double"},"f":{"$ref":"#/$defs/float"},"g":{"$ref":"#/$defs/double"},"h":{"$ref":"#/$defs/double"}},"additionalProperties":false},"maxItems":1},"thing_ptr":{"anyOf":[{"$ref":"#/$defs/sub_thing"},{"type":"null"}]},"v":{"type":"object","oneOf":[{"type":"object","properties":{"x":{"$ref":"#/$defs/double"}},"additionalProperties":false,"title":"var1_t"},{"type":"object","properties":{"y":{"$ref":"#/$defs/double"}},"additionalProperties":false,"title":"var2_t"}]},"vb":{"type":"array","items":{"type":"boolean"}},"vec3":{"$ref":"#/$defs/V3"},"vector":{"type":"array","items":{"$ref":"#/$defs/V3"}}},"additionalProperties":false,"$defs":{"V3":{"type":"array","prefixItems":[{"type":"number"},{"type":"number"},{"type":"number"}],"items":false,"maxItems":3},"double":{"type":"number"},"float":{"type":"number","minimum":-3.4028234663852886E38,"maximum":3.4028234663852886E38},"int32_t":{"type":"integer","minimum":-2147483648,"maximum":2147483647},"sub_thing":{"type":"object","properties":{"a":{"$ref":"#/$defs/double"},"b":{"type":"string"}},"additionalProperties":false}},"examples":[{"thing":{},"i":42}],"required":["thing","i"],"title":"Thing"})")
         << schema;
   };
};

// custom type handling
struct date
{
   uint64_t data;
   std::string human_readable;
};

template <>
struct glz::meta<date>
{
   using T = date;
   static constexpr auto value = object("date", &T::human_readable);
};

namespace glz
{
   template <>
   struct from<JSON, date>
   {
      template <auto Opts>
      static void op(date& value, auto&&... args)
      {
         parse<JSON>::op<Opts>(value.human_readable, args...);
         value.data = std::stoi(value.human_readable);
      }
   };

   template <>
   struct to<JSON, date>
   {
      template <auto Opts>
      static void op(date& value, auto&&... args) noexcept
      {
         value.human_readable = std::to_string(value.data);
         serialize<JSON>::op<Opts>(value.human_readable, args...);
      }
   };
}

suite date_test = [] {
   "date"_test = [] {
      date d{};
      d.data = 55;

      std::string s{};
      expect(not glz::write_json(d, s));

      expect(s == R"("55")");

      d.data = 0;
      expect(not glz::read_json(d, s));
      expect(d.data == 55);
   };
};

struct date_base
{
   uint64_t data;
   std::string human_readable;
};

template <class T>
   requires std::derived_from<T, date_base>
struct glz::meta<T>
{
   static constexpr auto value = glz::object("date", &T::human_readable);
   static constexpr auto custom_read = true;
   static constexpr auto custom_write = true;
};

namespace glz
{
   template <class T>
      requires std::derived_from<T, date_base>
   struct from<JSON, T>
   {
      template <auto Opts>
      static void op(date_base& value, auto&&... args)
      {
         parse<JSON>::op<Opts>(value.human_readable, args...);
         value.data = std::stoi(value.human_readable);
      }
   };

   template <class T>
      requires std::derived_from<T, date_base>
   struct to<JSON, T>
   {
      template <auto Opts>
      static void op(date_base& value, auto&&... args) noexcept
      {
         value.human_readable = std::to_string(value.data);
         serialize<JSON>::op<Opts>(value.human_readable, args...);
      }
   };
}

struct date_derived : date_base
{};

suite date_base_test = [] {
   "date_base"_test = [] {
      date_derived d{};
      d.data = 55;

      std::string s{};
      expect(not glz::write_json(d, s));

      expect(s == R"("55")");

      d.data = 0;
      expect(not glz::read_json(d, s));
      expect(d.data == 55);
   };
};

struct unicode_keys_t
{
   std::string happy{};
};

template <>
struct glz::meta<unicode_keys_t>
{
   using T = unicode_keys_t;
   static constexpr auto value = object("😀", &T::happy);
};

struct question_t
{
   std::string text{};
};

template <>
struct glz::meta<question_t>
{
   using T = question_t;
   static constexpr auto value = object("ᇿ", &T::text);
};

#if GLZ_HAS_CONSTEXPR_STRING
struct question_escaped_t
{
   std::string text{};
};

template <>
struct glz::meta<question_escaped_t>
{
   using T = question_escaped_t;
   static constexpr auto value = object("ᇿ", &T::text, escape_unicode<"ᇿ">, &T::text);
};

static_assert(glz::escape_unicode<"ᇿ"> == R"(\u11FF)");
#endif

suite unicode_tests = [] {
   "unicode"_test = [] {
      std::string str = "😀😃😄🍌💐🌹🥀🌺🌷🌸💮🏵️🌻🌼";

      std::string buffer{};
      expect(not glz::write_json(str, buffer));

      str.clear();
      expect(not glz::read_json(str, buffer));

      expect(str == "😀😃😄🍌💐🌹🥀🌺🌷🌸💮🏵️🌻🌼");
   };

   "unicode_unescaped_smile"_test = [] {
      std::string str = R"({"😀":"smile"})";
      unicode_keys_t obj{};
      expect(not glz::read_json(obj, str));

      expect(obj.happy == "smile");
   };

   "unicode_escaped_smile"_test = [] {
      // more than 4 characters in unicode is not valid JSON
      std::string str = R"({"\u1F600":"smile"})";
      unicode_keys_t obj{};
      expect(glz::read_json(obj, str) != glz::error_code::none);
   };

   "unicode_unescaped"_test = [] {
      std::string str = R"({"ᇿ":"ᇿ"})";
      question_t obj{};
      expect(not glz::read_json(obj, str));

      expect(obj.text == "ᇿ");
   };

#if GLZ_HAS_CONSTEXPR_STRING
   "unicode_escaped"_test = [] {
      std::string str = R"({"\u11FF":"\u11FF"})";
      question_escaped_t obj{};
      expect(not glz::read_json(obj, str));

      expect(obj.text == "ᇿ");
   };
#endif

   "surrogate pair"_test = [] {
      const char* json = R"("\uD83C\uDF40")"; // 🍀
      std::string val;
      expect(!glz::read_json(val, json));
      expect(val == "🍀");
   };

   "mixed unicode"_test = [] {
      const char* json = R"("\u11FF\uD83C\uDF40ᇿ🍀\u11FF")"; // ᇿ🍀ᇿ🍀ᇿ
      std::string val;
      expect(!glz::read_json(val, json));
      expect(val == "ᇿ🍀ᇿ🍀ᇿ");
   };

   "multi surrogate unicode"_test = [] {
      const char* json = R"("\uD83D\uDE00\uD83C\uDF40😀🍀\uD83D\uDE00")"; // 😀🍀😀🍀😀
      std::string val;
      expect(!glz::read_json(val, json));
      expect(val == "😀🍀😀🍀😀");
   };
};

// Custom options to enable control character escaping
struct opts_escape_control_characters : glz::opts
{
   bool escape_control_characters = true;
};

// Structure for escaped control chars
// Requires constexpr std::string support (not available with _GLIBCXX_USE_CXX11_ABI=0)
#if GLZ_HAS_CONSTEXPR_STRING
struct control_char_escaped_t
{
   std::string value{};
};

template <>
struct glz::meta<control_char_escaped_t>
{
   using T = control_char_escaped_t;
   static constexpr auto value = object(escape_unicode<"\x01">, &T::value);
};

static_assert(glz::escape_unicode<"\x01"> == R"(\u0001)");
static_assert(glz::escape_unicode<"\x1F"> == R"(\u001F)");
#endif

suite control_character_tests = [] {
   "basic_control_char_escaping"_test = [] {
      // Test basic escaping of control characters in strings
      std::string str = "Hello\x01World\x02!";

      std::string buffer{};
      expect(not glz::write<opts_escape_control_characters{}>(str, buffer));

      // Buffer should contain escaped control chars
      expect(buffer.find("\\u0001") != std::string::npos) << "SOH control character should be escaped";
      expect(buffer.find("\\u0002") != std::string::npos) << "STX control character should be escaped";

      // Reading back the escaped JSON
      std::string result;
      expect(not glz::read_json(result, buffer));
      expect(result == str) << "Original string should match after read/write";
   };

   "null_character_escaping"_test = [] {
      // Test NULL character (U+0000)
      std::string str = "before\0after", expected = "before\0after";
      str.resize(11); // Ensure null byte is included in size
      expected.resize(11);

      std::string buffer{};
      expect(not glz::write<opts_escape_control_characters{}>(str, buffer));

      // Buffer should contain escaped NULL
      expect(buffer.find("\\u0000") != std::string::npos) << "NULL character should be escaped";

      // Reading back the escaped JSON
      std::string result;
      expect(not glz::read_json(result, buffer));
      expect(result.size() == 11) << "String with NULL should preserve size";
      expect(result == expected) << "String with NULL should match original";
   };

#if GLZ_HAS_CONSTEXPR_STRING
   "control_char_explicitly_escaped"_test = [] {
      // Test explicitly escaped control character
      std::string str = R"({"\u0001":"control char value"})";
      control_char_escaped_t obj{};

      expect(not glz::read_json(obj, str));
      expect(obj.value == "control char value") << "Value with escaped control char key should be read correctly";
   };
#endif

   "mixed_control_and_regular"_test = [] {
      // Test mix of control and regular characters
      // Build string using individual characters to avoid compiler issues
      std::string str = "Regular";
      str += char(0x00);
      str += char(0x01);
      str += char(0x02);
      str += char(0x03);
      str += "Control";
      str += char(0x1F);
      str += "Chars";

      std::string buffer{};
      expect(not glz::write<opts_escape_control_characters{}>(str, buffer));

      expect(buffer == R"("Regular\u0000\u0001\u0002\u0003Control\u001FChars")");

      // Reading back
      std::string result;
      expect(not glz::read_json(result, buffer));
      expect(result == str) << "Mixed string should match original";
   };

   "multiple_control_chars"_test = [] {
      // String with multiple consecutive control characters
      std::string str = "\x01\x02\x03\x04\x05";

      std::string buffer{};
      expect(not glz::write<opts_escape_control_characters{}>(str, buffer));

      // Buffer should have all characters escaped
      expect(buffer.find("\\u0001\\u0002\\u0003\\u0004\\u0005") != std::string::npos)
         << "Multiple consecutive control chars should be escaped";

      // Reading back
      std::string result;
      expect(not glz::read_json(result, buffer));
      expect(result == str) << "Multiple control chars string should match original";
   };

   "control_with_surrogate_pairs"_test = [] {
      // Mix control chars with surrogate pairs
      std::string str = "\x01🍀\x02😀\x03";

      std::string buffer{};
      expect(not glz::write<opts_escape_control_characters{}>(str, buffer));

      // Reading back
      std::string result;
      expect(not glz::read_json(result, buffer));
      expect(result == str) << "Control chars with surrogate pairs should match original";
   };

   "object_with_control_chars"_test = [] {
      // Test object with control chars in both keys and values
      std::string json = R"({"normal":"\u0001\u0002\u0003","key\u0004":"value"})";

      std::map<std::string, std::string> obj;
      expect(not glz::read_json(obj, json));

      // Check the values were parsed correctly
      expect(obj["normal"] == "\x01\x02\x03") << "Control chars in values should be decoded";
      expect(obj.find("key\x04") != obj.end()) << "Control chars in keys should be decoded";
      expect(obj["key\x04"] == "value") << "Value for key with control char should match";
   };

   "invalid_escape_sequences"_test = [] {
      // Test invalid Unicode escape sequences
      const char* json = R"("\u001")"; // incomplete escape sequence
      std::string val;
      expect(glz::read_json(val, json) != glz::error_code::none) << "Invalid escape sequence should fail";
   };

   "all_ascii_control_chars"_test = [] {
      // Test all ASCII control characters (0-31 plus DEL=127)
      std::string str;
      for (int i = 0; i < 32; i++) {
         str += static_cast<char>(i);
      }
      str += static_cast<char>(127); // DEL

      std::string buffer{};
      expect(not glz::write<opts_escape_control_characters{}>(str, buffer))
         << "Should successfully write all control characters";

      std::string result;
      expect(not glz::read_json(result, buffer)) << "Should successfully read all control characters";

      expect(result == str) << "All control characters should roundtrip correctly";
   };

   "string_view_wrapped_char_array"_test = [] {
      // Wrap a char array with embedded nulls into a string_view to preserve length information
      char raw[4] = {0, 0, 1, 0};
      std::string_view view{raw, sizeof(raw)};

      std::string buffer{};
      expect(not glz::write<opts_escape_control_characters{}>(view, buffer));

      expect(buffer == R"("\u0000\u0000\u0001\u0000")")
         << "string_view constructed with explicit length should escape all bytes";

      std::string roundtrip;
      expect(not glz::read_json(roundtrip, buffer));
      expect(roundtrip.size() == view.size());
      expect(std::equal(roundtrip.begin(), roundtrip.end(), view.begin()))
         << "Roundtripped data should match original byte sequence";
   };

   "string_view_wrapped_std_array"_test = [] {
      // Same scenario using std::array documented for structured bindings
      const std::array<char, 5> arr{{'A', 0, 'B', 0, 'C'}};
      const std::string_view view{arr.data(), arr.size()};

      std::string buffer{};
      expect(not glz::write<opts_escape_control_characters{}>(view, buffer));

      expect(buffer == R"("A\u0000B\u0000C")") << "std::array wrapped in string_view should retain embedded nulls";

      std::string parsed;
      expect(not glz::read_json(parsed, buffer));
      expect(parsed.size() == view.size());
      expect(std::equal(parsed.begin(), parsed.end(), view.begin()))
         << "Parsed content should match the original array contents";
   };
};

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
      std::string s = "5";
      value_t v{};

      expect(glz::read_json(v, s) == glz::error_code::none);
      expect(v.x == 5);

      s.clear();
      expect(not glz::write_json(v, s));
      expect(s == "5");
   };

   "lambda value"_test = [] {
      std::string s = "5";
      lambda_value_t v{};

      expect(glz::read_json(v, s) == glz::error_code::none);
      expect(v.x == 5);

      s.clear();
      expect(not glz::write_json(v, s));
      expect(s == "5");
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
   "uint8_t buffer"_test = [] {
      TestMsg msg{};
      msg.id = 5;
      msg.val = "hello";
      std::vector<uint8_t> buffer{};
      expect(not glz::write_json(msg, buffer));

      buffer.emplace_back('\0');

      msg.id = 0;
      msg.val = "";

      expect(!glz::read_json(msg, buffer));
      expect(msg.id == 5);
      expect(msg.val == "hello");
   };

   "std::byte buffer"_test = [] {
      TestMsg msg{};
      msg.id = 5;
      msg.val = "hello";
      std::vector<std::byte> buffer{};
      expect(not glz::write_json(msg, buffer));

      buffer.emplace_back(static_cast<std::byte>('\0'));

      msg.id = 0;
      msg.val = "";

      expect(!glz::read_json(msg, buffer));
      expect(msg.id == 5);
      expect(msg.val == "hello");
   };

   "char8_t buffer"_test = [] {
      TestMsg msg{};
      msg.id = 5;
      msg.val = "hello";
      std::vector<char8_t> buffer{};
      expect(not glz::write_json(msg, buffer));

      buffer.emplace_back('\0');

      msg.id = 0;
      msg.val = "";

      expect(!glz::read_json(msg, buffer));
      expect(msg.id == 5);
      expect(msg.val == "hello");
   };
};

template <class T>
struct custom_unique
{
   std::unique_ptr<T> x{};

   custom_unique(std::unique_ptr<T>&& in) : x(std::move(in)) {}

   operator bool() { return bool(x); }

   T& operator*() { return *x; }

   void reset() { x.reset(); }
};

template <class T, class... Args>
inline auto make_custom_unique(Args&&... args)
{
   return custom_unique{std::make_unique<T>(std::forward<Args>(args)...)};
}

template <class T>
struct glz::meta<custom_unique<T>>
{
   static constexpr auto construct = [] { return make_custom_unique<T>(); };
};

suite custom_unique_tests = [] {
   "custom unique"_test = [] {
      auto c = make_custom_unique<int>(5);

      std::string s = "5";
      expect(glz::read_json(c, s) == glz::error_code::none);

      expect(*c.x == 5);

      s.clear();
      expect(not glz::write_json(c, s));
      expect(s == "5");

      s = "null";
      expect(glz::read_json(c, s) == glz::error_code::none);
      expect(!c);

      s = "5";
      expect(glz::read_json(c, s) == glz::error_code::none);

      expect(*c.x == 5);
   };
};

static_assert(glz::emplaceable<std::set<std::string>>);

suite sets = [] {
   "std::unordered_set"_test = [] {
      std::unordered_set<std::string> set;
      expect(glz::read_json(set, "[]") == glz::error_code::none);
      expect(set.empty());

      set = {"hello", "world"};
      std::string b{};
      expect(not glz::write_json(set, b));

      expect(b == R"(["hello","world"])" || b == R"(["world","hello"])");

      set.clear();

      std::string_view withSpaces = R"(
      [
         "hello",
         "world"
      ]
      )";

      expect(glz::read_json(set, withSpaces) == glz::error_code::none);

      expect(set.count("hello") == 1);
      expect(set.count("world") == 1);
   };

   "std::set<int>"_test = [] {
      std::set<int> set;
      expect(glz::read_json(set, "[]") == glz::error_code::none);
      expect(set.empty());

      expect(glz::read_json(set, " [  ] ") == glz::error_code::none);
      expect(set.empty());

      set = {5, 4, 3, 2, 1};
      std::string b{};
      expect(not glz::write_json(set, b));

      expect(b == R"([1,2,3,4,5])");

      set.clear();

      expect(glz::read_json(set, b) == glz::error_code::none);

      expect(set.count(1) == 1);
      expect(set.count(2) == 1);
      expect(set.count(3) == 1);
      expect(set.count(4) == 1);
      expect(set.count(5) == 1);

      b = "[6,7,8,9,10]";
      expect(!glz::read_json(set, b)); // second reading
      expect(set.size() == 5);

      std::set<int> set2;
      std::string_view withSpaces = R"(
      [
         6,
         7,
         8,
         9,
         10
      ]
      )";
      expect(!glz::read_json(set2, withSpaces)); // third reading with spaces
      expect(set == set2);
   };

   "std::set<std::string>"_test = [] {
      std::set<std::string> set;
      expect(glz::read_json(set, "[]") == glz::error_code::none);
      expect(set.empty());

      set = {"a", "b", "c", "d", "e"};
      std::string b{};
      expect(not glz::write_json(set, b));

      expect(b == R"(["a","b","c","d","e"])");

      set.clear();

      expect(glz::read_json(set, b) == glz::error_code::none);

      expect(set.count("a") == 1);
      expect(set.count("b") == 1);
      expect(set.count("c") == 1);
      expect(set.count("d") == 1);
      expect(set.count("e") == 1);

      b = R"(["f","g","h","i","j"])";
      expect(!glz::read_json(set, b)); // second reading
      expect(set.size() == 5);
   };

   "std::multiset"_test = [] {
      std::multiset<int> set;
      expect(glz::read_json(set, "[]") == glz::error_code::none);
      expect(set.empty());

      set = {5, 4, 3, 2, 1, 4, 1};
      std::string b{};
      expect(not glz::write_json(set, b));

      expect(b == R"([1,1,2,3,4,4,5])");

      set.clear();

      expect(glz::read_json(set, b) == glz::error_code::none);

      expect(set.count(1) == 2);
      expect(set.count(2) == 1);
      expect(set.count(3) == 1);
      expect(set.count(4) == 2);
      expect(set.count(5) == 1);
   };

   "std::set<std::map<>>"_test = [] {
      // test is important: map is amended in its parsing, not replaced like other entry types
      using Entry = std::map<std::string, int>;
      std::set<Entry> things;
      const auto input_string = R"([
        {"one": 1},
        {"two": 2},
        {"three": 3},
        {"four": 4},
        {"five": 5}
      ])";
      expect(!glz::read_json(things, input_string));
      auto s = glz::write_json(things).value_or("error");
      expect(s == R"([{"five":5},{"four":4},{"one":1},{"three":3},{"two":2}])") << s;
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
      expect(not glz::write_json(s, b));

      expect(b == R"(["x","z"])");

      s.x = false;
      s.z = false;

      expect(glz::read_json(s, b) == glz::error_code::none);

      expect(s.x);
      expect(s.z);
   };
};

struct bomb_t
{
   xy_t data{};
};

template <>
struct glz::meta<bomb_t>
{
   using T = bomb_t;
   static constexpr auto value = object("action", skip{}, "data", &T::data);
};

suite get_sv = [] {
   "get_sv"_test = [] {
      std::string s = R"({"obj":{"x":5.5}})";
      const auto x = glz::get_view_json<"/obj/x">(s).value();

      auto str = glz::sv{x.data(), x.size()};
      expect(str == "5.5");

      double y;
      expect(glz::read_json(y, x) == glz::error_code::none);

      auto z = glz::get_as_json<double, "/obj/x">(s);

      expect(z == 5.5);

      auto view = glz::get_sv_json<"/obj/x">(s);

      expect(view == "5.5");
   };

   "get_sv_array"_test = [] {
      std::string s = R"({"obj":{"x":[0,1,2]}})";

      auto x = glz::get_as_json<std::vector<int>, "/obj/x">(s);
      expect(x == std::vector<int>{0, 1, 2});
      auto x0 = glz::get_as_json<int, "/obj/x/0">(s);
      expect(x0 == 0);
   };

   "get_as_json valid"_test = [] {
      std::string_view data = R"({ "data": [ {"a": true} ] })";

      auto a = glz::get_as_json<bool, "/data/0/a">(data);
      expect(a.has_value());
      expect(a.value());
   };

   "action"_test = [] {
      std::string buffer = R"( { "action": "DELETE", "data": { "x": 10, "y": 200 }})";

      auto action = glz::get_sv_json<"/action">(buffer);

      expect(action == R"("DELETE")");
      if (action == R"("DELETE")") {
         auto bomb = glz::read_json<bomb_t>(buffer);
         expect(bomb->data.x == 10);
         expect(bomb->data.y == 200);
      }
   };

   "write_at"_test = [] {
      std::string buffer = R"( { "action": "DELETE", "data": { "x": 10, "y": 200 }})";

      auto ec = glz::write_at<"/action">(R"("GO!")", buffer);
      expect(not ec);
      expect(buffer == R"( { "action": "GO!", "data": { "x": 10, "y": 200 }})");
   };

   "write_at"_test = [] {
      std::string buffer = R"({"str":"hello","number":3.14,"sub":{"target":"X"}})";

      auto ec = glz::write_at<"/sub/target">("42", buffer);
      expect(not ec);
      expect(buffer == R"({"str":"hello","number":3.14,"sub":{"target":42}})");
   };

   // Runtime JSON pointer tests
   "runtime get_view_json"_test = [] {
      std::string buffer = R"({"action":"DELETE","data":{"x":10,"y":200}})";

      auto view = glz::get_view_json("/action", buffer);
      expect(view.has_value());
      expect(glz::sv{view->data(), view->size()} == R"("DELETE")");

      auto view2 = glz::get_view_json("/data/x", buffer);
      expect(view2.has_value());
      expect(glz::sv{view2->data(), view2->size()} == "10");

      auto view3 = glz::get_view_json("/data", buffer);
      expect(view3.has_value());
      expect(glz::sv{view3->data(), view3->size()} == R"({"x":10,"y":200})");

      // Non-existent key
      auto view4 = glz::get_view_json("/nonexistent", buffer);
      expect(not view4.has_value());
   };

   "runtime get_view_json array"_test = [] {
      std::string buffer = R"({"items":[1,2,3,4,5]})";

      auto view = glz::get_view_json("/items/0", buffer);
      expect(view.has_value());
      expect(glz::sv{view->data(), view->size()} == "1");

      auto view2 = glz::get_view_json("/items/2", buffer);
      expect(view2.has_value());
      expect(glz::sv{view2->data(), view2->size()} == "3");

      auto view3 = glz::get_view_json("/items/4", buffer);
      expect(view3.has_value());
      expect(glz::sv{view3->data(), view3->size()} == "5");

      // Out of bounds
      auto view4 = glz::get_view_json("/items/10", buffer);
      expect(not view4.has_value());
   };

   "runtime write_at"_test = [] {
      std::string buffer = R"( { "action": "DELETE", "data": { "x": 10, "y": 200 }})";

      auto ec = glz::write_at("/action", R"("GO!")", buffer);
      expect(not ec);
      expect(buffer == R"( { "action": "GO!", "data": { "x": 10, "y": 200 }})");
   };

   "runtime write_at nested"_test = [] {
      std::string buffer = R"({"str":"hello","number":3.14,"sub":{"target":"X"}})";

      auto ec = glz::write_at("/sub/target", "42", buffer);
      expect(not ec);
      expect(buffer == R"({"str":"hello","number":3.14,"sub":{"target":42}})");
   };

   "runtime write_at array"_test = [] {
      std::string buffer = R"({"items":[1,2,3,4,5]})";

      auto ec = glz::write_at("/items/2", "999", buffer);
      expect(not ec);
      expect(buffer == R"({"items":[1,2,999,4,5]})");
   };

   "runtime write_at with dynamic path"_test = [] {
      std::string buffer = R"({"a":1,"b":2,"c":3})";

      std::string path = "/b";
      auto ec = glz::write_at(path, "42", buffer);
      expect(not ec);
      expect(buffer == R"({"a":1,"b":42,"c":3})");
   };

   "runtime write_at escaped pointer"_test = [] {
      // Test RFC 6901 escape sequences: ~0 -> ~, ~1 -> /
      std::string buffer = R"({"a/b":1,"c~d":2})";

      // Key with slash: use ~1
      auto ec = glz::write_at("/a~1b", "10", buffer);
      expect(not ec);
      expect(buffer == R"({"a/b":10,"c~d":2})");

      // Key with tilde: use ~0
      auto ec2 = glz::write_at("/c~0d", "20", buffer);
      expect(not ec2);
      expect(buffer == R"({"a/b":10,"c~d":20})");
   };

   "runtime json_ptr invalid escape"_test = [] {
      // RFC 6901 3: '~' must be followed by '0' or '1'. An invalid escape must not resolve to the
      // key before the '~' and drop the rest of the pointer.
      const std::string original = R"({"a":{"x":"secret"},"a~2":1,"b":1})";
      std::string buffer = original;

      for (const auto* ptr : {"/a~2", "/a~", "/a~2/zzz", "/a~9/x", "/b/a~"}) {
         auto view = glz::get_view_json(std::string_view{ptr}, buffer);
         expect(not view.has_value()) << ptr;
         if (not view) {
            expect(view.error().ec == glz::error_code::invalid_json_pointer) << ptr;
         }
      }

      auto ec = glz::write_at("/a~2/deep", "0", buffer);
      expect(ec.ec == glz::error_code::invalid_json_pointer);
      expect(buffer == original);

      // Valid escapes are unaffected
      const std::string escaped = R"({"a~2":7})";
      auto view = glz::get_view_json("/a~02", escaped);
      expect(view.has_value());
      if (view) {
         expect(glz::sv{view->data(), view->size()} == "7");
      }
   };

   "runtime get_view_json empty pointer"_test = [] {
      std::string buffer = R"({"x":1})";

      // Empty pointer returns the whole document
      auto view = glz::get_view_json("", buffer);
      expect(view.has_value());
      expect(glz::sv{view->data(), view->size()} == R"({"x":1})");
   };

   // ============ Additional comprehensive tests ============

   // Deep nesting tests
   "runtime json_ptr deep nesting"_test = [] {
      std::string buffer = R"({"a":{"b":{"c":{"d":{"e":42}}}}})";

      auto view = glz::get_view_json("/a/b/c/d/e", buffer);
      expect(view.has_value());
      expect(glz::sv{view->data(), view->size()} == "42");

      auto view2 = glz::get_view_json("/a/b/c/d", buffer);
      expect(view2.has_value());
      expect(glz::sv{view2->data(), view2->size()} == R"({"e":42})");

      auto view3 = glz::get_view_json("/a/b/c", buffer);
      expect(view3.has_value());
      expect(glz::sv{view3->data(), view3->size()} == R"({"d":{"e":42}})");

      // Write at deep level
      auto ec = glz::write_at("/a/b/c/d/e", "999", buffer);
      expect(not ec);
      expect(buffer == R"({"a":{"b":{"c":{"d":{"e":999}}}}})");
   };

   // Mixed arrays and objects
   "runtime json_ptr mixed arrays and objects"_test = [] {
      std::string buffer = R"({"users":[{"name":"Alice","scores":[10,20,30]},{"name":"Bob","scores":[40,50,60]}]})";

      // Access nested array within object within array
      auto view = glz::get_view_json("/users/0/scores/1", buffer);
      expect(view.has_value());
      expect(glz::sv{view->data(), view->size()} == "20");

      auto view2 = glz::get_view_json("/users/1/name", buffer);
      expect(view2.has_value());
      expect(glz::sv{view2->data(), view2->size()} == R"("Bob")");

      // Modify nested value
      auto ec = glz::write_at("/users/0/scores/2", "35", buffer);
      expect(not ec);

      auto view3 = glz::get_view_json("/users/0/scores/2", buffer);
      expect(view3.has_value());
      expect(glz::sv{view3->data(), view3->size()} == "35");
   };

   // Numeric keys in objects (not array indices)
   "runtime json_ptr numeric object keys"_test = [] {
      std::string buffer = R"({"123":"numeric key","456":{"nested":true}})";

      auto view = glz::get_view_json("/123", buffer);
      expect(view.has_value());
      expect(glz::sv{view->data(), view->size()} == R"("numeric key")");

      auto view2 = glz::get_view_json("/456/nested", buffer);
      expect(view2.has_value());
      expect(glz::sv{view2->data(), view2->size()} == "true");

      auto ec = glz::write_at("/123", R"("updated")", buffer);
      expect(not ec);
      expect(buffer == R"({"123":"updated","456":{"nested":true}})");
   };

   // Empty string key
   "runtime json_ptr empty string key"_test = [] {
      std::string buffer = R"({"":"empty key value","other":"value"})";

      auto view = glz::get_view_json("/", buffer);
      expect(view.has_value());
      expect(glz::sv{view->data(), view->size()} == R"("empty key value")");

      auto ec = glz::write_at("/", R"("new empty")", buffer);
      expect(not ec);
      expect(buffer == R"({"":"new empty","other":"value"})");
   };

   // Various JSON value types
   "runtime json_ptr value types"_test = [] {
      std::string buffer =
         R"({"str":"hello","int":42,"float":3.14,"neg":-17,"sci":1.5e10,"bool_t":true,"bool_f":false,"null_v":null,"obj":{},"arr":[]})";

      // String
      auto v1 = glz::get_view_json("/str", buffer);
      expect(v1.has_value());
      expect(glz::sv{v1->data(), v1->size()} == R"("hello")");

      // Integer
      auto v2 = glz::get_view_json("/int", buffer);
      expect(v2.has_value());
      expect(glz::sv{v2->data(), v2->size()} == "42");

      // Float
      auto v3 = glz::get_view_json("/float", buffer);
      expect(v3.has_value());
      expect(glz::sv{v3->data(), v3->size()} == "3.14");

      // Negative
      auto v4 = glz::get_view_json("/neg", buffer);
      expect(v4.has_value());
      expect(glz::sv{v4->data(), v4->size()} == "-17");

      // Scientific notation
      auto v5 = glz::get_view_json("/sci", buffer);
      expect(v5.has_value());
      expect(glz::sv{v5->data(), v5->size()} == "1.5e10");

      // Boolean true
      auto v6 = glz::get_view_json("/bool_t", buffer);
      expect(v6.has_value());
      expect(glz::sv{v6->data(), v6->size()} == "true");

      // Boolean false
      auto v7 = glz::get_view_json("/bool_f", buffer);
      expect(v7.has_value());
      expect(glz::sv{v7->data(), v7->size()} == "false");

      // Null
      auto v8 = glz::get_view_json("/null_v", buffer);
      expect(v8.has_value());
      expect(glz::sv{v8->data(), v8->size()} == "null");

      // Empty object
      auto v9 = glz::get_view_json("/obj", buffer);
      expect(v9.has_value());
      expect(glz::sv{v9->data(), v9->size()} == "{}");

      // Empty array
      auto v10 = glz::get_view_json("/arr", buffer);
      expect(v10.has_value());
      expect(glz::sv{v10->data(), v10->size()} == "[]");
   };

   // Write different value types
   "runtime write_at value types"_test = [] {
      std::string buffer = R"({"v":null})";

      // Write string
      (void)glz::write_at("/v", R"("hello")", buffer);
      expect(buffer == R"({"v":"hello"})");

      // Write number
      (void)glz::write_at("/v", "42", buffer);
      expect(buffer == R"({"v":42})");

      // Write boolean
      (void)glz::write_at("/v", "true", buffer);
      expect(buffer == R"({"v":true})");

      // Write null
      (void)glz::write_at("/v", "null", buffer);
      expect(buffer == R"({"v":null})");

      // Write object
      (void)glz::write_at("/v", R"({"nested":1})", buffer);
      expect(buffer == R"({"v":{"nested":1}})");

      // Write array
      (void)glz::write_at("/v", "[1,2,3]", buffer);
      expect(buffer == R"({"v":[1,2,3]})");
   };

   // Whitespace handling
   "runtime json_ptr whitespace"_test = [] {
      std::string buffer = R"({
         "key1" : "value1" ,
         "key2" : {
            "nested" : 42
         } ,
         "arr" : [ 1 , 2 , 3 ]
      })";

      auto v1 = glz::get_view_json("/key1", buffer);
      expect(v1.has_value());
      expect(glz::sv{v1->data(), v1->size()} == R"("value1")");

      auto v2 = glz::get_view_json("/key2/nested", buffer);
      expect(v2.has_value());
      expect(glz::sv{v2->data(), v2->size()} == "42");

      auto v3 = glz::get_view_json("/arr/1", buffer);
      expect(v3.has_value());
      expect(glz::sv{v3->data(), v3->size()} == "2");
   };

   // Error cases
   "runtime json_ptr errors"_test = [] {
      std::string buffer = R"({"a":1,"b":{"c":2},"arr":[1,2,3]})";

      // Non-existent key
      auto e1 = glz::get_view_json("/nonexistent", buffer);
      expect(not e1.has_value());

      // Non-existent nested key
      auto e2 = glz::get_view_json("/b/nonexistent", buffer);
      expect(not e2.has_value());

      // Array index out of bounds
      auto e3 = glz::get_view_json("/arr/10", buffer);
      expect(not e3.has_value());

      // Path into non-container (trying to descend into a number)
      auto e4 = glz::get_view_json("/a/foo", buffer);
      expect(not e4.has_value());

      // Non-numeric array index
      auto e5 = glz::get_view_json("/arr/abc", buffer);
      expect(not e5.has_value());

      // write_at errors
      auto ec1 = glz::write_at("/nonexistent", "42", buffer);
      expect(bool(ec1)); // should fail

      auto ec2 = glz::write_at("/arr/100", "42", buffer);
      expect(bool(ec2)); // should fail
   };

   // Invalid JSON pointer format
   "runtime json_ptr invalid format"_test = [] {
      std::string buffer = R"({"a":1})";

      // Missing leading slash (non-empty pointer must start with /)
      auto e1 = glz::get_view_json("a", buffer);
      expect(not e1.has_value());

      // The implementation should handle this gracefully
      auto e2 = glz::get_view_json("not/valid/pointer", buffer);
      expect(not e2.has_value());
   };

   // Empty buffer
   "runtime json_ptr empty buffer"_test = [] {
      std::string buffer = "";

      auto view = glz::get_view_json("/key", buffer);
      expect(not view.has_value());

      auto ec = glz::write_at("/key", "42", buffer);
      expect(bool(ec)); // should fail
   };

   // Multiple escape sequences
   "runtime json_ptr multiple escapes"_test = [] {
      // Key with both / and ~
      std::string buffer = R"({"a/b~c":1,"~/":2,"~0~1":3})";

      // a/b~c requires ~1 for / and ~0 for ~
      auto v1 = glz::get_view_json("/a~1b~0c", buffer);
      expect(v1.has_value());
      expect(glz::sv{v1->data(), v1->size()} == "1");

      // Key is literally "~/" - need ~0 for ~ and ~1 for /
      auto v2 = glz::get_view_json("/~0~1", buffer);
      expect(v2.has_value());
      expect(glz::sv{v2->data(), v2->size()} == "2");

      // Key is literally "~0~1" (the escape codes themselves)
      auto v3 = glz::get_view_json("/~00~01", buffer);
      expect(v3.has_value());
      expect(glz::sv{v3->data(), v3->size()} == "3");

      // Write with escapes
      auto ec = glz::write_at("/a~1b~0c", "100", buffer);
      expect(not ec);
      auto v4 = glz::get_view_json("/a~1b~0c", buffer);
      expect(glz::sv{v4->data(), v4->size()} == "100");
   };

   // Array edge cases
   "runtime json_ptr array edges"_test = [] {
      std::string buffer = R"({"arr":[100,200,300,400,500]})";

      // First element
      auto v1 = glz::get_view_json("/arr/0", buffer);
      expect(v1.has_value());
      expect(glz::sv{v1->data(), v1->size()} == "100");

      // Last element
      auto v2 = glz::get_view_json("/arr/4", buffer);
      expect(v2.has_value());
      expect(glz::sv{v2->data(), v2->size()} == "500");

      // Write to first
      auto ec1 = glz::write_at("/arr/0", "1", buffer);
      expect(not ec1);

      // Write to last
      auto ec2 = glz::write_at("/arr/4", "5", buffer);
      expect(not ec2);

      expect(buffer == R"({"arr":[1,200,300,400,5]})");
   };

   // Nested arrays
   "runtime json_ptr nested arrays"_test = [] {
      std::string buffer = R"([[1,2],[3,4],[5,6]])";

      auto v1 = glz::get_view_json("/0/0", buffer);
      expect(v1.has_value());
      expect(glz::sv{v1->data(), v1->size()} == "1");

      auto v2 = glz::get_view_json("/1/1", buffer);
      expect(v2.has_value());
      expect(glz::sv{v2->data(), v2->size()} == "4");

      auto v3 = glz::get_view_json("/2", buffer);
      expect(v3.has_value());
      expect(glz::sv{v3->data(), v3->size()} == "[5,6]");

      auto ec = glz::write_at("/1/0", "33", buffer);
      expect(not ec);
      expect(buffer == R"([[1,2],[33,4],[5,6]])");
   };

   // Root array
   "runtime json_ptr root array"_test = [] {
      std::string buffer = R"([10,20,30])";

      auto v1 = glz::get_view_json("/0", buffer);
      expect(v1.has_value());
      expect(glz::sv{v1->data(), v1->size()} == "10");

      auto v2 = glz::get_view_json("/2", buffer);
      expect(v2.has_value());
      expect(glz::sv{v2->data(), v2->size()} == "30");

      auto ec = glz::write_at("/1", "25", buffer);
      expect(not ec);
      expect(buffer == R"([10,25,30])");
   };

   // Size changes during write
   "runtime write_at size changes"_test = [] {
      // Small to large
      std::string buffer1 = R"({"v":1})";
      auto ec1 = glz::write_at("/v", "123456789", buffer1);
      expect(not ec1);
      expect(buffer1 == R"({"v":123456789})");

      // Large to small
      std::string buffer2 = R"({"v":123456789})";
      auto ec2 = glz::write_at("/v", "1", buffer2);
      expect(not ec2);
      expect(buffer2 == R"({"v":1})");

      // String to much longer string
      std::string buffer3 = R"({"v":"x"})";
      auto ec3 = glz::write_at("/v", R"("this is a much longer string value")", buffer3);
      expect(not ec3);
      expect(buffer3 == R"({"v":"this is a much longer string value"})");

      // Object to primitive
      std::string buffer4 = R"({"v":{"a":1,"b":2,"c":3}})";
      auto ec4 = glz::write_at("/v", "null", buffer4);
      expect(not ec4);
      expect(buffer4 == R"({"v":null})");

      // Primitive to object
      std::string buffer5 = R"({"v":1})";
      auto ec5 = glz::write_at("/v", R"({"x":1,"y":2})", buffer5);
      expect(not ec5);
      expect(buffer5 == R"({"v":{"x":1,"y":2}})");
   };

   // Multiple writes to same buffer
   "runtime write_at multiple writes"_test = [] {
      std::string buffer = R"({"a":1,"b":2,"c":3})";

      auto ec1 = glz::write_at("/a", "10", buffer);
      expect(not ec1);

      auto ec2 = glz::write_at("/b", "20", buffer);
      expect(not ec2);

      auto ec3 = glz::write_at("/c", "30", buffer);
      expect(not ec3);

      expect(buffer == R"({"a":10,"b":20,"c":30})");

      // Write again
      auto ec4 = glz::write_at("/b", "200", buffer);
      expect(not ec4);
      expect(buffer == R"({"a":10,"b":200,"c":30})");
   };

   // Unicode in keys and values
   "runtime json_ptr unicode"_test = [] {
      std::string buffer = R"({"日本語":"Japanese","emoji":"😀","mixed":"hello世界"})";

      auto v1 = glz::get_view_json("/emoji", buffer);
      expect(v1.has_value());
      expect(glz::sv{v1->data(), v1->size()} == R"("😀")");

      auto v2 = glz::get_view_json("/mixed", buffer);
      expect(v2.has_value());
      expect(glz::sv{v2->data(), v2->size()} == R"("hello世界")");

      auto ec = glz::write_at("/emoji", R"("🎉")", buffer);
      expect(not ec);
      auto v3 = glz::get_view_json("/emoji", buffer);
      expect(glz::sv{v3->data(), v3->size()} == R"("🎉")");
   };

   // Comparison with compile-time version
   "runtime vs compile-time json_ptr"_test = [] {
      std::string buffer1 = R"({"a":{"b":{"c":42}}})";
      std::string buffer2 = buffer1;

      // Compile-time
      auto ct_view = glz::get_view_json<"/a/b/c">(buffer1);
      expect(ct_view.has_value());

      // Runtime
      auto rt_view = glz::get_view_json("/a/b/c", buffer2);
      expect(rt_view.has_value());

      // Should get same result
      expect(glz::sv{ct_view->data(), ct_view->size()} == glz::sv{rt_view->data(), rt_view->size()});

      // Write with compile-time
      auto ct_ec = glz::write_at<"/a/b/c">("100", buffer1);
      expect(not ct_ec);

      // Write with runtime
      auto rt_ec = glz::write_at("/a/b/c", "100", buffer2);
      expect(not rt_ec);

      // Should produce same result
      expect(buffer1 == buffer2);
   };

   // Keys at different positions in object
   "runtime json_ptr key positions"_test = [] {
      std::string buffer = R"({"first":1,"middle":2,"last":3})";

      // First key
      auto v1 = glz::get_view_json("/first", buffer);
      expect(v1.has_value());
      expect(glz::sv{v1->data(), v1->size()} == "1");

      // Middle key
      auto v2 = glz::get_view_json("/middle", buffer);
      expect(v2.has_value());
      expect(glz::sv{v2->data(), v2->size()} == "2");

      // Last key
      auto v3 = glz::get_view_json("/last", buffer);
      expect(v3.has_value());
      expect(glz::sv{v3->data(), v3->size()} == "3");

      // Write to each position
      (void)glz::write_at("/first", "10", buffer);
      (void)glz::write_at("/middle", "20", buffer);
      (void)glz::write_at("/last", "30", buffer);
      expect(buffer == R"({"first":10,"middle":20,"last":30})");
   };

   // Large array indices
   "runtime json_ptr large array index"_test = [] {
      // Create array with many elements
      std::string buffer = R"({"arr":[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19]})";

      auto v1 = glz::get_view_json("/arr/19", buffer);
      expect(v1.has_value());
      expect(glz::sv{v1->data(), v1->size()} == "19");

      auto v2 = glz::get_view_json("/arr/10", buffer);
      expect(v2.has_value());
      expect(glz::sv{v2->data(), v2->size()} == "10");

      auto ec = glz::write_at("/arr/15", "1500", buffer);
      expect(not ec);
      auto v3 = glz::get_view_json("/arr/15", buffer);
      expect(glz::sv{v3->data(), v3->size()} == "1500");
   };

   // String values with special characters
   "runtime json_ptr string special chars"_test = [] {
      std::string buffer = R"({"escaped":"hello\nworld","quotes":"say \"hi\"","backslash":"path\\to\\file"})";

      auto v1 = glz::get_view_json("/escaped", buffer);
      expect(v1.has_value());
      expect(glz::sv{v1->data(), v1->size()} == R"("hello\nworld")");

      auto v2 = glz::get_view_json("/quotes", buffer);
      expect(v2.has_value());
      expect(glz::sv{v2->data(), v2->size()} == R"("say \"hi\"")");

      auto v3 = glz::get_view_json("/backslash", buffer);
      expect(v3.has_value());
      expect(glz::sv{v3->data(), v3->size()} == R"("path\\to\\file")");
   };

   // Single element containers
   "runtime json_ptr single element"_test = [] {
      std::string buffer1 = R"({"only":42})";
      auto v1 = glz::get_view_json("/only", buffer1);
      expect(v1.has_value());
      expect(glz::sv{v1->data(), v1->size()} == "42");

      std::string buffer2 = R"([99])";
      auto v2 = glz::get_view_json("/0", buffer2);
      expect(v2.has_value());
      expect(glz::sv{v2->data(), v2->size()} == "99");

      auto ec1 = glz::write_at("/only", "0", buffer1);
      expect(not ec1);
      expect(buffer1 == R"({"only":0})");

      auto ec2 = glz::write_at("/0", "0", buffer2);
      expect(not ec2);
      expect(buffer2 == R"([0])");
   };

   // Complex real-world-like JSON
   "runtime json_ptr complex json"_test = [] {
      std::string buffer = R"({
         "apiVersion": "v1",
         "kind": "Pod",
         "metadata": {
            "name": "test-pod",
            "labels": {
               "app": "myapp",
               "version": "1.0"
            }
         },
         "spec": {
            "containers": [
               {
                  "name": "main",
                  "image": "nginx:latest",
                  "ports": [{"containerPort": 80}]
               }
            ]
         }
      })";

      // Read various paths
      auto v1 = glz::get_view_json("/apiVersion", buffer);
      expect(v1.has_value());
      expect(glz::sv{v1->data(), v1->size()} == R"("v1")");

      auto v2 = glz::get_view_json("/metadata/labels/app", buffer);
      expect(v2.has_value());
      expect(glz::sv{v2->data(), v2->size()} == R"("myapp")");

      auto v3 = glz::get_view_json("/spec/containers/0/image", buffer);
      expect(v3.has_value());
      expect(glz::sv{v3->data(), v3->size()} == R"("nginx:latest")");

      auto v4 = glz::get_view_json("/spec/containers/0/ports/0/containerPort", buffer);
      expect(v4.has_value());
      expect(glz::sv{v4->data(), v4->size()} == "80");

      // Update version
      auto ec = glz::write_at("/metadata/labels/version", R"("2.0")", buffer);
      expect(not ec);

      auto v5 = glz::get_view_json("/metadata/labels/version", buffer);
      expect(glz::sv{v5->data(), v5->size()} == R"("2.0")");
   };
};

suite no_except_tests = [] {
   "no except"_test = [] {
      my_struct s{};
      std::string b = R"({"i":5,,})";
      auto ec = glz::read_json(s, b);
      expect(ec != glz::error_code::none) << static_cast<uint32_t>(ec);
   };
};

struct opts_validate_trailing_whitespace : glz::opts
{
   bool validate_trailing_whitespace = false;
};

suite validation_tests = [] {
   "validate_json"_test = [] {
      glz::generic json{};

      // Tests are taken from the https://www.json.org/JSON_checker/ test suite

      std::string fail10 = R"({"Extra value after close": true} "misplaced quoted value")";
      auto ec_fail10 = glz::read<opts_validate_trailing_whitespace{true}>(json, fail10);
      expect(ec_fail10 != glz::error_code::none);
      expect(glz::validate_json(fail10) != glz::error_code::none);

      std::string fail11 = R"({"Illegal expression": 1 + 2})";
      auto ec_fail11 = glz::read_json(json, fail11);
      expect(ec_fail11 != glz::error_code::none);
      expect(glz::validate_json(fail11) != glz::error_code::none);

      std::string fail12 = R"({"Illegal invocation": alert()})";
      auto ec_fail12 = glz::read_json(json, fail12);
      expect(ec_fail12 != glz::error_code::none);
      expect(glz::validate_json(fail12) != glz::error_code::none);

      std::string fail13 = R"({"Numbers cannot have leading zeroes": 013})";
      auto ec_fail13 = glz::read_json(json, fail13);
      expect(ec_fail13 != glz::error_code::none);
      expect(glz::validate_json(fail13) != glz::error_code::none);

      std::string fail14 = R"({"Numbers cannot be hex": 0x14})";
      auto ec_fail14 = glz::read_json(json, fail14);
      expect(ec_fail14 != glz::error_code::none);
      expect(glz::validate_json(fail14) != glz::error_code::none);

      std::string fail15 = R"(["Illegal backslash escape: \x15"])";
      auto ec_fail15 = glz::read_json(json, fail15);
      expect(ec_fail15 != glz::error_code::none);
      expect(glz::validate_json(fail15) != glz::error_code::none);

      std::string fail16 = R"([\naked])";
      auto ec_fail16 = glz::read_json(json, fail16);
      expect(ec_fail16 != glz::error_code::none);
      expect(glz::validate_json(fail16) != glz::error_code::none);

      std::string fail17 = R"(["Illegal backslash escape: \017"])";
      auto ec_fail17 = glz::read_json(json, fail17);
      expect(ec_fail17 != glz::error_code::none);
      expect(glz::validate_json(fail17) != glz::error_code::none);

      std::string fail19 = R"({"Missing colon" null})";
      auto ec_fail19 = glz::read_json(json, fail19);
      expect(ec_fail19 != glz::error_code::none);
      expect(glz::validate_json(fail19) != glz::error_code::none);

      std::string fail2 = R"(["Unclosed array")";
      auto ec_fail2 = glz::read_json(json, fail2);
      expect(ec_fail2 != glz::error_code::none);
      expect(glz::validate_json(fail2) != glz::error_code::none);

      std::string fail20 = R"({"Double colon":: null})";
      auto ec_fail20 = glz::read_json(json, fail20);
      expect(ec_fail20 != glz::error_code::none);
      expect(glz::validate_json(fail20) != glz::error_code::none);

      std::string fail21 = R"({"Comma instead of colon", null})";
      auto ec_fail21 = glz::read_json(json, fail21);
      expect(ec_fail21 != glz::error_code::none);
      expect(glz::validate_json(fail21) != glz::error_code::none);

      std::string fail22 = R"(["Colon instead of comma": false])";
      auto ec_fail22 = glz::read_json(json, fail22);
      expect(ec_fail22 != glz::error_code::none);
      expect(glz::validate_json(fail22) != glz::error_code::none);

      std::string fail23 = R"(["Bad value", truth])";
      auto ec_fail23 = glz::read_json(json, fail23);
      expect(ec_fail23 != glz::error_code::none);
      expect(glz::validate_json(fail23) != glz::error_code::none);

      std::string fail24 = R"(['single quote'])";
      auto ec_fail24 = glz::read_json(json, fail24);
      expect(ec_fail24 != glz::error_code::none);
      expect(glz::validate_json(fail24) != glz::error_code::none);

      std::string fail25 = R"(["	tab	character	in	string	"])";
      auto ec_fail25 = glz::read_json(json, fail25);
      expect(ec_fail25 != glz::error_code::none);
      expect(glz::validate_json(fail25) != glz::error_code::none);

      std::string fail26 = R"(["tab\   character\   in\  string\  "])";
      auto ec_fail26 = glz::read_json(json, fail26);
      expect(ec_fail26 != glz::error_code::none);
      expect(glz::validate_json(fail26) != glz::error_code::none);

      std::string fail27 = R"(["line
break"])";
      auto ec_fail27 = glz::read_json(json, fail27);
      expect(ec_fail27 != glz::error_code::none);
      expect(glz::validate_json(fail27) != glz::error_code::none);

      std::string fail28 = R"(["line\
break"])";
      auto ec_fail28 = glz::read_json(json, fail28);
      expect(ec_fail28 != glz::error_code::none);
      expect(glz::validate_json(fail28) != glz::error_code::none);

      std::string fail29 = R"([0e])";
      auto ec_fail29 = glz::read_json(json, fail29);
      expect(ec_fail29 != glz::error_code::none);
      expect(glz::validate_json(fail29) != glz::error_code::none);

      std::string fail3 = R"({unquoted_key: "keys must be quoted"})";
      auto ec_fail3 = glz::read_json(json, fail3);
      expect(ec_fail3 != glz::error_code::none);
      expect(glz::validate_json(fail3) != glz::error_code::none);

      std::string fail30 = R"([0e+])";
      auto ec_fail30 = glz::read_json(json, fail30);
      expect(ec_fail30 != glz::error_code::none);
      expect(glz::validate_json(fail30) != glz::error_code::none);

      std::string fail31 = R"([0e+-1])";
      auto ec_fail31 = glz::read_json(json, fail31);
      expect(ec_fail31 != glz::error_code::none);
      expect(glz::validate_json(fail31) != glz::error_code::none);

      std::string fail32 = R"({"Comma instead if closing brace": true,)";
      auto ec_fail32 = glz::read_json(json, fail32);
      expect(ec_fail32 != glz::error_code::none);
      expect(glz::validate_json(fail32) != glz::error_code::none);

      std::string fail33 = R"(["mismatch"})";
      auto ec_fail33 = glz::read_json(json, fail33);
      expect(ec_fail33 != glz::error_code::none);
      expect(glz::validate_json(fail33) != glz::error_code::none);

      std::string fail4 = R"(["extra comma",])";
      auto ec_fail4 = glz::read_json(json, fail4);
      expect(ec_fail4 != glz::error_code::none);
      expect(glz::validate_json(fail4) != glz::error_code::none);

      std::string fail5 = R"(["double extra comma",,])";
      auto ec_fail5 = glz::read_json(json, fail5);
      expect(ec_fail5 != glz::error_code::none);
      expect(glz::validate_json(fail5) != glz::error_code::none);

      std::string fail6 = R"([   , "<-- missing value"])";
      auto ec_fail6 = glz::read_json(json, fail6);
      expect(ec_fail6 != glz::error_code::none);
      expect(glz::validate_json(fail6) != glz::error_code::none);

      std::string fail7 = R"(["Comma after the close"],)";
      auto ec_fail7 = glz::read<opts_validate_trailing_whitespace{true}>(json, fail7);
      expect(ec_fail7 != glz::error_code::none);
      expect(glz::validate_json(fail7) != glz::error_code::none);

      std::string fail8 = R"(["Extra close"]])";
      auto ec_fail8 = glz::read<opts_validate_trailing_whitespace{true}>(json, fail8);
      expect(ec_fail8 != glz::error_code::none);
      expect(glz::validate_json(fail8) != glz::error_code::none);

      std::string fail9 = R"({"Extra comma": true,})";
      auto ec_fail9 = glz::read_json(json, fail9);
      expect(ec_fail9 != glz::error_code::none);
      expect(glz::validate_json(fail9) != glz::error_code::none);

      std::string pass1 = R"([
    "JSON Test Pattern pass1",
    {"object with 1 member":["array with 1 element"]},
    {},
    [],
    -42,
    true,
    false,
    null,
    {
        "integer": 1234567890,
        "real": -9876.543210,
        "e": 0.123456789e-12,
        "E": 1.234567890E+34,
        "":  23456789012E66,
        "zero": 0,
        "one": 1,
        "space": " ",
        "quote": "\"",
        "backslash": "\\",
        "controls": "\b\f\n\r\t",
        "slash": "/ & \/",
        "alpha": "abcdefghijklmnopqrstuvwyz",
        "ALPHA": "ABCDEFGHIJKLMNOPQRSTUVWYZ",
        "digit": "0123456789",
        "0123456789": "digit",
        "special": "`1~!@#$%^&*()_+-={':[,]}|;.</>?",
        "hex": "\u0123\u4567\u89AB\uCDEF\uabcd\uef4A",
        "true": true,
        "false": false,
        "null": null,
        "array":[  ],
        "object":{  },
        "address": "50 St. James Street",
        "url": "http://www.JSON.org/",
        "comment": "// /* <!-- --",
        "# -- --> */": " ",
        " s p a c e d " :[1,2 , 3

,

4 , 5        ,          6           ,7        ],"compact":[1,2,3,4,5,6,7],
        "jsontext": "{\"object with 1 member\":[\"array with 1 element\"]}",
        "quotes": "&#34; \u0022 %22 0x22 034 &#x22;",
        "\/\\\"\uCAFE\uBABE\uAB98\uFCDE\ubcda\uef4A\b\f\n\r\t`1~!@#$%^&*()_+-=[]{}|;:',./<>?"
: "A key can be any string"
    },
    0.5 ,98.6
,
99.44
,

1066,
1e1,
0.1e1,
1e-1,
1e00,2e+00,2e-00
,"rosebud"])";
      auto ec_pass1 = glz::read_json(json, pass1);
      expect(ec_pass1 == glz::error_code::none) << glz::format_error(ec_pass1, pass1);
      expect(!glz::validate_json(pass1));

      std::string pass2 = R"([[[[[[[[[[[[[[[[[[["Not too deep"]]]]]]]]]]]]]]]]]]])";
      auto ec_pass2 = glz::read_json(json, pass2);
      expect(ec_pass2 == glz::error_code::none);
      expect(glz::validate_json(pass2) == glz::error_code::none);

      std::string pass3 = R"({
    "JSON Test Pattern pass3": {
        "The outermost value": "must be an object or array.",
        "In this test": "It is an object."
    }
}
)";
      auto ec_pass3 = glz::read_json(json, pass3);
      expect(!ec_pass3);
      expect(!glz::validate_json(pass3));
   };
};

suite utf8_validate = [] {
   "utf8_validate"_test = [] {
      // In ANSI (GBK) encoding
      {
         auto e = glz::validate_json(R"({"key":"value中文"})");
         expect(!e);
      }

      // In UTF-8
      {
         auto e = glz::validate_json((const char*)u8R"({"key":"value中文"})");
         expect(!e);
      }
   };
};

struct StructE
{
   std::string e;
};

struct Sample
{
   int a;
   StructE d;
};

suite invalid_keys = [] {
   "invalid_keys"_test = [] {
      std::string test_str = R"({"a":1,"bbbbbb":"0","c":"Hello World","d":{"e":"123"} })";
      auto s = Sample{};

      expect(glz::read<glz::opts{.error_on_unknown_keys = true}>(s, test_str) != glz::error_code::none);
      expect(glz::read<glz::opts{.error_on_unknown_keys = false}>(s, test_str) == glz::error_code::none);
   };
};

struct my_struct2
{
   std::string string1;
   std::string string2;
   struct glaze
   {
      using T = my_struct2;
      static constexpr auto value = glz::object("jsonrpc", &T::string1, "method", &T::string2);
   };
};

suite invalid_array_as_object = [] {
   "invalid_array_as_object"_test = [] {
      {
         std::string raw_json = R"([1])";
         my_struct2 request_object;
         expect(glz::read_json<my_struct2>(request_object, raw_json) != glz::error_code::none);
      }
      {
         const std::string raw_json = R"(
          [1]
        )";
         my_struct2 request_object;
         expect(glz::read_json<my_struct2>(request_object, raw_json) != glz::error_code::none);
      }
   };
};

struct OKX_OrderBook_Data
{
   std::string alias;
   std::string baseCcy;
   std::string category;
   std::string ctMult;
   std::string ctType;
   std::string ctVal;
   std::string ctValCcy;
   std::string expTime;
   std::string instFamily;
   std::string instId;
   std::string instType;
   std::string lever;
   std::string listTime;
   std::string lotSz;
   std::string maxIcebergSz;
   std::string maxLmtSz;
   std::string maxMktSz;
   std::string maxStopSz;
   std::string maxTriggerSz;
   std::string maxTwapSz;
   std::string minSz;

   std::string optType;
   std::string quoteCcy;
   std::string settleCcy;
   std::string state;
   std::string stk;
   std::string tickSz;
   std::string uly;
};

struct OKX_OrderBook
{
   std::string code;
   std::vector<OKX_OrderBook_Data> data;
   std::string msg;
};

template <>
struct glz::meta<OKX_OrderBook>
{
   using T = OKX_OrderBook;
   static constexpr auto value = object("code", &T::code, "data", &T::data, "msg", &T::msg);
};

suite long_object = [] {
   "long_object"_test = [] {
      std::string_view order_book_str = R"(
    {"code":"0","data":[{"alias":"","baseCcy":"BTC","category":"1","ctMult":"","ctType":"","ctVal":"",
    "ctValCcy":"","expTime":"","instFamily":"","instId":"BTC-USDT",
    "instType":"SPOT","lever":"10","listTime":"1548133413000","lotSz":"0.00000001","maxIcebergSz":"9999999999",
    "maxLmtSz":"9999999999","maxMktSz":"1000000","maxStopSz":"1000000","maxTriggerSz":"9999999999","maxTwapSz":"9999999999",
    "minSz":"0.00001","optType":"","quoteCcy":"USDT","settleCcy":"","state":"live","stk":"","tickSz":"0.1","uly":""}],
    "msg":""}
)";

      OKX_OrderBook order_book{};
      auto ec = glz::read<glz::opts{.error_on_unknown_keys = false}>(order_book, order_book_str);
      expect(ec == glz::error_code::none);

      std::string buffer{};
      expect(not glz::write_json(order_book, buffer));
      expect(order_book.data[0].instType == "SPOT");
   };
};

struct A
{
   double x;
   std::vector<uint32_t> y;
   std::vector<std::vector<uint32_t>> z;
};

template <>
struct glz::meta<A>
{
   static constexpr auto value =
      object("x", glz::quoted_num<&A::x>, "y", glz::quoted_num<&A::y>, "z", glz::quoted_num<&A::z>);
};

suite lamda_wrapper = [] {
   "lamda_wrapper"_test = [] {
      A a{3.14, {1, 2, 3}, {{1, 2, 3}}};
      std::string buffer{};
      expect(not glz::write_json(a, buffer));
      expect(buffer == R"({"x":"3.14","y":["1","2","3"],"z":[["1","2","3"]]})");

      buffer = R"({"x":"999.2","y":["4","5","6"],"z":[["4","5"]]})";
      expect(glz::read_json(a, buffer) == glz::error_code::none);
      expect(a.x == 999.2);
      expect(a.y == std::vector<uint32_t>{4, 5, 6});
      expect(a.z == std::vector<std::vector<uint32_t>>{{4, 5}});
   };
   "lamda_wrapper_error_on_missing_keys"_test = [] {
      A a{3.14, {1, 2, 3}, {{1, 2, 3}}};
      std::string buffer{};
      expect(not glz::write_json(a, buffer));
      expect(buffer == R"({"x":"3.14","y":["1","2","3"],"z":[["1","2","3"]]})");

      buffer = R"({"x":"999.2","y":["4","5","6"],"z":[["4","5"]]})";
      auto ec = glz::read<glz::opts{.error_on_missing_keys = true}>(a, buffer);
      expect(ec == glz::error_code::none) << glz::format_error(ec, buffer);
      expect(a.x == 999.2);
      expect(a.y == std::vector<uint32_t>{4, 5, 6});
      expect(a.z == std::vector<std::vector<uint32_t>>{{4, 5}});
   };
};

struct map_quoted_num
{
   std::map<uint32_t, uint64_t> x;
};

template <>
struct glz::meta<map_quoted_num>
{
   static constexpr auto value = object("x", glz::quoted_num<&map_quoted_num::x>);
};

suite quote_map = [] {
   "map_quoted_num"_test = [] {
      map_quoted_num a{{{1, 2}}};
      std::string buffer{};
      expect(not glz::write_json(a, buffer));
      expect(buffer == R"({"x":{"1":"2"}})");

      a = {};
      buffer = R"({"x":{"3":"4"}})";
      expect(glz::read_json(a, buffer) == glz::error_code::none);
      expect(a.x == std::map<uint32_t, uint64_t>{{3, 4}});
   };
};

struct nullable_quoted_num_t
{
   std::optional<int> i{};

   struct glaze
   {
      using T = nullable_quoted_num_t;
      static constexpr auto value = glz::object("i", glz::quoted_num<&T::i>);
   };
};

suite nullable_quoted_num = [] {
   "nullable_quoted_num"_test = [] {
      std::string_view json = R"({"i":"42"})";
      nullable_quoted_num_t obj{};
      expect(!glz::read_json(obj, json));
      expect(obj.i.value() == 42);

      json = R"({"i":null})";
      expect(!glz::read_json(obj, json));
      expect(!obj.i.has_value());

      json = R"({"i":""})";
      expect(glz::read_json(obj, json) == glz::error_code::parse_number_failure);
   };

   "nullable_quoted_num error_on_missing_keys"_test = [] {
      std::string_view json = R"({})";
      nullable_quoted_num_t obj{};
      expect(!glz::read<glz::opts{.error_on_missing_keys = true}>(obj, json));
      expect(!obj.i.has_value());
   };

   "nullable_quoted_num null value"_test = [] {
      nullable_quoted_num_t obj{};
      expect(glz::write_json(obj) == R"({})");
   };
};

struct bool_map
{
   std::map<bool, std::string> x;
};

template <>
struct glz::meta<bool_map>
{
   static constexpr auto value = object("x", &bool_map::x);
};

suite map_with_bool_key = [] {
   "bool_map"_test = [] {
      bool_map a{{{true, "true"}}};
      std::string buffer{};
      expect(not glz::write_json(a, buffer));
      expect(buffer == R"({"x":{"true":"true"}})");

      a = {};
      buffer = R"({"x":{"false":"false"}})";
      expect(glz::read_json(a, buffer) == glz::error_code::none);
      expect(a.x == std::map<bool, std::string>{{false, "false"}});
   };
};

struct array_map
{
   std::map<std::array<int, 3>, std::string> x;
};

template <>
struct glz::meta<array_map>
{
   static constexpr auto value = object("x", &array_map::x);
};

struct custom_key_map
{
   struct key_type
   {
      int field1{};
      std::string field2{};

      [[nodiscard]] std::strong_ordering operator<=>(const key_type&) const noexcept = default;

      struct glaze
      {
         static constexpr auto value = glz::object("field1", &key_type::field1, "field2", &key_type::field2);
      };
   };

   std::map<key_type, std::string> x;
};

template <>
struct glz::meta<custom_key_map>
{
   static constexpr auto value = object("x", &custom_key_map::x);
};

template <typename Map>
struct Arbitrary_key_test_case
{
   std::string_view name{};
   Map input{};
   std::string_view serialized{};
};

suite arbitrary_key_maps = [] {
   using namespace ut;
   "arbitrary_key_maps"_test = [] {
      auto tester = [](const auto& test_case) {
         const auto& [name, input, serialized] = test_case;
         std::string buffer{};
         expect(not glz::write_json(input, buffer));
         expect(buffer == serialized);

         std::decay_t<decltype(input)> parsed{};
         expect(glz::read_json(parsed, serialized) == glz::error_code::none);
         expect(parsed.x == input.x);
      };

      std::tuple tests{
         Arbitrary_key_test_case<array_map>{.name = "array_map",
                                            .input = {.x = {{{1, 2, 3}, "hello"}, {{4, 5, 6}, "goodbye"}}},
                                            .serialized = R"({"x":{"[1,2,3]":"hello","[4,5,6]":"goodbye"}})"},
         Arbitrary_key_test_case<custom_key_map>{
            .name = "custom_key_map",
            .input = {.x = {{{-1, "k.2"}, "value"}}},
            .serialized = R"({"x":{"{\"field1\":-1,\"field2\":\"k.2\"}":"value"}})",
         }};

      glz::for_each_apply(tester, tests);
   };
};

// Test for issue #1477: Double quoted keys for custom struct json write
// When a custom type with custom serialization is used as a map key,
// the mimics<T, std::string> concept prevents double-quoting
struct mimics_string_key
{
   std::string value{};

   [[nodiscard]] std::strong_ordering operator<=>(const mimics_string_key&) const noexcept = default;
};

template <>
struct glz::meta<mimics_string_key>
{
   using mimic = std::string;
   static constexpr auto value = &mimics_string_key::value;
};

// Struct for testing mimics in nested context
struct mimics_string_nested_struct
{
   std::map<mimics_string_key, bool> data;

   bool operator==(const mimics_string_nested_struct&) const = default;
};

suite mimics_string_key_tests = [] {
   "mimics<T, std::string> key write"_test = [] {
      std::map<mimics_string_key, int> m{{{"hello"}, 42}, {{"world"}, 99}};

      std::string buffer{};
      expect(not glz::write_json(m, buffer));
      // With using mimic = std::string, the key should be "hello" not "\"hello\""
      expect(buffer == R"({"hello":42,"world":99})") << buffer;
   };

   "mimics<T, std::string> key read"_test = [] {
      std::map<mimics_string_key, int> m{};
      std::string json = R"({"hello":42,"world":99})";

      expect(not glz::read_json(m, json));
      expect(m.size() == 2);
      expect(m[{"hello"}] == 42);
      expect(m[{"world"}] == 99);
   };

   "mimics<T, std::string> key roundtrip"_test = [] {
      std::map<mimics_string_key, std::string> original{{{"key1"}, "value1"}, {{"key2"}, "value2"}};

      std::string buffer{};
      expect(not glz::write_json(original, buffer));

      std::map<mimics_string_key, std::string> parsed{};
      expect(not glz::read_json(parsed, buffer));

      expect(parsed.size() == original.size());
      for (const auto& [key, val] : original) {
         expect(parsed.contains(key));
         expect(parsed[key] == val);
      }
   };

   "mimics<T, std::string> key in struct"_test = [] {
      mimics_string_nested_struct obj{.data = {{{"enabled"}, true}, {{"disabled"}, false}}};

      std::string buffer{};
      expect(not glz::write_json(obj, buffer));
      expect(buffer == R"({"data":{"disabled":false,"enabled":true}})") << buffer;

      mimics_string_nested_struct parsed{};
      expect(not glz::read_json(parsed, buffer));
      expect(parsed == obj);
   };

   "mimic concepts"_test = [] {
      // Test that the concepts work correctly
      static_assert(glz::has_mimic<mimics_string_key>);
      static_assert(glz::mimics<mimics_string_key, std::string>);
      static_assert(glz::mimics_str_t<mimics_string_key>);
      expect(true);
   };

   // Test for issue #2285: mimic = std::string doesn't work in std::vector<std::pair<...>>
   "mimics<T, std::string> in vector<pair> write"_test = [] {
      std::vector<std::pair<mimics_string_key, mimics_string_key>> v{{{"key1"}, {"value1"}}, {{"key2"}, {"value2"}}};

      std::string buffer{};
      expect(not glz::write_json(v, buffer));
      expect(buffer == R"({"key1":"value1","key2":"value2"})") << buffer;
   };

   "mimics<T, std::string> in vector<pair> read"_test = [] {
      std::vector<std::pair<mimics_string_key, mimics_string_key>> v;
      std::string json = R"({"key1":"value1","key2":"value2"})";

      expect(not glz::read_json(v, json));
      expect(v.size() == 2);
      expect(v[0].first.value == "key1");
      expect(v[0].second.value == "value1");
      expect(v[1].first.value == "key2");
      expect(v[1].second.value == "value2");
   };

   "mimics<T, std::string> in vector<pair> roundtrip"_test = [] {
      std::vector<std::pair<mimics_string_key, mimics_string_key>> original{{{"key1"}, {"value1"}},
                                                                            {{"key2"}, {"value2"}}};

      std::string buffer{};
      expect(not glz::write_json(original, buffer));

      std::vector<std::pair<mimics_string_key, mimics_string_key>> parsed;
      expect(not glz::read_json(parsed, buffer));

      expect(parsed.size() == original.size());
      for (size_t i = 0; i < original.size(); ++i) {
         expect(parsed[i].first.value == original[i].first.value);
         expect(parsed[i].second.value == original[i].second.value);
      }
   };
};

suite char_array = [] {
   "char array write"_test = [] {
      char arr[12] = "Hello World";

      std::string s{};
      expect(not glz::write_json(arr, s));
      expect(s == R"("Hello World")");

      char arr2[12] = "Hello\0World";

      expect(not glz::write_json(arr2, s));
      expect(s == R"("Hello")");
   };

   "char array read"_test = [] {
      char arr[12];
      std::string s = R"("Hello World")";
      expect(glz::read_json(arr, s) == glz::error_code::none);
      expect(std::string(arr) == "Hello World");

      s = R"("Hello")";
      expect(glz::read_json(arr, s) == glz::error_code::none);
      expect(std::string(arr) == "Hello");

      s = R"("Text that is too long")";
      expect(glz::read_json(arr, s) != glz::error_code::none);

      s = R"("Hello WorldX")";
      expect(glz::read_json(arr, s) != glz::error_code::none);
   };
};

struct nullable_keys
{
   double req{};
   std::optional<double> opt{};
   double req2{};
   std::optional<double> opt2{};
};

template <>
struct glz::meta<nullable_keys>
{
   using T = nullable_keys;
   static constexpr auto value = object("req", &T::req, "opt", &T::opt, "req2", &T::req2, "opt2", &T::opt2);
};

suite required_keys = [] {
   "required_keys"_test = [] {
      std::string buffer{};
      my_struct obj{};

      buffer = R"({"i":287,"d":3.14,"hello":"Hello World","arr":[1,2,3]})";
      expect(glz::read_json(obj, buffer) == glz::error_code::none);
      expect(glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer) == glz::error_code::none);
      buffer = R"({"d":3.14,"arr":[1,2,3],"hello":"Hello World","i":287})";
      expect(glz::read_json(obj, buffer) == glz::error_code::none);
      expect(glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer) == glz::error_code::none);
      buffer = R"({"d":3.14,"hello":"Hello World","arr":[1,2,3]})";
      expect(glz::read_json(obj, buffer) == glz::error_code::none);
      expect(glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer) != glz::error_code::none);
      buffer = R"({"i":287,"hello":"Hello World","arr":[1,2,3]})";
      expect(glz::read_json(obj, buffer) == glz::error_code::none);
      expect(glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer) != glz::error_code::none);
      buffer = R"({"i":287,"d":3.14,"arr":[1,2,3]})";
      expect(glz::read_json(obj, buffer) == glz::error_code::none);
      expect(glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer) != glz::error_code::none);
      buffer = R"({"i":287,"d":3.14,"hello":"Hello World"})";
      expect(glz::read_json(obj, buffer) == glz::error_code::none);
      expect(glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer) != glz::error_code::none);
   };

   "required_keys_with_nullable"_test = [] {
      std::string buffer{};
      nullable_keys obj{};

      buffer = R"({"req": 0, "opt": null, "req2": 0, "opt2": 0})";
      expect(glz::read_json(obj, buffer) == glz::error_code::none);
      expect(glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer) == glz::error_code::none);
      buffer = R"({"req": 0, "opt": null, "opt2": 0})";
      expect(glz::read_json(obj, buffer) == glz::error_code::none);
      expect(glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer) == glz::error_code::missing_key);
      buffer = R"({"opt": null, "req2": 0, "opt2": 0})";
      expect(glz::read_json(obj, buffer) == glz::error_code::none);
      expect(glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer) == glz::error_code::missing_key);
      buffer = R"({"req": 0, "req2": 0, "opt2": 0})";
      expect(glz::read_json(obj, buffer) == glz::error_code::none);
      expect(glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer) == glz::error_code::none);
      buffer = R"({"req": 0, "req2": 0})";
      expect(glz::read_json(obj, buffer) == glz::error_code::none);
      expect(glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer) == glz::error_code::none);
   };

   "required_keys_long_object"_test = [] {
      std::string_view order_book_str = R"(
         {"code":"0","data":[{"alias":"","baseCcy":"BTC","category":"1","ctMult":"","ctType":"","ctVal":"",
         "ctValCcy":"","expTime":"","instFamily":"","instId":"BTC-USDT",
         "instType":"SPOT","lever":"10","listTime":"1548133413000","lotSz":"0.00000001","maxIcebergSz":"9999999999",
         "maxLmtSz":"9999999999","maxMktSz":"1000000","maxStopSz":"1000000","maxTriggerSz":"9999999999","maxTwapSz":"9999999999",
         "minSz":"0.00001","optType":"","quoteCcy":"USDT","settleCcy":"","state":"live","stk":"","tickSz":"0.1","uly":""}],
         "msg":""}
      )";

      OKX_OrderBook order_book{};
      auto ec = glz::read<glz::opts{.error_on_unknown_keys = false, .error_on_missing_keys = true}>(order_book,
                                                                                                    order_book_str);
      expect(ec == glz::error_code::none);

      std::string_view order_book_str_missing = R"(
         {"code":"0","data":[{"alias":"","baseCcy":"BTC","ctMult":"","ctType":"","ctVal":"",
         "ctValCcy":"","expTime":"","instFamily":"","instId":"BTC-USDT",
         "instType":"SPOT","lever":"10","listTime":"1548133413000","lotSz":"0.00000001","maxIcebergSz":"9999999999",
         "maxLmtSz":"9999999999","maxMktSz":"1000000","maxStopSz":"1000000","maxTriggerSz":"9999999999","maxTwapSz":"9999999999",
         "minSz":"0.00001","optType":"","quoteCcy":"USDT","settleCcy":"","state":"live","stk":"","tickSz":"0.1","uly":""}],
         "msg":""}
      )";
      ec = glz::read<glz::opts{.error_on_unknown_keys = false, .error_on_missing_keys = true}>(order_book,
                                                                                               order_book_str_missing);
      expect(ec == glz::error_code::missing_key);
   };

   "required_keys_format_error"_test = [] {
      my_struct obj{};
      std::string buffer = R"({"i":287,"hello":"Hello World","arr":[1,2,3]})";
      auto err = glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer);
      expect(bool(err));
      auto err_msg = glz::format_error(err, buffer);
      expect(err_msg == R"(1:45: missing_key
   {"i":287,"hello":"Hello World","arr":[1,2,3]}
                                               ^ d)")
         << err_msg;

      buffer = R"({"i":287,"d":0.0,"arr":[1,2,3]})";
      err = glz::read<glz::opts{.error_on_missing_keys = true}>(obj, buffer);
      expect(bool(err));
      err_msg = glz::format_error(err, buffer);
      expect(err_msg == R"(1:31: missing_key
   {"i":287,"d":0.0,"arr":[1,2,3]}
                                 ^ hello)")
         << err_msg;

      std::vector<my_struct> vec{};
      buffer = R"([{"i":287,"d":0.0,"arr":[1,2,3]}])";
      err = glz::read<glz::opts{.error_on_missing_keys = true}>(vec, buffer);
      expect(bool(err));
      err_msg = glz::format_error(err, buffer);
      expect(err_msg ==
             R"(1:32: missing_key
   [{"i":287,"d":0.0,"arr":[1,2,3]}]
                                  ^ hello)")
         << err_msg;
   };

   "required_keys_format_error_issue1866"_test = [] {
      std::vector<Issue1866> exports;
      std::vector<Issue1866> gen;
      std::string buffer{
         R"([{"uniqueName": "/Lotus/Characters/TwinQueens","name": "Twin Queens","description": "Rulers of the Grineer with their own banner.","codexSecret": false,"parentName": "/Lotus/Characters"}])"};

      std::string buffer1{
         R"([{"uniqueName": "/Lotus/Characters/TwinQueens","name": "Twin Queens","description": "Rulers of the Grineer with their own banner.","codexSecret": false}])"};
      auto er = glz::read<glz::opts{.error_on_missing_keys = true}>(exports, buffer);
      expect(!er);

      auto er1 = glz::read<glz::opts{.error_on_missing_keys = true}>(gen, buffer1);
      expect(er1);
      expect(er1.custom_error_message == "parentName");
   };
};

struct numbers_as_strings
{
   std::string x{};
   std::string y{};
};

template <>
struct glz::meta<numbers_as_strings>
{
   using T = numbers_as_strings;
   static constexpr auto value = object("x", glz::string_as_number<&T::x>, "y", glz::string_as_number<&T::y>);
};

struct numbers_as_strings2
{
   std::string i{};
   std::string d{};
   std::string hello{};
};

template <>
struct glz::meta<numbers_as_strings2>
{
   using T = numbers_as_strings2;
   static constexpr auto value = object("i", string_as_number<&T::i>, "d", string_as_number<&T::d>, &T::hello);
};

suite numbers_as_strings_suite = [] {
   "numbers_as_strings"_test = [] {
      numbers_as_strings obj{};

      std::string input = R"({"x":555,"y":3.14})";
      expect(!glz::read_json(obj, input));
      expect(obj.x == "555");
      expect(obj.y == "3.14");

      std::string output;
      expect(not glz::write_json(obj, output));
      expect(input == output);
   };

   "numbers_as_strings2"_test = [] {
      const std::string buffer = R"({"i":287,"d":3.14,"hello":"Hello World"})";

      numbers_as_strings2 value{};
      const auto error_ctx = glz::read_json(value, buffer);
      expect(not error_ctx) << glz::format_error(error_ctx, buffer);
      expect(value.i == "287");
      expect(value.d == "3.14");
   };
};

using short_string_t = std::array<char, 64>;

void copy_to_short_string(short_string_t& out, const std::string_view value)
{
   const auto n = (std::min)(value.size(), out.size() - 1);
   std::fill(out.begin(), out.end(), '\0');
   std::memcpy(out.data(), value.data(), n);
}

struct short_string_glaze_proxy_t
{
   short_string_t* proxy{};

   explicit short_string_glaze_proxy_t(short_string_t& value) : proxy{&value} {}
};

template <>
struct glz::meta<short_string_glaze_proxy_t>
{
   static constexpr auto read = [](short_string_glaze_proxy_t& obj, const std::string_view& value) {
      copy_to_short_string(*obj.proxy, value);
   };

   static constexpr auto write = [](short_string_glaze_proxy_t& obj) -> std::string_view {
      return {obj.proxy->data()};
   };

   static constexpr auto value = glz::custom<read, write>;
};

struct object_with_short_string
{
   short_string_t value{};
};

template <>
struct glz::meta<object_with_short_string>
{
   using T = object_with_short_string;
   static constexpr auto value = glz::object("value", glz::string_as_number<&T::value>);
};

struct object_with_short_string_proxy
{
   short_string_glaze_proxy_t value;
};

template <>
struct glz::meta<object_with_short_string_proxy>
{
   using T = object_with_short_string_proxy;
   static constexpr auto value = glz::object("value", glz::string_as_number<&T::value>);
};

suite string_as_number_custom_proxy_suite = [] {
   "string_as_number_with_custom_string_view_proxy"_test = [] {
      object_with_short_string target{};
      object_with_short_string_proxy proxy{short_string_glaze_proxy_t{target.value}};

      const std::string input = R"({"value":13})";
      const auto err = glz::read_json(proxy, input);
      expect(not err) << glz::format_error(err, input);
      expect(std::string_view{target.value.data()} == "13");

      std::string output{};
      expect(not glz::write_json(proxy, output));
      expect(output == input) << output;
   };

   "string_as_number_with_char_array_storage"_test = [] {
      object_with_short_string target{};

      const std::string input = R"({"value":42})";
      const auto err = glz::read_json(target, input);
      expect(not err) << glz::format_error(err, input);
      expect(std::string_view{target.value.data()} == "42");

      std::string output{};
      expect(not glz::write_json(target, output));
      expect(output == input) << output;
   };
};

enum struct MyEnum { VALUE_1 = 200, VALUE_2 = 300, VALUE_3 = 400, UNUSED_VALUE = 500 };

suite numeric_enums_suite = [] {
   "numeric_enums"_test = [] {
      std::vector<MyEnum> v{};

      std::string input = R"([200, 300, 400])";
      expect(glz::read_json(v, input) == glz::error_code::none);
      expect(v[0] == MyEnum::VALUE_1);
      expect(v[1] == MyEnum::VALUE_2);
      expect(v[2] == MyEnum::VALUE_3);
   };
};

struct data_type
{
   std::string hello;
};

suite json_logging = [] {
   "json_logging"_test = [] {
      glz::arr vec = {1, 2, 3};
      glz::obj map = {"a", 1, "b", 2, "c", 3};
      auto obj = glz::obj{
         "pi", 3.141, "happy", true, "name", "Stephen", "map", map, "arr", glz::arr{"Hello", "World", 2}, "vec", vec};

      glz::get<0>(map.value) = "aa"; // testing lvalue reference storage

      std::string s{};
      expect(not glz::write_json(obj, s));

      expect(
         s ==
         R"({"pi":3.141,"happy":true,"name":"Stephen","map":{"aa":1,"b":2,"c":3},"arr":["Hello","World",2],"vec":[1,2,3]})")
         << s;
   };

   "json_custom_logging"_test = [] {
      std::vector vec = {1, 2, 3};
      std::map<std::string_view, int> map = {{"a", 1}, {"b", 2}, {"c", 3}};
      auto obj =
         glz::obj{"pi", 3.141, "happy", true, "name", "Stephen", "map", map, "vec", vec, "my_struct", my_struct{}};

      map["a"] = 0; // testing lvalue reference storage

      std::string s{};
      expect(not glz::write_json(obj, s));

      expect(
         s ==
         R"({"pi":3.141,"happy":true,"name":"Stephen","map":{"a":0,"b":2,"c":3},"vec":[1,2,3],"my_struct":{"i":287,"d":3.14,"hello":"Hello World","arr":[1,2,3]}})")
         << s;
   };

   "merge_obj"_test = [] {
      glz::obj obj0{"pi", 3.141};
      glz::obj obj1{"happy", true};
      auto merged = glz::merge{obj0, obj1, glz::obj{"arr", glz::arr{"Hello", "World", 2}}};
      glz::get<0>(obj0.value) = "pie"; // testing that we have an lvalue reference
      std::string s{};
      expect(not glz::write_json(merged, s));

      expect(s == R"({"pie":3.141,"happy":true,"arr":["Hello","World",2]})") << s;
   };

   "merge_custom"_test = [] {
      glz::obj obj0{"pi", 3.141};
      std::map<std::string_view, int> map = {{"a", 1}, {"b", 2}, {"c", 3}};
      auto merged = glz::merge{obj0, map, my_struct{}};
      map["a"] = 0; // testing lvalue reference storage
      std::string s{};
      expect(not glz::write_json(merged, s));

      expect(s == R"({"pi":3.141,"a":0,"b":2,"c":3,"i":287,"d":3.14,"hello":"Hello World","arr":[1,2,3]})") << s;
   };

   "merged potentiallyContainsUnknownJSON"_test = [] {
      data_type data{};
      std::vector<int> my_arr;
      std::map<std::string_view, glz::raw_json_view> potentiallyContainsUnknownJSON;

      data.hello = "goodbye";
      std::string buffer{};
      expect(not glz::write_json(glz::merge{glz::obj{"my_arr", my_arr, "data", data}, potentiallyContainsUnknownJSON},
                                 buffer));

      expect(buffer == R"({"my_arr":[],"data":{"hello":"goodbye"}})") << buffer;
   };
};
