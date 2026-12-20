cmake_minimum_required(VERSION 3.15)
project(NoROOTio VERSION 0.2.0 LANGUAGES CXX)

option(NOROOTIO_ENABLE_ZLIB "Support zlib compression (needs zlib)" ON)

include(cmake/CPM.cmake)

# PackageProject.cmake makes the target installable and findable with find_package()
CPMAddPackage(NAME PackageProject.cmake SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/cmake/PackageProject.cmake)

# ---- Library ----

add_library(NoROOTio
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Buffer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Compress.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/File.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Histogram.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/StreamerInfoData.cpp
)
add_library(NoROOTio::NoROOTio ALIAS NoROOTio)

set_target_properties(NoROOTio PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON)

target_include_directories(NoROOTio
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/${PROJECT_NAME}-${PROJECT_VERSION}>
    PRIVATE
        ${PROJECT_SOURCE_DIR}/src
)

set(NOROOTIO_DEPENDENCIES "")
if(NOROOTIO_ENABLE_ZLIB)
    find_package(ZLIB REQUIRED)
    target_link_libraries(NoROOTio PRIVATE ZLIB::ZLIB)
    target_compile_definitions(NoROOTio PRIVATE NOROOTIO_HAVE_ZLIB)
    set(NOROOTIO_DEPENDENCIES "ZLIB")
endif()

# ---- Install ----

packageProject(
    NAME ${PROJECT_NAME}
    VERSION ${PROJECT_VERSION}
    NAMESPACE ${PROJECT_NAME}
    BINARY_DIR ${PROJECT_BINARY_DIR}
    INCLUDE_DIR ${PROJECT_SOURCE_DIR}/include
    INCLUDE_DESTINATION include/${PROJECT_NAME}-${PROJECT_VERSION}
    VERSION_HEADER "noroot/version.h"
    COMPATIBILITY SameMajorVersion
    DEPENDENCIES "${NOROOTIO_DEPENDENCIES}"
)
