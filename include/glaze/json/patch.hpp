// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

// RFC 6902 JSON Patch implementation
// https://datatracker.ietf.org/doc/html/rfc6902

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "glaze/json/generic.hpp"

namespace glz
{
   // Trait to detect any generic_json specialization
   template <class T>
   struct is_generic_json_t : std::false_type
   {};

   template <num_mode Mode, template <class> class MapType>
   struct is_generic_json_t<generic_json<Mode, MapType>> : std::true_type
   {};

   template <class T>
   concept is_generic_json = is_generic_json_t<std::decay_t<T>>::value;

   // RFC 6902 operation types
   enum struct patch_op_type : uint8_t { add, remove, replace, move, copy, test };

   // Single patch operation
   // Uses std::optional for fields that are only present for certain operations:
   // - value: required for add, replace, test
   // - from: required for move, copy
   template <class GenericType = generic>
   struct patch_op_t
   {
      patch_op_type op{};
      std::string path{};
      std::optional<GenericType> value{};
      std::optional<std::string> from{};
   };

   // Backward-compatible aliases
   using patch_op = patch_op_t<>;

   // A patch document is an array of operations
   template <class GenericType = generic>
   using patch_document_t = std::vector<patch_op_t<GenericType>>;

   using patch_document = patch_document_t<>;

   // Options for diff generation
   struct diff_opts
   {
      // Generate move operations when a value is removed and added elsewhere
      // Default: false (only generates add/remove/replace like nlohmann)
      bool detect_moves = false;

      // Generate copy operations when identical values appear in target
      // Default: false
      bool detect_copies = false;

      // For arrays: use LCS (longest common subsequence) for smarter diffs
      // Default: false (simpler index-based comparison)
      bool array_lcs = false;
   };

   // Options for patch application
   struct patch_opts
   {
      // If true, create intermediate objects/arrays for add operations
      // Default: false (RFC 6902 compliant - parent must exist)
      bool create_intermediate = false;

      // If true, rollback all changes on any operation failure
      // Default: true (atomic application)
      // Note: Requires O(n) space and time for backup copy of large documents
      bool atomic = true;

      // How many bytes copy operations may add to the document before the patch is refused with
      // exceeded_max_expansion. Only copy duplicates a subtree, and a copy whose source an earlier
      // copy already grew turns geometric: `copy /a -> /a/k1`, `copy /a -> /a/k2`, ... doubles the
      // document with every operation, so a patch of a few hundred bytes reaches gigabytes and the
      // depth guard sees nothing unusual on the way. A copy is charged the length of every string
      // and key in its source plus patch_node_cost per value. 0 seeds the budget from what the call
      // was handed: the larger of min_patch_expansion_bytes and max_patch_expansion_factor times
      // the cost of the document and the operation values.
      size_t max_expansion_bytes = 0;
   };

   // What each value costs the budget on top of its own text. A nominal figure rather than a sizeof,
   // so that a patch is accepted or refused alike on every platform.
   inline constexpr size_t patch_node_cost = 64;
   // How many times over what it was handed a patch may grow the document. Deliberately loose, since
   // replaying a subtree is the copy feature working as intended and a generated patch that clones a
   // large template into hundreds of entries is ordinary; growth that does not track the input at all
   // is caught by the floor below, not by this factor.
   inline constexpr size_t max_patch_expansion_factor = 64;
   // ...plus a floor, because the factor alone would refuse ordinary patches to small documents. It
   // admits 65536 small values, which cost tens of megabytes in memory rather than gigabytes.
   inline constexpr size_t min_patch_expansion_bytes = 65536 * patch_node_cost;
}

template <>
struct glz::meta<glz::patch_op_type>
{
   using enum glz::patch_op_type;
   static constexpr auto value = enumerate(add, remove, replace, move, copy, test);
};

// "value" is read through a custom setter so that a member which is present and JSON null is kept
// distinct from a member that is absent: GenericType represents null itself, so reading into it
// always engages the optional, while an absent member never calls the setter and stays nullopt.
// Reading straight into std::optional<GenericType> would collapse both cases to nullopt and make
// {"op":"add","path":"/a","value":null} indistinguishable from a malformed operation missing its
// value. The getter hands back the optional so an absent value is still skipped when writing.
template <class GenericType>
struct glz::meta<glz::patch_op_t<GenericType>>
{
   using T = glz::patch_op_t<GenericType>;

   static constexpr auto read_value = [](T& op, GenericType input) { op.value = std::move(input); };
   static constexpr auto write_value = [](const T& op) -> const std::optional<GenericType>& { return op.value; };

   static constexpr auto value =
      glz::object("op", &T::op, "path", &T::path, "value", glz::custom<read_value, write_value>, "from", &T::from);

   // RFC 6902 section 4: every operation carries "op" and "path". "value" and "from" are required
   // only for particular operations, which apply_operation checks, so they are not required here.
   static constexpr bool requires_key(const std::string_view key, const bool) { return key == "op" || key == "path"; }
};

namespace glz
{
   // ============================================================================
   // Helper Functions
   // ============================================================================

   // Escape special characters in JSON Pointer tokens (RFC 6901)
   [[nodiscard]] inline std::string escape_json_ptr(std::string_view token)
   {
      std::string result;
      result.reserve(token.size());
      for (char c : token) {
         if (c == '~')
            result += "~0";
         else if (c == '/')
            result += "~1";
         else
            result += c;
      }
      return result;
   }

