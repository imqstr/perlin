include_guard(GLOBAL)

set(PERLIN_API_SOURCE_DIR "" CACHE PATH "Local perlin-api checkout to build against instead of fetching it")
# The client requires revision 10, which is not yet on perlin-api/main.
set(_perlin_sdk_revision "e5d4263d0994b8665ae9011faf1f728a2853417f")
set(PERLIN_API_TAG "${_perlin_sdk_revision}" CACHE STRING "perlin-api revision fetched when PERLIN_API_SOURCE_DIR is empty")

if(PERLIN_API_SOURCE_DIR)
    get_filename_component(perlin_api_SOURCE_DIR "${PERLIN_API_SOURCE_DIR}" ABSOLUTE)
else()
    include(FetchContent)

    if(PERLIN_API_TAG STREQUAL _perlin_sdk_revision)
        FetchContent_Declare(perlin_api
            URL "https://codeload.github.com/theperlinproject/perlin-api/tar.gz/${PERLIN_API_TAG}"
            URL_HASH SHA256=398fe1f4b1513c4e78d10df0a98adb02f2bb275bad18145024606d3485d22918
            SOURCE_SUBDIR no-cmake-project)
    else()
        FetchContent_Declare(perlin_api
            GIT_REPOSITORY https://github.com/theperlinproject/perlin-api.git
            GIT_TAG ${PERLIN_API_TAG}
            GIT_SHALLOW TRUE
            SOURCE_SUBDIR no-cmake-project)
    endif()
    FetchContent_MakeAvailable(perlin_api)
    if(PERLIN_API_TAG STREQUAL "main")
        message(WARNING "perlin-api is tracking the moving 'main' branch; set PERLIN_API_TAG to a tag or commit for reproducible builds")
    endif()
endif()
message(STATUS "perlin-api: ${perlin_api_SOURCE_DIR}")
include("${perlin_api_SOURCE_DIR}/cmake/PerlinApi.cmake")

include("${CMAKE_CURRENT_LIST_DIR}/PerlinApiContract.cmake")
perlin_check_api_contract("${PERLIN_API_DIR}")
