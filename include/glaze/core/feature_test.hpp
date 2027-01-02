// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <version>

// Detect constexpr std::string support
// The old GCC ABI (_GLIBCXX_USE_CXX11_ABI=0) does not have constexpr std::string::size()
// This affects features like rename_key returning std::string
#if defined(__GLIBCXX__) && defined(_GLIBCXX_USE_CXX11_ABI) && _GLIBCXX_USE_CXX11_ABI == 0
#define GLZ_HAS_CONSTEXPR_STRING 0
#else
#define GLZ_HAS_CONSTEXPR_STRING 1
#endif

// C++26 P2996 Reflection Support
// Can be enabled via:
// 1. CMake option: glaze_ENABLE_REFLECTION26
// 2. Compiler define: -DGLZ_REFLECTION26=1
// 3. Automatic detection via __cpp_lib_reflection or __cpp_impl_reflection
#ifndef GLZ_REFLECTION26
#if defined(__cpp_lib_reflection) || defined(__cpp_impl_reflection)
#define GLZ_REFLECTION26 1
#else
#define GLZ_REFLECTION26 0
#endif
#endif

// C++26 P2988 std::optional<T&> support.
#ifndef GLZ_HAS_OPTIONAL_REF
#if defined(__cpp_lib_optional) && __cpp_lib_optional >= 202506L
#define GLZ_HAS_OPTIONAL_REF 1
#else
#define GLZ_HAS_OPTIONAL_REF 0
#endif
#endif

// C++20 std::chrono::utc_clock, clock_cast and leap-second support (P0355). __cpp_lib_chrono
// reaches 201907L only once the calendar and time zone library is complete; Apple libc++
// reports a lower value and has no utc_clock.
#ifndef GLZ_HAS_UTC_CLOCK
#if defined(__cpp_lib_chrono) && __cpp_lib_chrono >= 201907L
#define GLZ_HAS_UTC_CLOCK 1
#else
#define GLZ_HAS_UTC_CLOCK 0
#endif
#endif

namespace glz
{
   // Constexpr bool for use in if constexpr or other compile-time contexts
   // Use GLZ_HAS_CONSTEXPR_STRING macro for #if preprocessor guards
   inline constexpr bool has_constexpr_string = GLZ_HAS_CONSTEXPR_STRING;

   // C++26 P2996 reflection support
   // Use GLZ_REFLECTION26 macro for #if preprocessor guards
   inline constexpr bool has_reflection26 = GLZ_REFLECTION26;

   // C++26 P2988 std::optional<T&> support
   // Use GLZ_HAS_OPTIONAL_REF macro for #if preprocessor guards
   inline constexpr bool has_optional_ref = GLZ_HAS_OPTIONAL_REF;

   // C++20 std::chrono::utc_clock support
   // Use GLZ_HAS_UTC_CLOCK macro for #if preprocessor guards
   inline constexpr bool has_utc_clock = GLZ_HAS_UTC_CLOCK;
}

// Glaze Feature Test Macros for breaking changes

// v10.1.0 writes a range of pairs as one map in CBOR, JSONB and YAML
//
// This changes the output for types such as std::vector<std::pair<std::string, int>>. They were written as a
// list of one-entry maps, [{"a":1},{"b":2}], and are now {"a":1,"b":2}, as in JSON and BEVE. The list still
// reads, but earlier versions cannot read the map. Set the concatenate option to false to write the list.
//
// - A pair with a null value is an empty map while skip_null_members is on.
// - YAML: skip_null_members now applies to the entries of maps too.
// - YAML: a flow mapping that is cut off after its '{' or a comma is now an error.
// - JSONB: reading a variant with both a map and a range of pairs is now a compile error, as both are objects.
#define glaze_v10_1_0_pair_ranges

// v10.0.0 rejects C strings as input to binary formats
//
// Reading BEVE, CBOR, MessagePack, BSON, JSONB or EETF from a const char* is now a compile error.
// Its length came from strlen, which stops at the first zero byte, and binary data may hold one
// anywhere. Pass the buffer itself, or a std::string_view or std::span with an explicit size.
#define glaze_v10_0_0_binary_c_string

