project(cli_menu_test)

add_executable(${PROJECT_NAME} ${PROJECT_NAME}.cpp)

target_link_libraries(${PROJECT_NAME} PRIVATE glz_test_common)

add_executable(cli_menu_stdin_test cli_menu_stdin_test.cpp)

target_link_libraries(cli_menu_stdin_test PRIVATE glz_test_common)

add_test(NAME cli_menu_stdin_test COMMAND cli_menu_stdin_test)
