// Glaze Library
// For the license information refer to glaze.hpp

#include "glaze/containers/ordered_map.hpp"

#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <vector>

#include "ut/ut.hpp"

using namespace ut;

namespace
{
   struct emplace_counter_value
   {
      int value = 0;
      static inline int constructions = 0;

      emplace_counter_value() = delete;
      explicit emplace_counter_value(int v) : value(v) { ++constructions; }
      emplace_counter_value(const emplace_counter_value& other) : value(other.value) { ++constructions; }
      emplace_counter_value(emplace_counter_value&& other) noexcept : value(other.value) { ++constructions; }

      emplace_counter_value& operator=(const emplace_counter_value&) = default;
      emplace_counter_value& operator=(emplace_counter_value&&) noexcept = default;

      static void reset() { constructions = 0; }
   };

   struct transparent_string_hash
   {
      using is_transparent = void;
      size_t operator()(std::string_view sv) const { return std::hash<std::string_view>{}(sv); }
   };

   struct transparent_string_equal
   {
      using is_transparent = void;
      bool operator()(std::string_view a, std::string_view b) const { return a == b; }
   };

#if GLZ_HAS_OPTIONAL_REF
   template <class Map, class K>
   concept has_lookup = requires(Map& m, const K& key) { m.lookup(key); };
#endif
}

