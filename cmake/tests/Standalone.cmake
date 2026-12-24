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

file(GLOB_RECURSE PERLIN_MOVEMENT_SYSTEM_SOURCES CONFIGURE_DEPENDS
    src/client/systems/actor/system/*.cpp src/client/systems/player/system/*.cpp)
add_library(perlin_standalone STATIC ${PERLIN_MOVEMENT_SYSTEM_SOURCES}
    src/client/systems/bindings/Keys.cpp
    src/client/systems/bindings/KeyMapping.cpp
    src/client/systems/diagnostics/Benchmark.cpp
    src/client/systems/diagnostics/BenchmarkDriver.cpp
    src/client/systems/gfx/Lightmap.cpp
    src/client/systems/gfx/SkyGeometry.cpp
    src/client/systems/actor/EntityMotion.cpp
    src/client/systems/actor/EntityTracker.cpp
    src/client/systems/actor/ProjectileMotion.cpp
    src/client/systems/actor/RayBox.cpp
    src/client/systems/multiplayer/session/VersionRules.cpp
    src/client/systems/player/DrivenVehicle.cpp
    src/client/systems/player/VehiclePose.cpp
    src/client/systems/renderer/Environment.cpp
    src/client/systems/renderer/Fog.cpp
    src/client/systems/renderer/gpu/device/GpuFeatures.cpp
    src/client/screen/ScreenManager.cpp
    src/util/GamePerformance.cpp
    src/util/Paths.cpp
    src/util/SystemInfo.cpp
    src/util/java/1.20.1/Java1201Traits.cpp
    src/world/movement/PlayerCollision.cpp
    src/world/movement/PlayerPhysics.cpp
    src/world/movement/java/1.20.1/Physics.cpp
    src/world/movement/java/1.20.1/Pistons.cpp)
target_compile_features(perlin_standalone PUBLIC cxx_std_23)
target_link_libraries(perlin_standalone PUBLIC EnTT::EnTT Threads::Threads)

set(PERLIN_TEST_LIBRARY perlin_standalone)
include(cmake/TestProgram.cmake)

file(GLOB PERLIN_BEDROCK_MOVEMENT_TESTS CONFIGURE_DEPENDS tests/bedrock/movement/*_selftest.cpp)
set(names
    # movement
    bamboo_shape bedsim_trace block_breaking crawling flight gliding item_use java_movement physics player_correction_offset
    player_tick sneaking sprinting swimming vehicle_prediction version_rules
    # entities
    actor_lerp actor_lifecycle damage entity_visibility parallel_snapshot projectile_motion skin_lifetime
    # rendering
    atlas_grid cull_work_policy fps_v4 gpu_features mesh_job_lease occlusion_stability pack_frame_work pack_hand
    pack_mip_validity pack_shadow_policy pack_stability pack_target_policy pack_terrain_color pack_visibility render_workers
    renderer_round11 renderer_round8 renderer_round9 streaming_pacer
    # application
    device_tuner game_mode input mod_timing notification scene_test scoreboard_ranking screen_manager status_effect
    subchunk_queue world_icon)
list(TRANSFORM names PREPEND tests/)
list(TRANSFORM names APPEND _selftest.cpp)
perlin_test_executable(perlin_standalone_tests STRICT_MATH SOURCES ${names} ${PERLIN_BEDROCK_MOVEMENT_TESTS}
    tests/physics/TestWorld.cpp tests/physics/FluidAndFlight.cpp tests/physics/WorldMovement.cpp)
perlin_discover_tests(perlin_standalone_tests)
perlin_discover_tests(perlin_standalone_tests FILTER "Notification.*" PREFIX "experiments/"
    ENVIRONMENT "PERLIN_UI_EXPERIMENTS=1")

find_package(OpenSSL QUIET)
if(TARGET OpenSSL::Crypto)
    target_sources(perlin_standalone PRIVATE src/client/systems/multiplayer/DeviceProfile.cpp)
    target_link_libraries(perlin_standalone PUBLIC OpenSSL::Crypto)
    target_sources(perlin_standalone_tests PRIVATE tests/device_profile_selftest.cpp)
endif()
