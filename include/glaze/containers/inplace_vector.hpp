// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <algorithm>
#include <compare>
#include <cstddef>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <new>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "glaze/core/feature_test.hpp"
#include "glaze/util/attributes.hpp"

#ifndef GLZ_THROW_OR_ABORT
#if __cpp_exceptions
#define GLZ_THROW_OR_ABORT(EXC) (throw(EXC))
#define GLZ_NOEXCEPT noexcept(false)
#else
#include <cstdlib> // for std::abort
#define GLZ_THROW_OR_ABORT(EXC) (std::abort())
#define GLZ_NOEXCEPT noexcept(true)
#endif
#endif

namespace glz
{
   namespace detail::inplace_vector
   {
      template <class T, size_t N>
      struct byte_storage
      {
         alignas(T) unsigned char storage[sizeof(T) * N];
         size_t size_ = 0;
         constexpr T* data_ptr() noexcept { return std::launder(reinterpret_cast<T*>(storage)); }
         constexpr const T* data_ptr() const noexcept { return std::launder(reinterpret_cast<const T*>(storage)); }
         constexpr size_t storage_size() const noexcept { return size_; }
         constexpr void set_storage_size(size_t new_size) noexcept { size_ = new_size; }
      };

      template <class T>
      struct zero_storage
      {
         constexpr T* data_ptr() noexcept { return nullptr; }
         constexpr const T* data_ptr() const noexcept { return nullptr; }
         constexpr size_t storage_size() const noexcept { return 0; }
         constexpr void set_storage_size(size_t) noexcept {};
      };

      template <class T, size_t N>
      using storage_type = std::conditional_t<N == 0, zero_storage<T>, byte_storage<T, N>>;

      template <class T, size_t N>
      class inplace_vector_base : protected storage_type<T, N>
      {
        protected:
         using storage_t = storage_type<T, N>;

         using storage_t::data_ptr;
         using storage_t::set_storage_size;
         using storage_t::storage_size;

        public:
         using value_type = T;
         using pointer = T*;
         using const_pointer = const T*;
         using reference = value_type&;
         using const_reference = const value_type&;
         using size_type = size_t;
         using difference_type = std::ptrdiff_t;
         using iterator = T*;
         using const_iterator = const T*;
         using reverse_iterator = std::reverse_iterator<iterator>;
         using const_reverse_iterator = std::reverse_iterator<const_iterator>;

        protected:
         // Helper to destroy a range of elements
         constexpr void destroy_range(size_type start, size_type end) noexcept
         {
            if constexpr (!std::is_trivially_destructible_v<T>) {
               for (size_type i = start; i < end; ++i) {
                  std::destroy_at(this->data_ptr() + i);
               }
            }
         }

         // Replaces the contents with the n elements starting at first, for the assignment operators. Live elements are
         // assigned over and the remainder is constructed or destroyed. Pass move iterators to move the source
         // elements.
         template <class InputIt>
         constexpr void assign_n(InputIt first, size_type n)
         {
            const size_type old_size = storage_size();
            const size_type common = (std::min)(n, old_size);
            for (size_type i = 0; i < common; ++i, ++first) {
               this->data_ptr()[i] = *first;
            }
            if (n > old_size) {
               // uninitialized_copy_n destroys what it built if a constructor throws, leaving old_size intact
               std::uninitialized_copy_n(first, n - old_size, this->data_ptr() + old_size);
            }
            else {
               destroy_range(n, old_size);
            }
            set_storage_size(n);
         }

        public:
         // Constructors

         constexpr inplace_vector_base() noexcept = default;

         // Trivially copyable copy constructor
         constexpr inplace_vector_base(const inplace_vector_base& other)
            requires std::is_trivially_copyable_v<T>
         = default;

         // Non-trivially copyable copy constructor
         constexpr inplace_vector_base(const inplace_vector_base& other)
            requires(!std::is_trivially_copyable_v<T>)
         {
            // Construct directly: copy construction must not require T to be assignable
            std::uninitialized_copy_n(other.begin(), other.storage_size(), this->data_ptr());
            set_storage_size(other.storage_size());
         }

         // Trivially copyable move constructor
         constexpr inplace_vector_base(inplace_vector_base&& other) noexcept(N == 0 ||
                                                                             std::is_nothrow_move_constructible_v<T>)
            requires std::is_trivially_copyable_v<T>
         = default;

         // Non-trivially copyable move constructor
         constexpr inplace_vector_base(inplace_vector_base&& other) noexcept(N == 0 ||
                                                                             std::is_nothrow_move_constructible_v<T>)
            requires(!std::is_trivially_copyable_v<T>)
         {
            // Construct directly: move construction must not require T to be assignable
            std::uninitialized_copy_n(std::make_move_iterator(other.begin()), other.storage_size(), this->data_ptr());
            set_storage_size(other.storage_size());
            other.clear();
         }