suite ordered_map_tests = [] {
   "insertion_order_preserved"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["zebra"] = 1;
      d["apple"] = 2;
      d["mango"] = 3;
      d["banana"] = 4;

      std::vector<std::string> keys;
      for (const auto& [key, value] : d) {
         keys.push_back(key);
      }

      expect(keys.size() == 4);
      expect(keys[0] == "zebra");
      expect(keys[1] == "apple");
      expect(keys[2] == "mango");
      expect(keys[3] == "banana");
   };

   "basic_insert_and_find"_test = [] {
      glz::ordered_map<std::string, int> d;
      auto [it1, inserted1] = d.insert({"one", 1});
      expect(inserted1);
      expect(it1->first == "one");
      expect(it1->second == 1);

      auto [it2, inserted2] = d.insert({"one", 99});
      expect(!inserted2);
      expect(it2->second == 1); // not overwritten

      expect(d.size() == 1);
   };

   "operator_bracket"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 10;
      d["b"] = 20;
      d["c"] = 30;

      expect(d["a"] == 10);
      expect(d["b"] == 20);
      expect(d["c"] == 30);
      expect(d.size() == 3);

      d["a"] = 100;
      expect(d["a"] == 100);
      expect(d.size() == 3);
   };

   "at_works"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["exists"] = 42;

      expect(d.at("exists") == 42);
   };

   "find_works"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["key"] = 42;

      auto it = d.find("key");
      expect(it != d.end());
      expect(it->second == 42);

      auto it2 = d.find("missing");
      expect(it2 == d.end());
   };

   "contains_and_count"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;

      expect(d.contains("a"));
      expect(!d.contains("c"));
      expect(d.count("b") == 1);
      expect(d.count("z") == 0);
   };

   "ordered_erase_by_iterator"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;
      d["c"] = 3;
      d["d"] = 4;

      // Erase "b"
      auto it = d.find("b");
      d.erase(it);

      expect(d.size() == 3);
      expect(!d.contains("b"));

      // Order preserved: a, c, d
      std::vector<std::string> keys;
      for (const auto& [k, v] : d) keys.push_back(k);
      expect(keys[0] == "a");
      expect(keys[1] == "c");
      expect(keys[2] == "d");

      // Remaining elements still findable
      expect(d.at("a") == 1);
      expect(d.at("c") == 3);
      expect(d.at("d") == 4);
   };

   "ordered_erase_by_key"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["x"] = 10;
      d["y"] = 20;
      d["z"] = 30;

      expect(d.erase("y") == 1);
      expect(d.erase("missing") == 0);
      expect(d.size() == 2);
      expect(!d.contains("y"));
      expect(d.at("x") == 10);
      expect(d.at("z") == 30);
   };

   "ordered_erase_range"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;
      d["c"] = 3;
      d["d"] = 4;
      d["e"] = 5;

      // Erase b, c, d (indices 1..4)
      auto first = d.nth(1);
      auto last = d.nth(4);
      d.erase(first, last);

      expect(d.size() == 2);
      expect(d.at("a") == 1);
      expect(d.at("e") == 5);
   };

   "unordered_erase"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;
      d["c"] = 3;

      d.unordered_erase(d.find("a"));

      expect(d.size() == 2);
      expect(!d.contains("a"));
      // "c" was moved to position 0 (swapped with last), "b" stays at position 1
      expect(d.contains("b"));
      expect(d.contains("c"));
      expect(d.at("b") == 2);
      expect(d.at("c") == 3);
   };

   "unordered_erase_by_key"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["x"] = 10;
      d["y"] = 20;
      d["z"] = 30;

      expect(d.unordered_erase("y") == 1);
      expect(d.unordered_erase("missing") == 0);
      expect(d.size() == 2);
      expect(d.contains("x"));
      expect(d.contains("z"));
   };

   "insert_or_assign"_test = [] {
      glz::ordered_map<std::string, int> d;

      auto [it1, ins1] = d.insert_or_assign("key", 10);
      expect(ins1);
      expect(it1->second == 10);

      auto [it2, ins2] = d.insert_or_assign("key", 20);
      expect(!ins2);
      expect(it2->second == 20);

      expect(d.size() == 1);
      expect(d.at("key") == 20);
   };

   "try_emplace"_test = [] {
      glz::ordered_map<std::string, int> d;

      auto [it1, ins1] = d.try_emplace("key", 10);
      expect(ins1);
      expect(it1->second == 10);

      auto [it2, ins2] = d.try_emplace("key", 99);
      expect(!ins2);
      expect(it2->second == 10); // not overwritten

      expect(d.size() == 1);
   };

   "emplace"_test = [] {
      glz::ordered_map<std::string, int> d;

      auto [it, ins] = d.emplace("hello", 42);
      expect(ins);
      expect(it->first == "hello");
      expect(it->second == 42);

      auto [it2, ins2] = d.emplace("hello", 99);
      expect(!ins2);
      expect(it2->second == 42);
   };

   "emplace_key_path_skips_duplicate_mapped_construction"_test = [] {
      emplace_counter_value::reset();

      glz::ordered_map<std::string, emplace_counter_value> d;
      auto [it, ins] = d.emplace("hello", 42);
      expect(ins);
      expect(it->second.value == 42);
      expect(emplace_counter_value::constructions == 1);

      const auto before_dup = emplace_counter_value::constructions;
      auto [it2, ins2] = d.emplace("hello", 99);
      expect(!ins2);
      expect(it2->second.value == 42);
      expect(emplace_counter_value::constructions == before_dup);
   };

   "emplace_piecewise_fallback"_test = [] {
      glz::ordered_map<std::string, std::string> d;

      auto [it, ins] =
         d.emplace(std::piecewise_construct, std::forward_as_tuple("k"), std::forward_as_tuple(size_t{3}, 'x'));
      expect(ins);
      expect(it->first == "k");
      expect(it->second == "xxx");

      auto [it2, ins2] =
         d.emplace(std::piecewise_construct, std::forward_as_tuple("k"), std::forward_as_tuple(size_t{5}, 'y'));
      expect(!ins2);
      expect(it2->second == "xxx");
   };

   "copy_constructor"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;
      d["c"] = 3;

      glz::ordered_map<std::string, int> d2(d);

      expect(d2.size() == 3);
      expect(d2.at("a") == 1);
      expect(d2.at("b") == 2);
      expect(d2.at("c") == 3);

      // Verify order preserved
      auto it = d2.begin();
      expect(it->first == "a");
      ++it;
      expect(it->first == "b");
      ++it;
      expect(it->first == "c");
   };

   "move_constructor"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["x"] = 10;
      d["y"] = 20;

      glz::ordered_map<std::string, int> d2(std::move(d));

      expect(d2.size() == 2);
      expect(d2.at("x") == 10);
      expect(d2.at("y") == 20);
      expect(d.empty()); // NOLINT: moved-from state
   };

   "copy_assignment"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;

      glz::ordered_map<std::string, int> d2;
      d2["z"] = 99;
      d2 = d;

      expect(d2.size() == 1);
      expect(d2.at("a") == 1);
      expect(!d2.contains("z"));
   };

   "move_assignment"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;

      glz::ordered_map<std::string, int> d2;
      d2 = std::move(d);

      expect(d2.size() == 1);
      expect(d2.at("a") == 1);
   };

   "initializer_list_constructor"_test = [] {
      glz::ordered_map<std::string, int> d{{"a", 1}, {"b", 2}, {"c", 3}};

      expect(d.size() == 3);
      expect(d.at("a") == 1);
      expect(d.at("b") == 2);
      expect(d.at("c") == 3);

      // Duplicates in initializer list should be ignored
      glz::ordered_map<std::string, int> d2{{"x", 1}, {"x", 2}, {"y", 3}};
      expect(d2.size() == 2);
      expect(d2.at("x") == 1);
      expect(d2.at("y") == 3);
   };

   "initializer_list_assignment"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["old"] = 99;
      d = {{"a", 1}, {"b", 2}};

      expect(d.size() == 2);
      expect(!d.contains("old"));
      expect(d.at("a") == 1);
      expect(d.at("b") == 2);
   };

   "range_constructor"_test = [] {
      std::vector<std::pair<std::string, int>> vec{{"a", 1}, {"b", 2}, {"c", 3}};
      glz::ordered_map<std::string, int> d(vec.begin(), vec.end());

      expect(d.size() == 3);
      expect(d.at("a") == 1);
      expect(d.at("c") == 3);
   };

   "clear"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;

      d.clear();
      expect(d.empty());
      expect(d.size() == 0);

      // Should be able to insert again
      d["c"] = 3;
      expect(d.size() == 1);
      expect(d.at("c") == 3);
   };

   "front_and_back"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["first"] = 1;
      d["second"] = 2;
      d["third"] = 3;

      expect(d.front().first == "first");
      expect(d.front().second == 1);
      expect(d.back().first == "third");
      expect(d.back().second == 3);
   };

   "nth"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;
      d["c"] = 3;

      expect(d.nth(0)->first == "a");
      expect(d.nth(1)->first == "b");
      expect(d.nth(2)->first == "c");
      expect(d.nth(3) == d.end());
   };

   "equal_range"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["key"] = 42;

      auto [first, last] = d.equal_range("key");
      expect(first != d.end());
      expect(std::distance(first, last) == 1);
      expect(first->second == 42);

      auto [f2, l2] = d.equal_range("missing");
      expect(f2 == d.end());
      expect(l2 == d.end());
   };

   "reverse_iterators"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;
      d["c"] = 3;

      std::vector<std::string> keys;
      for (auto it = d.rbegin(); it != d.rend(); ++it) {
         keys.push_back(it->first);
      }
      expect(keys[0] == "c");
      expect(keys[1] == "b");
      expect(keys[2] == "a");
   };

   "rehash_and_reserve"_test = [] {
      glz::ordered_map<std::string, int> d;
      d.reserve(100);

      expect(d.bucket_count() >= 100);

      for (int i = 0; i < 100; ++i) {
         d[std::to_string(i)] = i;
      }

      expect(d.size() == 100);
      for (int i = 0; i < 100; ++i) {
         expect(d.at(std::to_string(i)) == i);
      }
   };

   "load_factor"_test = [] {
      glz::ordered_map<std::string, int> d;
      expect(d.load_factor() == 0.0f);
      expect(d.max_load_factor() == 0.75f);

      d["a"] = 1;
      expect(d.load_factor() > 0.0f);

      d.max_load_factor(0.5f);
      expect(d.max_load_factor() == 0.5f);
   };

   "swap"_test = [] {
      glz::ordered_map<std::string, int> d1{{"a", 1}};
      glz::ordered_map<std::string, int> d2{{"b", 2}, {"c", 3}};

      d1.swap(d2);

      expect(d1.size() == 2);
      expect(d1.contains("b"));
      expect(d2.size() == 1);
      expect(d2.contains("a"));
   };

   "observers"_test = [] {
      glz::ordered_map<std::string, int> d;
      [[maybe_unused]] auto h = d.hash_function();
      [[maybe_unused]] auto eq = d.key_eq();
   };

   "comparison"_test = [] {
      glz::ordered_map<std::string, int> d1{{"a", 1}, {"b", 2}};
      glz::ordered_map<std::string, int> d2{{"a", 1}, {"b", 2}};
      glz::ordered_map<std::string, int> d3{{"b", 2}, {"a", 1}};

      expect(d1 == d2);
      expect(d1 != d3); // different order
   };

   "integer_keys"_test = [] {
      glz::ordered_map<int, std::string> d;
      d[42] = "answer";
      d[7] = "lucky";
      d[13] = "unlucky";

      expect(d.size() == 3);
      expect(d.at(42) == "answer");
      expect(d.at(7) == "lucky");

      // Order preserved
      expect(d.front().first == 42);
      expect(d.back().first == 13);
   };

   "large_map_stress"_test = [] {
      glz::ordered_map<int, int> d;
      constexpr int N = 10000;

      for (int i = 0; i < N; ++i) {
         d[i] = i * 2;
      }

      expect(d.size() == N);

      // All elements findable
      for (int i = 0; i < N; ++i) {
         expect(d.at(i) == i * 2);
      }

      // Order preserved
      int idx = 0;
      for (const auto& [k, v] : d) {
         expect(k == idx);
         expect(v == idx * 2);
         ++idx;
      }

      // Erase half (unordered, for speed)
      for (int i = 0; i < N; i += 2) {
         d.unordered_erase(i);
      }

      expect(d.size() == N / 2);

      // Remaining odd elements still findable
      for (int i = 1; i < N; i += 2) {
         expect(d.contains(i));
         expect(d.at(i) == i * 2);
      }
   };

   "erase_all_and_reinsert"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;
      d["c"] = 3;

      d.erase(d.begin(), d.end());
      expect(d.empty());

      d["d"] = 4;
      expect(d.size() == 1);
      expect(d.at("d") == 4);
   };

   "data_pointer"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;

      auto* ptr = d.data();
      expect(ptr[0].first == "a");
      expect(ptr[0].second == 1);
      expect(ptr[1].first == "b");
      expect(ptr[1].second == 2);
   };

   "empty_operations"_test = [] {
      glz::ordered_map<std::string, int> d;
      expect(d.empty());
      expect(d.size() == 0);
      expect(d.find("x") == d.end());
      expect(!d.contains("x"));
      expect(d.count("x") == 0);
      expect(d.erase("x") == 0);
      expect(d.begin() == d.end());
   };

   "insert_move_semantics"_test = [] {
      glz::ordered_map<std::string, std::string> d;
      std::string key = "key";
      std::string val = "value";

      d.insert({std::move(key), std::move(val)});
      expect(d.at("key") == "value");
   };

   "many_collisions"_test = [] {
      // Use a hash that always returns the same value to force maximum collisions
      struct bad_hash
      {
         size_t operator()(int) const { return 42; }
      };

      glz::ordered_map<int, int, bad_hash> d;
      for (int i = 0; i < 50; ++i) {
         d[i] = i;
      }

      expect(d.size() == 50);
      for (int i = 0; i < 50; ++i) {
         expect(d.at(i) == i);
      }

      // Erase some
      for (int i = 0; i < 50; i += 3) {
         d.erase(d.find(i));
      }

      // Remaining elements still correct
      for (int i = 0; i < 50; ++i) {
         if (i % 3 == 0) {
            expect(!d.contains(i));
         }
         else {
            expect(d.at(i) == i);
         }
      }
   };

   "shrink_to_fit"_test = [] {
      glz::ordered_map<int, int> d;
      d.reserve(1000);
      auto bc_before = d.bucket_count();

      d[1] = 1;
      d[2] = 2;

      d.shrink_to_fit();
      expect(d.bucket_count() <= bc_before);
      expect(d.at(1) == 1);
      expect(d.at(2) == 2);
   };

   "max_size"_test = [] {
      glz::ordered_map<int, int> d;
      expect(d.max_size() > 0);
   };

   "capacity"_test = [] {
      glz::ordered_map<int, int> d;
      d.reserve(100);
      expect(d.capacity() >= 100);
   };

   "values_container"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;

      const auto& vals = d.values();
      expect(vals.size() == 2);
      expect(vals[0].first == "a");
      expect(vals[1].first == "b");
   };
   "heterogeneous_lookup"_test = [] {
      glz::ordered_map<std::string, int, transparent_string_hash, transparent_string_equal> d;
      d["alpha"] = 1;
      d["beta"] = 2;
      d["gamma"] = 3;

      // Lookup with string_view (no allocation)
      std::string_view sv = "beta";
      auto it = d.find(sv);
      expect(it != d.end());
      expect(it->second == 2);

      expect(d.contains(sv));
      expect(d.count(sv) == 1);
      expect(d.at(sv) == 2);

      // equal_range with string_view
      auto [first, last] = d.equal_range(sv);
      expect(first != d.end());
      expect(first->second == 2);

      // Erase with string_view
      expect(d.erase(sv) == 1);
      expect(!d.contains(sv));
      expect(d.size() == 2);

      // Unordered erase with string_view
      std::string_view sv2 = "alpha";
      expect(d.unordered_erase(sv2) == 1);
      expect(!d.contains(sv2));
      expect(d.size() == 1);

      // Lookup with const char* (also goes through string_view)
      expect(d.contains("gamma"));
      expect(d.at("gamma") == 3);
   };

   "non_transparent_no_implicit_conversion"_test = [] {
      // Default hash/equal (non-transparent): find(key_type&) is used,
      // string_view would require implicit conversion to string
      glz::ordered_map<std::string, int> d;
      d["hello"] = 42;

      // This uses the const key_type& overload (implicit conversion from literal to std::string)
      expect(d.find("hello") != d.end());
      expect(d.contains("hello"));
      expect(d.at("hello") == 42);
   };

