include(cmake/tests/MovementCore.cmake)

perlin_selftest(prediction_correction_selftest tests/prediction_correction_selftest.cpp
    src/client/systems/player/correction/MovementFlagCorrection.cpp
    src/client/systems/player/correction/PositionCorrection.cpp
    src/client/systems/player/correction/Replay.cpp
    src/client/systems/player/correction/UpcomingUpdates.cpp
    $<TARGET_OBJECTS:perlin_movement_systems> ${PERLIN_PHYSICS_SOURCES})
target_include_directories(prediction_correction_selftest PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated" "${glm_SOURCE_DIR}")
target_link_libraries(prediction_correction_selftest PRIVATE perlin_protocol EnTT::EnTT)

perlin_selftest(shulker_lid_selftest tests/shulker_lid_selftest.cpp
    src/client/systems/player/correction/Replay.cpp
    $<TARGET_OBJECTS:perlin_movement_systems> ${PERLIN_PHYSICS_SOURCES})
target_include_directories(shulker_lid_selftest PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated" "${glm_SOURCE_DIR}")
target_link_libraries(shulker_lid_selftest PRIVATE perlin_protocol EnTT::EnTT)

add_executable(voxel_shapes_selftest tests/voxel_shapes_selftest.cpp src/world/movement/VoxelShapes.cpp)
target_include_directories(voxel_shapes_selftest PRIVATE src)
target_link_libraries(voxel_shapes_selftest PRIVATE perlin_protocol)
add_test(NAME voxel_shapes_selftest COMMAND voxel_shapes_selftest)

add_executable(block_offset_definition_selftest tests/block_offset_definition_selftest.cpp
    src/client/systems/resources/BlockOffsetDefinition.cpp src/client/systems/resources/ServerBlocks.cpp
    src/util/JsonValue.cpp)
target_include_directories(block_offset_definition_selftest PRIVATE src)
target_compile_features(block_offset_definition_selftest PRIVATE cxx_std_23)
add_test(NAME block_offset_definition_selftest COMMAND block_offset_definition_selftest
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/bds_block_offset.txt")

perlin_selftest(panorama_selftest tests/panorama_selftest.cpp src/client/ui/TitlePanorama.cpp)

add_executable(trace_diff
    tests/trace_diff.cpp
    $<TARGET_OBJECTS:perlin_movement_systems> ${PERLIN_PHYSICS_SOURCES})
target_include_directories(trace_diff PRIVATE src "${glm_SOURCE_DIR}")
target_link_libraries(trace_diff PRIVATE EnTT::EnTT)
target_compile_features(trace_diff PRIVATE cxx_std_23)

