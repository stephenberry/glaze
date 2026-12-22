project(beve_test)

# Compiled from several source files so that no one file needs more memory to compile than a CI runner
# can spare; see beve_test_common.hpp
add_executable(${PROJECT_NAME}
    ${PROJECT_NAME}.cpp
    ${PROJECT_NAME}_2.cpp
    ${PROJECT_NAME}_3.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE glz_test_common)

add_test(NAME ${PROJECT_NAME} COMMAND ${PROJECT_NAME})

target_code_coverage(${PROJECT_NAME} AUTO ALL)

## Skip null on read test - test for issue #1047 (BEVE format)

add_executable(beve_skip_null_on_read_test skip_null_on_read_test.cpp)

target_link_libraries(beve_skip_null_on_read_test PRIVATE glz_test_common)

add_test(NAME beve_skip_null_on_read_test COMMAND beve_skip_null_on_read_test)

## Lazy BEVE test - for lazy parsing of BEVE data

add_executable(lazy_beve_test lazy_beve_test.cpp)

target_link_libraries(lazy_beve_test PRIVATE glz_test_common)

add_test(NAME lazy_beve_test COMMAND lazy_beve_test)

## Variants with more than 64 alternatives

add_executable(beve_wide_variant_test beve_wide_variant_test.cpp)

target_link_libraries(beve_wide_variant_test PRIVATE glz_test_common)

add_test(NAME beve_wide_variant_test COMMAND beve_wide_variant_test)
