project(p2996_test)

# P2996 reflection test - requires C++26 with P2996 support
# Only built when glaze_ENABLE_REFLECTION26 is ON

add_executable(${PROJECT_NAME} p2996_test.cpp)

target_link_libraries(${PROJECT_NAME} PRIVATE glz_test_common)

# P2996 requires specific compiler flags
target_compile_options(${PROJECT_NAME} PRIVATE
    -freflection
)

# -fexpansion-statements is Bloomberg Clang-specific, not supported by GCC
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    target_compile_options(${PROJECT_NAME} PRIVATE
        -fexpansion-statements
    )
endif()

add_test(NAME ${PROJECT_NAME} COMMAND ${PROJECT_NAME})

target_code_coverage(${PROJECT_NAME} AUTO ALL)

# Verifies automatic P2996 detection in glaze/core/feature_test.hpp without -DGLZ_REFLECTION26=1
add_executable(p2996_autodetect_test p2996_autodetect_test.cpp)

target_include_directories(p2996_autodetect_test PRIVATE
    "${glaze_SOURCE_DIR}/include"
    "${glaze_SOURCE_DIR}/tests"
)

if(MSVC)
    target_compile_options(p2996_autodetect_test PRIVATE /GR- /bigobj /W4 /wd4459 /wd4805)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    target_compile_options(p2996_autodetect_test PRIVATE
        -fno-exceptions
        -fno-rtti
        -Wall
        -Wextra
        -pedantic
        -Wno-missing-braces
    )
endif()

target_compile_options(p2996_autodetect_test PRIVATE
    -freflection
)

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    target_compile_options(p2996_autodetect_test PRIVATE
        -fexpansion-statements
    )
endif()

add_test(NAME p2996_autodetect_test COMMAND p2996_autodetect_test)

target_code_coverage(p2996_autodetect_test AUTO ALL)
