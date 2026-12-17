project(ordered_map_test)

add_executable(${PROJECT_NAME} ${PROJECT_NAME}.cpp)

target_link_libraries(${PROJECT_NAME} PRIVATE glz_test_common)

add_test(NAME ${PROJECT_NAME} COMMAND ${PROJECT_NAME})

add_executable(${PROJECT_NAME}_exceptions ${PROJECT_NAME}.cpp)

target_link_libraries(${PROJECT_NAME}_exceptions PRIVATE glz_test_exceptions)

add_test(NAME ${PROJECT_NAME}_exceptions COMMAND ${PROJECT_NAME}_exceptions)