// v10.0.0 rejects duplicate keys in glz::meta
//
// Listing the same key twice for an object or an enum is now a compile error.
#define glaze_v10_0_0_duplicate_keys

// v10.0.0 rejects reading JSON into a variant whose alternatives cannot be told apart
//
// Alternatives with the same keys holding the same types always read as the first of them, so this
// is now a compile error. Declare a `tag` in the variant's glz::meta. Writing is unaffected.
#define glaze_v10_0_0_ambiguous_variants

// v10.0.0 rejects BEVE keys that are not strings or integers
//
// These are now compile errors, where they used to write data that did not read back:
// - a floating-point or std::complex map key, or first type of a std::pair
// - a glz::obj or glz::obj_copy key that is not a string
// - a map inside glz::merge, whose entries were written after the merged object instead of in it
#define glaze_v10_0_0_beve_keys

// v10.0.0 rejects map keys of type std::string_view that would dangle
//
// Reading TOML into a map keyed by std::string_view is now a compile error. JSONB still reads such a
// map, but returns syntax_error for an escaped key. Use std::string keys.
#define glaze_v10_0_0_string_view_keys

// v10.0.0 validates JSON pointers
//
// A pointer is empty or starts with '/', and '~' appears only in "~0" and "~1" (RFC 6901). A
// malformed pointer given as a template argument, as in glz::get_view_json<"a">, is now a compile
// error. At runtime glz::get returns invalid_json_pointer for a malformed pointer and get_wrong_type
// for a type mismatch. Both used to be nonexistent_json_ptr.
#define glaze_v10_0_0_json_pointers

// v10.0.0 bounds writes into char[N]
//
// A char[N] was written as a bare char*, so output that did not fit ran past the end. It is now a
// bounded buffer like std::array<char, N>, and such a write returns buffer_overflow. The check reserves
// room beyond the output, so an array only just large enough also fails: allow glz::write_padding_bytes
// plus the length of the longest key, rounded up to a multiple of 16. A char* is still unchecked.
#define glaze_v10_0_0_char_array_buffers

// v10.0.0 honors meta<T>::skip and meta<T>::skip_if in the formats that ignored them
//
// - skip now applies to EETF, and to CSV with headers.
// - skip_if now applies to every format that writes keyed objects except CSV. Only JSON and YAML
//   block mappings used it.
// - A data member that skip hides has no REPE, REST or JSON-RPC endpoint of its own. A skipped
//   function can still be called.
#define glaze_v10_0_0_skip_all_formats

// v10.0.0 ends EETF property lists as Erlang requires
//
// This changes the wire format of proplist_layout, which Erlang could not decode. A property list
// written by an earlier version returns unexpected_end. The default map layout is unchanged.
#define glaze_v10_0_0_eetf_proplist

// v10.0.0 enforces self_constraint in binary formats and YAML
//
// Only JSON checked it. BEVE, CBOR, MessagePack, BSON, JSONB and YAML now also return
// constraint_violated. The skip_self_constraint option turns the check off.
#define glaze_v10_0_0_self_constraint

// v10.0.0 rejects malformed or unsafe input that readers used to accept
//
// - JSON: a missing value for an unknown key that is skipped, as in {"unknown":,"x":1}, and a name
//   that is not one of a glz::flags type's
// - NDJSON: records on the same line, as in {}{}
// - glz::lazy_json: iterating a container with a missing separator or end yields an error element
// - TOML: a dotted key that extends an inline table
// - YAML: a sequence or mapping where a string is expected, a sequence longer than the std::array it
//   is read into, and aliases that expand past the larger of 16 times the input (was 64) and 2 MiB
//   (was 8). Set the max_alias_expansion_factor option for documents that need more.
// - BEVE: a std::span read from a buffer that is not aligned for its element type
#define glaze_v10_0_0_strict_readers

// v10.0.0 limits how far copy operations in a JSON Patch may grow the document
//
// A patch over the limit returns exceeded_max_expansion. The default is the larger of 4 MiB and 64
// times the size of the document and the operation values. Set patch_opts::max_expansion_bytes to change it.
#define glaze_v10_0_0_json_patch_limit