#if GLZ_HAS_OPTIONAL_REF
   "lookup_present_and_absent"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;

      const auto a = d.lookup("a");
      expect(a.has_value());
      expect(*a == 1);

      expect(d.lookup("z") == std::nullopt);
   };

   "lookup_on_empty_map"_test = [] {
      glz::ordered_map<std::string, int> d;

      expect(!d.lookup("a").has_value());
   };

   "lookup_yields_reference_into_map"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;

      if (auto a = d.lookup("a")) {
         *a = 42;
      }

      expect(d.at("a") == 42);
      expect(d.at("b") == 2);
      expect(&*d.lookup("a") == &d.at("a")) << "lookup must alias the stored value, not a copy\n";
   };

   "lookup_result_types"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      const auto& cd = d;

      static_assert(std::is_same_v<decltype(d.lookup("a")), std::optional<int&>>);
      static_assert(std::is_same_v<decltype(cd.lookup("a")), std::optional<const int&>>);

      expect(&*cd.lookup("a") == &d.at("a"));
   };

   "lookup_reflects_erase_and_insert"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;

      expect(d.erase("a") == 1);
      expect(!d.lookup("a").has_value());

      d["a"] = 7;
      const auto a = d.lookup("a");
      expect(a.has_value());
      expect(*a == 7);
   };

   "lookup_survives_unordered_erase"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;
      d["b"] = 2;
      d["c"] = 3;

      expect(d.unordered_erase("a") == 1);
      expect(!d.lookup("a").has_value());
      expect(*d.lookup("b") == 2) << "unordered_erase must not disturb the surviving entries\n";
      expect(*d.lookup("c") == 3);
   };

   "lookup_composes_with_monadic_operations"_test = [] {
      glz::ordered_map<std::string, int> d;
      d["a"] = 1;

      expect(d.lookup("a").transform([](int v) { return v * 2; }) == 2);
      expect(d.lookup("z").value_or(-1) == -1);
   };

   "lookup_heterogeneous_key"_test = [] {
      glz::ordered_map<std::string, int, transparent_string_hash, transparent_string_equal> d;
      d["alpha"] = 1;
      d["beta"] = 2;

      const std::string_view sv = "beta";
      const auto b = d.lookup(sv);
      expect(b.has_value());
      expect(*b == 2);
      expect(&*b == &d.at(sv));

      expect(!d.lookup(std::string_view{"gamma"}).has_value());
   };

   "lookup_rejects_heterogeneous_key_without_transparency"_test = [] {
      using plain = glz::ordered_map<std::string, int>;
      using transparent = glz::ordered_map<std::string, int, transparent_string_hash, transparent_string_equal>;

      static_assert(has_lookup<transparent, std::string_view>);
      static_assert(!has_lookup<plain, std::string_view>);
      static_assert(has_lookup<plain, std::string>);
   };

   "lookup_with_move_only_mapped_type"_test = [] {
      glz::ordered_map<std::string, std::unique_ptr<int>> d;
      d.emplace("a", std::make_unique<int>(1));

      const auto a = d.lookup("a");
      expect(a.has_value());
      expect(**a == 1);
   };
