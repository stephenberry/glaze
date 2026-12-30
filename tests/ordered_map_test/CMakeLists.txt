project(ordered_map_test)

add_executable(${PROJECT_NAME} ${PROJECT_NAME}.cpp)

target_link_libraries(${PROJECT_NAME} PRIVATE glz_test_common)

add_test(NAME ${PROJECT_NAME} COMMAND ${PROJECT_NAME})

# MSVC builds glz_test_common and glz_test_exceptions with the same options, so there this would be the
# same test twice
if (NOT MSVC)
    add_executable(${PROJECT_NAME}_exceptions ${PROJECT_NAME}.cpp)

    target_link_libraries(${PROJECT_NAME}_exceptions PRIVATE glz_test_exceptions)

    add_test(NAME ${PROJECT_NAME}_exceptions COMMAND ${PROJECT_NAME}_exceptions)
endif ()
