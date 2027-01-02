# Compile-failure tests: a BEVE map key or std::pair first type with no BEVE key type (floating
# point, complex, or bool) must not compile, rather than being written under an integer or string
# header and read back as a different value. See streaming_view_rejection for how these targets are
# driven: each case is its own EXCLUDE_FROM_ALL target that ctest builds, passing only when the
# guard's own message appears.
foreach(case IN ITEMS
    FLOAT_MAP_KEY
    DOUBLE_MAP_KEY_READ
    PAIR_FIRST
    PAIR_FIRST_READ
    RANGE_OF_PAIRS
    RANGE_OF_PAIRS_READ
    META_WRAPPED_KEY
    NESTED_META_KEY
    CAST_KEY
    DURATION_KEY
    TIME_POINT_KEY
    COMPLEX_KEY
    BOOL_KEY
    BOOL_ENUM_KEY
)
    string(TOLOWER "${case}" case_lower)
    set(target "beve_key_rejects_${case_lower}")

    add_executable(${target} EXCLUDE_FROM_ALL rejection_cases.cpp)
    target_link_libraries(${target} PRIVATE glaze::glaze)
    target_compile_features(${target} PRIVATE cxx_std_23)
    target_compile_definitions(${target} PRIVATE GLZ_REJECT_CASE_${case})

    add_test(
        NAME ${target}
        COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target ${target} --config $<CONFIG>
    )
    set_tests_properties(${target} PROPERTIES
        PASS_REGULAR_EXPRESSION "the BEVE spec has no floating-point, complex, or bool key type"
        RESOURCE_LOCK glz_build_tree
        LABELS compile_rejection)
endforeach()