   // Unescape JSON Pointer tokens (RFC 6901)
   // Returns error for malformed sequences (e.g., "~" at end, "~2")
   [[nodiscard]] inline expected<std::string, error_ctx> unescape_json_ptr(std::string_view token)
   {
      std::string result;
      result.reserve(token.size());
      for (size_t i = 0; i < token.size(); ++i) {
         if (token[i] == '~') {
            if (i + 1 >= token.size()) {
               return unexpected(error_ctx{0, error_code::invalid_json_pointer});
            }
            if (token[i + 1] == '0') {
               result += '~';
               ++i;
            }
            else if (token[i + 1] == '1') {
               result += '/';
               ++i;
            }
            else {
               return unexpected(error_ctx{0, error_code::invalid_json_pointer});
            }
         }
         else {
            result += token[i];
         }
      }
      return result;
   }

   namespace detail
   {
      template <class T>
      concept generic_number = std::same_as<T, double> || std::same_as<T, int64_t> || std::same_as<T, uint64_t>;

      // Exact: the integer is never rounded to a double, so 2^53 + 1 does not equal 2^53.
      template <std::integral I>
      [[nodiscard]] inline bool integer_equals_double(const I integer, const double number) noexcept
      {
         // The limits below are exact powers of two, and max rounds up to the first value past the type.
         constexpr auto lower = static_cast<double>((std::numeric_limits<I>::min)());
         constexpr auto upper = static_cast<double>((std::numeric_limits<I>::max)());
         if (!(number >= lower && number < upper) || std::trunc(number) != number) {
            return false;
         }
         return static_cast<I>(number) == integer;
      }

      // Generic numbers are held as whichever alternative their text selected, so 1 and 1.0 are different
      // alternatives of the same value.
      template <generic_number A, generic_number B>
      [[nodiscard]] inline bool numbers_equal(const A a, const B b) noexcept
      {
         if constexpr (std::same_as<A, B>) {
            return a == b;
         }
         else if constexpr (std::same_as<A, double>) {
            return integer_equals_double(b, a);
         }
         else if constexpr (std::same_as<B, double>) {
            return integer_equals_double(a, b);
         }
         else {
            return std::cmp_equal(a, b);
         }
      }
   }

   // Deep equality comparison for generic values
   template <class GenericType>
      requires is_generic_json<GenericType>
   [[nodiscard]] bool equal(const GenericType& a, const GenericType& b) noexcept
   {
      if (a.data.index() != b.data.index()) {
         // RFC 6902 section 4.6: numbers are equal when their values are numerically equal
         return std::visit(
            []<class A, class B>(const A& val_a, const B& val_b) -> bool {
               if constexpr (detail::generic_number<A> && detail::generic_number<B>) {
                  return detail::numbers_equal(val_a, val_b);
               }
               else {
                  return false;
               }
            },
            a.data, b.data);
      }

      // After index check, we know both variants hold the same type
      return std::visit(
         [&b](const auto& val_a) -> bool {
            using T = std::decay_t<decltype(val_a)>;
            const auto& val_b = std::get<T>(b.data); // Safe: index check guarantees same type

            if constexpr (std::same_as<T, std::nullptr_t>) {
               return true;
            }
            else if constexpr (std::same_as<T, typename GenericType::array_t>) {
               if (val_a.size() != val_b.size()) return false;
               for (size_t i = 0; i < val_a.size(); ++i) {
                  if (!equal(val_a[i], val_b[i])) return false;
               }
               return true;
            }
            else if constexpr (std::same_as<T, typename GenericType::object_t>) {
               if (val_a.size() != val_b.size()) return false;
               for (const auto& [key, value] : val_a) {
                  auto it = val_b.find(key);
                  if (it == val_b.end()) return false;
                  if (!equal(value, it->second)) return false;
               }
               return true;
            }
            else {
               return val_a == val_b;
            }
         },
         a.data);
   }

   namespace detail
   {
      // Parse a JSON pointer path into parent path and final token
      // Returns {parent_path, token} or error
      [[nodiscard]] inline expected<std::pair<std::string_view, std::string>, error_ctx> split_path(
         std::string_view path)
      {
         if (path.empty()) {
            return std::pair<std::string_view, std::string>{"", ""};
         }

         if (path[0] != '/') {
            return unexpected(error_ctx{0, error_code::invalid_json_pointer});
         }

         auto last_slash = path.rfind('/');
         std::string_view parent = path.substr(0, last_slash);
         std::string_view token_escaped = path.substr(last_slash + 1);

         auto token = unescape_json_ptr(token_escaped);
         if (!token) {
            return unexpected(token.error());
         }

         return std::pair<std::string_view, std::string>{parent, std::move(*token)};
      }
   } // namespace detail

