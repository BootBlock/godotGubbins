# The build rules every C++ GDExtension built over godot-cpp shares: the oldest compilers, the language level, strict
# warnings, and the shape of the extension library. It names no project, so another repository can include this file
# alone (for example from a pinned submodule) and build its own extension to the same rules.
#
#   include(<this folder>/GodotNative.cmake)
#   godot_native_check_compilers()                     fails configuring with a compiler older than the minimums
#   godot_native_cxx(<target> [LIBRARY])               C++20, no extensions; with LIBRARY (code that goes into an
#                                                      extension), hidden symbols and position-independent code
#   godot_native_warnings(<target>)                    strict warnings, treated as errors (never for godot-cpp)
#   godot_native_extension(<target> NAME <base> OUTPUT_DIR <folder>)
#                                                      an extension library named <prefix><base><godot-cpp suffix>,
#                                                      written to <folder>; call it after add_subdirectory(godot-cpp)
#
# The minimums below are a support policy, set above what C++20 alone needs: the oldest compilers these rules are
# supported on. A project may raise one by setting it after including this file and before it calls
# godot_native_check_compilers(); they are plain variables, never cached, so a build folder never keeps an old minimum
# and a command line cannot lower one.

include_guard(GLOBAL)

set(GODOT_NATIVE_MIN_MSVC "19.40")
set(GODOT_NATIVE_MIN_GCC "13")
set(GODOT_NATIVE_MIN_CLANG "18")

function(godot_native_check_compilers)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        set(minimum "${GODOT_NATIVE_MIN_MSVC}")
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set(minimum "${GODOT_NATIVE_MIN_GCC}")
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        set(minimum "${GODOT_NATIVE_MIN_CLANG}")
    else()
        message(FATAL_ERROR "${PROJECT_NAME} builds with MSVC, GCC or Clang, not ${CMAKE_CXX_COMPILER_ID}.")
    endif()
    if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS minimum)
        message(FATAL_ERROR
            "${PROJECT_NAME} needs ${CMAKE_CXX_COMPILER_ID} ${minimum} or later; found ${CMAKE_CXX_COMPILER_VERSION}.")
    endif()
endfunction()

function(godot_native_cxx target)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "LIBRARY" "" "")
    set_target_properties(${target} PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    if(ARG_LIBRARY)
        set_target_properties(
            ${target}
            PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON POSITION_INDEPENDENT_CODE ON
        )
    endif()
endfunction()

function(godot_native_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX /permissive- /utf-8 /Zc:__cplusplus)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror)
    endif()
endfunction()

function(godot_native_extension target)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "NAME;OUTPUT_DIR" "")
    if(NOT ARG_NAME OR NOT ARG_OUTPUT_DIR)
        message(FATAL_ERROR "godot_native_extension(${target}) needs NAME and OUTPUT_DIR.")
    endif()
    get_target_property(suffix godot-cpp GODOTCPP_SUFFIX)
    godot_native_cxx(${target} LIBRARY)
    godot_native_warnings(${target})
    target_link_libraries(${target} PRIVATE godot-cpp)
    set_target_properties(
        ${target}
        PROPERTIES
            BUILD_RPATH_USE_ORIGIN ON
            LINK_SEARCH_START_STATIC ON
            LINK_SEARCH_END_STATIC ON
            LIBRARY_OUTPUT_DIRECTORY "$<1:${ARG_OUTPUT_DIR}>"
            RUNTIME_OUTPUT_DIRECTORY "$<1:${ARG_OUTPUT_DIR}>"
            PDB_OUTPUT_DIRECTORY "$<1:${ARG_OUTPUT_DIR}>"
            PREFIX "lib"
            OUTPUT_NAME "${ARG_NAME}${suffix}"
    )
endfunction()
