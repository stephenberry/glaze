#include <array>
#include <atomic>
#include <charconv>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <stdio.h>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <unistd.h>

#include <ei.h>

#include <erlis/erlis.h>

#ifndef ERLIS_NO_EI_NEW_FORMAT
#include "ei_new_format.h"
#endif

namespace
{

// erl interpreter found by FindErlang at configure time; fall back to a
// plain PATH lookup when the layout was supplied with explicit paths
#ifdef ERLIS_ERL_BIN
constexpr std::string_view erl_executable{ERLIS_ERL_BIN};
#else
constexpr std::string_view erl_executable{"erl"};
#endif

using pclose_deleter = int (*)(FILE *);

// One interpreter invocation for the whole batch: `erl -noinput -eval <body> -s init stop`.
// body must not contain single quotes (it is shell-quoted with them). Returns false when
// the interpreter could not be started or exited non-zero; output holds stdout+stderr.
bool run_erl_eval(const std::string& body, std::string& output)
{
	std::stringstream es;
	es << std::quoted(erl_executable, '\'');
	const std::string quoted_erl = es.str();
	const std::string cmd =
		std::vformat(R"({} -noinput -eval '{}' -s init stop 2>&1)",
					 std::make_format_args(quoted_erl, body));

	std::array<char, 1024> buffer;
	FILE* pipe = ::popen(cmd.c_str(), "r");
	if (!pipe)
	{
		return false;
	}

	while (fgets(buffer.data(), buffer.size(), pipe) != nullptr)
	{
		output += buffer.data();
	}

	return ::pclose(pipe) == 0;
}

std::vector<std::string> split_lines(const std::string& text)
{
	std::vector<std::string> lines;
	std::size_t start = 0;
	while (start < text.size())
	{
		const std::size_t nl = text.find('\n', start);
		if (nl == std::string::npos)
		{
			lines.push_back(text.substr(start));
			break;
		}
		lines.push_back(text.substr(start, nl - start));
		start = nl + 1;
	}
	while (!lines.empty() && lines.back().empty())
		lines.pop_back();
	return lines;
}

// The io_lib:write form of a binary, `<<131, 97, 0>>` (spaces after commas
// allowed), into its bytes.
bool parse_binary_line(const std::string& line, std::vector<std::uint8_t>& out)
{
	std::size_t i = 0;
	const auto skip_ws = [&] {
		while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
			++i;
	};

	skip_ws();
	if (line.compare(i, 2, "<<") != 0)
		return false;
	i += 2;

	skip_ws();
	if (i < line.size() && line[i] != '>')
	{
		for (;;)
		{
			const std::size_t s = i;
			while (i < line.size() && line[i] >= '0' && line[i] <= '9')
				++i;
			if (i == s)
				return false;
			std::uint8_t b;
			const auto [ptr, ec] = std::from_chars(line.data() + s, line.data() + i, b);
			if (ec != std::errc())
				return false;
			out.push_back(b);
			skip_ws();
			if (i >= line.size())
				return false;
			if (line[i] == ',')
			{
				++i;
				skip_ws();
				continue;
			}
			break; // at the first '>'
		}
	}
	++i; // first '>'
	skip_ws();
	if (i >= line.size() || line[i] != '>')
		return false;
	++i;
	skip_ws();
	return i == line.size();
}

// Erlang string literal quoting (file paths only; backslash and double quote).
std::string erl_string(const std::string_view s)
{
	std::string out;
	out.reserve(s.size());
	for (const char c : s)
	{
		if (c == '"' || c == '\\')
			out += '\\';
		out += c;
	}
	return out;
}

std::atomic<unsigned> temp_seq{0};

// Removes the temp directory on every path out of terms_to_text.
struct dir_guard
{
	std::filesystem::path dir;
	~dir_guard()
	{
		if (!dir.empty())
		{
			std::error_code ec;
			std::filesystem::remove_all(dir, ec);
		}
	}
};

} // namespace

