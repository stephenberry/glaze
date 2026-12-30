cmake_minimum_required(VERSION 3.19)

project(ErlangInteractiveShell
	VERSION 2.0
	LANGUAGES CXX
	DESCRIPTION "Erlang Interactive Shell"
)

option(ERLIS_TESTS "Tests" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
find_package(Erlang REQUIRED)

set(LIBRARY_NAME erlis)

add_library(${LIBRARY_NAME} STATIC)
target_compile_features(${LIBRARY_NAME} PUBLIC cxx_std_20)

# The bundled term parser (ei_new_format) backports the term-literal parsing
# that erl_interface 5.5 (OTP 26.2) gained in its standard ei_x_format. When
# Erlang_ERL_INTERFACE_VERSION is 5.5 or newer the bundled parser is not
# compiled and binary_term2 uses the standard ei_x_format. The version is
# only known in auto-detection mode, so an unknown version (explicit-paths
# mode) keeps the bundled parser to stay safe.
if(Erlang_ERL_INTERFACE_VERSION AND Erlang_ERL_INTERFACE_VERSION VERSION_GREATER_EQUAL 5.5)
	target_compile_definitions(${LIBRARY_NAME} PUBLIC ERLIS_NO_EI_NEW_FORMAT=1)
	set(ERLIS_NEW_FORMAT_SOURCES)
else()
	set(ERLIS_NEW_FORMAT_SOURCES
		src/ei_malloc.cpp
		src/ei_malloc.h
		src/ei_new_format.cpp
		src/ei_new_format.h
	)
endif()

target_sources(${LIBRARY_NAME}
	PUBLIC
		include/erlis/erlis.h

	PRIVATE
		src/erlis.cpp
		${ERLIS_NEW_FORMAT_SOURCES}
)

# bake the interpreter path found by FindErlang into the library so
# binary_term does not rely on PATH at runtime; explicit-paths mode has no
# runnable erl, so binary_term then falls back to a bare "erl" lookup
if(Erlang_RUNTIME)
	target_compile_definitions(${LIBRARY_NAME} PRIVATE ERLIS_ERL_BIN="${Erlang_RUNTIME}")
endif()

target_include_directories(${LIBRARY_NAME}
	PUBLIC
		include
)

target_link_libraries(${LIBRARY_NAME}
	PUBLIC
		Erlang::EI
		Erlang::Erlang
)

if(ERLIS_TESTS)
	add_subdirectory(tests)
endif(ERLIS_TESTS)