#endif
};

namespace
{
   // Single-pass iterator yielding {n, n} for each integer read from a stream
   struct stream_pair_iterator
   {
      using iterator_category = std::input_iterator_tag;
      using value_type = std::pair<int, int>;
      using difference_type = std::ptrdiff_t;
      using pointer = void;
      using reference = value_type;

      std::istream_iterator<int> it{};

      value_type operator*() const { return {*it, *it}; }
      stream_pair_iterator& operator++()
      {
         ++it;
         return *this;
      }
      stream_pair_iterator operator++(int)
      {
         auto copy = *this;
         ++it;
         return copy;
      }
      bool operator==(const stream_pair_iterator&) const = default;
   };

   // Sends every key to one of three home buckets so inserts displace entries along long probe chains
   struct colliding_hash
   {
      size_t operator()(int key) const noexcept { return static_cast<size_t>(key % 3); }
   };
}

suite ordered_map_range_insert_tests = [] {
   "insert_from_single_pass_iterator"_test = [] {
      std::istringstream in("3 1 2 1");
      glz::ordered_map<int, int> m;
      m.insert(stream_pair_iterator{std::istream_iterator<int>(in)}, stream_pair_iterator{});
      expect(m.size() == 3u);
      expect(m.begin()->first == 3);
      expect(m.at(1) == 1 && m.at(2) == 2);
   };
};

