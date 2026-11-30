// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include "glaze/beve/header.hpp"
#include "glaze/core/chrono.hpp"
#include "glaze/core/common.hpp"

namespace glz
{
   template <class Member, bool = is_cast<std::remove_cvref_t<Member>>>
   struct beve_member_resolver
   {
      using type = std::remove_cvref_t<Member>;
   };

   template <class Member>
   struct beve_member_resolver<Member, true>
   {
      using cast_member = std::remove_cvref_t<Member>;
      using type = std::remove_cvref_t<typename cast_member::cast_type>;
   };

   // Resolves a BEVE map key to the arithmetic type that drives its numeric header
   // and key tag. Enums unwrap to their underlying integer; durations and count-based
   // time points (steady_clock / high_resolution_clock) unwrap to their `rep` so such a
   // key encodes (and round-trips) as a plain numeric key, matching the bare-count
   // encoding the generic to/from<Format, is_duration / is_count_time_point> emits for the
   // key bytes. Without these cases the header would advertise a string key while the key
   // bytes are numeric, producing an unreadable buffer.
   template <class T, class = void>
   struct beve_numeric_type
   {
      using type = std::remove_cvref_t<T>;
   };

   template <class T>
   struct beve_numeric_type<T, std::enable_if_t<std::is_enum_v<std::remove_cvref_t<T>>>>
   {
      using type = std::underlying_type_t<std::remove_cvref_t<T>>;
   };

   template <class T>
   struct beve_numeric_type<T, std::enable_if_t<is_duration<std::remove_cvref_t<T>>>>
   {
      using type = typename std::remove_cvref_t<T>::rep;
   };

   template <class T>
   struct beve_numeric_type<T, std::enable_if_t<is_count_time_point<std::remove_cvref_t<T>>>>
   {
      using type = typename std::remove_cvref_t<T>::rep;
   };

   template <class T, class = void>
   struct beve_underlying_member
   {
      using type = std::remove_cvref_t<T>;
   };

   template <class T>
   struct beve_underlying_member<T, std::enable_if_t<glaze_value_t<std::remove_cvref_t<T>>>>
   {
      using key_t = std::remove_cvref_t<T>;
      using member = std::remove_cvref_t<member_t<key_t, decltype(meta_wrapper_v<key_t>)>>;
      using type = typename beve_member_resolver<member>::type;
   };

   // A type with its own header-less BEVE encoding, which an object key requires.
   template <class T>
   concept beve_headerless_writable = requires(T& value, context& ctx, std::string& b, size_t& ix) {
      to<BEVE, T>::template no_header<opts{.format = BEVE}>(value, ctx, b, ix);
   };

   template <class Key>
   struct beve_key_traits
   {
      using key_t = std::remove_cvref_t<Key>;
      using underlying_member = typename beve_underlying_member<key_t>::type;
      using underlying = std::remove_cvref_t<underlying_member>;
      using numeric_type = typename beve_numeric_type<underlying>::type;

      static constexpr bool numeric = std::is_arithmetic_v<numeric_type>;

      // BEVE object keys carry no header of their own; the object header declares the key type for all of
      // them. So a key must be a string or a number (possibly through glz::meta), or a type that provides
      // a header-less encoding.
      static constexpr bool valid = numeric || str_t<underlying> || beve_headerless_writable<underlying>;
      static_assert(valid,
                    "BEVE map keys and std::pair first types must be strings or numbers. Map the key type to "
                    "a string or number with glz::meta, or specialize glz::to/glz::from for the container. "
                    "See docs/binary.md.");

      static constexpr bool as_string = str_t<underlying> || !numeric;
      static constexpr bool as_number = !as_string;

      static constexpr uint8_t type =
         as_string ? uint8_t(0) : (std::is_signed_v<numeric_type> ? uint8_t(0b000'01'000) : uint8_t(0b000'10'000));

      static constexpr uint8_t width = as_string ? uint8_t(0) : glz::byte_count<numeric_type>;

      static constexpr uint8_t header = uint8_t(tag::object | type | (width << 5));

      static constexpr uint8_t key_tag = as_string ? uint8_t(tag::string) : uint8_t(tag::number | type | (width << 5));
   };

   // glz::obj and glz::obj_copy always write a string-keyed BEVE object: glz::merge folds them into the same
   // object as struct fields, which share a single string-key header. A key of any other type would be written
   // under that header in an encoding the reader cannot decode.
   template <class Obj>
   inline constexpr bool beve_obj_keys_are_strings = []<size_t... I>(std::index_sequence<I...>) {
      using V = std::decay_t<decltype(std::declval<Obj>().value)>;
      return (str_t<std::decay_t<glz::tuple_element_t<2 * I, V>>> && ...);
   }(std::make_index_sequence<glz::tuple_size_v<std::decay_t<decltype(std::declval<Obj>().value)>> / 2>{});

   template <class Obj>
   consteval void check_beve_obj_keys()
   {
      static_assert(beve_obj_keys_are_strings<Obj>,
                    "BEVE glz::obj and glz::obj_copy keys must be strings. Convert other keys to strings, or "
                    "write a map (e.g. std::map<int, T>) for a numeric-keyed object.");
   }
}
