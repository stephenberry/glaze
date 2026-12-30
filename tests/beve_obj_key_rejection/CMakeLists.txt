# Compile-failure tests: a BEVE glz::obj / glz::obj_copy key, or a map key in a partial write, that is
# not written as a string must not compile, since the object header declares string keys. See
# streaming_view_rejection for how these targets are driven: each case is its own EXCLUDE_FROM_ALL
# target that ctest builds, passing only when the guard's own message appears. The positive direction
# is covered in beve_test.
function(glz_add_beve_obj_key_rejection case message)
    string(TOLOWER "${case}" case_lower)
    set(target "beve_obj_key_rejects_${case_lower}")

    add_executable(${target} EXCLUDE_FROM_ALL rejection_cases.cpp)
    target_link_libraries(${target} PRIVATE glaze::glaze)
    target_compile_features(${target} PRIVATE cxx_std_23)
    target_compile_definitions(${target} PRIVATE GLZ_REJECT_CASE_${case})

    add_test(
        NAME ${target}
        COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target ${target} --config $<CONFIG>
    )
    set_tests_properties(${target} PROPERTIES
        PASS_REGULAR_EXPRESSION "${message}"
        RESOURCE_LOCK glz_build_tree
        LABELS compile_rejection)
endfunction()

foreach(case IN ITEMS INT_KEY FLOAT_KEY CHAR_KEY MIXED_KEYS OBJ_COPY_INT_KEY MERGE_INT_KEY SIZE_INT_KEY)
    glz_add_beve_obj_key_rejection(${case} "BEVE glz::obj and glz::obj_copy keys must be strings")
endforeach()

glz_add_beve_obj_key_rejection(PARTIAL_INT_MAP "BEVE partial writes of a map require a key type written as a string")