// v10.0.0 makes at() on a mutable glz::generic throw for a missing key
//
// It inserted a null instead. Use operator[] to insert.
#define glaze_v10_0_0_generic_at

// v10.0.0 changes generated JSON schemas and OpenAPI documents
//
// - A std::filesystem::path is a string, 64-bit integers carry an int64 or uint64 format, and a
//   double has no minimum or maximum.
// - OpenAPI documents are version 3.1.0 rather than 3.0.3, and hold each schema as a glz::generic_u64
//   rather than a glz::schema.
#define glaze_v10_0_0_json_schema

// v10.0.0 follows the JSON-RPC 2.0 rules for responses
//
// A notification is never answered, even when it fails, and a batch of only notifications returns an
// empty string rather than "[]". Parameters of the wrong type return -32602 (Invalid params) rather
// than -32600 (Invalid request).
#define glaze_v10_0_0_jsonrpc_responses

// v10.0.0 makes writes through a registry all or nothing
//
// A REPE, REST or JSON-RPC write is read into a copy, which replaces the value only if the whole read
// succeeds. Pointers, references and views into the old value do not survive a write. A type that
// cannot be copied is still written in place.
#define glaze_v10_0_0_registry_writes

// v10.0.0 lets http_server middleware reject a request
//
// When middleware added with use() sets a status of 400 or above, the route handler no longer runs.
// Middleware also runs for streaming and WebSocket routes now, which it did not before.
#define glaze_v10_0_0_http_middleware

// v10.0.0 stops the default CORS wildcard from overriding allowed_origins_validator
//
// allowed_origins defaults to "*", which allowed every origin the validator refused. With a validator
// set, an origin must be accepted by it or be listed exactly.
#define glaze_v10_0_0_cors_validator

// v10.0.0 limits the headers an http_client accepts
//
// A response with more than 64 KiB of headers returns response_headers_too_large. Change the limit
// with http_client::max_response_header_size.
#define glaze_v10_0_0_http_client_headers

// v10.0.0 includes base class members under C++26 P2996 reflection
//
// They were left out. The members of a base now come before those of the class itself. It is a compile
// error if a base has its own glz::meta, or if two members share a name. Give the class a glz::meta.
#define glaze_v10_0_0_p2996_base_members

// v9.0.0 honors meta<T>::skip in every format that writes keyed objects
//
// meta<T>::skip was only consulted by JSON and YAML. BEVE, CBOR, MessagePack, TOML, BSON and
// JSONB wrote a key skipped on serialize and read a key skipped on parse. They now leave the
// key out of their output and consume it without reading, as JSON does, and a skipped member
// needs no reader or writer in these formats either. Positional layouts (structs_as_arrays)
// have no keys and are unchanged.
#define glaze_v9_0_0_meta_skip_all_formats

// v9.0.0 removes glz::invoke_update and makes writing a glz::invoke member an error
//
// glz::invoke_update is gone. It detected change by comparing the raw JSON text of the
// argument array, so "[]" and "[ ]" counted as different and fired the callback, and it
// kept parser state (prev, initialized) inside the user's data model. To call a function
// when a value changes, specialize from<JSON, T> for a type of your own, where the
// comparison is over parsed values rather than text.
//
// Writing a glz::invoke member is now a compile error. It previously wrote "[]" for a
// member function pointer, "[[0]]" (fabricated zeroed arguments, which Glaze cannot read
// back) for a std::function with by-value arguments, and failed to compile for zero
// argument or reference argument std::functions. An invoke member is a call site rather
// than state, and reading the written "[]" back invokes the function. Exclude these
// members from output with a meta<T>::skip that returns true for operation::serialize:
//
//   static constexpr bool skip(const std::string_view key, const glz::meta_context& ctx)
//   {
//      return ctx.op == glz::operation::serialize && key == "add_one";
//   }
#define glaze_v9_0_0_invoke

