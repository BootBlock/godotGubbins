# Puts the guides for agents into the pitwall program, byte for byte, so that a client without skills reads the same
# files. The folder of the skill and docs/pitwall.md are the only source.

# Writes `output`, which defines `gubbins::pitwall::GUIDES` (src/pitwall/guides.h), from "topic=file" pairs.
function(gubbins_embed_guides output)
    set(arrays "")
    set(rows "")
    foreach(pair IN LISTS ARGN)
        string(REGEX MATCH "^([a-z-]+)=(.+)$" matched "${pair}")
        set(topic "${CMAKE_MATCH_1}")
        string(REPLACE "-" "_" name "${topic}")
        set(file "${CMAKE_CURRENT_SOURCE_DIR}/${CMAKE_MATCH_2}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
        file(READ "${file}" bytes HEX)
        # A checkout on Windows may have changed the ends of the lines.
        string(REGEX REPLACE "([0-9a-f][0-9a-f])" "\\1," bytes "${bytes}")
        string(REPLACE "0d,0a," "0a," bytes "${bytes}")
        string(REGEX REPLACE "([0-9a-f][0-9a-f])," "'\\\\x\\1'," bytes "${bytes}")
        string(APPEND arrays "constexpr char ${name}_text[] = {${bytes}};\n")
        string(APPEND rows "	{ \"${topic}\", { ${name}_text, sizeof(${name}_text) } },\n")
    endforeach()
    list(LENGTH ARGN count)
    file(CONFIGURE OUTPUT "${output}" @ONLY CONTENT "// Made by cmake/PitwallGuides.cmake. Edit the guides, not this file.
#include \"pitwall/guides.h\"

namespace gubbins::pitwall {

namespace {
@arrays@
} // namespace

const std::array<Guide, GUIDE_COUNT> GUIDES{ {
@rows@} };

} // namespace gubbins::pitwall
")
endfunction()
