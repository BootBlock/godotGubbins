# The oldest compilers the suite supports. docs/building.md lists the same.
set(GUBBINS_MIN_MSVC "19.40")
set(GUBBINS_MIN_GCC "13")
set(GUBBINS_MIN_CLANG "18")

if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    set(_gubbins_min "${GUBBINS_MIN_MSVC}")
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(_gubbins_min "${GUBBINS_MIN_GCC}")
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(_gubbins_min "${GUBBINS_MIN_CLANG}")
else()
    message(FATAL_ERROR "godotGubbins builds with MSVC, GCC or Clang, not ${CMAKE_CXX_COMPILER_ID}.")
endif()
if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS _gubbins_min)
    message(FATAL_ERROR
        "godotGubbins needs ${CMAKE_CXX_COMPILER_ID} ${_gubbins_min} or later; found ${CMAKE_CXX_COMPILER_VERSION}.")
endif()
