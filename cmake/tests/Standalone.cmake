enable_testing()
find_package(Threads REQUIRED)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(PERLIN_CONDUIT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../conduit-main" CACHE PATH "Local Conduit checkout")
# These tests only need declarations. Keep the libraries out of the test build.
FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1 GIT_SHALLOW TRUE SOURCE_SUBDIR headers_only)
FetchContent_Declare(perlin_molang GIT_REPOSITORY https://github.com/theperlinproject/molang.git
    GIT_TAG main GIT_SHALLOW TRUE SOURCE_SUBDIR headers_only)
FetchContent_MakeAvailable(glm perlin_molang)
include_directories(src "${CMAKE_CURRENT_BINARY_DIR}/generated" "${glm_SOURCE_DIR}"
    "${perlin_molang_SOURCE_DIR}/include" "${PERLIN_CONDUIT_DIR}/include")
include(cmake/SineTable.cmake)
include(cmake/PerlinSourceGroups.cmake)
if(MSVC)
    add_compile_options(/fp:strict /bigobj /Gy)
    add_link_options(/OPT:REF)
else()
    add_compile_options(-ffp-contract=off -ffunction-sections -fdata-sections)
    if(APPLE)
        add_link_options(-Wl,-dead_strip)
    else()
        add_link_options(-Wl,--gc-sections)
    endif()
endif()

function(perlin_selftest name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE Threads::Threads)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_library(core_motion OBJECT ${PERLIN_PHYSICS_SOURCES})
set(PERLIN_PHYSICS_SOURCES $<TARGET_OBJECTS:core_motion>)
add_library(core_actors OBJECT ${PERLIN_ENTITY_TRACKER_SOURCES})
target_link_libraries(core_actors PRIVATE EnTT::EnTT)
foreach(name IN ITEMS skin_lifetime actor_lifecycle actor_lerp parallel_snapshot projectile_motion entity_visibility)
    perlin_selftest(${name}_selftest tests/${name}_selftest.cpp $<TARGET_OBJECTS:core_actors>)
endforeach()
foreach(name IN ITEMS game_mode pack_frame_work renderer_round9 mod_timing scoreboard_ranking subchunk_queue cull_work_policy occlusion_stability renderer_round8 device_tuner status_effect)
    perlin_selftest(${name}_selftest tests/${name}_selftest.cpp)
endforeach()
perlin_selftest(gpu_features_selftest tests/gpu_features_selftest.cpp src/client/systems/renderer/gpu/device/GpuFeatures.cpp)
include(cmake/tests/MovementCore.cmake)

perlin_selftest(screen_manager_selftest tests/screen_manager_selftest.cpp src/client/screen/ScreenManager.cpp)
target_link_libraries(screen_manager_selftest PRIVATE EnTT::EnTT)
perlin_selftest(notification_selftest tests/notification_selftest.cpp)
add_test(NAME notification_experiment_selftest COMMAND notification_selftest)
set_tests_properties(notification_experiment_selftest PROPERTIES ENVIRONMENT "PERLIN_UI_EXPERIMENTS=1")

perlin_selftest(scene_test_selftest tests/scene_test_selftest.cpp
    src/client/systems/diagnostics/Benchmark.cpp src/client/systems/diagnostics/BenchmarkDriver.cpp)
perlin_selftest(streaming_pacer_selftest tests/streaming_pacer_selftest.cpp)
perlin_selftest(render_workers_selftest tests/render_workers_selftest.cpp)
foreach(name IN ITEMS renderer_round11 fps_v4 mesh_job_lease)
    perlin_selftest(${name}_selftest tests/${name}_selftest.cpp)
endforeach()
perlin_selftest(world_icon_selftest tests/world_icon_selftest.cpp)
perlin_selftest(atlas_grid_selftest tests/atlas_grid_selftest.cpp)
perlin_selftest(input_selftest tests/input_selftest.cpp
    src/client/systems/bindings/Keys.cpp
    src/client/systems/bindings/KeyMapping.cpp
    src/client/systems/renderer/Environment.cpp
    src/client/systems/renderer/Fog.cpp
    src/client/systems/gfx/Lightmap.cpp
    src/client/systems/gfx/SkyGeometry.cpp)
find_package(OpenSSL QUIET)
if(TARGET OpenSSL::Crypto)
    perlin_selftest(device_profile_selftest tests/device_profile_selftest.cpp
        src/client/systems/multiplayer/DeviceProfile.cpp
        src/util/SystemInfo.cpp src/util/Paths.cpp)
    target_link_libraries(device_profile_selftest PRIVATE OpenSSL::Crypto)
    set_tests_properties(device_profile_selftest PROPERTIES
        ENVIRONMENT "PERLIN_DATA_DIR=${CMAKE_BINARY_DIR}/device_profile_data")
endif()

foreach(name IN ITEMS mip_validity stability visibility terrain_color shadow_policy target_policy hand)
    perlin_selftest(pack_${name}_selftest tests/pack_${name}_selftest.cpp)
endforeach()
