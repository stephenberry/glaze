# MessagePack

Glaze ships with first–class MessagePack support. You can read and write payloads using
the same reflection metadata that drives JSON, BEVE, and TOML so there is no extra boilerplate.

MessagePack is not pulled in by `glaze/glaze.hpp`. Include `glaze/msgpack.hpp` directly to use it.

## Specification Compliance

Glaze implements the [MessagePack specification](https://github.com/msgpack/msgpack/blob/master/spec.md) (2.0), providing full support for:

| Feature | Description |
|---------|-------------|
| Core types | nil, bool, integers, floats, strings, binary, arrays, maps |
| Extension types | Generic `ext` support and the standard timestamp extension |
| Timestamp extension | Type -1 per the MessagePack spec, all three formats (32, 64, 96 bit) |

This ensures interoperability with MessagePack implementations in other languages (Python, Ruby, Go, JavaScript, etc.).

```cpp
#include "glaze/msgpack.hpp"

struct point
{
   double x{};
   double y{};
};

template <> struct glz::meta<point>
{
   using T = point;
   static constexpr auto value = object(&T::x, &T::y);
};

point p{.x = 4.2, .y = 1.3};
std::string buffer{};

// Write MessagePack into a std::string
auto write_error = glz::write_msgpack(p, buffer);
if (write_error) {
   const auto message = glz::format_error(write_error, buffer);
   // handle serialization failure
}

// Read the buffer back
point decoded{};
auto read_error = glz::read_msgpack(decoded, std::string_view{buffer});
if (read_error) {
   const auto message = glz::format_error(read_error, buffer);
   // handle parse problems
}
```

`glz::write_msgpack` and `glz::read_msgpack` mirror the JSON helpers:

- They work with any reflected type, STL container, or custom specialization.
- Overloads exist for output buffers (`std::string`, `std::vector<std::byte>`, `std::vector<char>`, etc.).
- Write functions return `error_ctx` with `count` field for bytes written. Read functions also return `error_ctx`.
- Check for success with `if (!ec)` (falsy = success, truthy = error).

## `glz::msgpack::ext`

MessagePack “ext” values are supported through `glz::msgpack::ext`. The struct stores the type code and
raw payload bytes. You can embed it inside your objects or work with it directly.

```cpp
glz::msgpack::ext payload{5, {std::byte{0xCA}, std::byte{0xFE}}};
auto encoded = glz::write_msgpack(payload);

if (encoded) {
   auto decoded = glz::read_msgpack<glz::msgpack::ext>(std::string_view{encoded.value()});
   // decoded->type == 5, decoded->data == {0xCA, 0xFE}
}
```

## Timestamp Extension

Glaze supports the MessagePack [timestamp extension](https://github.com/msgpack/msgpack/blob/master/spec.md#timestamp-extension-type) (type -1), which is the standard way to represent timestamps in MessagePack. This enables interoperability with other MessagePack implementations.

### `glz::msgpack::timestamp`

The `glz::msgpack::timestamp` struct stores seconds since the Unix epoch and optional nanoseconds:

```cpp
glz::msgpack::timestamp ts{1700000000, 123456789}; // seconds, nanoseconds
std::string buffer;
auto ec = glz::write_msgpack(ts, buffer);

glz::msgpack::timestamp decoded;
ec = glz::read_msgpack(decoded, buffer);
// decoded.seconds == 1700000000
// decoded.nanoseconds == 123456789
```

### Timestamp Formats

Glaze automatically chooses the most compact format when writing:

| Format | Condition | Wire Size |
|--------|-----------|-----------|
| Timestamp 32 | `nsec == 0` and `sec` fits in `uint32` | 6 bytes |
| Timestamp 64 | `sec` fits in 34 bits (0 to 17179869183) | 10 bytes |
| Timestamp 96 | All other cases (including negative seconds) | 15 bytes |

When reading, all three formats are supported regardless of how the data was written.

### `std::chrono::system_clock::time_point`

Glaze provides automatic conversion between `std::chrono::system_clock::time_point` and the MessagePack timestamp extension:

```cpp
#include <chrono>

// Write a time_point
auto now = std::chrono::system_clock::now();
std::string buffer;
glz::write_msgpack(now, buffer);

// Read back to time_point
std::chrono::system_clock::time_point decoded;
glz::read_msgpack(decoded, buffer);
```

This allows seamless serialization of C++ time points with nanosecond precision.

### Timestamps in Structs

Timestamps work naturally as struct members:

```cpp
struct event {
   std::string name;
   glz::msgpack::timestamp time;
};

event e{"user_login", {1700000000, 0}};
auto encoded = glz::write_msgpack(e);
```

### `std::chrono::duration`

Durations serialize as their bare numeric count (the `rep`), exactly as the equivalent integer or floating-point value would, so a duration field interoperates with a schema that reads it back as a number. See [std::chrono Support](./chrono.md#durations) for the cross-format details.

```cpp
std::chrono::milliseconds ms{12345};
std::string buffer;
glz::write_msgpack(ms, buffer);

std::chrono::milliseconds decoded{};
glz::read_msgpack(decoded, buffer); // decoded.count() == 12345
```

## Structs

A struct is written as a map whose keys are the member names, the same shape JSON, CBOR, and BEVE use:

```cpp
struct point { int x{}; int y{}; };
glz::write_msgpack(point{1, 2}, buffer); // 82 a1 78 01 a1 79 02  ->  {"x":1,"y":2}
```

Set `structs_as_arrays` to write the members positionally instead, dropping the keys.

> **Wire format change.** Glaze 8.3.0 and earlier wrote a struct with no `glz::meta` as a positional array while writing one with a `glz::meta` as a map. Both are now maps.

## Pairs

A `std::pair` is written as a map with one entry, and a range of pairs as one map holding all of them, as in JSON:

```cpp
std::vector<std::pair<std::string, int>> entries{{"b", 1}, {"a", 2}};
std::string buffer{};
auto ec = glz::write_msgpack(entries, buffer); // fixmap(2): {"b": 1, "a": 2}
```

Reading a map into a range of pairs keeps the order of the entries and any repeated keys. Set the [`concatenate`](options.md#concatenate) option to `false` to write and read an array of one-entry maps instead.

## Variants and `glz::generic`

A variant takes the shape its `glz::meta` declares, exactly as it does in JSON and BEVE:

| `glz::meta` | Shape |
|---|---|
| `tag` alone | `{ tag : id, ...members }` — the discriminator merged into the alternative's map |
| `tag` and `content` | `{ tag : id, content : value }` — the discriminator beside a value of any shape |
| neither | the active alternative's own value, bare |

Nothing is invented for a variant you did not describe:

```cpp
std::variant<int, std::string> v{std::string{"x"}};
glz::write_msgpack(v, buffer); // a1 78  ->  "x", byte-identical to writing the string alone
```

Reading an undeclared variant tries the alternatives in declaration order and keeps the first that matches the type byte. Alternatives that share a wire shape — `int32_t` and `int64_t`, or two structs with the same field names — cannot be told apart; declare a `tag` when that matters.

> **Wire format change.** Glaze 8.3.0 and earlier wrote every variant as the two element array `[id, value]`. Without a `glz::meta::ids` declaration that `id` fell back to `glz::name_v`, the compiler's own spelling of the type, so a buffer written by MSVC could not be read by a GCC build. msgpack containing a variant written by an older Glaze will not read back.

`glz::generic` is a variant of exactly the JSON value categories and declares no `tag`, so it falls out of the rule above as plain MessagePack that any implementation can consume:

```cpp
glz::generic_u64 value;
auto ec = glz::read_json(value, R"({"a":[1,2,3],"c":"text"})");

std::string buffer;
ec = glz::write_msgpack(value, buffer); // fixmap(2), no per-element type information
```

Reading into a `glz::generic` accepts every MessagePack type that has a JSON counterpart. `bin`, `ext` (including the timestamp extension), and the reserved `0xC1` do not; read those into the type that models them, such as `glz::msgpack::ext`.

## Recursion Depth

A `fixarray` or `fixmap` nesting level costs a single byte, so a small hostile buffer could otherwise drive the reader deep enough to overflow the stack. The readers and the value skipper cap nesting at `max_recursive_depth_limit` (256 levels) and return `error_code::exceeded_max_recursive_depth` beyond it. Structs are written as arrays, so a struct holding a vector of itself counts two levels per struct and reaches the cap at 128 struct levels.

## Binary Buffers

Glaze automatically emits the compact MessagePack `bin*` tags for contiguous byte buffers such as
`std::vector<std::byte>`, `std::vector<unsigned char>`, or `std::span<std::byte>`. Reads follow the same path,
so you can round–trip arbitrary binary payloads without extra adapters.

```cpp
std::vector<std::byte> blob{std::byte{0x00}, std::byte{0x7F}};
auto encoded = glz::write_msgpack(blob);

std::vector<std::byte> restored;
auto ec = glz::read_msgpack(restored, std::string_view{encoded.value()});
```

## Partial Write and Partial Read

The generic options system works for MessagePack as well. You can serialize only a subset of fields by
leveraging JSON pointers, or short–circuit deserialization with `.partial_read`:

```cpp
struct user {
   std::string name;
   int64_t id{};
   bool active{};
};

template <> struct glz::meta<user>
{
   using T = user;
   static constexpr auto value = object(&T::name, &T::id, &T::active);
};

static constexpr auto partial = glz::json_ptrs("/name");

user u{.name = "Bailey", .id = 42, .active = true};
auto encoded = glz::write_msgpack<partial>(u);

user decoded{.id = 99};
auto ec = glz::read_msgpack(decoded, std::string_view{encoded.value()});
// decoded.name is populated, id remains 99, active stays default.
```

Partial reading reuses the `glz::opts` struct:

```cpp
auto ec = glz::read<glz::opts{.format = glz::MSGPACK, .partial_read = true}>(decoded, std::string_view{payload});
```

Glaze updates only the members present in the MessagePack map and stops parsing once every tracked field has been visited, which is helpful when you only need a few keys from a large document.

## File Helpers

Use `glz::write_file_msgpack` and `glz::read_file_msgpack` when you want to work with files. The helpers reuse the
same error reporting pipeline as JSON/TOML:

```cpp
std::vector<std::byte> buffer{};
glz::write_file_msgpack(u, "user.bin", buffer);

user restored{};
glz::read_file_msgpack(restored, "user.bin", buffer);
```

Because the helpers accept any contiguous buffer, you can reuse the same `std::vector<std::byte>` for both operations to avoid extra allocations.

## Low-Level API

When you need more control, the generic `glz::read`/`glz::write` templates accept `opts` with `.format = glz::MSGPACK`.
This unlocks advanced scenarios such as:

- Disabling unknown-key errors (`.error_on_unknown_keys = false`)
- Structs-as-arrays (`.structs_as_arrays = true`)
- Enabling partial reads as shown earlier

```cpp
static constexpr glz::opts permissive{.format = glz::MSGPACK, .error_on_unknown_keys = false};
user flexible{};
glz::read<permissive>(flexible, std::string_view{payload});
```

The MessagePack reader/writer plug into the same core pipeline as the JSON and BEVE backends, so hooks such as custom read/write functions or wrappers continue to work.