// v9.0.0 stops reflecting Glaze's own wrapper types
//
// A format with no specialization for a wrapper (glz::invoke, glz::quoted, glz::raw_string,
// glz::escaped, glz::escape_bytes, ...) reflected the wrapper struct itself: it wrote the
// wrapper's internals, usually an empty object, and read into them. That is now a compile
// error. glz::invoke is rejected with a message in every format for writing, and in every
// format but JSON for reading. Exclude such members from the other formats with a
// meta<T>::skip (which applies to every format).
#define glaze_v9_0_0_wrappers_not_reflected

// v8.3.0 fixes GLZ_NO_UNIQUE_ADDRESS on the MSVC ABI
//
// The macro tested the standard [[no_unique_address]] before [[msvc::no_unique_address]].
// MSVC accepts the standard spelling but gives it no layout effect, so a front end that
// reports it through __has_cpp_attribute would select the inert form and lose the empty
// member optimization. This can shrink glz::tuple, glz::lazy_document and glz::ordered_map
// on MSVC, which is a layout change for object files built against an older Glaze.
#define glaze_v8_3_0_msvc_no_unique_address

// v8.3.0 reimplements glz::tuple and moves it to <glaze/core/tuple.hpp>
//
// glz::tuple keeps its API but is now a fresh implementation with no third-party
// lineage, so <glaze/glaze.hpp> no longer carries a non-MIT dependency. Element
// access is a base-class cast rather than an operator[] overload set, which cuts
// tuple compile time without changing generated code.
//
// <glaze/tuplet/tuple.hpp> still forwards to the new location and will be removed
// in a future major release. The glz::tuplet namespace retains make_tuple,
// forward_as_tuple, tuple_cat and convert; its internal metaprogramming helpers
// (tag, type_list, base_list, tuple_elem, ...) are gone.
#define glaze_v8_3_0_tuple

// v7.7.0 drops glaze/msgpack.hpp from the glaze/glaze.hpp aggregate header.
//
// MessagePack support is opt-in. Users who relied on the umbrella include
// must now include the format header explicitly:
//   #include <glaze/msgpack.hpp>
//
// Rationale: MessagePack pulls in its own parser/writer chain. Excluding it
// from the aggregate header reduces compile time for translation units that
// only need JSON / BEVE / etc.
#define glaze_v7_7_0_msgpack_header

// v7.7.0 drops glaze/record/recorder.hpp from the glaze/glaze.hpp aggregate header.
//
// The recorder is a niche utility; users who need it must now include the
// header directly:
//   #include <glaze/record/recorder.hpp>
//
// Rationale: avoid paying the recorder's template / <variant> / <deque>
// instantiation cost in every TU that includes glaze.hpp.
#define glaze_v7_7_0_recorder_header

// v7.0.1 moves std::error_code integration to separate optional header
//
// The glaze_error_category struct, error_category global, and make_error_code() function
// are now in <glaze/core/std_error_code.hpp> instead of being included by default.
//
// This reduces binary size by ~34KB for users who don't need std::error_code integration.
// The overhead comes from the global error_category variable with std::error_category vtable
// which forces a DATA segment with page alignment overhead.
//
// To restore std::error_code integration, include:
//   #include <glaze/core/std_error_code.hpp>
#define glaze_v7_0_1_std_error_code_header

// v7.0.0 renames write_member_functions to write_function_pointers
//
// Options:
// - 'write_member_functions' renamed to 'write_function_pointers'
// - This option now controls serialization of both member and non-member function pointers
// - check_write_member_functions() renamed to check_write_function_pointers()
//
// context struct:
// - 'indentation_level' renamed to 'depth'
// - This field tracks nesting depth of structures (objects/arrays)
// - Used for indentation when writing and stack overflow protection when reading
//
// is_context concept:
// - Now checks for 'depth' member instead of 'indentation_level'
#define glaze_v7_0_0_write_function_pointers
#define glaze_v7_0_0_depth