         // Trivially destructible destructor
         constexpr ~inplace_vector_base()
            requires std::is_trivially_destructible_v<T>
         = default;

         // Non-trivially destructible destructor
         constexpr ~inplace_vector_base()
            requires(!std::is_trivially_destructible_v<T>)
         {
            destroy_range(0, storage_size());
         }

         // Trivially copyable copy assignment
         constexpr inplace_vector_base& operator=(const inplace_vector_base& other)
            requires std::is_trivially_copyable_v<T>
         = default;

         // Non-trivially copyable copy assignment
         constexpr inplace_vector_base& operator=(const inplace_vector_base& other)
            requires(!std::is_trivially_copyable_v<T>)
         {
            if (this != &other) {
               assign_n(other.begin(), other.storage_size());
            }
            return *this;
         }

         // Trivially copyable move assignment
         constexpr inplace_vector_base& operator=(inplace_vector_base&& other) noexcept(
            N == 0 || (std::is_nothrow_move_assignable_v<T> && std::is_nothrow_move_constructible_v<T>))
            requires std::is_trivially_copyable_v<T>
         = default;

         // Non-trivially copyable move assignment
         constexpr inplace_vector_base& operator=(inplace_vector_base&& other) noexcept(
            N == 0 || (std::is_nothrow_move_assignable_v<T> && std::is_nothrow_move_constructible_v<T>))
            requires(!std::is_trivially_copyable_v<T>)
         {
            if (this != &other) {
               assign_n(std::make_move_iterator(other.begin()), other.storage_size());
               other.clear();
            }
            return *this;
         }

         // Iterators
         constexpr iterator begin() noexcept { return this->data_ptr(); }

         constexpr const_iterator begin() const noexcept { return this->data_ptr(); }

         constexpr iterator end() noexcept { return this->data_ptr() + storage_size(); }

         constexpr const_iterator end() const noexcept { return this->data_ptr() + storage_size(); }

         constexpr reverse_iterator rbegin() noexcept { return reverse_iterator(end()); }

         constexpr const_reverse_iterator rbegin() const noexcept { return const_reverse_iterator(end()); }

         constexpr reverse_iterator rend() noexcept { return reverse_iterator(begin()); }

         constexpr const_reverse_iterator rend() const noexcept { return const_reverse_iterator(begin()); }

         constexpr const_iterator cbegin() const noexcept { return begin(); }

         constexpr const_iterator cend() const noexcept { return end(); }

         constexpr const_reverse_iterator crbegin() const noexcept { return rbegin(); }

         constexpr const_reverse_iterator crend() const noexcept { return rend(); }

         // Capacity
         constexpr bool empty() const noexcept { return storage_size() == 0; }

         constexpr size_type size() const noexcept { return storage_size(); }

         static constexpr size_type max_size() noexcept { return N; }

         static constexpr size_type capacity() noexcept { return N; }

         static constexpr void shrink_to_fit() noexcept
         {
            // No-op for inplace_vector since capacity is fixed
         }

         // Element access
         constexpr reference operator[](size_type n) { return this->data_ptr()[n]; }

         constexpr const_reference operator[](size_type n) const { return this->data_ptr()[n]; }

         constexpr reference front() { return this->data_ptr()[0]; }

         constexpr const_reference front() const { return this->data_ptr()[0]; }

         constexpr reference back() { return this->data_ptr()[storage_size() - 1]; }

         constexpr const_reference back() const { return this->data_ptr()[storage_size() - 1]; }

         constexpr T* data() noexcept { return this->data_ptr(); }

         constexpr const T* data() const noexcept { return this->data_ptr(); }

         // Standard modifiers
         constexpr void pop_back()
         {
            std::destroy_at(&back());
            set_storage_size(storage_size() - 1);
         }

         // Fallible APIs
         //
         // C++26 P3981 changed the return type of try_emplace_back / try_push_back
         // from T* (C++23) to std::optional<T&>. We emit the matching shape when the
         // stdlib provides std::optional<T&> (gated by GLZ_HAS_OPTIONAL_REF), and fall
         // back to T* otherwise. Both spellings are contextually convertible to bool
         // and support operator* / operator->, so the unchecked_* wrappers below work
         // unchanged.
#if GLZ_HAS_OPTIONAL_REF
         using try_emplace_back_result = std::optional<T&>;
#else
         using try_emplace_back_result = T*;
#endif

         template <class... Args>
         constexpr try_emplace_back_result try_emplace_back(Args&&... args)
            requires(std::constructible_from<T, Args...>)
         {
            if (storage_size() >= N) {
#if GLZ_HAS_OPTIONAL_REF
               return std::nullopt;
#else
               return nullptr;
#endif
            }

            std::construct_at(this->data_ptr() + storage_size(), std::forward<Args>(args)...);
            set_storage_size(storage_size() + 1);
#if GLZ_HAS_OPTIONAL_REF
            return std::optional<T&>{back()};
#else
            return &back();
#endif
         }