   // Navigate to parent of the target path and return the final key/index
   // Examples:
   //   path=""       → error (root has no parent)
   //   path="/foo"   → returns {&root, "foo"} (root is parent of top-level keys)
   //   path="/a/b"   → returns {&root["a"], "b"}
   template <class GenericType>
      requires is_generic_json<GenericType>
   [[nodiscard]] expected<std::pair<GenericType*, std::string>, error_ctx> navigate_to_parent(GenericType& root,
                                                                                              std::string_view path)
   {
      if (path.empty()) {
         // Empty path refers to root itself, which has no parent
         return unexpected(error_ctx{0, error_code::nonexistent_json_ptr});
      }

      auto split = detail::split_path(path);
      if (!split) {
         return unexpected(split.error());
      }

      auto [parent_path, token] = *split;

      // Determine the parent:
      // - If parent_path is empty (e.g., path="/foo"), the parent is root
      // - Otherwise, navigate to parent_path (e.g., path="/a/b" → navigate to "/a")
      GenericType* parent = nullptr;
      if (parent_path.empty()) {
         parent = &root;
      }
      else {
         parent = navigate_to(&root, parent_path);
      }

      if (!parent) {
         return unexpected(error_ctx{0, error_code::nonexistent_json_ptr});
      }

      return std::pair<GenericType*, std::string>{parent, std::move(token)};
   }

   // Insert a value at a JSON Pointer path
   // If create_intermediate is true, creates intermediate objects as needed (like mkdir -p)
   template <class GenericType>
      requires is_generic_json<GenericType>
   [[nodiscard]] error_ctx insert_at(GenericType& root, std::string_view path, GenericType value,
                                     bool create_intermediate = false)
   {
      // Empty path means replace root
      if (path.empty()) {
         root = std::move(value);
         return {};
      }

      auto nav = navigate_to_parent(root, path);
      if (!nav) {
         if (!create_intermediate) {
            return nav.error();
         }

         // Create intermediate objects along the path
         // Parse path into segments and create missing intermediate objects
         if (path.empty() || path[0] != '/') {
            return error_ctx{0, error_code::invalid_json_pointer};
         }

         GenericType* current = &root;
         std::string_view remaining = path.substr(1); // Skip leading '/'

         while (!remaining.empty()) {
            // Find next '/' or end
            size_t slash_pos = remaining.find('/');
            std::string_view segment_escaped =
               (slash_pos == std::string_view::npos) ? remaining : remaining.substr(0, slash_pos);

            auto segment = unescape_json_ptr(segment_escaped);
            if (!segment) {
               return segment.error();
            }

            bool is_last_segment = (slash_pos == std::string_view::npos);

            if (is_last_segment) {
               // Final segment - insert the value
               if (current->is_null()) {
                  current->data = typename GenericType::object_t{};
               }
               if (current->is_object()) {
                  current->get_object()[*segment] = std::move(value);
                  return {};
               }
               else if (current->is_array()) {
                  auto& arr = current->get_array();
                  if (*segment == "-") {
                     arr.push_back(std::move(value));
                     return {};
                  }
                  auto index_opt = detail::parse_json_ptr_array_index(*segment);
                  if (!index_opt || *index_opt > arr.size()) {
                     return error_ctx{0, error_code::nonexistent_json_ptr};
                  }
                  arr.insert(arr.begin() + static_cast<ptrdiff_t>(*index_opt), std::move(value));
                  return {};
               }
               else {
                  return error_ctx{0, error_code::nonexistent_json_ptr};
               }
            }
            else {
               // Intermediate segment - navigate or create
               if (current->is_null()) {
                  current->data = typename GenericType::object_t{};
               }
               if (current->is_object()) {
                  auto& obj = current->get_object();
                  auto it = obj.find(*segment);
                  if (it == obj.end()) {
                     // Create intermediate object
                     // Note: Use emplace + assignment to avoid brace init creating an array
                     auto [new_it, inserted] = obj.emplace(*segment, GenericType{});
                     new_it->second.data = typename GenericType::object_t{};
                     it = new_it;
                  }
                  current = &it->second;
               }
               else if (current->is_array()) {
                  auto index_opt = detail::parse_json_ptr_array_index(*segment);
                  if (!index_opt) {
                     return error_ctx{0, error_code::nonexistent_json_ptr};
                  }
                  auto& arr = current->get_array();
                  if (*index_opt >= arr.size()) {
                     return error_ctx{0, error_code::nonexistent_json_ptr};
                  }
                  current = &arr[*index_opt];
               }
               else {
                  return error_ctx{0, error_code::nonexistent_json_ptr};
               }

               remaining = remaining.substr(slash_pos + 1);
            }
         }

         return {};
      }

      auto [parent, token] = *nav;

      if (parent->is_object()) {
         auto& obj = parent->get_object();
         obj[token] = std::move(value);
         return {};
      }
      else if (parent->is_array()) {
         auto& arr = parent->get_array();

         // "-" means append
         if (token == "-") {
            arr.push_back(std::move(value));
            return {};
         }

         auto index_opt = detail::parse_json_ptr_array_index(token);
         if (!index_opt) {
            return error_ctx{0, error_code::nonexistent_json_ptr};
         }

         size_t index = *index_opt;
         if (index > arr.size()) {
            return error_ctx{0, error_code::nonexistent_json_ptr};
         }

         arr.insert(arr.begin() + static_cast<ptrdiff_t>(index), std::move(value));
         return {};
      }
      else {
         return error_ctx{0, error_code::nonexistent_json_ptr};
      }
   }

