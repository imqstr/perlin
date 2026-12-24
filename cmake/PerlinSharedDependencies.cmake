include_guard(GLOBAL)

# What the client and the standalone Perlite server both build: one version and one set of options.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
CPMAddPackage("gh:stephenberry/glaze@7.1.1")
CPMAddPackage(NAME miniz GITHUB_REPOSITORY richgel999/miniz GIT_TAG 3.0.2)
set_target_properties(miniz PROPERTIES POSITION_INDEPENDENT_CODE ON)

# The deflate that the game uses for its batches. The prefix keeps it apart from another zlib.
CPMAddPackage(NAME zlib GITHUB_REPOSITORY madler/zlib GIT_TAG v1.3.1 DOWNLOAD_ONLY YES)
add_library(perlin_deflate STATIC
    "${zlib_SOURCE_DIR}/adler32.c" "${zlib_SOURCE_DIR}/deflate.c" "${zlib_SOURCE_DIR}/trees.c"
    "${zlib_SOURCE_DIR}/zutil.c")
target_include_directories(perlin_deflate PUBLIC "${zlib_SOURCE_DIR}")
target_compile_definitions(perlin_deflate PUBLIC Z_PREFIX NO_GZIP)
# Z_PREFIX leaves the error table shared with Perlite's full static zlib.
target_compile_definitions(perlin_deflate PRIVATE z_errmsg=perlin_deflate_errmsg)
set_target_properties(perlin_deflate PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(perlin_deflate PRIVATE -w)
endif()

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