         constexpr try_emplace_back_result try_push_back(const T& x)
         {
            if (storage_size() >= N) {
#if GLZ_HAS_OPTIONAL_REF
               return std::nullopt;
#else
               return nullptr;
#endif
            }

            if constexpr (std::is_trivially_copyable_v<T>) {
               std::memcpy(this->data_ptr() + storage_size(), &x, sizeof(T));
            }
            else {
               std::construct_at(this->data_ptr() + storage_size(), x);
            }
            set_storage_size(storage_size() + 1);
#if GLZ_HAS_OPTIONAL_REF
            return std::optional<T&>{back()};
#else
            return &back();
#endif
         }

         constexpr try_emplace_back_result try_push_back(T&& x)
         {
            if (storage_size() >= N) {
#if GLZ_HAS_OPTIONAL_REF
               return std::nullopt;
#else
               return nullptr;
#endif
            }

            std::construct_at(this->data_ptr() + storage_size(), std::move(x));
            set_storage_size(storage_size() + 1);
#if GLZ_HAS_OPTIONAL_REF
            return std::optional<T&>{back()};
#else
            return &back();
#endif
         }

         template <std::ranges::input_range R>
            requires std::convertible_to<std::ranges::range_reference_t<R>, T>
         constexpr auto try_append_range(R&& rg) -> std::ranges::borrowed_iterator_t<R>
         {
            auto it = std::ranges::begin(rg);
            const auto end = std::ranges::end(rg);
            for (; storage_size() != N && it != end; ++it) {
               try_emplace_back(*it);
            }
            return it;
         }

         // Unchecked APIs
         //
         // The element is bound to a reference before it is returned. In C++26 the try_* functions
         // return std::optional<T&>, and Clang can reject `return *try_push_back(x);` as a reference
         // to that temporary, although it refers to the stored element.
         template <class... Args>
         constexpr reference unchecked_emplace_back(Args&&... args)
         {
            auto result = try_emplace_back(std::forward<Args>(args)...);
            reference element = *result;
            return element;
         }

         constexpr reference unchecked_push_back(const T& x)
         {
            auto result = try_push_back(x);
            reference element = *result;
            return element;
         }

         constexpr reference unchecked_push_back(T&& x)
         {
            auto result = try_push_back(std::move(x));
            reference element = *result;
            return element;
         }

         // Erase operations
         constexpr iterator erase(const_iterator position) { return erase(position, position + 1); }

         constexpr iterator erase(const_iterator first, const_iterator last)
         {
            const auto first_idx = static_cast<size_type>(first - cbegin());
            const auto last_idx = static_cast<size_type>(last - cbegin());
            const size_type count = last_idx - first_idx;
            if (count == 0) return begin() + first_idx;

            const size_type old_size = storage_size();
            if constexpr (std::is_trivially_copyable_v<T> && std::is_trivially_destructible_v<T>) {
               if (last_idx < old_size) {
                  std::memmove(this->data_ptr() + first_idx, this->data_ptr() + last_idx,
                               (old_size - last_idx) * sizeof(T));
               }
            }
            else {
               // Shift the tail left over the erased elements, then destroy the moved-from leftovers at the end.
               // Every element stays alive until it is destroyed exactly once.
               std::move(begin() + last_idx, end(), begin() + first_idx);
               destroy_range(old_size - count, old_size);
            }

            set_storage_size(old_size - count);
            return begin() + first_idx;
         }

         constexpr void clear() noexcept
         {
            destroy_range(0, storage_size());
            set_storage_size(0);
         }

         constexpr void swap(inplace_vector_base& x) noexcept(N == 0 || (std::is_nothrow_swappable_v<T> &&
                                                                         std::is_nothrow_move_constructible_v<T>))
         {
            if constexpr (N == 0) {
               // Both vectors are always empty and own no storage
               (void)x;
            }
            else if constexpr (std::is_trivially_copyable_v<T>) {
               if (this == &x) return;
               // For trivially copyable types, we can use a temporary buffer
               alignas(T) unsigned char temp[sizeof(T) * N];
               const size_type my_size = storage_size();
               std::memcpy(temp, data_ptr(), my_size * sizeof(T));
               std::memcpy(data_ptr(), x.data_ptr(), x.storage_size() * sizeof(T));
               std::memcpy(x.data_ptr(), temp, my_size * sizeof(T));
               set_storage_size(x.storage_size());
               x.set_storage_size(my_size);
            }
            else {
               if (this == &x) return;
               inplace_vector_base* longer = this;
               inplace_vector_base* shorter = &x;
               if (shorter->storage_size() > longer->storage_size()) {
                  std::swap(longer, shorter);
               }
               const size_type short_size = shorter->storage_size();
               const size_type long_size = longer->storage_size();

               for (size_type i = 0; i < short_size; ++i) {
                  std::ranges::swap(this->data_ptr()[i], x.data_ptr()[i]);
               }

               // Move the excess elements across one at a time, growing the shorter vector as each is built, so a
               // throwing move constructor leaves both vectors valid
               for (size_type i = short_size; i < long_size; ++i) {
                  std::construct_at(shorter->data_ptr() + i, std::move(longer->data_ptr()[i]));
                  shorter->set_storage_size(i + 1);
               }
               longer->destroy_range(short_size, long_size);
               longer->set_storage_size(short_size);
            }
         }