#if __cpp_exceptions
namespace
{
   inline bool fail_allocation = false;

   template <class T>
   struct failing_allocator
   {
      using value_type = T;

      failing_allocator() = default;
      template <class U>
      failing_allocator(const failing_allocator<U>&) noexcept
      {}

      T* allocate(size_t n)
      {
         if (fail_allocation) throw std::bad_alloc{};
         return std::allocator<T>{}.allocate(n);
      }
      void deallocate(T* p, size_t n) noexcept { std::allocator<T>{}.deallocate(p, n); }

      friend bool operator==(const failing_allocator&, const failing_allocator&) = default;
   };

   inline bool fail_construction = false;

   // Mapped type whose construction and copy throw while fail_construction is set
   struct fragile
   {
      int value = 0;

      fragile()
      {
         if (fail_construction) throw std::runtime_error("construction failed");
      }
      fragile(int v) : value(v)
      {
         if (fail_construction) throw std::runtime_error("construction failed");
      }
      fragile(const fragile& other) : value(other.value)
      {
         if (fail_construction) throw std::runtime_error("copy failed");
      }
      fragile(fragile&&) noexcept = default;
      fragile& operator=(const fragile&) = default;
      fragile& operator=(fragile&&) noexcept = default;
   };

   // Checks that keys [0, inserted) are all found and that failed_key left nothing behind
   template <class Map>
   void expect_intact(const Map& m, int inserted, int failed_key)
   {
      expect(m.size() == static_cast<size_t>(inserted));
      for (int key = 0; key < inserted; ++key) {
         const auto it = m.find(key);
         expect(it != m.end() && it->first == key) << "key " << key << " lost after failed insert of " << failed_key;
      }
      expect(m.find(failed_key) == m.end()) << "failed insert of " << failed_key << " left a bucket entry";
   }
}