namespace erlis
{

std::vector<std::uint8_t> binary_term(const std::string_view term)
{
	using pclose_deleter = int (*)(FILE *);
	constexpr std::string_view fmt{R"({} -noinput -eval 'io:write(erlang:term_to_binary({})).' -s init stop)"};

	// single-quote the interpreter path (safe for spaces in the path)
	std::stringstream es;
	es << std::quoted(erl_executable, '\'');
	const auto quoted_erl{es.str()};

	std::string cmd = std::vformat(fmt, std::make_format_args(quoted_erl, term));

	std::array<char, 128> output_buffer;
	std::string output;

	std::unique_ptr<FILE, pclose_deleter> pipe(popen(cmd.c_str(), "r"), pclose);
	if (!pipe)
	{
		throw std::runtime_error("popen() failed!");
	}

	while (fgets(output_buffer.data(), output_buffer.size(), pipe.get()) != nullptr)
	{
		output += output_buffer.data();
	}

	// parse output to vector
	std::vector<std::uint8_t> res;
	res.reserve(output.size() / 2);

	auto c = output.begin();
	auto s = c;
	while (c != output.end())
	{
		if (*c < '0' || *c > '9')
		{
			if (c != s)
			{
				std::uint8_t b;
				const auto [ptr, ec] = std::from_chars(&*s, &*c, b);
				if (ec == std::errc())
					res.push_back(b);
				else if (ec == std::errc::invalid_argument)
					throw std::invalid_argument("invalid data: " + *s);
				else if (ec == std::errc::result_out_of_range)
					throw std::invalid_argument("number larger than uint8: " + *s);

				s = ++c;
			}
			else
			{
				++c;
				++s;
			}
		}
		else
		{
			++c;
		}
	}

	return res;
}

std::vector<std::uint8_t> binary_term2(const std::string_view term)
{
	[[maybe_unused]] static const int i = ei_init();
	ei_x_buff buf;
	ei_x_new(&buf);

#ifdef ERLIS_NO_EI_NEW_FORMAT
	// erl_interface >= 5.5 parses term literals in the standard ei_x_format
	const int err = ei_x_format(&buf, term.data());
#else
	const int err = ei_new_format(&buf, term.data());
#endif
	if (err)
	{
		throw std::runtime_error("bad term");
	}

	std::vector<std::uint8_t> ret(buf.index, 0);
	std::memcpy(ret.data(), buf.buff, buf.index);
	ei_x_free(&buf);
	return ret;
}

terms_bytes try_binary_terms(const std::vector<std::string_view> terms)
{
	try
	{
		terms_bytes result;
		if (terms.empty())
		{
			result.error = "empty term list";
			return result;
		}

		std::string body;
		for (const auto& term : terms)
		{
			if (term.find('\'') != std::string_view::npos)
			{
				result.error = "single quote in term literal: " + std::string(term);
				return result;
			}
			if (!body.empty())
				body += ", ";
			body += "io:format(\"~s~n\", [io_lib:write(erlang:term_to_binary(" + std::string(term) + "))])";
		}
		body += ".";

		std::string output;
		if (!run_erl_eval(body, output))
		{
			result.error = "erl failed: " + output;
			return result;
		}

		const std::vector<std::string> lines = split_lines(output);
		if (lines.size() != terms.size())
		{
			result.error = std::format("expected {} lines, got {}\n{}", terms.size(), lines.size(), output);
			return result;
		}

		result.terms.reserve(lines.size());
		for (const auto& line : lines)
		{
			std::vector<std::uint8_t> bytes;
			if (!parse_binary_line(line, bytes))
			{
				result.error = "bad binary line: " + line;
				return result;
			}
			result.terms.push_back(std::move(bytes));
		}

		result.ok = true;
		return result;
	}
	catch (const std::exception& e)
	{
		terms_bytes result;
		result.error = e.what();
		return result;
	}
	catch (...)
	{
		terms_bytes result;
		result.error = "unknown exception";
		return result;
	}
}

terms_text terms_to_text(const std::vector<std::vector<std::uint8_t>> terms)
{
	try
	{
		terms_text result;
		if (terms.empty())
		{
			result.error = "empty term list";
			return result;
		}

		std::error_code ec;
		const std::filesystem::path dir =
			std::filesystem::temp_directory_path(ec) /
			std::format("erlis_{}_{}", static_cast<unsigned long long>(::getpid()), temp_seq.fetch_add(1) + 1);
		if (ec)
		{
			result.error = "temp_directory_path: " + ec.message();
			return result;
		}

		dir_guard guard{dir};
		std::filesystem::create_directories(dir, ec);
		if (ec)
		{
			result.error = "creating temp dir: " + ec.message();
			return result;
		}

		std::string ps;
		for (std::size_t i = 0; i < terms.size(); ++i)
		{
			const std::filesystem::path file = dir / std::format("term{}", i);
			std::ofstream out(file, std::ios::binary);
			if (out)
			{
				out.write(reinterpret_cast<const char*>(terms[i].data()),
							static_cast<std::streamsize>(terms[i].size()));
			}
			if (!out)
			{
				result.error = "writing temp file " + file.string();
				return result;
			}
			if (!ps.empty())
				ps += ", ";
			ps += '"' + erl_string(file.string()) + '"';
		}

		// try/catch, not `catch`: `catch` turns a raised error into a plain {error, R, ST}
		// value, which a case match cannot tell apart from a *decoded* term that happens to
		// be such a tuple (and an uppercase pattern variable like {EXIT, R} matches *any*
		// 2-tuple). Classifying at the exception boundary keeps the two apart.
		// depth is far above the longest list the tests produce; a flat list longer than
		// depth-1 elements would be printed truncated as [... |...].
		const std::string body =
			"Ps = [" + ps + "], "
			"L = [B || {ok, B} <- [file:read_file(P) || P <- Ps]], "
			"N = fun "
			"N(M) when is_map(M) -> {map, lists:sort(maps:to_list(M))}; "
			"N(L) when is_list(L) -> [N(X) || X <- L]; "
			"N(T) when is_tuple(T) -> lists:map(N, tuple_to_list(T)); "
			"N(X) -> X "
			"end, "
			"F = fun(B) -> try {ok, erlang:binary_to_term(B)} "
			"catch "
			"error:R -> {rejected, R}; "
			"exit:R -> {rejected, R}; "
			"throw:R -> {rejected, R} "
			"end end, "
			"[begin "
			"case F(X) of "
			"{ok, T} -> io:format(\"~s~n\", [io_lib:write(N(T), [{depth, 100000}])]); "
			"{rejected, R} -> io:format(\"~s~n\", [io_lib:write({rejected, R}, [])]) "
			"end "
			"end || X <- L].";

		std::string output;
		const bool ok = run_erl_eval(body, output);

		if (!ok)
		{
			result.error = "erl failed: " + output;
			return result;
		}

		std::vector<std::string> lines = split_lines(output);
		if (lines.size() != terms.size())
		{
			result.error = std::format("expected {} lines, got {}\n{}", terms.size(), lines.size(), output);
			return result;
		}

		result.lines = std::move(lines);
		result.ok = true;
		return result;
	}
	catch (const std::exception& e)
	{
		terms_text result;
		result.error = e.what();
		return result;
	}
	catch (...)
	{
		terms_text result;
		result.error = "unknown exception";
		return result;
	}
}

} // namespace erlis
