// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <string>

#include "glaze/glaze.hpp"

// The purpose of this command line interface menu is to use reflection to build the menu,
// but also allow this menu to be registered as an RPC interface.
// So, either the command line interface can be used or another program can call the same
// functions over RPC.

namespace glz
{
   // To support bool and std::atomic<bool> and other custom boolean types
   template <class T>
   concept cli_menu_boolean = requires(T t) {
      { t } -> std::convertible_to<bool>;
   };

   namespace detail
   {
      template <class T>
      inline void print_input_type()
      {
         if constexpr (string_t<T>) {
            std::printf("json string> ");
         }
         else if constexpr (num_t<T>) {
            std::printf("json number> ");
         }
         else if constexpr (readable_array_t<T> || tuple_t<T> || is_std_tuple<T>) {
            if constexpr (tuple_t<T> || is_std_tuple<T>) {
               std::printf("json array[%d]>", int(glz::tuple_size_v<T>));
            }
            else {
               std::printf("json array> ");
            }
         }
         else if constexpr (boolean_like<T>) {
            std::printf("json bool> ");
         }
         else if constexpr (glaze_object_t<T> || reflectable<T> || writable_map_t<T>) {
            std::printf("json object> ");
         }
         else {
            std::printf("json> ");
         }
      }

      // Reads one line of any length from stdin, leaving out its newline.
      // Returns false when there is no line, because the input has ended or could not be read.
      inline bool read_line(std::string& line)
      {
         line.clear();
         int c{};
         while ((c = std::getc(stdin)) != EOF && c != '\n') {
            line.push_back(char(c));
         }
         return c == '\n' || (std::feof(stdin) && !line.empty());
      }
   }

   // When running with exceptions enabled we allow the user to provide an exceptions callback, which will be invoked
   // when an exception is thrown from running a menu item. The exception callback must take a `const std::exception&`

