// Glaze Library
// For the license information refer to glaze.hpp

#include <cstdio>
#include <fstream>
#include <functional>
#include <string>
#include <string_view>

#include "glaze/ext/cli_menu.hpp"
#include "scratch_directory.hpp"
#include "ut/ut.hpp"

using namespace ut;

// run_cli_menu reads its answers from stdin, so this suite writes a script and points stdin at it.
// See scratch_directory.hpp for why the directory is declared ahead of the suite.
const glz_test::scratch_directory scratch{"cli_menu_stdin_test"};

int last_input = -1;
std::string last_text{};

// Takes its parameter through a std::function member.
struct invocable_input
{
   std::function<void(int)> take = [](int i) { last_input = i; };
};

// Takes its parameter through a member function pointer, which run_cli_menu reads on a
// separate branch.
struct member_input
{
   void take(int i) { last_input = i; }
};

template <>
struct glz::meta<member_input>
{
   using T = member_input;
   static constexpr auto value = glz::object(&T::take);
};

// The same two routes, for an answer that can be any length.
struct invocable_text
{
   std::function<void(const std::string&)> take = [](const std::string& text) { last_text = text; };
};

struct member_text
{
   void take(const std::string& text) { last_text = text; }
};

template <>
struct glz::meta<member_text>
{
   using T = member_text;
   static constexpr auto value = glz::object(&T::take);
};

namespace
{
   // A show_menu that turns false by itself after enough prompts, so that a menu which never leaves
   // fails its test instead of hanging it.
   struct limited_show_menu
   {
      bool show = true;
      int prompts_left = 20;

      operator bool() { return show && prompts_left-- > 0; }

      limited_show_menu& operator=(const bool value)
      {
         show = value;
         return *this;
      }
   };

   // Points stdin at a file holding `script`, which may carry embedded nulls.
   bool feed_stdin(const std::string_view script)
   {
      {
         std::ofstream file{"cli_menu_script.bin", std::ios::binary};
         if (!file) {
            return false;
         }
         file.write(script.data(), static_cast<std::streamsize>(script.size()));
      }
      return std::freopen("cli_menu_script.bin", "rb", stdin) != nullptr;
   }

   // Pick the one menu item, answer its prompt with a null byte, pick it again, answer 7, then exit.
   const std::string null_led_script{
      "1\n"
      "\0"
      "\n"
      "1\n"
      "7\n"
      "2\n",
      10};
}

// fgets stores a null byte like any other, but the string_view built from the buffer ends there, so
// a line that opens with one is an empty view from a read that succeeded. Trimming a trailing
// newline off that view without a size check reads the byte in front of the buffer, which a
// sanitizer build reports as a stack-buffer-overflow. The menu has to survive the line and go on to
// read the next answer.
suite cli_menu_null_input = [] {
   "null led answer to a std::function parameter"_test = [] {
      last_input = -1;
      expect(feed_stdin(null_led_script));

      invocable_input menu{};
      glz::run_cli_menu(menu);

      expect(last_input == 7) << last_input;
   };

   "null led answer to a member function parameter"_test = [] {
      last_input = -1;
      expect(feed_stdin(null_led_script));

      member_input menu{};
      glz::run_cli_menu(menu);

      expect(last_input == 7) << last_input;
   };
};

suite cli_menu_input_end = [] {
   "input that ends without choosing exit leaves the menu"_test = [] {
      last_input = -1;
      expect(feed_stdin("1\n7\n"));

      invocable_input menu{};
      limited_show_menu show_menu{};
      glz::run_cli_menu(menu, show_menu);

      expect(last_input == 7) << last_input;
      expect(not show_menu.show);
   };

   "input that ends at a parameter prompt leaves the menu"_test = [] {
      last_input = -1;
      expect(feed_stdin("1\n"));

      member_input menu{};
      limited_show_menu show_menu{};
      glz::run_cli_menu(menu, show_menu);

      expect(last_input == -1) << last_input;
      expect(not show_menu.show);
   };

   "a last line without a newline is still read"_test = [] {
      last_input = -1;
      expect(feed_stdin("1\n7"));

      invocable_input menu{};
      limited_show_menu show_menu{};
      glz::run_cli_menu(menu, show_menu);

      expect(last_input == 7) << last_input;
      expect(not show_menu.show);
   };
};

suite cli_menu_long_input = [] {
   static const std::string text(10'000, 'x');
   static const std::string script = "1\n\"" + text + "\"\n2\n";

   "long answer to a std::function parameter"_test = [] {
      last_text.clear();
      expect(feed_stdin(script));

      invocable_text menu{};
      limited_show_menu show_menu{};
      glz::run_cli_menu(menu, show_menu);

      expect(last_text == text) << last_text.size();
      expect(not show_menu.show);
   };

   "long answer to a member function parameter"_test = [] {
      last_text.clear();
      expect(feed_stdin(script));

      member_text menu{};
      limited_show_menu show_menu{};
      glz::run_cli_menu(menu, show_menu);

      expect(last_text == text) << last_text.size();
      expect(not show_menu.show);
   };

   // Every tail of the command line is a menu item, so reading it in pieces would run one.
   "the end of a long command line is not a command of its own"_test = [] {
      last_input = -1;
      expect(feed_stdin("x" + std::string(500, ' ') + "1\n7\n2\n"));

      invocable_input menu{};
      limited_show_menu show_menu{};
      glz::run_cli_menu(menu, show_menu);

      expect(last_input == -1) << last_input;
      expect(not show_menu.show);
   };
};

int main() { return 0; }
