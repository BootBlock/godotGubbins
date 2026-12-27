# The XR spikes: built by hand, never with the suite, and never shipped (see README.md).
#
#   cmake -S spikes/xr -B <folder> -DOPENXR_INCLUDE=<OpenXR SDK>/include [-DOPENVR_ROOT=<OpenVR SDK>]
cmake_minimum_required(VERSION 3.28)
project(gubbins_xr_spikes LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(OPENXR_INCLUDE "" CACHE PATH "The include folder of the OpenXR SDK")
set(OPENVR_ROOT "" CACHE PATH "The OpenVR SDK (its headers and lib folders); empty leaves the SteamVR probe out")
if(NOT EXISTS "${OPENXR_INCLUDE}/openxr/openxr_loader_negotiation.h")
    message(FATAL_ERROR "Set OPENXR_INCLUDE to the include folder of the OpenXR SDK.")
endif()

add_library(gubbins_xr_layer SHARED layer/call_times.h layer/xr_layer.cpp)
target_include_directories(gubbins_xr_layer SYSTEM PRIVATE "${OPENXR_INCLUDE}")
set_target_properties(gubbins_xr_layer PROPERTIES PREFIX "" CXX_VISIBILITY_PRESET hidden)
set(LAYER_LIBRARY "./gubbins_xr_layer${CMAKE_SHARED_LIBRARY_SUFFIX}")
configure_file(layer/xr_layer.json.in "${CMAKE_CURRENT_BINARY_DIR}/gubbins_xr_layer.json.configured" @ONLY)
add_custom_command(
    TARGET gubbins_xr_layer POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_BINARY_DIR}/gubbins_xr_layer.json.configured"
            "$<TARGET_FILE_DIR:gubbins_xr_layer>/gubbins_xr_layer.json")

# The test compiles the layer in, so it needs no loader.
add_executable(test_xr_layer layer/test_xr_layer.cpp layer/xr_layer.cpp)
target_include_directories(
    test_xr_layer SYSTEM PRIVATE "${OPENXR_INCLUDE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../extern/doctest")
target_compile_definitions(test_xr_layer PRIVATE DOCTEST_CONFIG_USE_STD_HEADERS)
enable_testing()
add_test(NAME test_xr_layer COMMAND test_xr_layer --no-intro)

if(OPENVR_ROOT)
    add_executable(openvr_probe openvr/probe.cpp)
    target_include_directories(openvr_probe SYSTEM PRIVATE "${OPENVR_ROOT}/headers")
    find_library(OPENVR_LIBRARY openvr_api PATHS "${OPENVR_ROOT}/lib/win64" "${OPENVR_ROOT}/lib/linux64" REQUIRED
                 NO_DEFAULT_PATH)
    target_link_libraries(openvr_probe PRIVATE "${OPENVR_LIBRARY}")
endif()

foreach(target IN ITEMS gubbins_xr_layer test_xr_layer openvr_probe)
    if(TARGET ${target})
        if(MSVC)
            target_compile_options(${target} PRIVATE /W4 /WX /permissive- /utf-8)
            target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
        else()
            target_compile_options(${target} PRIVATE -Wall -Wextra -Werror)
        endif()
    endif()
endforeach()
