project(jmespath)

add_executable(${PROJECT_NAME} ${PROJECT_NAME}.cpp)

target_link_libraries(${PROJECT_NAME} PRIVATE glz_test_common)

if (MINGW)
    target_compile_options(${PROJECT_NAME} PRIVATE "-Wa,-mbig-obj")
endif ()

add_test(NAME ${PROJECT_NAME} COMMAND ${PROJECT_NAME})

target_code_coverage(${PROJECT_NAME} AUTO ALL)

# Builds (does not run) the compile-time JSON pointer and JMESPath API with -fsanitize=undefined, under which a
# std::string_view search over a template parameter object is not a constant expression on GCC.
if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang" AND NOT MINGW)
    add_library(jmespath_ubsan_compile_time OBJECT ubsan_compile_time.cpp)
    target_link_libraries(jmespath_ubsan_compile_time PRIVATE glz_test_common)
    target_compile_options(jmespath_ubsan_compile_time PRIVATE -fsanitize=undefined)
endif ()
