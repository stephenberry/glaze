// Glaze Library
// For the license information refer to glaze.hpp

#include "glaze/json/jmespath.hpp"

#include <list>
#include <variant>
#include <vector>

#include "glaze/glaze.hpp"
#include "speculation_guard.hpp"
#include "ut/ut.hpp"

using namespace ut;

struct Person
{
   std::string first_name{};
   std::string last_name{};
   uint16_t age{};
};

struct Family
{
   Person father{};
   Person mother{};
   std::vector<Person> children{};
};

struct Home
{
   Family family{};
   std::string address{};
};

suite jmespath_read_tests = [] {
   Home home{.family = {.father = {"Gilbert", "Fox", 28},
                        .mother = {"Anne", "Fox", 30},
                        .children = {{"Lilly", "Fox", 7}, {"Vincent", "Fox", 3}}},
             .address = "123 Maple Street"};

   std::string buffer{};
   expect(not glz::write_json(home, buffer));

   "compile-time read_jmespath"_test = [&] {
      std::string first_name{};
      auto ec = glz::read_jmespath<"family.father.first_name">(first_name, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(first_name == "Gilbert");

      std::string mother_last_name{};
      ec = glz::read_jmespath<"family.mother.last_name">(mother_last_name, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(mother_last_name == "Fox");

      uint16_t father_age{};
      ec = glz::read_jmespath<"family.father.age">(father_age, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(father_age == 28);

      std::string address{};
      ec = glz::read_jmespath<"address">(address, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(address == "123 Maple Street");

      Person child{};
      expect(not glz::read_jmespath<"family.children[0]">(child, buffer));
      expect(child.first_name == "Lilly");
      expect(not glz::read_jmespath<"family.children[1]">(child, buffer));
      expect(child.first_name == "Vincent");

      Person non_existent_child{};
      ec = glz::read_jmespath<"family.children[3]">(non_existent_child, buffer);
      expect(ec) << "Expected error for out-of-bounds index";
   };

   "run-time read_jmespath"_test = [&] {
      std::string first_name{};
      auto ec = glz::read_jmespath("family.father.first_name", first_name, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(first_name == "Gilbert");

      std::string mother_last_name{};
      ec = glz::read_jmespath("family.mother.last_name", mother_last_name, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(mother_last_name == "Fox");

      uint16_t father_age{};
      ec = glz::read_jmespath("family.father.age", father_age, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(father_age == 28);

      std::string address{};
      ec = glz::read_jmespath("address", address, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(address == "123 Maple Street");

      Person child{};
      expect(not glz::read_jmespath("family.children[0]", child, buffer));
      expect(child.first_name == "Lilly");
      expect(not glz::read_jmespath("family.children[1]", child, buffer));
      expect(child.first_name == "Vincent");

      Person non_existent_child{};
      ec = glz::read_jmespath("family.children[3]", non_existent_child, buffer);
      expect(ec) << "Expected error for out-of-bounds index";
   };

   "pre-compiled run-time"_test = [&] {
      Person child{};
      // A runtime expression can be pre-computed and saved for more efficient lookups
      glz::jmespath_expression expression{"family.children[0]"};
      expect(not glz::read_jmespath(expression, child, buffer));
      expect(child.first_name == "Lilly");
   };

   "compile-time error_handling"_test = [&] {
      std::string middle_name{};
      auto ec = glz::read_jmespath<"family.father.middle_name">(middle_name, buffer);
      // std::cout << glz::format_error(ec, buffer) << '\n';
      expect(ec) << "Expected error for non-existent field";

      // Invalid JMESPath expression
      // Note: Compile-time JMESPath expressions are validated at compile time,
      // so invalid expressions would cause a compile-time error.
      // Therefore, runtime tests should cover invalid expressions.
   };

   "run-time error_handling"_test = [&] {
      // Access non-existent field
      std::string middle_name{};
      auto ec = glz::read_jmespath("family.father.middle_name", middle_name, buffer);
      expect(ec) << "Expected error for non-existent field";

      // Invalid JMESPath expression
      std::string invalid_query_result{};
      ec = glz::read_jmespath("family..father", invalid_query_result, buffer); // Invalid due to double dot
      expect(ec) << "Expected error for invalid JMESPath expression";
   };
};

suite jmespath_slice_tests = [] {
   "slice compile-time"_test = [] {
      std::vector<int> data{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      std::vector<int> slice{};
      expect(not glz::read_jmespath<"[0:5]">(slice, buffer));
      expect(slice.size() == 5);
      expect(slice[0] == 0);
      expect(slice[1] == 1);
      expect(slice[2] == 2);
      expect(slice[3] == 3);
      expect(slice[4] == 4);
   };

   "slice run-time"_test = [] {
      std::vector<int> data{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      std::vector<int> slice{};
      expect(not glz::read_jmespath("[0:5]", slice, buffer));
      expect(slice.size() == 5);
      expect(slice[0] == 0);
      expect(slice[1] == 1);
      expect(slice[2] == 2);
      expect(slice[3] == 3);
      expect(slice[4] == 4);
   };

   "slice does not self-move the first element"_test = [] {
      std::vector<std::string> data{"a", "b", "c", "d", "e"};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      std::vector<std::string> slice{};
      expect(not glz::read_jmespath("[::2]", slice, buffer));
      expect(slice == (std::vector<std::string>{"a", "c", "e"}));

      std::vector<std::string> zero_start{};
      expect(not glz::read_jmespath("[0::2]", zero_start, buffer));
      expect(zero_start == (std::vector<std::string>{"a", "c", "e"}));
   };

   "a step larger than the range stops at the end"_test = [] {
      std::vector<std::string> data{"a", "b"};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      std::vector<std::string> slice{};
      expect(not glz::read_jmespath("[1::2147483647]", slice, buffer));
      expect(slice == (std::vector<std::string>{"b"}));
   };

   "trailing junk in an index is rejected"_test = [] {
      std::vector<std::string> data{"a", "b"};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      for (const char* expression : {"[0abc]", "[1x]", "[1:2x]"}) {
         std::vector<std::string> slice{};
         expect(glz::read_jmespath(glz::jmespath_expression{expression}, slice, buffer).ec ==
                glz::error_code::syntax_error)
            << expression;
      }
   };

   "slice negative step start past end"_test = [] {
      // [start:end:-1] with start >= size clamped the start index to size and read
      // value[size] (one past the end) on the first move. The reversed read also
      // aliased the in-place compaction, so even an in-bounds start returned garbage.
      std::vector<int> data{1, 2, 3, 4, 5};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      std::vector<int> slice{};
      glz::jmespath_expression expr{"[10:0:-1]"};
      expect(not glz::read_jmespath(expr, slice, buffer));
      expect(slice == (std::vector<int>{5, 4, 3, 2}));

      std::vector<int> slice_ct{};
      expect(not glz::read_jmespath<"[4:0:-1]">(slice_ct, buffer));
      expect(slice_ct == (std::vector<int>{5, 4, 3, 2}));

      std::vector<int> slice_step{};
      expect(not glz::read_jmespath<"[5:0:-2]">(slice_step, buffer));
      expect(slice_step == (std::vector<int>{5, 3}));

      // Start past the end of a shorter array (the heap-buffer-overflow case).
      std::vector<int> small{1, 2, 3};
      std::string small_buf{};
      expect(not glz::write_json(small, small_buf));
      std::vector<int> slice_small{};
      glz::jmespath_expression expr_small{"[5:0:-1]"};
      expect(not glz::read_jmespath(expr_small, slice_small, small_buf));
      expect(slice_small == (std::vector<int>{3, 2}));
   };

   "slice compile-time multi-bracket"_test = [] {
      std::vector<std::vector<int>> data{{1, 2}, {3, 4, 5}, {6, 7}};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      int v{};
      expect(not glz::read_jmespath<"[1][2]">(v, buffer));
      expect(v == 5);
   };

   "slice run-time multi-bracket"_test = [] {
      std::vector<std::vector<int>> data{{1, 2}, {3, 4, 5}, {6, 7}};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      int v{};
      expect(not glz::read_jmespath("[1][2]", v, buffer));
      expect(v == 5);
   };
};

suite jmespath_negative_slice_tests = [] {
   "slice omitted-end negative step reverses"_test = [] {
      // With an omitted end and a negative step the slice descends to and includes index 0,
      // so "[::-1]" reverses the whole array (previously it returned empty).
      std::vector<int> data{1, 2, 3, 4, 5};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      std::vector<int> rev{};
      expect(not glz::read_jmespath(glz::jmespath_expression{"[::-1]"}, rev, buffer));
      expect(rev == (std::vector<int>{5, 4, 3, 2, 1}));

      std::vector<int> rev_ct{};
      expect(not glz::read_jmespath<"[::-1]">(rev_ct, buffer));
      expect(rev_ct == (std::vector<int>{5, 4, 3, 2, 1}));

      std::vector<int> from2{};
      expect(not glz::read_jmespath<"[2::-1]">(from2, buffer));
      expect(from2 == (std::vector<int>{3, 2, 1}));

      std::vector<int> step2{};
      expect(not glz::read_jmespath<"[4::-2]">(step2, buffer));
      expect(step2 == (std::vector<int>{5, 3, 1}));
   };

   "slice negative end wraps to include index 0"_test = [] {
      // A negative end that resolves below 0 means "include index 0"; it must not be clamped
      // up to 0, which would drop the first element on a reverse slice.
      std::vector<int> data{1, 2, 3, 4, 5};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      std::vector<int> all{};
      expect(not glz::read_jmespath<"[4:-6:-1]">(all, buffer));
      expect(all == (std::vector<int>{5, 4, 3, 2, 1}));

      std::vector<int> neg_start{};
      expect(not glz::read_jmespath<"[-1::-1]">(neg_start, buffer));
      expect(neg_start == (std::vector<int>{5, 4, 3, 2, 1}));
   };

   "slice step of zero is rejected"_test = [] {
      // A step of 0 is invalid; previously it spun in a non-terminating loop. It must error.
      std::vector<int> data{1, 2, 3, 4, 5};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      std::vector<int> out{};
      expect(glz::read_jmespath(glz::jmespath_expression{"[5:0:0]"}, out, buffer));
      expect(glz::read_jmespath(glz::jmespath_expression{"[3:1:0]"}, out, buffer));
      expect(glz::read_jmespath(glz::jmespath_expression{"[::0]"}, out, buffer));
   };

   "slice out-of-range literal is rejected"_test = [] {
      // A bound/step/index literal that overflows int32 is malformed; it must error rather than
      // silently fall back to default bounds (which previously returned the whole array).
      std::vector<int> data{1, 2, 3, 4, 5};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      std::vector<int> out{};
      expect(glz::read_jmespath(glz::jmespath_expression{"[::9999999999]"}, out, buffer));
      expect(glz::read_jmespath(glz::jmespath_expression{"[9999999999:0:-1]"}, out, buffer));
      expect(glz::read_jmespath(glz::jmespath_expression{"[0:9999999999]"}, out, buffer));

      int v{};
      expect(glz::read_jmespath(glz::jmespath_expression{"[9999999999]"}, v, buffer));
   };

   "slice step larger than the remaining range does not overflow"_test = [] {
      // A step that fits int32 but exceeds the elements left after the first one stepped the
      // index past INT32_MAX (signed overflow), which wrapped to a negative index and read
      // outside the array. The slice holds the single element the start index names.
      std::vector<int> data{1, 2, 3};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      std::vector<int> out{};
      expect(not glz::read_jmespath(glz::jmespath_expression{"[1::2147483647]"}, out, buffer));
      expect(out == (std::vector<int>{2}));

      expect(not glz::read_jmespath(glz::jmespath_expression{"[1::-2147483648]"}, out, buffer));
      expect(out == (std::vector<int>{2}));

      expect(not glz::read_jmespath<"[1::2147483647]">(out, buffer));
      expect(out == (std::vector<int>{2}));

      expect(not glz::read_jmespath<"[2::-2147483648]">(out, buffer));
      expect(out == (std::vector<int>{3}));
   };
};

suite jmespath_negative_index_tests = [] {
   "negative single index"_test = [] {
      // [-1] is the last element, [-n] counts back from the end.
      std::vector<int> data{10, 20, 30, 40, 50};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      int v{};
      expect(not glz::read_jmespath<"[-1]">(v, buffer));
      expect(v == 50);
      expect(not glz::read_jmespath<"[-2]">(v, buffer));
      expect(v == 40);
      expect(not glz::read_jmespath<"[-5]">(v, buffer));
      expect(v == 10);

      expect(not glz::read_jmespath(glz::jmespath_expression{"[-1]"}, v, buffer));
      expect(v == 50);

      // Out of range still errors rather than wrapping further.
      int oob{};
      expect(glz::read_jmespath<"[-6]">(oob, buffer));
   };

   "negative index on empty array errors"_test = [] {
      std::vector<int> data{};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));
      int v{};
      expect(glz::read_jmespath<"[-1]">(v, buffer));
   };

   "negative index after key"_test = [] {
      std::string buffer = R"({"v":[10,20,30]})";
      int v{};
      expect(not glz::read_jmespath<"v[-1]">(v, buffer));
      expect(v == 30);
      expect(not glz::read_jmespath(glz::jmespath_expression{"v[-3]"}, v, buffer));
      expect(v == 10);
      expect(glz::read_jmespath<"v[-4]">(v, buffer));
   };

   "negative index nested"_test = [] {
      std::vector<std::vector<int>> data{{1, 2}, {3, 4, 5}, {6, 7}};
      std::string buffer{};
      expect(not glz::write_json(data, buffer));

      int v{};
      expect(not glz::read_jmespath<"[-1][0]">(v, buffer));
      expect(v == 6);
      expect(not glz::read_jmespath<"[0][-1]">(v, buffer));
      expect(v == 2);
      expect(not glz::read_jmespath<"[-2][-1]">(v, buffer));
      expect(v == 5);
   };
};

// A test case for a GCC14 warning
struct gcc_maybe_uninitialized_t
{
   int acc{};
   int abbb{};
   int cqqq{};
};

suite gcc_maybe_uninitialized_tests = [] {
   "gcc_maybe_uninitialized"_test = [] {
      using namespace std::string_view_literals;

      gcc_maybe_uninitialized_t log{};

      constexpr glz::opts opts{.null_terminated = 0, .error_on_unknown_keys = 0};
      auto ec = glz::read_jmespath<"test", opts>(log, R"({"test":{"acc":1}})"sv);
      expect(not ec) << glz::format_error(ec, R"({"test":{"acc":1}})"sv);
      expect(log.acc == 1);
   };
};

suite fuzz_findings_tests = [] {
   "out_of_bounds_read"_test = [] {
      Person child{};
      std::vector<char> path(1, '\xff');
      std::vector<char> buffer{0x7b, 0x22, 0x22, 0x22, 0x22};
      static constexpr glz::opts options{.null_terminated = false};
      [[maybe_unused]] auto result = glz::read_jmespath<options>(std::string_view(path.data(), path.size()), child,
                                                                 std::string_view(buffer.data(), buffer.size()));
   };

   "unterminated_object_member"_test = [] {
      Person child{};
      const std::vector<char> path{'\x00', '\x43', '\x7c', '\x94', '\x7c', '\x00', '\x2b', '\x7f'};
      const std::vector<char> buffer{char(0x7b), char(0x22), char(0x00), char(0x22),
                                     char(0x22), char(0x22), char(0x2c)};
      static constexpr glz::opts options{.null_terminated = false};
      auto result = glz::read_jmespath<options>(std::string_view(path.data(), path.size()), child,
                                                std::string_view(buffer.data(), buffer.size()));
      expect(result == glz::error_code::unexpected_end);
   };
};

suite tuple_slice_tests = [] {
   "mixed_type_array_tuple_deserialization_correct_slice"_test = [] {
      std::string buffer = R"([1,"a","b",{"c":1}])";
      std::tuple<int, std::string> target;

      // Using [0:2] to get [1, "a"] which matches tuple<int, string>
      auto ec = glz::read_jmespath<"[0:2]">(target, buffer);
      expect(not ec) << "Error code: " << int(ec) << " " << glz::format_error(ec, buffer);
      expect(std::get<0>(target) == 1);
      expect(std::get<1>(target) == "a");
   };

   "mixed_type_array_tuple_deserialization_user_slice"_test = [] {
      std::string buffer = R"([1,"a","b",{"c":1}])";
      std::tuple<int, std::string> target;

      // User used [0:1], which produces [1].
      // This results in partial fill of the tuple.
      auto ec = glz::read_jmespath<"[0:1]">(target, buffer);
      expect(not ec) << "Error code: " << int(ec) << " " << glz::format_error(ec, buffer);
      expect(std::get<0>(target) == 1);
      expect(std::get<1>(target) == ""); // Default constructed string
   };

   "mixed_type_array_glz_tuple_deserialization"_test = [] {
      std::string buffer = R"([1,"a","b",{"c":1}])";
      glz::tuple<int, std::string> target;

      static_assert(glz::tuple_t<decltype(target)>, "glz::tuple should satisfy tuple_t");
      static_assert(glz::is_std_tuple<std::tuple<int, std::string>>, "std::tuple should satisfy is_std_tuple");

      auto ec = glz::read_jmespath<"[0:2]">(target, buffer);
      expect(not ec) << "Error code: " << int(ec) << " " << glz::format_error(ec, buffer);

      expect(glz::get<0>(target) == 1);
      expect(glz::get<1>(target) == "a");
   };

   "tuple slice of an array with whitespace around its elements"_test = [] {
      // The space before a comma or the closing bracket was taken for the next element.
      for (const std::string buffer : {"[1 , 2 , 3 ]", "[\n   1,\n   2,\n   3\n]"}) {
         std::tuple<int, int> target{};
         auto ec = glz::read_jmespath<"[1:]">(target, buffer);
         expect(not ec) << glz::format_error(ec, buffer);
         expect(target == std::tuple{2, 3});

         target = {};
         ec = glz::read_jmespath(glz::jmespath_expression{"[0:2]"}, target, buffer);
         expect(not ec) << glz::format_error(ec, buffer);
         expect(target == std::tuple{1, 2});
      }

      std::tuple<int, int> target{};
      expect(glz::read_jmespath<"[0:2]">(target, std::string{"[1 2]"}) == glz::error_code::parse_error);
   };

   "tuple slice start near INT32_MAX does not wrap"_test = [] {
      // start + I wrapped to a negative index for I >= 1, so the first array element was read
      // into the second tuple slot and the read reported success.
      std::string buffer = R"([10,20,30])";

      std::tuple<int, int> target{-1, -1};
      expect(glz::read_jmespath<"[2147483647:]">(target, buffer) == glz::error_code::array_element_not_found);
      expect(std::get<1>(target) == -1);

      target = {-1, -1};
      expect(glz::read_jmespath(glz::jmespath_expression{"[2147483647:]"}, target, buffer) ==
             glz::error_code::array_element_not_found);
      expect(std::get<1>(target) == -1);

      // An explicit end bounds the slice, so the same start selects nothing.
      target = {-1, -1};
      expect(not glz::read_jmespath<"[2147483647:2147483647]">(target, buffer));
      expect(target == std::tuple{-1, -1});
   };
};

// Read every truncation prefix of `complete`, each over its own exact-size heap buffer (so ASAN
// flags any read past the end), with null_terminated = false. Every proper prefix of a complete
// array is malformed, so each must error rather than over-read.
template <class T, glz::string_literal Path>
void fuzz_slice_prefixes(std::string_view complete)
{
   static constexpr glz::opts options{.null_terminated = false};
   for (size_t n = 1; n < complete.size(); ++n) {
      std::vector<char> buf{complete.begin(), complete.begin() + n};
      T value{};
      const auto ec = glz::read_jmespath<Path, options>(value, std::string_view{buf.data(), buf.data() + n});
      expect(bool(ec)) << "expected truncation error at prefix length " << n;
   }
}

// Same truncation sweep, but through the runtime (jmespath_expression) read_jmespath overload. The
// runtime slice path passes its opts into handle_slice at a separate call site from the compile-time
// path, so it needs its own coverage.
template <class T>
void fuzz_slice_prefixes_runtime(std::string_view path, std::string_view complete)
{
   static constexpr glz::opts options{.null_terminated = false};
   const glz::jmespath_expression expr{path};
   for (size_t n = 1; n < complete.size(); ++n) {
      std::vector<char> buf{complete.begin(), complete.begin() + n};
      T value{};
      const auto ec = glz::read_jmespath<options>(expr, value, std::string_view{buf.data(), buf.data() + n});
      expect(bool(ec)) << "expected truncation error at prefix length " << n;
   }
}

// Bounds hardening for the JMESPath array-slice handlers (handle_slice). On a non-null-terminated
// buffer there is no trailing '\0' sentinel, so the structural ']' / ',' scans must respect end
// explicitly. Built under ASAN in CI, these cases catch reads past an exact-size buffer.
suite non_null_terminated_slice_bounds = [] {
   static constexpr glz::opts options{.null_terminated = false};

   "nnt vector slice (partial-read) stays in bounds"_test = [] {
      fuzz_slice_prefixes<std::vector<int>, "[0:2]">("[10,20,30,40,50]");
      fuzz_slice_prefixes<std::vector<int>, "[1:3]">("[ 10 , 20 , 30 , 40 ]");

      std::vector<char> buf{};
      const std::string_view complete = "[10,20,30,40,50]";
      buf.assign(complete.begin(), complete.end());
      std::vector<int> slice{};
      const auto ec =
         glz::read_jmespath<"[1:3]", options>(slice, std::string_view{buf.data(), buf.data() + buf.size()});
      expect(not ec);
      expect(slice == (std::vector<int>{20, 30}));
   };

   "nnt vector slice (read-all fallback) stays in bounds"_test = [] {
      // A negative step routes through the read-entire-array fallback.
      fuzz_slice_prefixes<std::vector<int>, "[::-1]">("[1,2,3,4,5]");
   };

   "nnt tuple slice stays in bounds"_test = [] {
      fuzz_slice_prefixes<std::tuple<int, int>, "[0:2]">("[1,2,3,4,5]");
      fuzz_slice_prefixes<std::tuple<int, int, int>, "[0:3]">("[1,2,3,4,5]");
      fuzz_slice_prefixes<std::tuple<int, int>, "[1:3]">("[ 1 , 2 , 3 , 4 ]");

      std::vector<char> buf{};
      const std::string_view complete = "[7,8,9]";
      buf.assign(complete.begin(), complete.end());
      std::tuple<int, int> target{};
      const auto ec =
         glz::read_jmespath<"[0:2]", options>(target, std::string_view{buf.data(), buf.data() + buf.size()});
      expect(not ec);
      expect(std::get<0>(target) == 7);
      expect(std::get<1>(target) == 8);
   };

   "nnt single index stays in bounds"_test = [] {
      // A negative index scans the whole array to resolve its length, and an out-of-range
      // positive index scans past every element, so both must respect end on a
      // non-null-terminated buffer rather than reading past it. (An in-range positive index
      // short-circuits as soon as its element is complete, so it is not a truncation case.)
      fuzz_slice_prefixes<int, "[-1]">("[10,20,30,40,50]");
      fuzz_slice_prefixes<int, "[10]">("[10,20,30,40,50]");

      std::vector<char> buf{};
      const std::string_view complete = "[10,20,30]";
      buf.assign(complete.begin(), complete.end());
      int value{};
      const auto ec = glz::read_jmespath<"[-1]", options>(value, std::string_view{buf.data(), buf.data() + buf.size()});
      expect(not ec);
      expect(value == 30);
   };

   "nnt runtime slice stays in bounds"_test = [] {
      // Runtime read_jmespath dispatches slices through the same handle_slice as the compile-time
      // path but at a different call site. That site did not forward its opts, so on a
      // non-null-terminated buffer handle_slice ran with the null_terminated default and scanned
      // the structural ']' / ',' past the end of the buffer. Cover both the top-level array slice
      // and the object-member (key[...]) slice.
      fuzz_slice_prefixes_runtime<std::vector<int>>("[1:3]", "[10,20,30,40,50]");
      fuzz_slice_prefixes_runtime<std::vector<int>>("[::-1]", "[1,2,3,4,5]");

      // Object-member slice with the array truncated before its ']': errors, does not over-read.
      {
         const std::string_view src = R"({"a":[10,20,30)";
         std::vector<char> buf{src.begin(), src.end()};
         std::vector<int> value{};
         const glz::jmespath_expression expr{std::string_view{"a[1:3]"}};
         const auto ec =
            glz::read_jmespath<options>(expr, value, std::string_view{buf.data(), buf.data() + buf.size()});
         expect(bool(ec));
      }

      // Complete inputs still resolve to the correct slice.
      {
         const std::string_view complete = "[10,20,30,40,50]";
         std::vector<char> buf{complete.begin(), complete.end()};
         std::vector<int> slice{};
         const glz::jmespath_expression expr{std::string_view{"[1:3]"}};
         const auto ec =
            glz::read_jmespath<options>(expr, slice, std::string_view{buf.data(), buf.data() + buf.size()});
         expect(not ec);
         expect(slice == (std::vector<int>{20, 30}));
      }
      {
         const std::string_view complete = R"({"a":[10,20,30,40,50]})";
         std::vector<char> buf{complete.begin(), complete.end()};
         std::vector<int> slice{};
         const glz::jmespath_expression expr{std::string_view{"a[1:3]"}};
         const auto ec =
            glz::read_jmespath<options>(expr, slice, std::string_view{buf.data(), buf.data() + buf.size()});
         expect(not ec);
         expect(slice == (std::vector<int>{20, 30}));
      }
   };
};

// A "key[...]" expression is tokenized as the key and the bracket separately ("a[1:3]" -> "a",
// "[1:3]"), so the array-access token always has an empty key and object-member navigation is
// handled by the preceding key token. The read paths rely on that invariant and carry no
// "key[...]" branch. These cases pin the behavior that invariant produces, on both the
// compile-time and runtime overloads.
suite key_prefixed_array_access = [] {
   "key-prefixed slice"_test = [] {
      std::string buffer = R"({"a":[10,20,30,40,50],"b":[1,2]})";

      std::vector<int> slice{};
      expect(not glz::read_jmespath<"a[1:3]">(slice, buffer));
      expect(slice == (std::vector<int>{20, 30}));

      slice.clear();
      expect(not glz::read_jmespath(glz::jmespath_expression{"a[1:3]"}, slice, buffer));
      expect(slice == (std::vector<int>{20, 30}));

      // Reverse slice behind a key.
      std::vector<int> rev{};
      expect(not glz::read_jmespath<"a[::-1]">(rev, buffer));
      expect(rev == (std::vector<int>{50, 40, 30, 20, 10}));

      // A later key is unaffected by the earlier one.
      std::vector<int> b{};
      expect(not glz::read_jmespath<"b[0:2]">(b, buffer));
      expect(b == (std::vector<int>{1, 2}));
   };

   "key-prefixed index and nesting"_test = [] {
      std::string buffer = R"({"a":{"b":{"c":[1,2,3,4]}},"list":[{"n":1},{"n":2},{"n":3}]})";

      int n{};
      expect(not glz::read_jmespath<"a.b.c[2]">(n, buffer));
      expect(n == 3);
      expect(not glz::read_jmespath(glz::jmespath_expression{"a.b.c[2]"}, n, buffer));
      expect(n == 3);

      std::vector<int> slice{};
      expect(not glz::read_jmespath<"a.b.c[1:3]">(slice, buffer));
      expect(slice == (std::vector<int>{2, 3}));

      // Index into an array of objects, then navigate a key.
      expect(not glz::read_jmespath<"list[1].n">(n, buffer));
      expect(n == 2);
      expect(not glz::read_jmespath(glz::jmespath_expression{"list[2].n"}, n, buffer));
      expect(n == 3);
   };

   "key-prefixed access on missing key errors"_test = [] {
      std::string buffer = R"({"a":[10,20,30]})";
      std::vector<int> slice{};
      expect(glz::read_jmespath<"missing[0:2]">(slice, buffer));
      expect(glz::read_jmespath(glz::jmespath_expression{"missing[0:2]"}, slice, buffer));

      int n{};
      expect(glz::read_jmespath<"missing[0]">(n, buffer));
   };
};

struct jmespath_partial_pair
{
   int a{};
   int b{};
};

suite jmespath_partial_read = [] {
   // Reading the selected value with partial_read stops early on success, which is not an error
   "partial read of the selected value reports success"_test = [] {
      std::string buffer = R"({"in":{"a":1,"b":2,"junk":3}})";
      static constexpr glz::opts opts{.error_on_unknown_keys = false, .partial_read = true};

      jmespath_partial_pair compiled{};
      auto ec = glz::read_jmespath<"in", opts>(compiled, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(compiled.a == 1 && compiled.b == 2);

      jmespath_partial_pair runtime{};
      ec = glz::read_jmespath<opts>(glz::jmespath_expression{"in"}, runtime, buffer);
      expect(not ec) << glz::format_error(ec, buffer);
      expect(runtime.a == 1 && runtime.b == 2);
   };
};

// Two array alternatives, so every level of the nest tries both (see json_test's ambiguous nest).
namespace jmespath_speculation
{
   struct node;
   using two_arrays = std::variant<std::vector<node>, std::list<node>>;
   struct node
   {
      two_arrays child{};
   };

   inline std::string ambiguous_nest(size_t levels)
   {
      std::string b;
      for (size_t i = 0; i < levels; ++i) b += R"([{"child":)";
      b += "[{]"; // malformed leaf
      for (size_t i = 0; i < levels; ++i) b += "}]";
      return b;
   }
}

suite jmespath_speculation_budget = [] {
   // read_jmespath parses on a context of its own; without the budget this nest takes seconds.
   "compile time read_jmespath seeds the speculation budget like glz::read"_test = [] {
      using namespace jmespath_speculation;
      const auto nest = ambiguous_nest(24);
      const auto buffer = R"({"a":)" + nest + "}";
      glz_test::expect_budgeted_like_read(
         [&] {
            two_arrays out{};
            return glz::read_json(out, nest).ec;
         },
         [&] {
            two_arrays out{};
            return glz::read_jmespath<"a">(out, buffer).ec;
         },
         glz::error_code::expected_quote);
   };

   "runtime read_jmespath seeds the speculation budget like glz::read"_test = [] {
      using namespace jmespath_speculation;
      const auto nest = ambiguous_nest(24);
      const auto buffer = R"({"a":)" + nest + "}";
      glz_test::expect_budgeted_like_read(
         [&] {
            two_arrays out{};
            return glz::read_json(out, nest).ec;
         },
         [&] {
            two_arrays out{};
            return glz::read_jmespath(glz::jmespath_expression{"a"}, out, buffer).ec;
         },
         glz::error_code::expected_quote);
   };
};

int main() { return 0; }
