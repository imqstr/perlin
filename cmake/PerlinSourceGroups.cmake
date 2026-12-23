set(PERLIN_PROJECTILE_MOTION_SOURCES
    src/client/systems/actor/ProjectileMotion.cpp
    src/client/systems/actor/RayBox.cpp)

set(PERLIN_ENTITY_TRACKER_SOURCES
    src/client/systems/actor/EntityTracker.cpp
    src/client/systems/actor/EntityMotion.cpp
    src/client/systems/actor/system/bedrock/ActorTick.cpp
    src/client/systems/actor/system/java/ActorTick.cpp
    src/client/systems/actor/system/java/BoatRowingSystem.cpp
    src/client/systems/actor/system/shared/DroppedItemSystem.cpp
    src/client/systems/actor/system/bedrock/FallingSystem.cpp
    src/client/systems/actor/system/bedrock/ProjectileSystem.cpp
    src/client/systems/actor/system/shared/FallingMotion.cpp
    src/client/systems/actor/system/java/FallingSystem.cpp
    src/client/systems/actor/system/java/ProjectileSystem.cpp
    src/client/systems/actor/system/shared/ProjectileFlight.cpp
    src/client/systems/actor/system/shared/InterpolationSystem.cpp
    src/client/systems/actor/system/shared/SquishSystem.cpp
    src/client/systems/actor/system/shared/StartTickSystem.cpp
    ${PERLIN_PROJECTILE_MOTION_SOURCES})

set(PERLIN_ENTITY_RENDERER_SOURCES
    src/client/systems/entity/EntityRenderer.cpp
    src/client/systems/entity/EntityAnimation.cpp
    src/client/systems/entity/EntityPose.cpp
    src/client/systems/entity/EntityDraw.cpp
    src/client/systems/entity/EntityEffects.cpp
    src/client/systems/entity/EntityOverlays.cpp
    src/client/systems/entity/BlockEntityDraw.cpp)

set(PERLIN_UI_LAYOUT_SOURCES
    src/client/ui/UiLayout.cpp)

set(PERLIN_CHUNK_MESHER_SOURCES
    src/client/systems/renderer/chunk/ChunkMesher.cpp
    src/client/systems/renderer/chunk/mesh/BlockLookup.cpp
    src/client/systems/renderer/chunk/mesh/BlockMesher.cpp
    src/client/systems/renderer/chunk/mesh/FaceLighting.cpp
    src/client/systems/renderer/chunk/mesh/Models.cpp
    src/client/systems/renderer/chunk/mesh/Shapes.cpp
    src/client/systems/renderer/chunk/mesh/Cubes.cpp)

set(PERLIN_LEVEL_SOURCES
    src/world/level/Level.cpp
    src/world/level/Chunk.cpp
    src/world/level/chunk/ChunkSection.cpp)

set(PERLIN_BLOCK_COLLISION_SOURCES
    src/client/systems/blocks/BlockCollision.cpp
    src/client/systems/blocks/BlockSelection.cpp
    $<TARGET_OBJECTS:java1201_test_motion>
    $<TARGET_OBJECTS:java1201_test_traits>)

set(PERLIN_BLOCK_LIBRARY_SOURCES
    src/client/systems/blocks/BlockLibrary.cpp
    src/client/systems/blocks/BlockTiles.cpp
    src/client/systems/blocks/CustomBlocks.cpp
    src/world/level/block/BlockData.cpp
    src/world/level/block/Harvest.cpp)

set(PERLIN_PHYSICS_SOURCES
    src/world/movement/PlayerPhysics.cpp
    src/world/movement/PlayerCollision.cpp)

set(PERLIN_XBOX_AUTH_SOURCES
    src/network/xbox/Auth.cpp
    src/network/xbox/Requests.cpp)

set(PERLIN_MOLANG_SOURCES)

set(PERLIN_JSON_UI_SOURCES
    src/client/ui/UiLibrary.cpp)

set(PERLIN_JAVA_INTERACTION_SOURCES
    src/world/movement/java/InteractionRules.cpp
    src/world/movement/java/Placement.cpp)
