cmake_minimum_required(VERSION 4.0)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_CXX_MODULE_STD 1)

project(flicker3 LANGUAGES CXX)

set(CMAKE_CXX_FLAGS_DEBUG "-g")
set(CMAKE_CXX_FLAGS_RELEASE "-O2")

include(FetchContent)

# Files are organized as a library so my code is only compiled once and flags can be applied specifically to it.
add_library(flicker_lib)
target_sources(flicker_lib
	PUBLIC FILE_SET HEADERS
	BASE_DIRS src
	FILES src/common.h

	PUBLIC FILE_SET CXX_MODULES FILES
	src/module.cppm
	src/lexer.cppm
	src/parser.cppm
	src/analyzer.cppm
	src/bytecode-gen.cppm
	src/vm.cppm

	src/util-modules/analyzer-host.cppm
	src/util-modules/ast.cppm
	src/util-modules/bytecode-chunk.cppm
	src/util-modules/bytecode-printer.cppm
	src/util-modules/core.fl.cppm
	src/util-modules/diagnostic.cppm
	src/util-modules/dot-printer.cppm
	src/util-modules/linenoise-wrapper.cppm
	src/util-modules/object.cppm
	src/util-modules/opcode.cppm
	src/util-modules/param.cppm
	src/util-modules/type.cppm
	src/util-modules/value-representation.cppm
	src/util-modules/value.cppm
)

# Import Linenoise
FetchContent_Declare(
	linenoise
	GIT_REPOSITORY https://github.com/yhirose/cpp-linenoise.git
	GIT_TAG 17c62e6a25158f911f97acb1490300c66095f1db
)
FetchContent_MakeAvailable(linenoise)

# Create the flicker_lib target
target_link_libraries(flicker_lib PRIVATE linenoise)
set_target_properties(flicker_lib PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON CMAKE_CXX_MODULE_STD 1 CMAKE_CXX_EXTENSIONS OFF)
target_compile_options(flicker_lib PRIVATE -Wall -Werror)

# Flicker 3
add_executable(flicker3 src/main.cpp)
target_link_libraries(flicker3 flicker_lib)

# GoogleTest
FetchContent_Declare(
	googletest
	GIT_REPOSITORY https://github.com/google/googletest.git
	GIT_TAG v1.17.0
)
FetchContent_MakeAvailable(googletest)
enable_testing()

# Lexer test
add_executable(test_lexer test/lexer-test.cpp)
target_link_libraries(test_lexer GTest::gtest_main flicker_lib)

# Parser test
add_executable(test_parser test/parser-test.cpp)
target_link_libraries(test_parser GTest::gtest_main flicker_lib)

# Type test
add_executable(test_type test/type-test.cpp)
target_link_libraries(test_type GTest::gtest_main flicker_lib)

add_executable(test_value test/value-test.cpp)
target_link_libraries(test_value GTest::gtest_main flicker_lib)

include(GoogleTest)
gtest_discover_tests(test_lexer)
gtest_discover_tests(test_parser)
gtest_discover_tests(test_type)
gtest_discover_tests(test_value)
