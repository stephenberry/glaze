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
	std::string term;
};

// Try to make binary_to_term (to text in fact).
[[nodiscard]] terms_text text_term(const std::vector<std::uint8_t> & binary, int offset = 1);

} // namespace erlis