   // Remove a value at a JSON Pointer path
   template <class GenericType>
      requires is_generic_json<GenericType>
   [[nodiscard]] expected<GenericType, error_ctx> remove_at(GenericType& root, std::string_view path)
   {
      if (path.empty()) {
         // Cannot remove root
         return unexpected(error_ctx{0, error_code::nonexistent_json_ptr});
      }

      auto nav = navigate_to_parent(root, path);
      if (!nav) {
         return unexpected(nav.error());
      }

      auto [parent, token] = *nav;

      if (parent->is_object()) {
         auto& obj = parent->get_object();
         auto it = obj.find(token);
         if (it == obj.end()) {
            return unexpected(error_ctx{0, error_code::nonexistent_json_ptr});
         }
         GenericType removed = std::move(it->second);
         obj.erase(it);
         return removed;
      }
      else if (parent->is_array()) {
         auto& arr = parent->get_array();

         auto index_opt = detail::parse_json_ptr_array_index(token);
         if (!index_opt) {
            return unexpected(error_ctx{0, error_code::nonexistent_json_ptr});
         }

         size_t index = *index_opt;
         if (index >= arr.size()) {
            return unexpected(error_ctx{0, error_code::nonexistent_json_ptr});
         }

         GenericType removed = std::move(arr[index]);
         arr.erase(arr.begin() + static_cast<ptrdiff_t>(index));
         return removed;
      }
      else {
         return unexpected(error_ctx{0, error_code::nonexistent_json_ptr});
      }
   }

   // ============================================================================
   // Patch Operations
   // ============================================================================

   namespace detail
   {
      // What a deep copy of value costs the expansion budget: patch_node_cost for every value, plus the
      // bytes of every string and key. Counting values alone would let one long string through at the
      // price of a null. Iterative, since a document that earlier copies deepened can nest further than
      // the readers would have let it.
      template <class GenericType>
         requires is_generic_json<GenericType>
      [[nodiscard]] size_t expansion_cost(const GenericType& value)
      {
         size_t cost = 0;
         std::vector<const GenericType*> stack{&value};
         while (!stack.empty()) {
            const auto* v = stack.back();
            stack.pop_back();
            cost += patch_node_cost;
            if (v->is_string()) {
               cost += v->get_string().size();
            }
            else if (v->is_array()) {
               for (const auto& element : v->get_array()) {
                  stack.push_back(&element);
               }
            }
            else if (v->is_object()) {
               for (const auto& [key, element] : v->get_object()) {
                  cost += key.size();
                  stack.push_back(&element);
               }
            }
         }
         return cost;
      }

      // What copy operations may still add to the document
      struct expansion_budget
      {
         size_t left{};

         [[nodiscard]] bool charge(const size_t cost) noexcept
         {
            if (cost > left) {
               return false;
            }
            left -= cost;
            return true;
         }
      };

      // The budget of a call that names none, seeded from everything it was handed: the document and
      // every operation value, since either may be what a copy duplicates.
      template <class GenericType>
         requires is_generic_json<GenericType>
      [[nodiscard]] size_t default_expansion_bytes(const GenericType& document,
                                                   const patch_document_t<GenericType>& ops)
      {
         size_t given = expansion_cost(document);
         for (const auto& op : ops) {
            if (op.value) {
               given += expansion_cost(*op.value);
            }
         }
         constexpr size_t limit = (std::numeric_limits<size_t>::max)();
         const size_t scaled = given > limit / max_patch_expansion_factor ? limit : given * max_patch_expansion_factor;
         return (std::max)(scaled, min_patch_expansion_bytes);
      }

      // Add operation
      template <class GenericType>
         requires is_generic_json<GenericType>
      [[nodiscard]] error_ctx apply_add(GenericType& doc, std::string_view path, const GenericType& value,
                                        const patch_opts& opts)
      {
         return insert_at(doc, path, value, opts.create_intermediate);
      }

      // Remove operation
      template <class GenericType>
         requires is_generic_json<GenericType>
      [[nodiscard]] error_ctx apply_remove(GenericType& doc, std::string_view path)
      {
         auto result = remove_at(doc, path);
         if (!result) {
            return result.error();
         }
         return {};
      }

      // Replace operation
      template <class GenericType>
         requires is_generic_json<GenericType>
      [[nodiscard]] error_ctx apply_replace(GenericType& doc, std::string_view path, const GenericType& value)
      {
         if (path.empty()) {
            doc = value;
            return {};
         }

         GenericType* target = navigate_to(&doc, path);
         if (!target) {
            return error_ctx{0, error_code::nonexistent_json_ptr};
         }

         *target = value;
         return {};
      }

      // Move operation
      template <class GenericType>
         requires is_generic_json<GenericType>
      [[nodiscard]] error_ctx apply_move(GenericType& doc, std::string_view from, std::string_view path,
                                         const patch_opts& opts)
      {
         // RFC 6902 section 4.4: "from" MUST NOT be a proper prefix of "path", i.e. a location
         // cannot be moved into one of its own children. Moving to the same location is a no-op.
         if (path.size() > from.size() && path.starts_with(from) && path[from.size()] == '/') {
            return error_ctx{0, error_code::syntax_error};
         }

         // Remove from source
         auto removed = remove_at(doc, from);
         if (!removed) {
            return error_ctx{0, error_code::nonexistent_json_ptr};
         }

         // Add to destination
         return insert_at(doc, path, std::move(*removed), opts.create_intermediate);
      }

