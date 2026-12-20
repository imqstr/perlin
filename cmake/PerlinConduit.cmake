include_guard(GLOBAL)

if(NOT TARGET conduit::conduit)
    # Conduit is a separate upstream project, including its native UWP backend.
    set(PERLIN_CONDUIT_DIR "" CACHE PATH "Optional separate local Conduit checkout")
    set(PERLIN_CONDUIT_TAG "main" CACHE STRING "Conduit Git commit, branch or tag")
    set(CONDUIT_BUILD_TESTS OFF CACHE BOOL "Build Conduit tests")
    set(CONDUIT_INSTALL OFF CACHE BOOL "Generate Conduit install target")
    if(PERLIN_CONDUIT_DIR)
        add_subdirectory("${PERLIN_CONDUIT_DIR}" "${CMAKE_BINARY_DIR}/_deps/conduit-build")
    else()
        include(FetchContent)
        if(EMSCRIPTEN)
            set(_perlin_conduit_patch PATCH_COMMAND "${CMAKE_COMMAND}" -P
                "${CMAKE_CURRENT_LIST_DIR}/PatchConduitWeb.cmake")
        elseif(APPLE)
            set(_perlin_conduit_patch PATCH_COMMAND "${CMAKE_COMMAND}" -P
                "${CMAKE_CURRENT_LIST_DIR}/PatchConduitApple.cmake")
        endif()
        FetchContent_Declare(conduit
            GIT_REPOSITORY https://github.com/theperlinproject/conduit.git
            GIT_TAG ${PERLIN_CONDUIT_TAG}
            ${_perlin_conduit_patch})
        unset(_perlin_conduit_patch)
        FetchContent_MakeAvailable(conduit)
        if(CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND CONDUIT_METAL AND NOT FETCHCONTENT_SOURCE_DIR_CONDUIT)
            # Also handle already-populated FetchContent trees whose original
            # patch command will not run again on a normal reconfigure.
            set(_mailbox_patch "${CMAKE_CURRENT_LIST_DIR}/ConduitMetalMailbox.patch")
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_mailbox_patch}")
            execute_process(COMMAND git apply --reverse --check "${_mailbox_patch}"
                WORKING_DIRECTORY "${conduit_SOURCE_DIR}" RESULT_VARIABLE _installed ERROR_QUIET)
            if(NOT _installed EQUAL 0)
                execute_process(COMMAND git apply "${_mailbox_patch}"
                    WORKING_DIRECTORY "${conduit_SOURCE_DIR}" RESULT_VARIABLE _result ERROR_VARIABLE _err)
                if(NOT _result EQUAL 0)
                    message(WARNING "Conduit Metal mailbox unavailable for this revision: ${_err}")
                endif()
            endif()
            target_include_directories(conduit PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/client/platform/macos")
        endif()
    endif()
endif()

if(PERLIN_UWP)
    get_target_property(_perlin_conduit_features conduit::conduit INTERFACE_COMPILE_DEFINITIONS)
    if(NOT "CONDUIT_HAS_UWP=1" IN_LIST _perlin_conduit_features)
        message(FATAL_ERROR "Xbox requires Conduit with native WindowsStore support. Update the separate Conduit repository or select its UWP-capable commit with PERLIN_CONDUIT_TAG/PERLIN_CONDUIT_DIR.")
    endif()
    unset(_perlin_conduit_features)
endif()
