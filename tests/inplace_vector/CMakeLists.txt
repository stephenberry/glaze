project(inplace_vector_test)

add_executable(${PROJECT_NAME} inplace_vector_test.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE glz_test_exceptions)

if (MINGW)
    target_compile_options(${PROJECT_NAME} PRIVATE "-Wa,-mbig-obj")
endif ()

add_test(NAME ${PROJECT_NAME} COMMAND ${PROJECT_NAME})

target_code_coverage(${PROJECT_NAME} AUTO ALL)

# MSVC builds glz_test_common and glz_test_exceptions with the same options, so there this would be the
# same test twice
if (NOT MSVC)
    add_executable(${PROJECT_NAME}_noexceptions inplace_vector_test.cpp)
    target_link_libraries(${PROJECT_NAME}_noexceptions PRIVATE glz_test_common)

    if (MINGW)
        target_compile_options(${PROJECT_NAME}_noexceptions PRIVATE "-Wa,-mbig-obj")
    endif ()

    add_test(NAME ${PROJECT_NAME}_noexceptions COMMAND ${PROJECT_NAME}_noexceptions)
endif ()
