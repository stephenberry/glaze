project(reflection)

add_executable(${PROJECT_NAME} ${PROJECT_NAME}.cpp)

target_link_libraries(${PROJECT_NAME} PRIVATE glz_test_common)

add_test(NAME ${PROJECT_NAME} COMMAND ${PROJECT_NAME})

target_code_coverage(${PROJECT_NAME} AUTO ALL)

## Enum hash test - tests for sparse enum hashing (issues #2246, #2262)

add_executable(enum_test enum_test.cpp)

target_link_libraries(enum_test PRIVATE glz_test_common)

add_test(NAME enum_test COMMAND enum_test)

target_code_coverage(enum_test AUTO ALL)

## Reflection tables wider than 8 bits

add_executable(wide_reflection_test wide_reflection_test.cpp)

target_link_libraries(wide_reflection_test PRIVATE glz_test_common)

add_test(NAME wide_reflection_test COMMAND wide_reflection_test)

target_code_coverage(wide_reflection_test AUTO ALL)

## Compile-failure test: duplicate keys in glz::meta are rejected. See wrapper_rejection for how
## these targets are driven: EXCLUDE_FROM_ALL plus a ctest build whose output must contain the
## static_assert message.

add_executable(duplicate_key_rejection EXCLUDE_FROM_ALL duplicate_key_rejection.cpp)
target_link_libraries(duplicate_key_rejection PRIVATE glaze::glaze)
target_compile_features(duplicate_key_rejection PRIVATE cxx_std_23)

add_test(
   NAME duplicate_key_rejection
   COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target duplicate_key_rejection --config
           $<CONFIG>)
set_tests_properties(duplicate_key_rejection PROPERTIES PASS_REGULAR_EXPRESSION "glz::meta contains a duplicate key"
                                                         RESOURCE_LOCK glz_build_tree
                                                         LABELS compile_rejection)
