include_guard(GLOBAL)
include(FetchContent)

if(NOT TARGET EnTT::EnTT)
    FetchContent_Declare(EnTT
        GIT_REPOSITORY https://github.com/skypjack/entt.git
        GIT_TAG v3.15.0
        GIT_SHALLOW TRUE
        SYSTEM EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(EnTT)
endif()
