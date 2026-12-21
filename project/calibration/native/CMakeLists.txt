# The native versions of the calibration pairs: a GDExtension of its own, built as a project outside this repository
# builds one over GodotNative.cmake and godot-cpp. godotGubbins's own library neither contains it nor needs it.
#
#   cmake -S project/calibration/native -B <build folder> -G Ninja -DCMAKE_BUILD_TYPE=Debug
#         -DGODOTCPP_TARGET=template_debug
#   cmake --build <build folder> --parallel <jobs>
#
# The library is written to project/calibration/bin/, where calibration.gdextension names it.

cmake_minimum_required(VERSION 3.28)

project(godotGubbinsCalibration LANGUAGES CXX)

# Where the two dependencies are: in this repository by default. Another project points them at its own copies.
set(CALIBRATION_GODOT_NATIVE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../cmake/godot-native/GodotNative.cmake"
    CACHE FILEPATH
    "The shared build rules (GodotNative.cmake)"
)
set(CALIBRATION_GODOT_CPP
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../extern/godot-cpp"
    CACHE PATH
    "The godot-cpp source folder"
)
set(CALIBRATION_OUTPUT_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../bin"
    CACHE PATH
    "The folder the extension library is written to"
)

# Godot 4.8 only: the pinned godot-cpp ships the 4.8 API file.
set(GODOTCPP_API_VERSION "4.8" CACHE STRING "Godot API the bindings are generated from" FORCE)
# Bindings for the classes this library names, plus OS, which godot-cpp's own sources name. The rest of the engine's
# classes are left out, so the build is short.
set(GODOTCPP_BUILD_PROFILE
    "${CMAKE_CURRENT_SOURCE_DIR}/build_profile.json"
    CACHE FILEPATH
    "The engine classes the bindings cover"
)

include("${CALIBRATION_GODOT_NATIVE}")
godot_native_check_compilers()
# The binary folder is named because godot-cpp is outside this project's folder.
add_subdirectory("${CALIBRATION_GODOT_CPP}" "${CMAKE_CURRENT_BINARY_DIR}/godot-cpp" SYSTEM)

add_library(calibration SHARED)
godot_native_extension(calibration NAME calibration OUTPUT_DIR "${CALIBRATION_OUTPUT_DIR}")
target_sources(
    calibration
    PRIVATE
        ../arithmetic_loop/arithmetic_loop.cpp
        ../arithmetic_loop/arithmetic_loop.h
        ../container_churn/container_churn.cpp
        ../container_churn/container_churn.h
        ../engine_call_loop/engine_call_loop.cpp
        ../engine_call_loop/engine_call_loop.h
        ../per_element_motion/per_element_motion.cpp
        ../per_element_motion/per_element_motion.h
        ../string_building/string_building.cpp
        ../string_building/string_building.h
        register_types.cpp
        register_types.h
)
target_include_directories(calibration PRIVATE . ..)