         // Comparison operators
         friend constexpr bool operator==(const inplace_vector_base& lhs, const inplace_vector_base& rhs)
         {
            if constexpr (N == 0) {
               return true; // Both are inplace_vector<T, 0>, always empty and thus equal.
            }
            else {
               if (lhs.storage_size() != rhs.storage_size()) return false;

               if constexpr (std::is_trivially_copyable_v<T>) {
                  return std::memcmp(lhs.data_ptr(), rhs.data_ptr(), lhs.storage_size() * sizeof(T)) == 0;
               }
               else {
                  return std::equal(lhs.begin(), lhs.end(), rhs.begin());
               }
            }
         }

         friend constexpr auto operator<=>(const inplace_vector_base& lhs, const inplace_vector_base& rhs)
         {
            return std::lexicographical_compare_three_way(lhs.begin(), lhs.end(), rhs.begin(), rhs.end(),
                                                          std::compare_three_way{});
         }
      };

   }

   // Non-member functions
   template <class T, size_t N>
   constexpr void swap(detail::inplace_vector::inplace_vector_base<T, N>& x,
                       detail::inplace_vector::inplace_vector_base<T, N>& y) noexcept(noexcept(x.swap(y)))
   {
      x.swap(y);
   }

   template <class T, size_t N, class U>
   constexpr typename detail::inplace_vector::inplace_vector_base<T, N>::size_type erase(
      detail::inplace_vector::inplace_vector_base<T, N>& c, const U& value)
   {
      auto it = std::remove(c.begin(), c.end(), value);
      auto r = c.end() - it;
      c.erase(it, c.end());
      return r;
   }

   template <class T, size_t N, class Predicate>
   constexpr typename detail::inplace_vector::inplace_vector_base<T, N>::size_type erase_if(
      detail::inplace_vector::inplace_vector_base<T, N>& c, Predicate pred)
   {
      auto it = std::remove_if(c.begin(), c.end(), pred);
      auto r = c.end() - it;
      c.erase(it, c.end());
      return r;
   }

   template <class T, size_t N>
   class inplace_vector : public detail::inplace_vector::inplace_vector_base<T, N>
   {
     public:
      // types
      using value_type = T;
      using pointer = T*;
      using const_pointer = const T*;
      using reference = value_type&;
      using const_reference = const value_type&;
      using size_type = size_t;
      using difference_type = std::ptrdiff_t;
      using iterator = T*;
      using const_iterator = const T*;
      using reverse_iterator = std::reverse_iterator<iterator>;
      using const_reverse_iterator = std::reverse_iterator<const_iterator>;

     private:
      // While engaged, destroys the elements appended past old_size and restores the size, so an insert that fails
      // part way through leaves the vector as it was
      struct append_rollback
      {
         inplace_vector* self;
         size_type old_size;

         constexpr ~append_rollback()
         {
            if (self) {
               self->destroy_range(old_size, self->storage_size());
               self->set_storage_size(old_size);
            }
         }

         constexpr void release() noexcept { self = nullptr; }
      };

      // Moves the elements appended at [old_size, size()) to pos_idx, shifting the previous tail to the right
      constexpr iterator rotate_appended_into_place(size_type pos_idx, size_type old_size)
      {
         std::rotate(this->begin() + pos_idx, this->begin() + old_size, this->end());
         return this->begin() + pos_idx;
      }

      // Opens a gap of count elements at pos_idx with memmove. Only for trivially copyable, trivially destructible T.
      constexpr void open_trivial_gap(size_type pos_idx, size_type count) noexcept
      {
         if (pos_idx < this->storage_size()) {
            std::memmove(this->data_ptr() + pos_idx + count, this->data_ptr() + pos_idx,
                         (this->storage_size() - pos_idx) * sizeof(T));
         }
      }

      template <class Iterator>
      static constexpr bool memcpy_source =
         std::is_trivially_copyable_v<T> && std::is_trivially_destructible_v<T> && std::contiguous_iterator<Iterator> &&
         std::same_as<std::remove_cvref_t<std::iter_reference_t<Iterator>>, T>;

     public:
      // Constructors
      constexpr inplace_vector() noexcept = default;

