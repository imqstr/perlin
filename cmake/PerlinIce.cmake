# libdatachannel 0.23.2 bundles libjuice 1.6.1. A featured server can send both
# a successful check and unsigned 401 replies for the same transaction. Require
# integrity on peer binding challenges before they can invalidate a candidate.
# Leave TURN authentication, signed errors and consent expiration unchanged.
function(perlin_configure_ice)
    if(NOT TARGET juice-static)
        return()
    endif()
    get_target_property(root juice-static SOURCE_DIR)
    get_target_property(sources juice-static SOURCES)
    set(original "${root}/src/agent.c")
    set(patched "${CMAKE_CURRENT_BINARY_DIR}/generated/ice/agent.c")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
    file(READ "${original}" code)
    set(check "msg->msg_class == STUN_CLASS_REQUEST || msg->msg_class == STUN_CLASS_RESP_SUCCESS")
    string(REPLACE "${check}" "${check} || (msg->msg_class == STUN_CLASS_RESP_ERROR && msg->error_code == 401)"
           updated "${code}")
    if(updated STREQUAL code OR NOT original IN_LIST sources)
        message(FATAL_ERROR "Review the peer STUN binding integrity check for this libjuice revision")
    endif()
    file(CONFIGURE OUTPUT "${patched}" CONTENT "${updated}" @ONLY)
    list(REMOVE_ITEM sources "${original}")
    set_property(TARGET juice-static PROPERTY SOURCES "${sources};${patched}")
endfunction()

perlin_configure_ice()
