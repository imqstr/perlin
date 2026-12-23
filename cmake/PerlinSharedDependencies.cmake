include_guard(GLOBAL)

# What the client and the standalone Perlite server both build: one version and one set of options.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
CPMAddPackage("gh:stephenberry/glaze@7.1.1")
CPMAddPackage(NAME miniz GITHUB_REPOSITORY richgel999/miniz GIT_TAG 3.0.2)
set_target_properties(miniz PROPERTIES POSITION_INDEPENDENT_CODE ON)
include("${CMAKE_CURRENT_LIST_DIR}/PerlinWasm.cmake")

if(NOT EMSCRIPTEN)
    CPMAddPackage(NAME httplib GITHUB_REPOSITORY yhirose/cpp-httplib GIT_TAG v0.60.1 DOWNLOAD_ONLY YES)
    # NetherNet uses data channels only. The library installs its dependencies unless it is shared.
    set(BUILD_SHARED_LIBS ON)
    CPMAddPackage(
        NAME libdatachannel
        GITHUB_REPOSITORY paullouisageneau/libdatachannel
        GIT_TAG v0.23.2
        EXCLUDE_FROM_ALL YES
        OPTIONS "USE_GNUTLS OFF" "USE_NICE OFF" "NO_MEDIA ON" "NO_WEBSOCKET ON" "NO_TESTS ON" "NO_EXAMPLES ON"
    )
    unset(BUILD_SHARED_LIBS)
    include("${CMAKE_CURRENT_LIST_DIR}/PerlinIce.cmake")
endif()
