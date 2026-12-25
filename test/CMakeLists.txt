cmake_minimum_required(VERSION 3.15)

project(NoROOToTests LANGUAGES CXX)

option(TEST_INSTALLED_VERSION "Test the version found by find_package" OFF)

include(../cmake/CPM.cmake)

CPMAddPackage("gh:doctest/doctest@2.5.2")

if(TEST_INSTALLED_VERSION)
    find_package(NoROOTo REQUIRED)
else()
    CPMAddPackage(NAME NoROOTo SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/..)
endif()

add_executable(${PROJECT_NAME}
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Buffer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/File.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Graph.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Histogram.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Parameter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tree.cpp
)
target_link_libraries(${PROJECT_NAME} doctest::doctest NoROOTo::NoROOTo)
# The tests check the serialized bytes, so they use the library's internal Buffer.
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)

# The test reader decompresses with zlib, when NoROOTo was built with it.
find_package(ZLIB)
if(ZLIB_FOUND)
    target_link_libraries(${PROJECT_NAME} ZLIB::ZLIB)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NOROOTO_TEST_HAVE_ZLIB)
endif()

# Likewise for zstd.
find_package(zstd CONFIG QUIET)
if(TARGET zstd::libzstd)
    target_link_libraries(${PROJECT_NAME} zstd::libzstd)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NOROOTO_TEST_HAVE_ZSTD)
elseif(TARGET zstd::libzstd_shared)
    target_link_libraries(${PROJECT_NAME} zstd::libzstd_shared)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NOROOTO_TEST_HAVE_ZSTD)
else()
    find_path(NOROOTO_TEST_ZSTD_INCLUDE_DIR zstd.h)
    find_library(NOROOTO_TEST_ZSTD_LIBRARY zstd)
    if(NOROOTO_TEST_ZSTD_INCLUDE_DIR AND NOROOTO_TEST_ZSTD_LIBRARY)
        target_include_directories(${PROJECT_NAME} PRIVATE ${NOROOTO_TEST_ZSTD_INCLUDE_DIR})
        target_link_libraries(${PROJECT_NAME} ${NOROOTO_TEST_ZSTD_LIBRARY})
        target_compile_definitions(${PROJECT_NAME} PRIVATE NOROOTO_TEST_HAVE_ZSTD)
    endif()
endif()
set_target_properties(${PROJECT_NAME} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)

add_executable(write_sample ${CMAKE_CURRENT_SOURCE_DIR}/src/write_sample.cpp)
target_link_libraries(write_sample NoROOTo::NoROOTo)
set_target_properties(write_sample PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)

if(NOT TEST_INSTALLED_VERSION)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_CXX_COMPILER_ID MATCHES "GNU")
        target_compile_options(NoROOTo PRIVATE -Wall -Wpedantic -Wextra -Werror)
    elseif(MSVC)
        target_compile_options(NoROOTo PRIVATE /W4 /WX)
    endif()
endif()

# ---- Code coverage (GCC or Clang): measures the library as the tests use it ----

option(ENABLE_TEST_COVERAGE "Build the library with coverage instrumentation" OFF)
if(ENABLE_TEST_COVERAGE AND NOT TEST_INSTALLED_VERSION)
    # Atomic counters: the library compresses on several threads, and gcov's plain
    # counters lose updates then, up to counts that gcovr rejects as negative.
    target_compile_options(NoROOTo PUBLIC -O0 -g --coverage -fprofile-update=atomic)
    target_link_options(NoROOTo PUBLIC --coverage)
endif()

enable_testing()

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
doctest_discover_tests(${PROJECT_NAME})

# ---- Read the files back with uproot, if it is installed ----

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    execute_process(COMMAND ${Python3_EXECUTABLE} -c "import uproot" RESULT_VARIABLE NOROOTO_NO_UPROOT OUTPUT_QUIET ERROR_QUIET)
    if(NOROOTO_NO_UPROOT EQUAL 0)
        add_test(NAME uproot_validation
                 COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/python/validate_uproot.py
                         $<TARGET_FILE:write_sample> ${CMAKE_CURRENT_BINARY_DIR}/uproot)
    else()
        message(STATUS "uproot not found: skipping the uproot validation test")
    endif()
endif()