      constexpr explicit inplace_vector(size_type n) // freestanding-deleted
      {
         if (n > N) GLZ_THROW_OR_ABORT(std::bad_alloc());

         // Use std::uninitialized_value_construct_n for proper value-initialization
         std::uninitialized_value_construct_n(this->data_ptr(), n);
         this->set_storage_size(n);
      }

      constexpr inplace_vector(size_type n, const T& value) // freestanding-deleted
      {
         if (n > N) GLZ_THROW_OR_ABORT(std::bad_alloc());

         if constexpr (std::is_trivially_copyable_v<T>) {
            // Construct first element then copy it
            if (n > 0) {
               std::construct_at(this->data_ptr(), value);
               for (size_type i = 1; i < n; ++i) {
                  std::memcpy(this->data_ptr() + i, this->data_ptr(), sizeof(T));
               }
            }
         }
         else {
            for (size_type i = 0; i < n; ++i) std::construct_at(this->data_ptr() + i, value);
         }

         this->set_storage_size(n);
      }

      template <std::input_iterator InputIterator>
      constexpr inplace_vector(InputIterator first, InputIterator last) // freestanding-deleted
      {
         assign(first, last);
      }

#ifdef __cpp_lib_containers_ranges
      template <std::ranges::input_range R>
         requires std::convertible_to<std::ranges::range_reference_t<R>, T>
      constexpr inplace_vector(std::from_range_t, R&& rg) // freestanding-deleted
      {
         assign_range(std::forward<R>(rg));
      }
#endif

      constexpr inplace_vector(std::initializer_list<T> il) // freestanding-deleted
      {
         assign(il.begin(), il.end());
      }
      constexpr inplace_vector& operator=(std::initializer_list<T> il) // freestanding-deleted
      {
         assign(il.begin(), il.end());
         return *this;
      }

      // Assign methods
      template <std::input_iterator InputIterator>
      constexpr void assign(InputIterator first, InputIterator last) // freestanding-deleted
      {
         // Multi-pass ranges are measured first so an oversized range throws before the contents change
         if constexpr (std::forward_iterator<InputIterator>) {
            const auto count = static_cast<size_type>(std::distance(first, last));
            if (count > N) GLZ_THROW_OR_ABORT(std::bad_alloc());

            if constexpr (memcpy_source<InputIterator>) {
               this->clear();
               if (count > 0) {
                  std::memcpy(this->data_ptr(), std::to_address(first), count * sizeof(T));
               }
               this->set_storage_size(count);
               return;
            }
         }

         this->clear();
         for (; first != last; ++first) {
            if (this->storage_size() >= N) GLZ_THROW_OR_ABORT(std::bad_alloc());

            std::construct_at(this->data_ptr() + this->storage_size(), *first);
            this->set_storage_size(this->storage_size() + 1);
         }
      }

      template <std::ranges::input_range R>
         requires std::convertible_to<std::ranges::range_reference_t<R>, T>
      constexpr void assign_range(R&& rg) // freestanding-deleted
      {
         // Measurable ranges are checked first so an oversized range throws before the contents change
         if constexpr (std::ranges::forward_range<R> || std::ranges::sized_range<R>) {
            const auto count = static_cast<size_type>(std::ranges::distance(rg));
            if (count > N) GLZ_THROW_OR_ABORT(std::bad_alloc());

            if constexpr (std::ranges::contiguous_range<R> && memcpy_source<std::ranges::iterator_t<R>>) {
               this->clear();
               if (count > 0) {
                  std::memcpy(this->data_ptr(), std::ranges::data(rg), count * sizeof(T));
               }
               this->set_storage_size(count);
               return;
            }
         }

         this->clear();
         for (auto&& item : rg) {
            if (this->storage_size() >= N) GLZ_THROW_OR_ABORT(std::bad_alloc());

            std::construct_at(this->data_ptr() + this->storage_size(), std::forward<decltype(item)>(item));
            this->set_storage_size(this->storage_size() + 1);
         }
      }

      constexpr void assign(size_type n, const T& value) // freestanding-deleted
      {
         if (n > N) GLZ_THROW_OR_ABORT(std::bad_alloc());

         this->clear();

         if constexpr (std::is_trivially_copyable_v<T>) {
            if (n > 0) {
               // Construct first element, then use memcpy for the rest
               std::construct_at(this->data_ptr(), value);
               for (size_type i = 1; i < n; ++i) {
                  std::memcpy(this->data_ptr() + i, this->data_ptr(), sizeof(T));
               }
               this->set_storage_size(n);
            }
         }
         else {
            for (size_type i = 0; i < n; ++i) {
               std::construct_at(this->data_ptr() + this->storage_size(), value);
               this->set_storage_size(this->storage_size() + 1);
            }
         }
      }

      // TODO add assign(initializer_list<T>)

