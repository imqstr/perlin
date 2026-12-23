include_guard(GLOBAL)

# The Bedrock packets, generated from tools/protogen/specs. The server only speaks the current
# version: set PERLIN_PROTOCOL_CURRENT_ONLY to leave out the older ones and their bridges.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
get_filename_component(PERLIN_PROTOCOL_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(PERLIN_PROTOGEN "${PERLIN_PROTOCOL_ROOT}/tools/protogen")
set(PERLIN_PROTOCOL_OUT "${CMAKE_CURRENT_BINARY_DIR}/generated/protocol")
set(PERLIN_PROTOCOL_PARTS 6)
set(PERLIN_PROTOCOL_LEGACY_PARTS 2)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PERLIN_PROTOGEN}/specs/versions.json")
file(READ "${PERLIN_PROTOGEN}/specs/versions.json" _versions)
string(JSON PERLIN_PROTOCOL_VERSION GET "${_versions}" protocol)
string(JSON PERLIN_PROTOCOL_GAME_VERSION GET "${_versions}" version)
string(JSON _legacy_count LENGTH "${_versions}" legacy)
math(EXPR _legacy_last "${_legacy_count} - 1")
string(JSON PERLIN_PROTOCOL_OLDEST_VERSION GET "${_versions}" legacy 0 protocol)
string(JSON PERLIN_PROTOCOL_PREVIOUS_VERSION GET "${_versions}" legacy ${_legacy_last} protocol)
string(JSON PERLIN_PROTOCOL_PREVIOUS_GAME_VERSION GET "${_versions}" legacy ${_legacy_last} version)
configure_file("${CMAKE_CURRENT_LIST_DIR}/ProtocolVersion.hpp.in" "${PERLIN_PROTOCOL_OUT}/Version.hpp" @ONLY)
include_directories("${CMAKE_CURRENT_BINARY_DIR}/generated")

set(_specs "${PERLIN_PROTOGEN}/specs/bedrock-${PERLIN_PROTOCOL_GAME_VERSION}.json")
set(PERLIN_PROTOCOL_HEADERS "${PERLIN_PROTOCOL_OUT}/Types.hpp" "${PERLIN_PROTOCOL_OUT}/Packets.hpp")
set(PERLIN_PROTOCOL_SOURCES)
math(EXPR _last_part "${PERLIN_PROTOCOL_PARTS} - 1")
foreach(_part RANGE ${_last_part})
    list(APPEND PERLIN_PROTOCOL_SOURCES "${PERLIN_PROTOCOL_OUT}/Codec${_part}.cpp")
endforeach()
if(PERLIN_PROTOCOL_CURRENT_ONLY)
    set(_current_only --current-only)
else()
    set(_current_only)
    list(APPEND PERLIN_PROTOCOL_HEADERS "${PERLIN_PROTOCOL_OUT}/Bridges.hpp")
    list(APPEND PERLIN_PROTOCOL_SOURCES "${PERLIN_PROTOCOL_OUT}/Bridge.cpp")
    math(EXPR _last_part "${PERLIN_PROTOCOL_LEGACY_PARTS} - 1")
    foreach(_index RANGE ${_legacy_last})
        string(JSON _protocol GET "${_versions}" legacy ${_index} protocol)
        string(JSON _version GET "${_versions}" legacy ${_index} version)
        list(APPEND _specs "${PERLIN_PROTOGEN}/specs/legacy/bedrock-${_version}.json")
        list(APPEND PERLIN_PROTOCOL_SOURCES "${PERLIN_PROTOCOL_OUT}/Bridge${_protocol}.cpp")
        foreach(_part RANGE ${_last_part})
            list(APPEND PERLIN_PROTOCOL_SOURCES "${PERLIN_PROTOCOL_OUT}/v${_protocol}/Codec${_part}.cpp")
        endforeach()
        list(APPEND PERLIN_PROTOCOL_HEADERS "${PERLIN_PROTOCOL_OUT}/v${_protocol}/Types.hpp"
            "${PERLIN_PROTOCOL_OUT}/v${_protocol}/Packets.hpp")
    endforeach()
endif()
set(PERLIN_PROTOCOL_ROUNDTRIP "${PERLIN_PROTOCOL_OUT}/RoundTrip.cpp")
set(PERLIN_PROTOCOL_JSON "${PERLIN_PROTOCOL_OUT}/PacketJson.cpp")

add_custom_command(
    OUTPUT ${PERLIN_PROTOCOL_HEADERS} ${PERLIN_PROTOCOL_SOURCES} ${PERLIN_PROTOCOL_ROUNDTRIP} ${PERLIN_PROTOCOL_JSON}
    COMMAND "${Python3_EXECUTABLE}" "${PERLIN_PROTOGEN}/protogen.py"
            --specs "${PERLIN_PROTOGEN}/specs"
            --out "${PERLIN_PROTOCOL_OUT}"
            --parts ${PERLIN_PROTOCOL_PARTS}
            --legacy-parts ${PERLIN_PROTOCOL_LEGACY_PARTS}
            ${_current_only}
    DEPENDS "${PERLIN_PROTOGEN}/protogen.py" "${PERLIN_PROTOGEN}/bridge.py" "${PERLIN_PROTOGEN}/schema.py"
            "${PERLIN_PROTOGEN}/specs/versions.json" ${_specs}
    COMMENT "Generating protocol codecs"
    VERBATIM)

add_library(perlin_protocol STATIC
    "${PERLIN_PROTOCOL_ROOT}/src/network/Nbt.cpp"
    ${PERLIN_PROTOCOL_SOURCES}
    ${PERLIN_PROTOCOL_HEADERS})
target_include_directories(perlin_protocol PUBLIC
    "${PERLIN_PROTOCOL_ROOT}/src"
    "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_features(perlin_protocol PUBLIC cxx_std_23)
set_target_properties(perlin_protocol PROPERTIES ARCHIVE_OUTPUT_NAME perlin_protocol_gen)
if(MSVC)
    set_source_files_properties(${PERLIN_PROTOCOL_SOURCES} PROPERTIES COMPILE_OPTIONS "/w;/bigobj;$<$<CONFIG:Debug>:/O1>")
else()
    set_source_files_properties(${PERLIN_PROTOCOL_SOURCES} PROPERTIES COMPILE_OPTIONS "-w;$<$<CONFIG:Debug>:-O1>")
endif()
