// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "glaze/core/context.hpp"

#if defined(_MSC_VER) && !defined(__clang__)
// Turn off MSVC warning for unsafe fopen
#pragma warning(push)
#pragma warning(disable : 4996)
#endif

namespace glz
{
   template <class T>
   [[nodiscard]] error_code file_to_buffer(T& buffer, auto* file, const std::string_view path)
   {
      if (!file) {
         return error_code::file_open_failure;
      }

      // The path may have been replaced or removed since `file` was opened, so its size is only a hint for
      // how much to allocate. The open handle decides what is read: keep reading until it ends.
      std::error_code ec{};
      std::uintmax_t size_hint = std::filesystem::file_size(path, ec);
      if (ec == std::errc::no_such_file_or_directory) {
         size_hint = 0;
      }
      else if (ec || size_hint >= (std::numeric_limits<std::size_t>::max)()) {
         std::fclose(file);
         return error_code::file_open_failure;
      }

      // The spare byte lets a correct hint reach the end of the file in a single fread.
      std::size_t capacity = static_cast<std::size_t>(size_hint) + 1;
      std::size_t size = 0;
      while (true) {
         buffer.resize(capacity);
         size += std::fread(static_cast<void*>(buffer.data() + size), 1, capacity - size, file);
         if (size < capacity) {
            break; // end of file or stream error
         }
         capacity *= 2;
      }
      if (std::ferror(file)) {
         std::fclose(file);
         return error_code::file_open_failure;
      }
      buffer.resize(size);

      if (std::fclose(file)) {
         return error_code::file_close_failure;
      }

      return {};
   }

   template <class T>
   [[nodiscard]] error_code file_to_buffer(T& buffer, const std::string_view file_name)
   {
      auto* file = std::fopen(file_name.data(), "rb");
      return file_to_buffer(buffer, file, file_name);
   }

   template <class T>
   std::string file_to_buffer(T&& file_name)
   {
      std::string buffer{};
      file_to_buffer(buffer, std::forward<T>(file_name));
      return buffer;
   }

   inline std::filesystem::path relativize_if_not_absolute(const std::filesystem::path& working_directory,
                                                           const std::filesystem::path& filepath)
   {
      if (filepath.is_absolute()) {
         return filepath;
      }

      return working_directory / filepath;
   }
}

#if defined(_MSC_VER) && !defined(__clang__)
// restore disabled warning
#pragma warning(pop)
#endif