      // Copy operation
      template <class GenericType>
         requires is_generic_json<GenericType>
      [[nodiscard]] error_ctx apply_copy(GenericType& doc, std::string_view from, std::string_view path,
                                         const patch_opts& opts, expansion_budget& budget)
      {
         const GenericType* source = navigate_to(&doc, from);
         if (!source) {
            return error_ctx{0, error_code::nonexistent_json_ptr};
         }

         // Charged before the insert deep copies the source, so that a source which earlier copies grew
         // is not duplicated once more on the way to being refused.
         if (!budget.charge(expansion_cost(*source))) {
            return error_ctx{0, error_code::exceeded_max_expansion};
         }

         return insert_at(doc, path, *source, opts.create_intermediate);
      }

      // Test operation
      template <class GenericType>
         requires is_generic_json<GenericType>
      [[nodiscard]] error_ctx apply_test(const GenericType& doc, std::string_view path, const GenericType& expected)
      {
         if (path.empty()) {
            if (!equal(doc, expected)) {
               return error_ctx{0, error_code::patch_test_failed};
            }
            return {};
         }

         const GenericType* target = navigate_to(&doc, path);
         if (!target) {
            return error_ctx{0, error_code::nonexistent_json_ptr};
         }

         if (!equal(*target, expected)) {
            return error_ctx{0, error_code::patch_test_failed};
         }

         return {};
      }

      // Apply a single patch operation
      template <class GenericType>
         requires is_generic_json<GenericType>
      [[nodiscard]] error_ctx apply_operation(GenericType& doc, const patch_op_t<GenericType>& op,
                                              const patch_opts& opts, expansion_budget& budget)
      {
         switch (op.op) {
         case patch_op_type::add:
            if (!op.value) {
               return error_ctx{0, error_code::missing_key};
            }
            return apply_add(doc, op.path, *op.value, opts);

         case patch_op_type::remove:
            return apply_remove(doc, op.path);

         case patch_op_type::replace:
            if (!op.value) {
               return error_ctx{0, error_code::missing_key};
            }
            return apply_replace(doc, op.path, *op.value);

         case patch_op_type::move:
            if (!op.from) {
               return error_ctx{0, error_code::missing_key};
            }
            return apply_move(doc, *op.from, op.path, opts);

         case patch_op_type::copy:
            if (!op.from) {
               return error_ctx{0, error_code::missing_key};
            }
            return apply_copy(doc, *op.from, op.path, opts, budget);

         case patch_op_type::test:
            if (!op.value) {
               return error_ctx{0, error_code::missing_key};
            }
            return apply_test(doc, op.path, *op.value);

         default:
            return error_ctx{0, error_code::syntax_error};
         }
      }
   } // namespace detail

   // ============================================================================
   // Diff Algorithm
   // ============================================================================

   namespace detail
   {
      // Note: diff_opts (detect_moves, detect_copies, array_lcs) are reserved for future implementation.
      // Currently only generates add/remove/replace operations (like nlohmann/json default behavior).
      template <class GenericType>
         requires is_generic_json<GenericType>
      void diff_impl(const GenericType& source, const GenericType& target, const std::string& path,
                     patch_document_t<GenericType>& ops, [[maybe_unused]] const diff_opts& opts)
      {
         // Different types -> replace
         if (source.data.index() != target.data.index()) {
            ops.push_back({patch_op_type::replace, path, target, std::nullopt});
            return;
         }

         std::visit(
            [&](const auto& src_val) {
               using T = std::decay_t<decltype(src_val)>;

               if constexpr (std::same_as<T, std::nullptr_t>) {
                  // Both null, nothing to do
               }
               else if constexpr (std::same_as<T, typename GenericType::object_t>) {
                  const auto& src_obj = src_val;
                  const auto& tgt_obj = std::get<typename GenericType::object_t>(target.data);

                  // Keys removed from source
                  for (const auto& [key, value] : src_obj) {
                     if (tgt_obj.find(key) == tgt_obj.end()) {
                        ops.push_back(
                           {patch_op_type::remove, path + "/" + escape_json_ptr(key), std::nullopt, std::nullopt});
                     }
                  }

                  // Keys added or modified
                  for (const auto& [key, tgt_value] : tgt_obj) {
                     std::string child_path = path + "/" + escape_json_ptr(key);
                     auto it = src_obj.find(key);
                     if (it == src_obj.end()) {
                        ops.push_back({patch_op_type::add, child_path, tgt_value, std::nullopt});
                     }
                     else {
                        diff_impl(it->second, tgt_value, child_path, ops, opts);
                     }
                  }
               }
               else if constexpr (std::same_as<T, typename GenericType::array_t>) {
                  const auto& src_arr = src_val;
                  const auto& tgt_arr = std::get<typename GenericType::array_t>(target.data);

                  size_t min_len = (std::min)(src_arr.size(), tgt_arr.size());

                  // Compare common elements
                  for (size_t i = 0; i < min_len; ++i) {
                     std::string child_path = path + "/" + std::to_string(i);
                     diff_impl(src_arr[i], tgt_arr[i], child_path, ops, opts);
                  }

                  // Target has more elements -> add
                  if (tgt_arr.size() > src_arr.size()) {
                     for (size_t i = min_len; i < tgt_arr.size(); ++i) {
                        std::string child_path = path + "/" + std::to_string(i);
                        ops.push_back({patch_op_type::add, child_path, tgt_arr[i], std::nullopt});
                     }
                  }
                  // Source has more elements -> remove from end to start
                  // IMPORTANT: We iterate backward (highest index first) so that when
                  // the patch is applied, removing element N doesn't shift the indices
                  // of elements we still need to remove (N-1, N-2, etc.)
                  else if (src_arr.size() > tgt_arr.size()) {
                     for (size_t i = src_arr.size(); i > min_len; --i) {
                        std::string child_path = path + "/" + std::to_string(i - 1);
                        ops.push_back({patch_op_type::remove, child_path, std::nullopt, std::nullopt});
                     }
                  }
               }
               else {
                  // All scalar types: double, int64_t, uint64_t, string, bool
                  const auto& tgt_val = std::get<T>(target.data);
                  if (src_val != tgt_val) {
                     ops.push_back({patch_op_type::replace, path, target, std::nullopt});
                  }
               }
            },
            source.data);
      }
   } // namespace detail

