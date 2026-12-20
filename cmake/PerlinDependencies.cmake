if(PERLIN_BUILD_APP)
    CPMAddPackage("gh:stephenberry/glaze@7.1.1")
    CPMAddPackage("gh:cameron314/concurrentqueue@1.0.4")
    CPMAddPackage("gh:g-truc/glm#1.0.1")
    CPMAddPackage(NAME stb GITHUB_REPOSITORY nothings/stb GIT_TAG master DOWNLOAD_ONLY YES)
    include(cmake/PerlinWasm.cmake)
    if(NOT EMSCRIPTEN)
        CPMAddPackage(NAME httplib GITHUB_REPOSITORY yhirose/cpp-httplib GIT_TAG v0.60.1 DOWNLOAD_ONLY YES)
    endif()
endif()

if(PERLIN_BUILD_APP AND NOT EMSCRIPTEN)
    set(DATACHANNEL_TESTS OFF CACHE BOOL "" FORCE)
    set(DBUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(NO_EXAMPLES ON CACHE BOOL "" FORCE)
    set(NO_TESTS ON CACHE BOOL "" FORCE)
    set(LIBSRTP_TEST_APPS OFF CACHE BOOL "" FORCE)
    set(ENABLE_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS ON CACHE BOOL "" FORCE)

    set(PERLIN_SAVED_PIC "${CMAKE_POSITION_INDEPENDENT_CODE}")
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    CPMAddPackage(
        NAME libdatachannel
        GITHUB_REPOSITORY paullouisageneau/libdatachannel
        GIT_TAG v0.23.2
        EXCLUDE_FROM_ALL YES
        OPTIONS "USE_GNUTLS OFF" "USE_NICE OFF" "NO_TESTS ON" "NO_EXAMPLES ON"
    )
    include(cmake/PerlinIce.cmake)
    set(CMAKE_POSITION_INDEPENDENT_CODE "${PERLIN_SAVED_PIC}")
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
endif()

if(PERLIN_BUILD_APP)
    CPMAddPackage(NAME miniz GITHUB_REPOSITORY richgel999/miniz GIT_TAG 3.0.2)

    # mimalloc replaces the global C++ allocator (see src/main.cpp). UI evaluation, JSON, networking
    # and meshing allocate heavily; on desktop this cuts JSON UI layout time by about a third.
    # Mobile, web and UWP keep their platform allocators.
    if(EMSCRIPTEN OR ANDROID OR PERLIN_IOS OR PERLIN_UWP)
        set(_perlin_mimalloc_default OFF)
    else()
        set(_perlin_mimalloc_default ON)
    endif()
    option(PERLIN_MIMALLOC "Use mimalloc for C++ allocations" ${_perlin_mimalloc_default})
    unset(_perlin_mimalloc_default)
    if(PERLIN_MIMALLOC)
        CPMAddPackage(
            NAME mimalloc
            GITHUB_REPOSITORY microsoft/mimalloc
            GIT_TAG v2.2.4
            EXCLUDE_FROM_ALL YES
            OPTIONS "MI_BUILD_SHARED OFF" "MI_BUILD_OBJECT OFF" "MI_BUILD_TESTS OFF" "MI_OVERRIDE OFF"
                    "MI_INSTALL_TOPLEVEL OFF")
        include(cmake/PerlinMimalloc.cmake)
        perlin_configure_mimalloc(mimalloc-static "${mimalloc_SOURCE_DIR}")
    endif()

    if(EMSCRIPTEN)
        set(SDL_PTHREADS ON CACHE BOOL "" FORCE)
    endif()
    if(ANDROID OR PERLIN_UWP)
        set(SDL_SHARED ON CACHE BOOL "" FORCE)
        set(SDL_STATIC OFF CACHE BOOL "" FORCE)
    else()
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
    endif()
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    if(PERLIN_UWP)
        # SDL's WinRT sources are C++/CX (/ZW), which MSVC cannot compile in
        # C++20 or C++23 mode. Do not downgrade Perlin or Conduit.
        set(_perlin_saved_cxx_standard "${CMAKE_CXX_STANDARD}")
        set(CMAKE_CXX_STANDARD 17)
        set(PERLIN_UWP_SDL_REPOSITORY "theperlinproject/SDL3-uwp" CACHE STRING "SDL UWP GitHub owner/repository")
        set(PERLIN_UWP_SDL_REF "uwp-3.4.20" CACHE STRING "SDL UWP revision (prefer an immutable commit)")
        set(PERLIN_UWP_SDL_SOURCE_DIR "" CACHE PATH "Optional corrected local SDL UWP checkout")
        if(PERLIN_UWP_SDL_APPLY_PATCHES)
            message(DEPRECATION "PERLIN_UWP_SDL_APPLY_PATCHES is obsolete; use the corrected SDL UWP fork. No dependency source will be modified.")
        endif()
        include(cmake/PerlinUwpSdlInput.cmake)
        if(PERLIN_UWP_SDL_SOURCE_DIR)
            get_filename_component(_perlin_uwp_sdl_source "${PERLIN_UWP_SDL_SOURCE_DIR}" ABSOLUTE)
            perlin_require_uwp_sdl_input("${_perlin_uwp_sdl_source}")
            CPMAddPackage(NAME SDL3 SOURCE_DIR "${_perlin_uwp_sdl_source}")
            unset(_perlin_uwp_sdl_source)
        else()
            CPMAddPackage(NAME SDL3 GITHUB_REPOSITORY "${PERLIN_UWP_SDL_REPOSITORY}" GIT_TAG "${PERLIN_UWP_SDL_REF}" GIT_SHALLOW NO)
        endif()
        # Check the source actually selected by CPM, including local overrides.
        perlin_require_uwp_sdl_input("${SDL3_SOURCE_DIR}")
        include(cmake/PerlinUwpSdl.cmake)
        perlin_configure_uwp_sdl()
        set(CMAKE_CXX_STANDARD "${_perlin_saved_cxx_standard}")
        unset(_perlin_saved_cxx_standard)
    else()
        CPMAddPackage(NAME SDL3 GITHUB_REPOSITORY libsdl-org/SDL GIT_TAG release-3.4.18)
    endif()

endif()

CPMAddPackage(NAME glslang GITHUB_REPOSITORY KhronosGroup/glslang GIT_TAG e2bb10631198bc9d73daf752d9170608d5e2c8bd GIT_SHALLOW NO DOWNLOAD_ONLY YES)
CPMAddPackage(NAME SPIRV-Cross GITHUB_REPOSITORY KhronosGroup/SPIRV-Cross GIT_TAG c8eacd0f807daa80d7c80762eda6343b03f50c9b GIT_SHALLOW NO DOWNLOAD_ONLY YES)
option(PERLIN_SPIRV_OPT "Optimize converted java pack shaders with SPIRV-Tools" ON)
if(EMSCRIPTEN)
    set(PERLIN_SPIRV_OPT OFF)
endif()
if(PERLIN_SPIRV_OPT)
    CPMAddPackage(NAME SPIRV-Headers GITHUB_REPOSITORY KhronosGroup/SPIRV-Headers GIT_TAG 496543121ce6419f23d6fa5d7194ba66c36212d2 GIT_SHALLOW NO DOWNLOAD_ONLY YES)
    CPMAddPackage(NAME SPIRV-Tools GITHUB_REPOSITORY KhronosGroup/SPIRV-Tools GIT_TAG ef96ed763b43b59b33b31b362f09a02b729fa1c9 GIT_SHALLOW NO DOWNLOAD_ONLY YES)
endif()
