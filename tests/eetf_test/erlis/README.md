# erlis

A thin shell over the Erlang VM (or erl_interface) for converting textual Erlang term representations into binary format, in C++.

`erlis` is a C++ static library that turns a string holding an Erlang term (a source-level literal) into bytes of the Erlang External Term Format — the binary format understood by the Erlang VM, NIFs, and EI client libraries.

## API

Header: [`include/erlis/erlis.h`](include/erlis/erlis.h)

```cpp
namespace erlis
{
    // A real Erlang shell (erl) — slow, ~1 s per call
    [[nodiscard]] std::vector<std::uint8_t> binary_term(const std::string_view term);

    // A built-in Erlang parser (EI) — fast, no process spawned
    [[nodiscard]] std::vector<std::uint8_t> binary_term2(const std::string_view term);
}
```

| Function | How it works | Pros | Cons |
|---|---|---|---|
| `binary_term` | Runs the `erl` interpreter found by `FindErlang` at configure time (the path is baked into the library; in explicit-paths mode it falls back to `erl` from PATH) with `-noinput -eval "io:write(erlang:term_to_binary(...))"` via `popen`, and parses the output | Guaranteed real-Erlang semantics; supports every type the Erlang interpreter handles | Slow (~1 s per call); requires a runnable `erl` |
| `binary_term2` | Parses the term in-process with `ei_new_format` from `erl_interface` | Fast, no external process; the supported type set is limited (for example, no binaries) | A subset of the EI parser's syntax |

Both functions throw on error (`std::runtime_error` / `std::invalid_argument`).

`binary_term2` is always available, but its implementation depends on the `erl_interface` version (the `Erlang_ERL_INTERFACE_VERSION` variable, known only in auto-detection mode):

- version < 5.5 (or unknown) — the term is parsed by the bundled `ei_new_format` parser (a backport of the newer EI parser, in particular with map support);
- version ≥ 5.5 (OTP ≥ 26.2) — `ei_new_format` and `ei_malloc` are not compiled, and the term is parsed by the standard `ei_x_format`.

The `ERLIS_NO_EI_NEW_FORMAT` definition (public, propagated to consumers) marks the second variant and lets you split code on `#ifdef` if needed.

### Example

```cpp
#include <erlis/erlis.h>

const auto bin = erlis::binary_term2(R"({"ABC", [1,2,3], #{a=>1}})");
// bin — External Term Format bytes, ready for ei_send_term / NIF, etc.
```

## Requirements

- C++20
- CMake ≥ 3.19
- Erlang/OTP: the `erl_interface` library (`libei`, header `ei.h`) and a runnable `erl` executable

Erlang is located by the CMake module [`cmake/FindErlang.cmake`](cmake/FindErlang.cmake), which supports two modes:

- **Automatic** (default): finds `erl` and queries it for the OTP component locations, `Erlang_OTP_VERSION`, and the `erl_interface` application version (`Erlang_ERL_INTERFACE_VERSION`).
- **Explicit paths** (for example, for cross-compilation): `erl` is never invoked,

  ```sh
  cmake -B build \
    -DERLANG_EI_INCLUDE=<sysroot>/lib/erlang/lib/erl_interface-5.5/include \
    -DERLANG_EI_LIB=<sysroot>/lib/erlang/lib/erl_interface-5.5/lib
  ```

  The `Erlang_ROOT` / `ERLANG_ROOT` / `ENV{ERLANG_HOME}` / `ERLANG_INCLUDE` variables are honored.

## Building

```sh
cmake -B build
cmake --build build
```

The result is the static library `liberlis.a` (imported target `erlis`).

Public targets: `erlis` (the static library); the links to `Erlang::EI` and `Erlang::Erlang` are propagated to consumers through `PUBLIC`.

### Using it in your own project

```cmake
add_subdirectory(erlis)
target_link_libraries(my_app PRIVATE erlis)
```

```cpp
#include <erlis/erlis.h>
```

### Tests

```sh
cmake -B build -DERLIS_TESTS=ON
cmake --build build
./build/tests/erlisTests   # main.cpp: prints the bytes every which way
```

## Project layout

```
erlis/
├── include/erlis/erlis.h      # public header
├── src/
│   ├── erlis.cpp              # binary_term / binary_term2 implementations
│   ├── ei_new_format.{h,cpp}  # built-in Erlang term parser
│   └── ei_malloc.{h,cpp}      # EI allocator wrappers
├── cmake/FindErlang.cmake     # locates Erlang/OTP and erl_interface
├── tests/                     # usage example/test
├── CMakeLists.txt
└── LICENSE                    # MIT
```

## License

[MIT](LICENSE) (c) 2023 Anton Filippov
