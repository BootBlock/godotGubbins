# Modules: each is a folder of sources compiled into the one library, switched at build time by the CMake option
# GUBBINS_MODULE_<NAME> (on by default) and at run time by the Project Setting gubbins/modules/<name>/enabled.
#
#   gubbins_module(<name> [REQUIRED] [DEBUG_ONLY] [DEPENDS <module>...] [LIBRARIES <target>...] SOURCES <file>...)
#
# LIBRARIES are linked into the library with the module (its engine-free logic, say), and only when it is built.
#
# A DEBUG_ONLY module is never built into a template_release library.
#
# A REQUIRED module (the core) has no switch. A module is declared after every module it depends on, and configuring
# fails when a module is on and one it depends on is off, so a module is never built without what it needs. Each
# module defines `gubbins_module_<name>` (a gubbins::ModuleDefinition); gubbins_write_module_list() writes the list of
# the modules built, which the library reads.

function(gubbins_module NAME)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "REQUIRED;DEBUG_ONLY" "" "DEPENDS;LIBRARIES;SOURCES")
    string(TOUPPER "${NAME}" upper)
    if(ARG_DEBUG_ONLY AND GODOTCPP_TARGET STREQUAL "template_release")
        message(STATUS "godotGubbins: the ${NAME} module is left out of a release library.")
        return()
    endif()
    if(ARG_REQUIRED)
        set(enabled ON)
    else()
        option(GUBBINS_MODULE_${upper} "Build the ${NAME} module into the library" ON)
        set(enabled "${GUBBINS_MODULE_${upper}}")
    endif()
    if(NOT enabled)
        message(STATUS "godotGubbins: the ${NAME} module is left out (GUBBINS_MODULE_${upper}=OFF).")
        return()
    endif()
    get_property(built GLOBAL PROPERTY GUBBINS_MODULES)
    foreach(needed IN LISTS ARG_DEPENDS)
        if(NOT needed IN_LIST built)
            string(TOUPPER "${needed}" needed_upper)
            message(FATAL_ERROR
                "godotGubbins: the ${NAME} module needs the ${needed} module, which is off or declared after it. "
                "Turn GUBBINS_MODULE_${needed_upper} on, or turn GUBBINS_MODULE_${upper} off.")
        endif()
    endforeach()
    target_sources(gubbins PRIVATE ${ARG_SOURCES})
    if(ARG_LIBRARIES)
        target_link_libraries(gubbins PRIVATE ${ARG_LIBRARIES})
    endif()
    set_property(GLOBAL APPEND PROPERTY GUBBINS_MODULES "${NAME}")
endfunction()

function(gubbins_write_module_list)
    get_property(built GLOBAL PROPERTY GUBBINS_MODULES)
    set(lines "// Written by CMake (cmake/GubbinsModules.cmake): the modules built into this library.\n")
    foreach(module IN LISTS built)
        string(APPEND lines "GUBBINS_MODULE(${module})\n")
    endforeach()
    set(list_dir "${CMAKE_BINARY_DIR}/gen/gubbins")
    file(CONFIGURE OUTPUT "${list_dir}/gubbins_module_list.gen.h" CONTENT "${lines}" @ONLY)
    target_include_directories(gubbins PRIVATE "${list_dir}")
endfunction()
