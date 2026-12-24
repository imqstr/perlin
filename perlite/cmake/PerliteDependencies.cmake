include_guard(GLOBAL)

# Saved worlds only: the client gets these through the embedded server.
if(NOT PERLITE_LEVELDB)
    return()
endif()

if(NOT ZLIB_LIBRARY STREQUAL "perlite_zlib")
    find_package(ZLIB QUIET)
endif()
if(NOT ZLIB_FOUND)
    CPMAddPackage(NAME zlib GITHUB_REPOSITORY madler/zlib GIT_TAG v1.3.1 DOWNLOAD_ONLY YES)
    if(NOT EXISTS "${zlib_SOURCE_DIR}/zlib.h" OR NOT EXISTS "${zlib_SOURCE_DIR}/zconf.h")
        file(REMOVE_RECURSE "${zlib_SOURCE_DIR}")
        message(FATAL_ERROR "perlite: the zlib download in ${zlib_SOURCE_DIR} was incomplete and has been removed; configure again")
    endif()
    set(_perlite_zlib_sources adler32 compress crc32 deflate gzclose gzlib gzread gzwrite infback inffast inflate inftrees trees uncompr zutil)
    list(TRANSFORM _perlite_zlib_sources PREPEND "${zlib_SOURCE_DIR}/")
    list(TRANSFORM _perlite_zlib_sources APPEND ".c")
    add_library(perlite_zlib STATIC ${_perlite_zlib_sources})
    target_include_directories(perlite_zlib PUBLIC "${zlib_SOURCE_DIR}")
    set_target_properties(perlite_zlib PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(MSVC)
        target_compile_definitions(perlite_zlib PRIVATE _CRT_SECURE_NO_DEPRECATE _CRT_NONSTDC_NO_DEPRECATE)
        target_compile_options(perlite_zlib PRIVATE /w)
    else()
        target_compile_definitions(perlite_zlib PRIVATE HAVE_UNISTD_H)
        target_compile_options(perlite_zlib PRIVATE -w)
    endif()
    set(ZLIB_INCLUDE_DIR "${zlib_SOURCE_DIR}" CACHE PATH "" FORCE)
    set(ZLIB_LIBRARY perlite_zlib CACHE STRING "" FORCE)
    set(ZLIB_LIBRARY_RELEASE perlite_zlib CACHE STRING "" FORCE)
    set(ZLIB_LIBRARY_DEBUG perlite_zlib CACHE STRING "" FORCE)
    find_package(ZLIB REQUIRED)
endif()

CPMAddPackage(
    NAME leveldb
    GITHUB_REPOSITORY pmmp/leveldb
    GIT_TAG aba9e148149bda96c5212905c67275a53e701b1c
    EXCLUDE_FROM_ALL YES
    OPTIONS "LEVELDB_BUILD_TESTS OFF" "LEVELDB_BUILD_BENCHMARKS OFF" "LEVELDB_INSTALL OFF" "LEVELDB_SNAPPY OFF"
            "LEVELDB_ZSTD OFF" "LEVELDB_TCMALLOC OFF" "LEVELDB_ZLIB ON"
)
set_target_properties(leveldb PROPERTIES POSITION_INDEPENDENT_CODE ON COMPILE_OPTIONS "" INTERFACE_COMPILE_OPTIONS "")
