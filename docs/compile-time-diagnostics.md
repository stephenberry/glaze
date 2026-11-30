# Compile Time Diagnostics

When a struct has a member that a format cannot write or read, Glaze reports it at compile time and
names the member.

## The Error

```c++
class Opaque
{
   int value{}; // private: not an aggregate, so traditional reflection cannot see into it

public:
   static constexpr bool glaze_reflect = false; // C++26 reflection opts out explicitly
   Opaque() = default;
};

struct Outer
{
   int a{};
   Opaque o{}; // no glz::meta and not reflectable: no format has a writer or reader for it
   int b{};
};

void write_example()
{
   std::string buffer;
   auto ec = glz::write_json(Outer{}, buffer);
   (void)ec; // the writer is rejected at compile time, so this line is never reached
}
```

The compiler reports a named error that identifies the object, the format, the member's index, its
key and its type (on GCC this is the first error; some paths may print cascade errors after it):

```
In instantiation of 'struct glz::detail::unsupported_writer<Outer, 10, 1,
  glz::string_literal<2>{"o"}, glz::string_literal<7>{"Opaque"}>':
include/glaze/core/reflect.hpp: error: static assertion failed: glz::to<Format, T>: one of this
object's members has no writer for this format. The glz::detail::unsupported_writer specialization in
the trace above names it: after the object come the format id and the member's index in
glz::reflect<T>, then the member's key and the name of its type. Give that type a glz::meta
specialization, make it reflectable, or, where the format supports skipping, exclude the member with
glz::skip.
```

The instantiation trace carries the identification because a compile time diagnostic cannot hold a
string value:

| Trace Argument | Meaning |
|----------------|---------|
| `Outer` | The object being written |
| `10` | The format id, `glz::JSON` |
| `1` | The member's index in `glz::reflect<Outer>` |
| `glz::string_literal<2>{"o"}` | The key the output uses, so a key renamed through `glz::meta` is reported under its document name |
| `glz::string_literal<7>{"Opaque"}` | The member's type |

Without the check, the same struct fails from inside the member loop. The only clue is
`error: incomplete type 'glz::to<10, Opaque>' used in nested name specifier`: a format id, no member,
and a stack of instantiation frames around it.

## Which Formats Report

JSON, JSONB, BEVE (both layouts), CBOR, MSGPACK (both its keyed and positional layouts, and its
tie-based path), BSON, YAML, TOML and CSV report in both directions where the format has that
direction. The format
ids that appear in a report are:

| Format | ID | Format | ID |
|--------|----|--------|----|
| BEVE | 1 | MSGPACK | 30 |
| CBOR | 2 | TOML | 400 |
| JSONB | 3 | YAML | 450 |
| BSON | 4 | CSV | 10000 |
| JSON | 10 | EETF (read only) | 20000 |

NDJSON needs nothing of its own: records are written through the JSON writer and reported under the
JSON id (10). EETF reads members through the same check. Its write side does not report a member: its
least specialized `to<EETF, T>` matches every type, so the member check cannot find one without a
writer, and the writer does not implement `glz::skip` either (its member loop has no skip check). That
specialization carries a message of its own instead of leaving the dispatcher to report a missing
`op`; the message points to `glz::meta` and reflectability, not to `glz::skip`.

EETF has no case in `tests/diagnostics_test/cases`: its headers include `<ei.h>` and are only built
with `GLZ_ENABLE_EETF`, so the suite leaves EETF out.

## What Is Not Reported

- **A member whose type contains an unsupported type.** `std::vector<Opaque>`, `std::optional<Opaque>`,
  `std::variant<int, Opaque>` and `std::map<K, Opaque>` answer as supported, because
  `to<Format, std::vector<T>>` and friends exist as specializations. The failure then comes from
  inside the container's writer or reader, with the original message this check exists to replace.
  For BSON the variant case is explicit: `bson_writes_member_inline` answers true for every
  `is_variant` without looking at its alternatives, so a variant member is never reported there even
  when an alternative cannot be written. CSV has no `to<CSV, std::optional<T>>` or
  `to<CSV, std::variant<...>>`, so those members are reported instead. Catching any of this would
  mean instantiating the container's writer or reader, which is the cost the check avoids.
- **A type the compiler cannot name.** The report carries the member's key and type name as template
  arguments, so it requires the compiler to be able to name the member's type. When the compiler
  cannot, its own error about the type appears instead of the report. Member names are produced
  through `fake_object_storage` in `glaze/reflection/get_name.hpp`; type names go through
  `mangled_name` in the same file. Local types were verified to report normally with GCC 15.2, and
  behavior on other compilers was not verified.