// v7.0.0 moves additional options out of glz::opts to inheritable options pattern
//
// Options moved out of glz::opts (use custom opts struct or opt tags in glz::meta):
// - 'quoted_num' - treat numbers as quoted strings
// - 'raw_string' - skip escape sequence processing for strings
// - 'structs_as_arrays' - serialize structs as arrays without field keys
//
// Options renamed AND moved out of glz::opts:
// - 'raw' renamed to 'unquoted' - write string values without surrounding quotes
// - 'number' renamed to 'string_as_number' - treat string types as numbers
//
// Wrapper aliases glz::raw and glz::number are deprecated (use glz::unquoted and glz::string_as_number)
//
// Migration for custom opts structs:
//   // OLD:
//   struct my_opts : glz::opts { bool raw = true; bool number = true; };
//   // NEW:
//   struct my_opts : glz::opts { bool unquoted = true; bool string_as_number = true; };
//
// New opt tags for glz::meta:
// - glz::quoted_num_opt_tag
// - glz::string_as_number_opt_tag (replaces number semantics)
// - glz::unquoted_opt_tag (replaces raw semantics)
// - glz::raw_string_opt_tag
// - glz::structs_as_arrays_opt_tag
#define glaze_v7_0_0_opts_quoted_num
#define glaze_v7_0_0_opts_string_as_number
#define glaze_v7_0_0_opts_unquoted
#define glaze_v7_0_0_opts_raw_string
#define glaze_v7_0_0_opts_structs_as_arrays

// v6.5.0 unified error_ctx and streaming I/O support
//
// error_ctx struct:
// - Field order changed: {count, ec, custom_error_message}
//   (was {ec, custom_error_message, location, includer_error})
// - 'location' field renamed to 'count' for consistency across read/write
// - 'includer_error' field removed (use custom_error_message)
//
// context struct:
// - No longer 'final' (now inheritable for streaming_context)
// - 'includer_error' field removed (use custom_error_message)
//
// is_context concept:
// - Changed from exact type match to structural concept
// - Old: std::same_as<std::decay_t<T>, context>
// - New: Checks for 'error' and 'indentation_level' members
//
// Return types:
// - Raw buffer writes (write_json(value, char*)) now return error_ctx
//   instead of expected<size_t, error_ctx>. Byte count is in error_ctx::count.
//
// New error code:
// - error_code::buffer_overflow: Returned when writing to fixed-size buffers
//   that are too small
#define glaze_v6_5_0_error_ctx

// v6.2.0 moves append_arrays and error_on_const_read out of glz::opts
// Use a custom opts struct inheriting from glz::opts to enable these options
#define glaze_v6_2_0_opts_append_arrays
#define glaze_v6_2_0_opts_error_on_const_read

// v6.2.0 changes std::array<char, N> serialization to respect array bounds instead of scanning for null terminator
// This fixes a potential buffer overflow when arrays lack null terminators
// Use const char* for null-terminated C-style string semantics
#define glaze_v6_2_0_array_char_bounds

// v6.1.0 removes bools_as_numbers from default glz::opts
#define glaze_v6_1_0_bools_as_numbers_opt

// v6.0.0 renames json/json_t.hpp to json/generic.hpp and deprecates glz::json_t alias
#define glaze_v6_0_0_generic_header

// v5.2.0 Moves `layout` CSV option into glz::opts_csv
#define glaze_v5_2_0_opts_csv

// v5.1.0 swaps the template parameters of read_supported/write_supported to enable cleaner concepts and usage
#define glaze_v5_1_0_supported_swap

// v5.0.0 removes many internal functions and concepts out of the detail namespace to enable cleaner customization
#define glaze_v5_0_0
// v5.0.0 moves to more generic read_supported and write_supported concepts
// removes concepts like `read_json_supported` and uses `read_supported<JSON, T>`
#define glaze_v5_0_0_generic_supported
// v5.0.0 makes glz::opts the default options and moves some of the compile time options out of the struct
#define glaze_v5_0_0_customized_opts

// v4.3.0 removed global glz::trace
#define glaze_v4_3_0_trace

// v4.2.3 renamed glz::tuplet::tuple to glz::tuple
#define glaze_v4_2_3_tuple

// v3.6.0 renames glz::refl to glz::reflect and does not instantiate the struct as an
// inline constexpr variable
#define glaze_v3_6_0_reflect

// v3.5.0 change glz::detail::to_json and glz::detail::from_json specializations
// to glz::to<JSON and glz::from<JSON
// The template specialization takes a uint32_t Format as the first template parameter
#define glaze_v3_5_0_to_from