suite ordered_map_insert_failure_tests = [] {
   "allocation_failure_leaves_map_unchanged"_test = [] {
      using map_t =
         glz::ordered_map<int, int, colliding_hash, std::equal_to<int>, failing_allocator<std::pair<int, int>>>;
      map_t m;
      int checked = 0;
      for (int key = 0; key < 64; ++key) {
         if (m.size() == m.capacity()) {
            // The next append has to grow values_, so the allocator failure hits it
            ++checked;
            fail_allocation = true;
            expect(throws([&] { m.insert({key, key}); }));
            expect(throws([&] { m.try_emplace(key, key); }));
            expect(throws([&] { m[key]; }));
            fail_allocation = false;
            expect_intact(m, key, key);
         }
         m.insert({key, key});
      }
      expect(checked > 3);
      expect_intact(m, 64, 64);
   };

   "value_construction_failure_leaves_map_unchanged"_test = [] {
      glz::ordered_map<int, fragile, colliding_hash> m;
      for (int key = 0; key < 48; ++key) {
         const std::pair<int, fragile> value{key, fragile{key}};
         fail_construction = true;
         expect(throws([&] { m.insert(value); }));
         expect(throws([&] { m.try_emplace(key, key); }));
         expect(throws([&] { m.insert_or_assign(key, value.second); }));
         expect(throws([&] { m[key]; }));
         fail_construction = false;
         expect_intact(m, key, key);

         m.insert(value);
      }

      // Erasing every key must find each one's bucket entry
      for (int key = 0; key < 48; ++key) {
         expect(m.erase(key) == 1u);
      }
      expect(m.empty());
   };
};
#endif

int main() { return 0; }