   // ============================================================================
   // Main API Functions
   // ============================================================================

   // Generate a patch document that transforms 'source' into 'target'
   template <class GenericType>
      requires is_generic_json<GenericType>
   [[nodiscard]] expected<patch_document_t<GenericType>, error_ctx> diff(const GenericType& source,
                                                                         const GenericType& target, diff_opts opts = {})
   {
      patch_document_t<GenericType> ops;
      detail::diff_impl(source, target, "", ops, opts);
      return ops;
   }

   // Apply a patch document to a JSON value (in-place modification)
   template <class GenericType>
      requires is_generic_json<GenericType>
   [[nodiscard]] error_ctx patch(GenericType& document, const patch_document_t<GenericType>& ops, patch_opts opts = {})
   {
      detail::expansion_budget budget{opts.max_expansion_bytes ? opts.max_expansion_bytes
                                                               : detail::default_expansion_bytes(document, ops)};

      if (opts.atomic) {
         // Deep copy for rollback
         GenericType backup = document;

         for (const auto& op : ops) {
            auto ec = detail::apply_operation(document, op, opts, budget);
            if (ec) {
               document = std::move(backup); // Rollback
               return ec;
            }
         }
      }
      else {
         for (const auto& op : ops) {
            auto ec = detail::apply_operation(document, op, opts, budget);
            if (ec) {
               return ec;
            }
         }
      }
      return {};
   }

   // Apply a patch document, returning a new value (non-mutating)
   template <class GenericType>
      requires is_generic_json<GenericType>
   [[nodiscard]] expected<GenericType, error_ctx> patched(const GenericType& document,
                                                          const patch_document_t<GenericType>& ops,
                                                          patch_opts opts = {})
   {
      GenericType result = document;
      opts.atomic = false; // No need for atomic since we're working on a copy
      auto ec = patch(result, ops, opts);
      if (ec) {
         return unexpected(ec);
      }
      return result;
   }

   // Convenience overload for JSON string input
   template <class GenericType = generic>
      requires is_generic_json<GenericType>
   [[nodiscard]] expected<patch_document_t<GenericType>, error_ctx> diff(std::string_view source_json,
                                                                         std::string_view target_json,
                                                                         diff_opts opts = {})
   {
      auto source = read_json<GenericType>(source_json);
      if (!source) {
         return unexpected(source.error());
      }

      auto target = read_json<GenericType>(target_json);
      if (!target) {
         return unexpected(target.error());
      }

      return diff(*source, *target, opts);
   }

   // Convenience overload for JSON string patch application
   template <class GenericType = generic>
      requires is_generic_json<GenericType>
   [[nodiscard]] expected<std::string, error_ctx> patch_json(std::string_view document_json,
                                                             std::string_view patch_json_str, patch_opts opts = {})
   {
      auto document = read_json<GenericType>(document_json);
      if (!document) {
         return unexpected(document.error());
      }

      // RFC 6902 section 4: "op" and "path" are required on every operation, and members that are
      // not explicitly defined for an operation are ignored. error_on_missing_keys requires exactly
      // the non-nullable members, which are "op" and "path"; "value" and "from" stay optional.
      // (glz::opts is qualified because the patch_opts parameter above is named opts)
      constexpr glz::opts read_opts{.error_on_unknown_keys = false, .error_on_missing_keys = true};
      patch_document_t<GenericType> ops{};
      if (const auto ec = read<read_opts>(ops, patch_json_str); ec) {
         return unexpected(ec);
      }

      auto ec = patch(*document, ops, opts);
      if (ec) {
         return unexpected(ec);
      }

      return write_json(*document);
   }

   // ============================================================================
   // RFC 7386 JSON Merge Patch
   // https://datatracker.ietf.org/doc/html/rfc7386
   // ============================================================================

