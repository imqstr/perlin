include_guard(GLOBAL)

if(NOT PERLITE_SOURCE_DIR)
    set(PERLITE_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/../perlite")
endif()
get_filename_component(PERLITE_SOURCE_DIR "${PERLITE_SOURCE_DIR}" ABSOLUTE)

set(PERLITE_EMBED ON CACHE BOOL "" FORCE)
set(PERLITE_BUILD_EXE OFF CACHE BOOL "" FORCE)
set(PERLITE_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(PERLITE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
if(EMSCRIPTEN)
    set(PERLITE_NETHERNET OFF CACHE BOOL "" FORCE)
    set(PERLITE_LEVELDB OFF CACHE BOOL "" FORCE)
endif()

add_subdirectory("${PERLITE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/perlite")

# Keep Bedrock-format world storage on Xbox. Only LevelDB needs the
# compatibility include; do not weaken WINAPI_FAMILY_APP or edit CPM files.
if(PERLIN_UWP AND TARGET leveldb)
    target_compile_options(leveldb PRIVATE
        "$<$<COMPILE_LANGUAGE:CXX>:/FI${CMAKE_CURRENT_LIST_DIR}/../platforms/xbox/LevelDbAppFileApi.hpp>")
    target_link_libraries(leveldb windowsapp)
endif()

# ServerIdentity persists the NetherNet identity using the desktop CreateFileW
# spelling. Compile just this source against the AppContainer-safe adapter.
if(PERLIN_UWP AND TARGET perlite_objects)
    set_property(SOURCE "${PERLITE_SOURCE_DIR}/src/network/nethernet/ServerIdentity.cpp"
        TARGET_DIRECTORY perlite_objects APPEND PROPERTY
        COMPILE_OPTIONS "/FI${CMAKE_CURRENT_LIST_DIR}/../platforms/xbox/PerliteAppFileApi.hpp")
endif()
