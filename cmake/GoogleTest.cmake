include_guard(GLOBAL)

set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(PERLIN_GOOGLETEST_COMMIT 52eb8108c5bdec04579160ae17225d66034bd723) # v1.17.0
if(COMMAND CPMAddPackage)
    CPMAddPackage(NAME googletest GITHUB_REPOSITORY google/googletest GIT_TAG ${PERLIN_GOOGLETEST_COMMIT}
        GIT_SHALLOW NO SYSTEM YES EXCLUDE_FROM_ALL YES)
else()
    include(FetchContent)
    FetchContent_Declare(googletest GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG ${PERLIN_GOOGLETEST_COMMIT} SYSTEM EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(googletest)
endif()
