project(yaml_test)

# Compiled from several source files so that no one file needs more memory to compile than a CI runner
# can spare; see yaml_test_common.hpp
add_executable(${PROJECT_NAME}
    ${PROJECT_NAME}.cpp
    ${PROJECT_NAME}_2.cpp
    ${PROJECT_NAME}_3.cpp
    ${PROJECT_NAME}_4.cpp
    ${PROJECT_NAME}_5.cpp
    ${PROJECT_NAME}_6.cpp
    ${PROJECT_NAME}_7.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE glz_test_common)

if (MINGW)
    target_compile_options(${PROJECT_NAME} PRIVATE "-Wa,-mbig-obj")
endif ()

target_compile_definitions(${PROJECT_NAME} PRIVATE
    GLZ_TEST_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}"
)

add_test(NAME ${PROJECT_NAME} COMMAND ${PROJECT_NAME})

target_code_coverage(${PROJECT_NAME} AUTO ALL)