      // Capacity

      constexpr void resize(size_type sz) // freestanding-deleted
      {
         if (sz > N) GLZ_THROW_OR_ABORT(std::bad_alloc());

         if (sz > this->storage_size()) {
            // Value-initialize the new elements
            std::uninitialized_value_construct_n(this->data_ptr() + this->storage_size(), sz - this->storage_size());
            this->set_storage_size(sz);
         }
         else if (sz < this->storage_size()) {
            // Destroy excess elements
            this->destroy_range(sz, this->storage_size());
            this->set_storage_size(sz);
         }
      }

      constexpr void resize(size_type sz, const T& c) // freestanding-deleted
      {
         if (sz > N) GLZ_THROW_OR_ABORT(std::bad_alloc());

         if (sz > this->storage_size()) {
            if constexpr (std::is_trivially_copyable_v<T>) {
               // For trivially copyable types, construct one and copy the rest
               if (this->storage_size() < sz) {
                  if (this->storage_size() == 0 && sz > 0) {
                     std::construct_at(this->data_ptr(), c);
                     for (size_type i = 1; i < sz; ++i) {
                        std::memcpy(this->data_ptr() + i, this->data_ptr(), sizeof(T));
                     }
                  }
                  else {
                     for (size_type i = this->storage_size(); i < sz; ++i) {
                        std::memcpy(this->data_ptr() + i, &c, sizeof(T));
                     }
                  }
               }
            }
            else {
               // Expand and copy-construct new elements
               for (size_type i = this->storage_size(); i < sz; ++i) std::construct_at(this->data_ptr() + i, c);
            }
            this->set_storage_size(sz);
         }
         else if (sz < this->storage_size()) {
            // Destroy excess elements
            this->destroy_range(sz, this->storage_size());
            this->set_storage_size(sz);
         }
      }

      static constexpr void reserve(size_type n) // freestanding-deleted
      {
         if (n > N) GLZ_THROW_OR_ABORT(std::bad_alloc());
         // No-op otherwise since capacity is fixed
      }

      // Element access

      constexpr reference at(size_type n) // freestanding-deleted
      {
         if (n >= this->storage_size()) GLZ_THROW_OR_ABORT(std::out_of_range("inplace_vector::at: index out of range"));
         return this->data_ptr()[n];
      }

      constexpr const_reference at(size_type n) const // freestanding-deleted
      {
         if (n >= this->storage_size()) GLZ_THROW_OR_ABORT(std::out_of_range("inplace_vector::at: index out of range"));
         return this->data_ptr()[n];
      }

      // Standard modifiers
      template <class... Args>
      constexpr reference emplace_back(Args&&... args) // freestanding-deleted
      {
         if (this->storage_size() >= N) GLZ_THROW_OR_ABORT(std::bad_alloc());
         return this->unchecked_emplace_back(std::forward<Args>(args)...);
      }

      constexpr reference push_back(const T& x) // freestanding-deleted
      {
         if (this->storage_size() >= N) GLZ_THROW_OR_ABORT(std::bad_alloc());
         return this->unchecked_emplace_back(x);
      }

      constexpr reference push_back(T&& x) // freestanding-deleted
      {
         return emplace_back(std::move(x));
      }

      template <std::ranges::input_range R>
         requires std::convertible_to<std::ranges::range_reference_t<R>, T>
      constexpr void append_range(R&& rg) // freestanding-deleted
      {
         // Check size if possible
         if constexpr (std::ranges::sized_range<R>) {
            if (this->storage_size() + std::ranges::size(rg) > N) GLZ_THROW_OR_ABORT(std::bad_alloc());
         }

         for (auto&& item : rg) {
            emplace_back(std::forward<decltype(item)>(item));
         }
      }

      // Insert operations
      //
      // Non-trivial elements are appended at the end and rotated into place. Appending never touches the existing
      // elements, so arguments that refer into the vector stay valid, and a constructor that throws is rolled back
      // before anything has moved. Trivially copyable elements shift with memmove instead.
      template <class... Args>
      constexpr iterator emplace(const_iterator position, Args&&... args) // freestanding-deleted
      {
         if (this->storage_size() >= N) GLZ_THROW_OR_ABORT(std::bad_alloc());

         const size_type pos_idx = static_cast<size_type>(position - this->cbegin());

         if constexpr (std::is_trivially_copyable_v<T> && std::is_trivially_destructible_v<T>) {
            // Build the value before shifting, since args may refer to an element that the shift moves
            T value(std::forward<Args>(args)...);
            open_trivial_gap(pos_idx, 1);
            std::memcpy(static_cast<void*>(this->data_ptr() + pos_idx), &value, sizeof(T));
            this->set_storage_size(this->storage_size() + 1);
            return this->begin() + pos_idx;
         }
         else {
            const size_type old_size = this->storage_size();
            std::construct_at(this->data_ptr() + old_size, std::forward<Args>(args)...);
            this->set_storage_size(old_size + 1);
            return rotate_appended_into_place(pos_idx, old_size);
         }
      }

