cmake_minimum_required(VERSION 3.28)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" GUBBINS_VERSION LIMIT_COUNT 1)
project(godotGubbins VERSION ${GUBBINS_VERSION} LANGUAGES CXX)

# Godot 4.8 only: the pinned godot-cpp ships the 4.8 API file, and it is the one API authority.
set(GODOTCPP_API_VERSION "4.8" CACHE STRING "Godot API the bindings are generated from" FORCE)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(GubbinsToolchain)
include(GubbinsWarnings)

add_subdirectory(extern/godot-cpp SYSTEM)

# Every module is compiled into this one library.
add_library(gubbins SHARED)
gubbins_set_warnings(gubbins)

target_sources(
    gubbins
    PRIVATE src/register_types.cpp src/register_types.h src/core/gubbins_info.cpp src/core/gubbins_info.h
)
target_include_directories(gubbins PRIVATE src)
target_compile_definitions(gubbins PRIVATE GUBBINS_VERSION="${PROJECT_VERSION}")
target_link_libraries(gubbins PRIVATE godot-cpp)

get_target_property(GUBBINS_GODOTCPP_SUFFIX godot-cpp GODOTCPP_SUFFIX)

set(GUBBINS_OUTPUT_DIR "${CMAKE_BINARY_DIR}/addons/gubbins/bin")

set_target_properties(
    gubbins
    PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
        POSITION_INDEPENDENT_CODE ON
        BUILD_RPATH_USE_ORIGIN ON
        LINK_SEARCH_START_STATIC ON
        LINK_SEARCH_END_STATIC ON
        LIBRARY_OUTPUT_DIRECTORY "$<1:${GUBBINS_OUTPUT_DIR}>"
        RUNTIME_OUTPUT_DIRECTORY "$<1:${GUBBINS_OUTPUT_DIR}>"
        PDB_OUTPUT_DIRECTORY "$<1:${GUBBINS_OUTPUT_DIR}>"
        PREFIX "lib"
        OUTPUT_NAME "gubbins${GUBBINS_GODOTCPP_SUFFIX}"
)