   namespace detail
   {
      // Recursive merge patch implementation
      // Modifies target in-place according to RFC 7386 algorithm
      template <class GenericType>
         requires is_generic_json<GenericType>
      [[nodiscard]] error_ctx apply_merge_patch_impl(GenericType& target, const GenericType& patch, uint32_t depth = 0)
      {
         if (depth >= max_recursive_depth_limit) [[unlikely]] {
            return error_ctx{0, error_code::exceeded_max_recursive_depth};
         }

         if (patch.is_object()) {
            // If target is not an object, replace with empty object
            if (!target.is_object()) {
               target.data = typename GenericType::object_t{};
            }

            auto& target_obj = target.get_object();
            const auto& patch_obj = patch.get_object();

            for (const auto& [key, value] : patch_obj) {
               if (value.is_null()) {
                  // Null means remove
                  target_obj.erase(key);
               }
               else if (value.is_object()) {
                  // Recursively merge objects
                  // Use try_emplace to avoid double lookup
                  auto [it, inserted] = target_obj.try_emplace(key, GenericType{});
                  auto ec = apply_merge_patch_impl(it->second, value, depth + 1);
                  if (ec) {
                     return ec;
                  }
               }
               else {
                  // Non-object value - direct assignment (no recursion needed)
                  target_obj[key] = value;
               }
            }
         }
         else {
            // Non-object patch replaces target entirely
            target = patch;
         }

         return {};
      }

      // Merge diff implementation - generates a merge patch from source to target
      template <class GenericType>
         requires is_generic_json<GenericType>
      void merge_diff_impl(const GenericType& source, const GenericType& target, GenericType& patch)
      {
         // If types differ or source is not an object, return target as patch
         if (!source.is_object() || !target.is_object()) {
            patch = target;
            return;
         }

         // Both are objects - compute diff
         patch.data = typename GenericType::object_t{};
         auto& patch_obj = patch.get_object();
         const auto& source_obj = source.get_object();
         const auto& target_obj = target.get_object();

         // Check for removed keys (in source but not in target)
         for (const auto& [key, value] : source_obj) {
            if (target_obj.find(key) == target_obj.end()) {
               // Key was removed - emit null
               patch_obj.emplace(key, nullptr);
            }
         }

         // Check for added or modified keys
         for (const auto& [key, target_value] : target_obj) {
            auto source_it = source_obj.find(key);
            if (source_it == source_obj.end()) {
               // Key was added
               patch_obj.emplace(key, target_value);
            }
            else if (!equal(source_it->second, target_value)) {
               // Key was modified
               if (source_it->second.is_object() && target_value.is_object()) {
                  // Both objects - recurse
                  GenericType child_patch;
                  merge_diff_impl(source_it->second, target_value, child_patch);
                  patch_obj.emplace(key, std::move(child_patch));
               }
               else {
                  // Different types or non-objects - replace
                  patch_obj.emplace(key, target_value);
               }
            }
            // If equal, no patch entry needed
         }
      }
   } // namespace detail

   // ============================================================================
   // Merge Patch API Functions
   // ============================================================================

   // Apply a merge patch to a JSON value (in-place modification)
   // Note: Uses template parameter to prevent ambiguity with string_view overload
   // (string literals would otherwise match both const generic& and string_view)
   template <class GenericType, class G>
      requires(is_generic_json<GenericType> && std::same_as<std::remove_cvref_t<G>, GenericType>)
   [[nodiscard]] inline error_ctx merge_patch(GenericType& target, G&& patch)
   {
      return detail::apply_merge_patch_impl(target, patch);
   }

   // Apply a merge patch, returning a new value (non-mutating)
   template <class GenericType, class G>
      requires(is_generic_json<GenericType> && std::same_as<std::remove_cvref_t<G>, GenericType>)
   [[nodiscard]] inline expected<GenericType, error_ctx> merge_patched(const GenericType& target, G&& patch)
   {
      GenericType result = target;
      auto ec = merge_patch(result, std::forward<G>(patch));
      if (ec) {
         return unexpected(ec);
      }
      return result;
   }

   // Convenience overload: apply merge patch from JSON string
   template <class GenericType>
      requires is_generic_json<GenericType>
   [[nodiscard]] inline error_ctx merge_patch(GenericType& target, std::string_view patch_json)
   {
      auto patch = read_json<GenericType>(patch_json);
      if (!patch) {
         return patch.error();
      }
      return merge_patch(target, *patch);
   }

   // Convenience overload: apply merge patch from JSON strings, return JSON string
   template <class GenericType = generic>
      requires is_generic_json<GenericType>
   [[nodiscard]] inline expected<std::string, error_ctx> merge_patch_json(std::string_view target_json,
                                                                          std::string_view patch_json)
   {
      auto target = read_json<GenericType>(target_json);
      if (!target) {
         return unexpected(target.error());
      }

      auto patch = read_json<GenericType>(patch_json);
      if (!patch) {
         return unexpected(patch.error());
      }

      auto ec = merge_patch(*target, *patch);
      if (ec) {
         return unexpected(ec);
      }

      return write_json(*target);
   }

   // Convenience overload: apply merge patch from JSON strings, return generic
   template <class GenericType = generic>
      requires is_generic_json<GenericType>
   [[nodiscard]] inline expected<GenericType, error_ctx> merge_patched(std::string_view target_json,
                                                                       std::string_view patch_json)
   {
      auto target = read_json<GenericType>(target_json);
      if (!target) {
         return unexpected(target.error());
      }

      auto patch = read_json<GenericType>(patch_json);
      if (!patch) {
         return unexpected(patch.error());
      }

      auto ec = merge_patch(*target, *patch);
      if (ec) {
         return unexpected(ec);
      }

      return *target;
   }