      constexpr iterator insert(const_iterator position, const T& x) // freestanding-deleted
      {
         return emplace(position, x);
      }

      constexpr iterator insert(const_iterator position, T&& x) // freestanding-deleted
      {
         return emplace(position, std::move(x));
      }

      constexpr iterator insert(const_iterator position, size_type n, const T& x) // freestanding-deleted
      {
         if (n > N - this->storage_size()) GLZ_THROW_OR_ABORT(std::bad_alloc());

         const size_type pos_idx = static_cast<size_type>(position - this->cbegin());
         if (n == 0) return this->begin() + pos_idx;

         if constexpr (std::is_trivially_copyable_v<T> && std::is_trivially_destructible_v<T>) {
            // Copy x out first, since it may refer to an element that the shift moves
            alignas(T) unsigned char value[sizeof(T)];
            std::memcpy(value, &x, sizeof(T));
            open_trivial_gap(pos_idx, n);
            for (size_type i = 0; i < n; ++i) {
               std::memcpy(static_cast<void*>(this->data_ptr() + pos_idx + i), value, sizeof(T));
            }
            this->set_storage_size(this->storage_size() + n);
            return this->begin() + pos_idx;
         }
         else {
            const size_type old_size = this->storage_size();
            append_rollback rollback{this, old_size};
            for (size_type i = 0; i < n; ++i) {
               std::construct_at(this->data_ptr() + this->storage_size(), x);
               this->set_storage_size(this->storage_size() + 1);
            }
            rollback.release();
            return rotate_appended_into_place(pos_idx, old_size);
         }
      }

      template <std::input_iterator InputIterator>
      constexpr iterator insert(const_iterator position, InputIterator first,
                                InputIterator last) // freestanding-deleted
      {
         const size_type pos_idx = static_cast<size_type>(position - this->cbegin());

         // Multi-pass ranges are measured first so an oversized range throws before the contents change
         if constexpr (std::forward_iterator<InputIterator>) {
            const auto count = static_cast<size_type>(std::distance(first, last));
            if (count > N - this->storage_size()) GLZ_THROW_OR_ABORT(std::bad_alloc());

            if constexpr (memcpy_source<InputIterator>) {
               if (count > 0) {
                  open_trivial_gap(pos_idx, count);
                  std::memcpy(this->data_ptr() + pos_idx, std::to_address(first), count * sizeof(T));
                  this->set_storage_size(this->storage_size() + count);
               }
               return this->begin() + pos_idx;
            }
         }

         // Single-pass ranges are checked element by element and rolled back if they overflow
         const size_type old_size = this->storage_size();
         append_rollback rollback{this, old_size};
         for (; first != last; ++first) {
            if (this->storage_size() >= N) GLZ_THROW_OR_ABORT(std::bad_alloc());

            std::construct_at(this->data_ptr() + this->storage_size(), *first);
            this->set_storage_size(this->storage_size() + 1);
         }
         rollback.release();
         return rotate_appended_into_place(pos_idx, old_size);
      }

      template <std::ranges::input_range R>
         requires std::convertible_to<std::ranges::range_reference_t<R>, T>
      constexpr iterator insert_range(const_iterator position, R&& rg) // freestanding-deleted
      {
         const size_type pos_idx = static_cast<size_type>(position - this->cbegin());

         // Measurable ranges are checked first so an oversized range throws before the contents change
         if constexpr (std::ranges::forward_range<R> || std::ranges::sized_range<R>) {
            const auto count = static_cast<size_type>(std::ranges::distance(rg));
            if (count > N - this->storage_size()) GLZ_THROW_OR_ABORT(std::bad_alloc());

            if constexpr (std::ranges::contiguous_range<R> && memcpy_source<std::ranges::iterator_t<R>>) {
               if (count > 0) {
                  open_trivial_gap(pos_idx, count);
                  std::memcpy(this->data_ptr() + pos_idx, std::ranges::data(rg), count * sizeof(T));
                  this->set_storage_size(this->storage_size() + count);
               }
               return this->begin() + pos_idx;
            }
         }

         // Single-pass ranges are checked element by element and rolled back if they overflow
         const size_type old_size = this->storage_size();
         append_rollback rollback{this, old_size};
         for (auto&& item : rg) {
            if (this->storage_size() >= N) GLZ_THROW_OR_ABORT(std::bad_alloc());

            std::construct_at(this->data_ptr() + this->storage_size(), std::forward<decltype(item)>(item));
            this->set_storage_size(this->storage_size() + 1);
         }
         rollback.release();
         return rotate_appended_into_place(pos_idx, old_size);
      }

