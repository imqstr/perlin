# Only for standalone tests that use the standard source path and take no arguments.
# Tests with fixtures or custom commands register those explicitly in their module.
function(perlin_selftest target)
    add_executable(${target} ${ARGN})
    target_include_directories(${target} PRIVATE src)
    target_compile_features(${target} PRIVATE cxx_std_23)
    add_test(NAME ${target} COMMAND ${target})
endfunction()

# Both Options and EntityTracker use the catalog. Compile the routines once for all tests.
add_library(perlin_test_emotes OBJECT src/client/systems/actor/Emote.cpp)
target_include_directories(perlin_test_emotes PRIVATE src "${glm_SOURCE_DIR}")
target_compile_features(perlin_test_emotes PRIVATE cxx_std_23)
set(PERLIN_TEST_OPTIONS_SOURCES src/client/systems/config/Options.cpp $<TARGET_OBJECTS:perlin_test_emotes>)
list(APPEND PERLIN_ENTITY_TRACKER_SOURCES $<TARGET_OBJECTS:perlin_test_emotes>)

include(cmake/tests/Core.cmake)
include(cmake/tests/Java.cmake)
include(cmake/tests/Presentation.cmake)
include(cmake/tests/Renderer.cmake)
include(cmake/tests/Client.cmake)
include(cmake/tests/Replay.cmake)
include(cmake/tests/Services.cmake)
include(cmake/tests/Bedrock.cmake)
include(cmake/tests/Movement.cmake)
include(cmake/tests/Meshing.cmake)
include(cmake/tests/AccountsAndPacks.cmake)
include(cmake/tests/Mods.cmake)

foreach(target IN ITEMS actor_lerp_selftest skin_lifetime_selftest fps_v6_selftest entity_render_selftest
        molang_query_selftest emote_selftest entity_state_selftest parallel_snapshot_selftest
        perlin_entity_scene actor_lifecycle_selftest screen_manager_selftest)
    target_link_libraries(${target} PRIVATE EnTT::EnTT)
endforeach()
