cmake_minimum_required(VERSION 3.15)
project(NoROOTo VERSION 0.5.1 LANGUAGES CXX)

option(NOROOTO_ENABLE_ZLIB "Support zlib compression (needs zlib)" ON)
option(NOROOTO_ENABLE_ZSTD "Support zstd compression if zstd is found" ON)

include(cmake/CPM.cmake)

# PackageProject.cmake makes the target installable and findable with find_package()
CPMAddPackage(NAME PackageProject.cmake SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/cmake/PackageProject.cmake)

# ---- Library ----

add_library(NoROOTo
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Buffer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Compress.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/File.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Graph.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Histogram.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Parameter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/StreamerInfoData.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tree.cpp
)
add_library(NoROOTo::NoROOTo ALIAS NoROOTo)

set_target_properties(NoROOTo PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON)

target_include_directories(NoROOTo
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/${PROJECT_NAME}-${PROJECT_VERSION}>
    PRIVATE
        ${PROJECT_SOURCE_DIR}/src
)

set(NOROOTO_DEPENDENCIES "")

# Large objects are compressed on several threads.
find_package(Threads REQUIRED)
target_link_libraries(NoROOTo PRIVATE Threads::Threads)
list(APPEND NOROOTO_DEPENDENCIES "Threads")
if(NOROOTO_ENABLE_ZLIB)
    find_package(ZLIB REQUIRED)
    target_link_libraries(NoROOTo PRIVATE ZLIB::ZLIB)
    target_compile_definitions(NoROOTo PRIVATE NOROOTO_HAVE_ZLIB)
    list(APPEND NOROOTO_DEPENDENCIES "ZLIB")
endif()

set(NOROOTO_HAVE_ZSTD OFF)
if(NOROOTO_ENABLE_ZSTD)
    # zstd's own CMake package (zstd >= 1.4.9), else a plain library search.
    find_package(zstd CONFIG QUIET)
    if(TARGET zstd::libzstd)
        target_link_libraries(NoROOTo PRIVATE zstd::libzstd)
        list(APPEND NOROOTO_DEPENDENCIES "zstd")
        set(NOROOTO_HAVE_ZSTD ON)
    elseif(TARGET zstd::libzstd_shared)
        target_link_libraries(NoROOTo PRIVATE zstd::libzstd_shared)
        list(APPEND NOROOTO_DEPENDENCIES "zstd")
        set(NOROOTO_HAVE_ZSTD ON)
    else()
        find_path(NOROOTO_ZSTD_INCLUDE_DIR zstd.h)
        find_library(NOROOTO_ZSTD_LIBRARY zstd)
        if(NOROOTO_ZSTD_INCLUDE_DIR AND NOROOTO_ZSTD_LIBRARY)
            target_include_directories(NoROOTo PRIVATE ${NOROOTO_ZSTD_INCLUDE_DIR})
            target_link_libraries(NoROOTo PRIVATE ${NOROOTO_ZSTD_LIBRARY})
            set(NOROOTO_HAVE_ZSTD ON)
        endif()
    endif()
    if(NOROOTO_HAVE_ZSTD)
        target_compile_definitions(NoROOTo PRIVATE NOROOTO_HAVE_ZSTD)
    else()
        message(STATUS "NoROOTo: zstd not found, zstd compression disabled")
    endif()
endif()

# ---- Install ----

packageProject(
    NAME ${PROJECT_NAME}
    VERSION ${PROJECT_VERSION}
    NAMESPACE ${PROJECT_NAME}
    BINARY_DIR ${PROJECT_BINARY_DIR}
    INCLUDE_DIR ${PROJECT_SOURCE_DIR}/include
    INCLUDE_DESTINATION include/${PROJECT_NAME}-${PROJECT_VERSION}
    VERSION_HEADER "norooto/version.h"
    COMPATIBILITY SameMajorVersion
    DEPENDENCIES "${NOROOTO_DEPENDENCIES}"
)