      constexpr iterator insert(const_iterator position, std::initializer_list<T> il) // freestanding-deleted
      {
         return insert(position, il.begin(), il.end());
      }
   };

   namespace freestanding
   {
      template <class T, size_t N>
      class inplace_vector : public detail::inplace_vector::inplace_vector_base<T, N>
      {
        public:
         // types
         using value_type = T;
         using pointer = T*;
         using const_pointer = const T*;
         using reference = value_type&;
         using const_reference = const value_type&;
         using size_type = size_t;
         using difference_type = std::ptrdiff_t;
         using iterator = T*;
         using const_iterator = const T*;
         using reverse_iterator = std::reverse_iterator<iterator>;
         using const_reverse_iterator = std::reverse_iterator<const_iterator>;

        public:

        public:
         // Constructors

         constexpr inplace_vector() noexcept = default;

         constexpr explicit inplace_vector(size_type n) = GLZ_DELETE("may throw; unavailable in freestanding");

         constexpr inplace_vector(size_type n, const T& value) = GLZ_DELETE("may throw; unavailable in freestanding");

         template <std::input_iterator InputIterator>
         constexpr inplace_vector(InputIterator first,
                                  InputIterator last) = GLZ_DELETE("may throw; unavailable in freestanding");

#ifdef __cpp_lib_containers_ranges
         template <std::ranges::input_range R>
            requires std::convertible_to<std::ranges::range_reference_t<R>, T>
         constexpr inplace_vector(std::from_range_t, R&& rg) = GLZ_DELETE("may throw; unavailable in freestanding");
#endif

         constexpr inplace_vector(std::initializer_list<T> il) = GLZ_DELETE("may throw; unavailable in freestanding");
         constexpr inplace_vector& operator=(std::initializer_list<T> il) =
            GLZ_DELETE("may throw; unavailable in freestanding");

         // Assign methods
         template <std::input_iterator InputIterator>
         constexpr void assign(InputIterator first,
                               InputIterator last) = GLZ_DELETE("may throw; unavailable in freestanding");

         template <std::ranges::input_range R>
            requires std::convertible_to<std::ranges::range_reference_t<R>, T>
         constexpr void assign_range(R&& rg) = GLZ_DELETE("may throw; unavailable in freestanding");

         constexpr void assign(size_type n, const T& value) = GLZ_DELETE("may throw; unavailable in freestanding");

         // TODO add assign(initializer_list<T>)

         // Capacity

         constexpr void resize(size_type sz) = GLZ_DELETE("may throw; unavailable in freestanding");

         constexpr void resize(size_type sz, const T& c) = GLZ_DELETE("may throw; unavailable in freestanding");

         static constexpr void reserve(size_type n) = GLZ_DELETE("may throw; unavailable in freestanding");

         // Element access

         constexpr reference at(size_type n) = GLZ_DELETE("may throw; check size() and use operator[]");

         constexpr const_reference at(size_type n) const = GLZ_DELETE("may throw; check size() and use operator[]");

         // Standard modifiers
         template <class... Args>
         constexpr reference emplace_back(Args&&... args) =
            GLZ_DELETE("may throw; use try_emplace_back or unchecked_emplace_back");

         constexpr reference push_back(const T& x) = GLZ_DELETE("may throw; use try_push_back or unchecked_push_back");

         constexpr reference push_back(T&& x) = GLZ_DELETE("may throw; use try_push_back or unchecked_push_back");

         template <std::ranges::input_range R>
            requires std::convertible_to<std::ranges::range_reference_t<R>, T>
         constexpr void append_range(R&& rg) = GLZ_DELETE("may throw; use try_append_range");

         // Insert operations
         template <class... Args>
         constexpr iterator emplace(const_iterator position,
                                    Args&&... args) = GLZ_DELETE("may throw; unavailable in freestanding");

         constexpr iterator insert(const_iterator position,
                                   const T& x) = GLZ_DELETE("may throw; unavailable in freestanding");

         constexpr iterator insert(const_iterator position,
                                   T&& x) = GLZ_DELETE("may throw; unavailable in freestanding");

         constexpr iterator insert(const_iterator position, size_type n,
                                   const T& x) = GLZ_DELETE("may throw; unavailable in freestanding");

         template <std::input_iterator InputIterator>
         constexpr iterator insert(const_iterator position, InputIterator first,
                                   InputIterator last) = GLZ_DELETE("may throw; unavailable in freestanding");

         template <std::ranges::input_range R>
            requires std::convertible_to<std::ranges::range_reference_t<R>, T>
         constexpr iterator insert_range(const_iterator position,
                                         R&& rg) = GLZ_DELETE("may throw; unavailable in freestanding");

         constexpr iterator insert(const_iterator position,
                                   std::initializer_list<T> il) = GLZ_DELETE("may throw; unavailable in freestanding");
      };

   }
}