- **Members that are skipped by design.** `glz::skip`, `hidden`, includers and `meta::skip` for the
  operation being compiled are passed over by the check, so a field with no writer for that direction
  can sit in a struct without breaking it. The exemption lives in the check, not in the formats, and
  the formats are not uniform about what they implement: CSV's writer and reader do not consult
  `meta::skip` or `always_skipped`, the readers of TOML and YAML do not consult `always_skipped`, and
  EETF's reader consults neither and has no `from<EETF, skip>` or `from<EETF, hidden>`. In those
  places the check is silent, but the format's own member loop still fails -- except for CSV's
  reader, which has a `from<CSV, skip>` specialization and skips a `glz::skip` member anyway. This
  is a known limitation; the format code is unchanged.
- **A `const` member whose type has no reader.** The readers that pass over a `const` member instead
  of reading into it (JSON, JSONB, BEVE, CBOR and EETF) do not report it; the other formats read
  through `from<Format, M>` and report it. A new format whose reader skips `const` declares
  `detail::reader_skips_const<Format>`.
- **Function pointer members.** They are never reported, in any format. What a format would actually
  do with one is not uniform. With `write_function_pointers` off (the default), every keyed object
  writer except CSV's and EETF's omits both kinds; MSGPACK's positional `structs_as_arrays` layout
  omits neither. With the option on, only JSON and BEVE have writers for both kinds, JSONB and CBOR
  only for member function pointers, and BSON, MSGPACK, TOML and YAML fail to compile. CSV and EETF
  fail either way: `opts_csv` has no `write_function_pointers` option, EETF's writer does not consult
  it, and EETF's member loop does not skip function pointers. On the read side, JSON skips free
  function pointers and reports a runtime error (`attempt_member_func_read`) for member function
  pointers; BEVE, CBOR and JSONB have a no-op `from` for member function pointers; the other readers
  have no reader for either kind and fail in their own member loop. The exemption is the lenient
  direction: such a member is never reported, which is not the same as being writable or readable
  everywhere.
- **A member whose declared type is a wrapper with its own writer.** `glz::custom` and the other
  wrapper types are written through the wrapper, so the check sees the wrapper type and asks about
  it. A value stored behind a `glz::custom` getter that has no writer of its own is not reported,
  and a reader could not see it anyway.

## `write_supported` and `read_supported` Are Unchanged

The check lives inside the writer and reader functions, not at class scope on `to<Format, T>`, and
it has to. `write_supported<T, Format>` is `requires { to<Format, T>{}; } &&
top_level_supported<Format, T>`, so a `static_assert` in the class body would fire while that
feature probe is evaluated and turn a query generic code depends on into a hard error. `op` is a
member template, so an assert in its body is invisible to the probe.

The concepts still answer `true` for a struct whose member has no writer: the class exists, its
member does not. Code that gates on `write_supported` and then writes still gets the compile error
described above; the concept answers the question it always answered.

The check's per-member question is narrower: it asks whether `to<Format, M>` (or `from<Format, M>`)
exists, without `top_level_supported`; a `const` member on a reader that skips it is the one
exception. The difference matters for BSON, whose top level must be a
document. `write_supported<int, BSON>` is false, but a struct's `int` member is written by the object
writer all the same, so asking the public concept would reject every BSON struct with a scalar
member.

## Adding a Format

Nothing enforces the check: a format's object writer and reader ask for it by hand, as the first
statement of `op()` or of the member-loop function `op()` delegates to. CBOR and MSGPACK put it in
`write_members` as well, because an internally tagged variant merges its discriminator into the
alternative's map and calls that function directly. YAML's block and flow mapping helpers, TOML's
inline-table and nested-table writers, and CSV's row readers and writers carry it for the same
reason: their object writer is not on the path that emits the members.

```c++
template <auto Opts, class B>
static void op(auto&& value, is_context auto&& ctx, B&& b, auto& ix)
{
   static_assert(detail::writable_members<MyFormat, T>,
                 "One of this object's members has no writer for MyFormat.");
   ...
}
```

A format that omits it keeps the old error from inside its member loop. A format whose object writer
emits some members itself, instead of dispatching to `to<Format, M>`, declares that with
`detail::writer_emits_member_inline<Format, M>`. BSON does, because a BSON element carries its type
next to its key: it emits nullable, null and variant members itself, and unwraps the transparent
write wrappers (a mimic and a `glz::custom` accessor) to one of those. TOML does for members that
are always null, which its writer emits as nothing. The declaration is per direction and only for
what the writer really handles: TOML's reader has no reader for those members either, so nothing is
exempted on that side and the diagnostic still reports them. A reader that passes over a `const`
member instead of dispatching to `from` declares `detail::reader_skips_const<Format>`; JSON, BEVE,
CBOR, JSONB and EETF do.
