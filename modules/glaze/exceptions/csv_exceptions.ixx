// Glaze Library
// For the license information refer to glaze.ixx
// glz:header path="glaze/exceptions/csv_exceptions.hpp"
// glz:header std=<cstddef>
// glz:header std=<cstdint>
// glz:header std=<stdexcept>
// glz:header std=<string>
// glz:header std=<utility>
export module glaze.exceptions.csv_exceptions;

#if __cpp_exceptions

import glaze.exceptions.core_exceptions;
import glaze.util.string_literal;
import glaze;

import std;

using std::size_t;
using std::uint32_t;

// Calls to the non-throwing functions are qualified with glz::, because the wrappers here share their names and an
// unqualified call would find the wrapper itself.

namespace glz::ex
{
   export template <uint32_t layout = rowwise, class T, class Buffer>
   inline void read_csv(T&& value, Buffer&& buffer)
   {
      const auto ec = glz::read_csv<layout>(std::forward<T>(value), buffer);
      if (ec) {
         throw std::runtime_error("read_csv error: " + glz::format_error(ec, buffer));
      }
   }

   export template <uint32_t layout = rowwise, class T, class Buffer>
   [[nodiscard]] inline T read_csv(Buffer&& buffer)
   {
      T value{};
      const auto ec = glz::read<opts_csv{.layout = layout}>(value, buffer);
      if (ec) {
         throw std::runtime_error("read_csv error: " + glz::format_error(ec, buffer));
      }
      return value;
   }

   export template <uint32_t layout = rowwise, class T>
   inline void read_file_csv(T& value, const sv file_name, auto&& buffer)
   {
      const auto ec = glz::read_file_csv<layout>(value, file_name, buffer);
      if (ec == glz::error_code::file_open_failure) {
         throw std::runtime_error("file failed to open: " + std::string(file_name));
      }
      else if (ec) {
         throw std::runtime_error("read_file_csv error: " + glz::format_error(ec, buffer));
      }
   }
}

namespace glz::ex
{
   // Returns the byte count, like glz::ex::write.
   export template <uint32_t layout = rowwise, class T, class Buffer>
   inline size_t write_csv(T&& value, Buffer&& buffer)
   {
      const auto ec = glz::write_csv<layout>(std::forward<T>(value), buffer);
      if (ec) {
         throw std::runtime_error("write_csv error: " + glz::format_error(ec));
      }
      return ec.count;
   }

   export template <uint32_t layout = rowwise, class T>
   [[nodiscard]] inline std::string write_csv(T&& value)
   {
      auto result = glz::write_csv<layout>(std::forward<T>(value));
      if (!result) {
         throw std::runtime_error("write_csv error: " + glz::format_error(result.error()));
      }
      return std::move(result.value());
   }

   // requires file_name to be null terminated, so it is taken as a std::string like glz::write_file_csv
   export template <uint32_t layout = rowwise, class T>
   inline void write_file_csv(T&& value, const std::string& file_name, auto&& buffer)
   {
      const auto ec = glz::write_file_csv<layout>(std::forward<T>(value), file_name, buffer);
      if (ec == glz::error_code::file_open_failure) {
         throw std::runtime_error("file failed to open: " + file_name);
      }
      else if (ec) {
         throw std::runtime_error("write_file_csv error: " + glz::format_error(ec));
      }
   }
}

#endif
