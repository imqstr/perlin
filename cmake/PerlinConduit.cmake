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
        FetchContent_Declare(conduit
            GIT_REPOSITORY https://github.com/theperlinproject/conduit.git
            GIT_TAG ${PERLIN_CONDUIT_TAG})
        FetchContent_MakeAvailable(conduit)
    endif()
endif()

if(PERLIN_UWP)
    get_target_property(_perlin_conduit_features conduit::conduit INTERFACE_COMPILE_DEFINITIONS)
    if(NOT "CONDUIT_HAS_UWP=1" IN_LIST _perlin_conduit_features)
        message(FATAL_ERROR "Xbox requires Conduit with native WindowsStore support. Update the separate Conduit repository or select its UWP-capable commit with PERLIN_CONDUIT_TAG/PERLIN_CONDUIT_DIR.")
    endif()
    unset(_perlin_conduit_features)
endif()