   template <auto Opts = opts{.prettify = true}, class T, cli_menu_boolean ShowMenu = std::atomic<bool>>
      requires(glaze_object_t<T> || reflectable<T>)
#if __cpp_exceptions
   inline void run_cli_menu(T& value, ShowMenu&& show_menu, auto&& exception_callback)
#else
   inline void run_cli_menu(T& value, ShowMenu&& show_menu = true)
#endif
   {
      using namespace detail;

      static constexpr auto N = reflect<T>::size;

      auto execute_menu_item = [&](const auto item_number) {
         if (item_number == N + 1) {
            show_menu = false;
            return;
         }

         [[maybe_unused]] decltype(auto) t = [&] {
            if constexpr (reflectable<T>) {
               return to_tie(value);
            }
            else {
               return nullptr;
            }
         }();

         if (item_number > 0 && item_number <= long(N)) {
            visit<N>(
               [&]<size_t I>() {
                  using E = refl_t<T, I>;

                  // MSVC bug requires Index alias here
                  decltype(auto) func = [&]<size_t J>() -> decltype(auto) {
                     if constexpr (reflectable<T>) {
                        return get_member(value, get<J>(t));
                     }
                     else {
                        return get_member(value, get<J>(reflect<T>::values));
                     }
                  }.template operator()<I>();

                  using Func = decltype(func);
                  if constexpr (std::is_member_function_pointer_v<std::decay_t<Func>>) {
                     using F = std::decay_t<Func>;
                     using Ret = typename return_type<F>::type;
                     using Tuple = typename inputs_as_tuple<F>::type;
                     constexpr auto n_args = glz::tuple_size_v<Tuple>;

                     if constexpr (n_args == 0) {
                        if constexpr (std::same_as<Ret, void>) {
                           (value.*func)();
                        }
                        else {
                           const auto result = glz::write<Opts>((value.*func)()).value_or("result serialization error");
                           std::printf("%.*s\n", int(result.size()), result.data());
                        }
                     }
                     else if constexpr (n_args == 1) {
                        using Params = glz::tuple_element_t<0, Tuple>;
                        using P = std::decay_t<Params>;
                        constexpr auto N = glz::tuple_size_v<Tuple>;
                        static_assert(N == 1, "Only one input is allowed for your function");
                        std::string input{};
                        if constexpr (is_help<P>) {
                           std::printf("%.*s\n", int(P::help_message.size()), P::help_message.data());
                           print_input_type<typename P::value_type>();
                        }
                        else {
                           print_input_type<P>();
                        }

                        if (read_line(input)) {
                           const std::string_view input_sv{input};
                           P params{};
                           // is_padded is the caller's promise about their own buffer, not this one.
                           const auto ec = glz::read<is_padded_off<Opts>()>(params, input_sv);
                           if (ec) {
                              const auto error = glz::format_error(ec, input_sv);
                              std::printf("%.*s\n", int(error.size()), error.data());
                           }
                           else {
                              if constexpr (std::same_as<Ret, void>) {
                                 (value.*func)(params);
                              }
                              else {
                                 const auto result =
                                    glz::write<Opts>((value.*func)(params)).value_or("result serialization error");
                                 std::printf("%.*s\n", int(result.size()), result.data());
                              }
                           }
                        }
                        else {
                           std::fprintf(stderr, "Invalid input.\n");
                        }
                     }
                     else {
                        static_assert(false_v<Func>, "function cannot have more than one input");
                     }
                  }
                  else if constexpr (std::is_invocable_v<Func>) {
                     using R = std::invoke_result_t<Func>;
                     if constexpr (std::same_as<R, void>) {
                        func();
                     }
                     else {
                        const auto result = glz::write<Opts>(func()).value_or("result serialization error");
                        std::printf("%.*s\n", int(result.size()), result.data());
                     }
                  }
                  else if constexpr (is_invocable_concrete<std::remove_cvref_t<Func>>) {
                     using Tuple = invocable_args_t<std::remove_cvref_t<Func>>;
                     using Params = glz::tuple_element_t<0, Tuple>;
                     using P = std::decay_t<Params>;
                     constexpr auto N = glz::tuple_size_v<Tuple>;
                     static_assert(N == 1, "Only one input is allowed for your function");
                     std::string input{};
                     if constexpr (is_help<P>) {
                        std::printf("%.*s\n", int(P::help_message.size()), P::help_message.data());
                        print_input_type<typename P::value_type>();
                     }
                     else {
                        print_input_type<P>();
                     }

                     if (read_line(input)) {
                        const std::string_view input_sv{input};
                        using R = std::invoke_result_t<Func, Params>;
                        P params{};
                        // is_padded is the caller's promise about their own buffer, not this one.
                        const auto ec = glz::read<is_padded_off<Opts>()>(params, input_sv);
                        if (ec) {
                           const auto error = glz::format_error(ec, input_sv);
                           std::printf("%.*s\n", int(error.size()), error.data());
                        }
                        else {
                           if constexpr (std::same_as<R, void>) {
                              func(params);
                           }
                           else {
                              const auto result = glz::write<Opts>(func(params)).value_or("result serialization error");
                              std::printf("%.*s\n", int(result.size()), result.data());
                           }
                        }
                     }
                     else {
                        std::fprintf(stderr, "Invalid input.\n");
                     }
                  }
                  else if constexpr (glaze_object_t<E> || reflectable<E>) {
                     std::atomic<bool> menu_boolean = true;
                     if constexpr (reflectable<T>) {
#if __cpp_exceptions
                        run_cli_menu<Opts>(get<I>(t), menu_boolean, exception_callback);
#else
                        run_cli_menu<Opts>(get<I>(t), menu_boolean);
#endif
                     }
                     else {
                        decltype(auto) v = get_member(value, get<I>(reflect<T>::values));
#if __cpp_exceptions
                        run_cli_menu<Opts>(v, menu_boolean, exception_callback);
#else
                        run_cli_menu<Opts>(v, menu_boolean);
#endif
                     }
                  }
                  else if constexpr (check_hide_non_invocable(Opts)) {
                  }
                  else {
                     static_assert(false_v<Func>, "Your function is not invocable or not concrete");
                  }
               },
               item_number - 1);
         }
         else {
            std::fprintf(stderr, "Invalid menu item.\n");
         }
      };

      while (show_menu) {
         std::printf("================================\n");
         for_each<N>([&]<auto I>() {
            using E = refl_t<T, I>;
            constexpr sv key = reflect<T>::keys[I];

            if constexpr (glaze_object_t<E> || reflectable<E>) {
               std::printf("  %d   %.*s\n", uint32_t(I + 1), int(key.size()), key.data());
            }
            else {
               [[maybe_unused]] decltype(auto) t = [&] {
                  if constexpr (reflectable<T>) {
                     return to_tie(value);
                  }
                  else {
                     return nullptr;
                  }
               }();

               decltype(auto) func = [&]() -> decltype(auto) {
                  if constexpr (reflectable<T>) {
                     return get<I>(t);
                  }
                  else {
                     return get_member(value, get<I>(reflect<T>::values));
                  }
               }();

               using Func = decltype(func);
               if constexpr (std::is_member_function_pointer_v<std::decay_t<Func>>) {
                  std::printf("  %d   %.*s\n", uint32_t(I + 1), int(key.size()), key.data());
               }
               else if constexpr (std::is_invocable_v<Func>) {
                  std::printf("  %d   %.*s\n", uint32_t(I + 1), int(key.size()), key.data());
               }
               else if constexpr (is_invocable_concrete<std::remove_cvref_t<Func>>) {
                  std::printf("  %d   %.*s\n", uint32_t(I + 1), int(key.size()), key.data());
               }
               else if constexpr (check_hide_non_invocable(Opts)) {
                  // do not print non-invocable member
               }
               else {
                  static_assert(false_v<Func>, "Your function is not invocable or not concrete");
               }
            }
         });
         std::printf("  %d   Exit Menu\n", uint32_t(N + 1));
         std::printf("--------------------------------\n");

         std::printf("cmd> ");
         std::fflush(stdout);

         std::string line{};
         bool has_line{};
         do { // skipping blank lines is needed to support std::cin within user functions
            errno = 0;
            has_line = read_line(line);
         } while (has_line && line.empty());

         if (!has_line) {
            if (errno == EINTR) {
               continue; // a signal interrupted the read, and its handler may have changed show_menu
            }
            // No more commands can arrive, so asking again would never end
            std::printf("\n");
            show_menu = false;
            break;
         }

         const auto word = std::string_view{line}.substr(0, 5);
         if (word == "cls" || word == "clear") {
            std::printf("\n");
            continue;
         }

         // https://web.archive.org/web/20201112034702/http://sekrit.de/webdocs/c/beginners-guide-away-from-scanf.html
         char* endptr{};
         errno = 0; // reset error number
         const long cmd = std::strtol(line.c_str(), &endptr, 10);
         if ((errno != ERANGE) && (endptr != line.c_str()) && (*endptr == '\0')) {
#if __cpp_exceptions
            if constexpr (std::invocable<decltype(exception_callback), const std::exception&>) {
               try {
                  execute_menu_item(cmd);
               }
               catch (const std::exception& e) {
                  exception_callback(e);
               }
            }
            else {
               execute_menu_item(cmd);
            }
#else
            execute_menu_item(cmd);
#endif
            continue;
         }

         std::fprintf(stderr, "Invalid input.\n");
      }
   }

#if __cpp_exceptions
   // Version without exception callback for platforms with exceptions enabled
   template <auto Opts = opts{.prettify = true}, class T, cli_menu_boolean ShowMenu = std::atomic<bool>>
      requires(glaze_object_t<T> || reflectable<T>)
   inline void run_cli_menu(T& value, ShowMenu&& show_menu = true)
   {
      run_cli_menu<Opts>(value, show_menu, nullptr);
   }
#endif
}