   // Generate a merge patch that transforms 'source' into 'target'
   // Note: Due to null semantics, this cannot perfectly round-trip if
   // the target contains explicit null values (they would be interpreted as removals)
   template <class GenericType>
      requires is_generic_json<GenericType>
   [[nodiscard]] inline expected<GenericType, error_ctx> merge_diff(const GenericType& source,
                                                                    const GenericType& target)
   {
      GenericType patch;
      detail::merge_diff_impl(source, target, patch);
      return patch;
   }

   // Convenience overload: generate merge patch from JSON strings, return JSON string
   template <class GenericType = generic>
      requires is_generic_json<GenericType>
   [[nodiscard]] inline expected<std::string, error_ctx> merge_diff_json(std::string_view source_json,
                                                                         std::string_view target_json)
   {
      auto source = read_json<GenericType>(source_json);
      if (!source) {
         return unexpected(source.error());
      }

      auto target = read_json<GenericType>(target_json);
      if (!target) {
         return unexpected(target.error());
      }

      auto patch = merge_diff(*source, *target);
      if (!patch) {
         return unexpected(patch.error());
      }

      return write_json(*patch);
   }

   // ============================================================================
   // Struct/Type-based Merge Patch API
   // ============================================================================

   // Concept to check if a type is not a generic_json specialization (to avoid ambiguous overloads)
   template <class T>
   concept not_generic = !is_generic_json<std::decay_t<T>>;

   // Concept to check if a type is a struct/class suitable for merge patching
   // (excludes generic and string-like types to avoid ambiguous overloads)
   template <class T>
   concept merge_patch_struct =
      not_generic<T> && !std::convertible_to<T, std::string_view> && !std::is_array_v<std::remove_cvref_t<T>>;

   // Apply a merge patch to a C++ struct/type (in-place modification)
   // Glaze's read_json already has merge-patch semantics: it only updates fields
   // present in the source and leaves other fields unchanged.
   // Note: Uses template parameter G constrained to generic_json to prevent implicit conversion
   // from string literals (which would cause ambiguity with the string_view overload)
   template <class T, class G>
      requires(merge_patch_struct<T> && is_generic_json<std::remove_cvref_t<G>>)
   [[nodiscard]] inline error_ctx merge_patch(T& target, G&& patch)
   {
      // Glaze can read directly from generic into structs, updating only fields present
      return read_json(target, patch);
   }

   // Apply a merge patch from JSON string to a C++ struct/type
   // Glaze's read_json already has merge-patch semantics: it only updates fields
   // present in the JSON and leaves other fields unchanged.
   template <class T>
      requires(merge_patch_struct<T>)
   [[nodiscard]] inline error_ctx merge_patch(T& target, std::string_view patch_json)
   {
      // Direct read - Glaze only updates fields present in the JSON
      return read_json(target, patch_json);
   }

   // Apply a merge patch, returning a new struct (non-mutating)
   // Note: Uses template parameter G constrained to generic_json to prevent implicit conversion
   // from string literals (which would cause ambiguity with the string_view overload)
   template <class T, class G>
      requires(merge_patch_struct<T> && std::is_default_constructible_v<T> && is_generic_json<std::remove_cvref_t<G>>)
   [[nodiscard]] inline expected<T, error_ctx> merge_patched(const T& target, G&& patch)
   {
      T result = target;
      auto ec = merge_patch(result, std::forward<G>(patch));
      if (ec) {
         return unexpected(ec);
      }
      return result;
   }

   // Apply a merge patch from JSON string, returning a new struct (non-mutating)
   template <class T>
      requires(merge_patch_struct<T> && std::is_default_constructible_v<T>)
   [[nodiscard]] inline expected<T, error_ctx> merge_patched(const T& target, std::string_view patch_json)
   {
      T result = target;
      auto ec = read_json(result, patch_json);
      if (ec) {
         return unexpected(ec);
      }
      return result;
   }

   // Generate a merge patch that transforms one struct into another
   template <class T, class GenericType = generic>
      requires(merge_patch_struct<T> && is_generic_json<GenericType>)
   [[nodiscard]] inline expected<GenericType, error_ctx> merge_diff(const T& source, const T& target)
   {
      // Serialize both to JSON then to generic
      auto source_json = write_json(source);
      if (!source_json) {
         return unexpected(source_json.error());
      }
      auto source_generic = read_json<GenericType>(*source_json);
      if (!source_generic) {
         return unexpected(source_generic.error());
      }

      auto target_json = write_json(target);
      if (!target_json) {
         return unexpected(target_json.error());
      }
      auto target_generic = read_json<GenericType>(*target_json);
      if (!target_generic) {
         return unexpected(target_generic.error());
      }

      return merge_diff(*source_generic, *target_generic);
   }

   // Generate a merge patch between two structs, return as JSON string
   template <class T>
      requires(merge_patch_struct<T>)
   [[nodiscard]] inline expected<std::string, error_ctx> merge_diff_json(const T& source, const T& target)
   {
      auto patch = merge_diff(source, target);
      if (!patch) {
         return unexpected(patch.error());
      }
      return write_json(*patch);
   }
}
