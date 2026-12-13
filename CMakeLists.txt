cmake_minimum_required(VERSION 3.28)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" GUBBINS_VERSION LIMIT_COUNT 1)
project(godotGubbins VERSION ${GUBBINS_VERSION} LANGUAGES CXX)

# Godot 4.8 only: the pinned godot-cpp ships the 4.8 API file, and it is the one API authority.
set(GODOTCPP_API_VERSION "4.8" CACHE STRING "Godot API the bindings are generated from" FORCE)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(godot-native/GodotNative)
include(GubbinsModules)
godot_native_check_compilers()

option(GUBBINS_BUILD_TESTS "Build the native unit tests (doctest, run by CTest)" ${PROJECT_IS_TOP_LEVEL})

add_subdirectory(extern/godot-cpp SYSTEM)

# The core's logic that needs no engine (rings, statistics, the frame split, probe counts, the module registry): one
# static library, linked into the extension and into the native tests, so both run the same code.
add_library(
    gubbins_logic STATIC
    src/core/logic/fixed_ring.h
    src/core/logic/frame_split.cpp
    src/core/logic/frame_split.h
    src/core/logic/memory_reading.h
    src/core/logic/module_registry.cpp
    src/core/logic/module_registry.h
    src/core/logic/probe_counts.h
    src/core/logic/rolling_stats.cpp
    src/core/logic/rolling_stats.h
    src/core/logic/run_stats.cpp
    src/core/logic/run_stats.h
)
target_include_directories(gubbins_logic PUBLIC src)
godot_native_cxx(gubbins_logic LIBRARY)
godot_native_warnings(gubbins_logic)

# Every module is compiled into this one library.
add_library(gubbins SHARED)
godot_native_extension(gubbins NAME gubbins OUTPUT_DIR "${CMAKE_BINARY_DIR}/addons/gubbins/bin")

target_sources(gubbins PRIVATE src/register_types.cpp src/register_types.h)
target_include_directories(gubbins PRIVATE src)
target_compile_definitions(gubbins PRIVATE GUBBINS_VERSION="${PROJECT_VERSION}")
target_link_libraries(gubbins PRIVATE gubbins_logic)

gubbins_module(
    core
    REQUIRED
    SOURCES
        src/core/core_module.cpp
        src/core/default_palette.h
        src/core/gubbins_host.cpp
        src/core/gubbins_host.h
        src/core/gubbins_info.cpp
        src/core/gubbins_info.h
        src/core/gubbins_machine_memory.cpp
        src/core/gubbins_machine_memory.h
        src/core/gubbins_modules.cpp
        src/core/gubbins_modules.h
        src/core/gubbins_probes.cpp
        src/core/gubbins_probes.h
        src/core/gubbins_run_stats.cpp
        src/core/gubbins_run_stats.h
        src/core/gubbins_sampler.cpp
        src/core/gubbins_sampler.h
        src/core/gubbins_source.cpp
        src/core/gubbins_source.h
        src/core/module_definition.h
        src/core/text.h
)
gubbins_write_module_list()

if(GUBBINS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests/native)
endif()
