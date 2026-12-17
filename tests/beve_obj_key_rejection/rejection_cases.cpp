// Each case below must FAIL to compile, with the message its ctest entry expects.
//
// A BEVE object header declares one key type for every key. glz::obj and glz::obj_copy always write a
// string-key header (glz::merge folds them into the same object as struct fields), so a non-string key
// used to be written under it in an encoding no reader could decode, with no error. Partial writes of a
// map likewise write a string-key header, since JSON pointer segments are strings. GLZ_REJECT_CASE_<name>
// selects the case.

#include <map>
#include <string>

#include "glaze/beve.hpp"

int main()
{
   [[maybe_unused]] std::string buffer{};
#if defined(GLZ_REJECT_CASE_INT_KEY)
   [[maybe_unused]] auto ec = glz::write_beve(glz::obj{42, 2}, buffer);
#elif defined(GLZ_REJECT_CASE_FLOAT_KEY)
   [[maybe_unused]] auto ec = glz::write_beve(glz::obj{1.5, 2}, buffer);
#elif defined(GLZ_REJECT_CASE_CHAR_KEY)
   [[maybe_unused]] auto ec = glz::write_beve(glz::obj{'a', 2}, buffer);
#elif defined(GLZ_REJECT_CASE_MIXED_KEYS)
   [[maybe_unused]] auto ec = glz::write_beve(glz::obj{"a", 1, 42, 2}, buffer);
#elif defined(GLZ_REJECT_CASE_OBJ_COPY_INT_KEY)
   [[maybe_unused]] auto ec = glz::write_beve(glz::obj_copy{42, 2}, buffer);
#elif defined(GLZ_REJECT_CASE_MERGE_INT_KEY)
   [[maybe_unused]] auto ec = glz::write_beve(glz::merge{glz::obj{"a", 1}, glz::obj{42, 2}}, buffer);
#elif defined(GLZ_REJECT_CASE_SIZE_INT_KEY)
   [[maybe_unused]] auto size = glz::beve_size(glz::obj{42, 2});
#elif defined(GLZ_REJECT_CASE_PARTIAL_INT_MAP)
   std::map<int, int> value{{1, 2}};
   static constexpr auto partial = glz::json_ptrs("/1");
   [[maybe_unused]] auto ec = glz::write<partial, glz::opts{.format = glz::BEVE}>(value, buffer);
#endif
   return 0;
}
