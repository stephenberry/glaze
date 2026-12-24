#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace erlis
{

// use real erlang shell for make binary (slow, about 1s)
[[nodiscard]] std::vector<std::uint8_t> binary_term(const std::string_view term);

// use erlang parser for make binary (fast)
// parsed by the bundled ei_new_format when built against erl_interface < 5.5,
// or by the standard ei_x_format when built against erl_interface >= 5.5
[[nodiscard]] std::vector<std::uint8_t> binary_term2(const std::string_view term);

// Batched results of try_binary_terms / terms_to_text. The boundary is
// exception-free on purpose: the test target is compiled with -fno-exceptions,
// so failures are reported in-band through ok/error.
struct terms_bytes
{
	bool ok = false;
	std::vector<std::vector<std::uint8_t>> terms;
	std::string error;
};

// N term literals -> N External Term Format binaries in ONE real erl
// invocation (each printed via io_lib:write as `<<b1,b2,...>>`).
// Term literals must not contain single quotes (they are spliced into an
// -eval program wrapped in single quotes).
[[nodiscard]] terms_bytes try_binary_terms(const std::vector<std::string_view> terms);

struct terms_text
{
	bool ok = false;
	std::vector<std::string> lines;
	std::string error;
};

// N external-term binaries -> N canonical text lines in ONE real erl
// invocation. Each line is the io_lib:write form of the term Erlang decoded
// from the binary, with map entries sorted lexicographically as {map, Pairs}
// so the output is comparable across runs. A binary Erlang rejects decodes
// to `{rejected, Reason}` instead of a line crash.
// Binaries are handed to erl through temporary files (one per term), since a
// term can grow beyond what fits in a single -eval argument.
[[nodiscard]] terms_text terms_to_text(const std::vector<std::vector<std::uint8_t>> terms);

} // namespace erlis
