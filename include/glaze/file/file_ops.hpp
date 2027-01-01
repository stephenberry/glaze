// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#if defined(_WIN32) || defined(__unix__) || defined(__APPLE__) || defined(__CYGWIN__)
#include <stdio.h>
#include <sys/stat.h>
#endif

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

#include "glaze/core/context.hpp"

#if defined(_MSC_VER) && !defined(__clang__)
// Turn off MSVC warning for unsafe fopen
#pragma warning(push)
#pragma warning(disable : 4996)
#endif

namespace glz
{
   namespace detail
   {
      // Determine the size of an already-open regular file from its underlying
      // descriptor so that concurrent pathname replacements (e.g. atomic rename)
      // cannot make us read a truncated prefix of the open inode.
      [[nodiscard]] inline bool open_file_size(std::FILE* file, [[maybe_unused]] const std::string_view path,
                                               std::size_t& out_size)
      {
#if defined(_WIN32)
         const int fd = _fileno(file);
         if (fd < 0) {
            return false;
         }
         struct _stat64 st{};
         if (_fstat64(fd, &st) != 0) {
            return false;
         }
         if ((st.st_mode & _S_IFMT) != _S_IFREG || st.st_size < 0) {
            return false;
         }
         if constexpr (sizeof(st.st_size) > sizeof(std::size_t)) {
            if (static_cast<std::uint64_t>(st.st_size) > (std::numeric_limits<std::size_t>::max)()) {
               return false;
            }
         }
         out_size = static_cast<std::size_t>(st.st_size);
         return true;
#elif defined(__unix__) || defined(__APPLE__) || defined(__CYGWIN__)
         const int fd = fileno(file);
         if (fd < 0) {
            return false;
         }
         struct stat st{};
         if (fstat(fd, &st) != 0) {
            return false;
         }
         if (!S_ISREG(st.st_mode) || st.st_size < 0) {
            return false;
         }
         if constexpr (sizeof(st.st_size) > sizeof(std::size_t)) {
            if (static_cast<std::uint64_t>(st.st_size) > (std::numeric_limits<std::size_t>::max)()) {
               return false;
            }
         }
         out_size = static_cast<std::size_t>(st.st_size);
         return true;
#else
         std::error_code ec{};
         const auto n = std::filesystem::file_size(path, ec);
         if (ec) {
            return false;
         }
         if constexpr (sizeof(n) > sizeof(std::size_t)) {
            if (n > (std::numeric_limits<std::size_t>::max)()) {
               return false;
            }
         }
         out_size = static_cast<std::size_t>(n);
         return true;
#endif
      }
   }

   template <class T>
   [[nodiscard]] error_code file_to_buffer(T& buffer, auto* file, [[maybe_unused]] const std::string_view path)
   {
      if (!file) {
         return error_code::file_open_failure;
      }

      std::size_t n{};
      if (!detail::open_file_size(file, path, n)) {
         std::fclose(file);
         return error_code::file_open_failure;
      }
      buffer.resize(n);

      // The open descriptor's stat and the read below observe the file at two
      // different moments (for example, a concurrent in-place truncate on the
      // same inode), while replacement by rename leaves this descriptor bound
      // to the original inode. Trust the bytes actually read from the open
      // handle: a short read that is not a stream error simply means fewer bytes
      // remained, so keep what was read instead of failing. This keeps the
      // common case a single fread with no added cost.
      if (n > 0) {
         const auto read = std::fread(static_cast<void*>(buffer.data()), 1, n, file);
         if (read != n) {
            if (std::ferror(file)) {
               std::fclose(file);
               return error_code::file_open_failure;
            }
            buffer.resize(read);
         }
      }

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
