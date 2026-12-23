set(PERLIN_PROJECTILE_MOTION_SOURCES
    src/client/systems/model/ProjectileMotion.cpp
    src/client/systems/model/RayBox.cpp)

set(PERLIN_ENTITY_TRACKER_SOURCES
    src/client/systems/model/EntityTracker.cpp
    src/client/systems/model/EntityMotion.cpp
    src/client/systems/model/system/ActorTick.cpp
    src/client/systems/model/system/BoatRowingSystem.cpp
    src/client/systems/model/system/DroppedItemSystem.cpp
    src/client/systems/model/system/BedrockFallingSystem.cpp
    src/client/systems/model/system/BedrockProjectileSystem.cpp
    src/client/systems/model/system/FallingMotion.cpp
    src/client/systems/model/system/JavaFallingSystem.cpp
    src/client/systems/model/system/JavaProjectileSystem.cpp
    src/client/systems/model/system/ProjectileFlight.cpp
    src/client/systems/model/system/InterpolationSystem.cpp
    src/client/systems/model/system/SquishSystem.cpp
    src/client/systems/model/system/StartTickSystem.cpp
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
    src/world/level/Chunk.cpp)

set(PERLIN_BLOCK_COLLISION_SOURCES
    src/client/systems/blocks/BlockCollision.cpp
    src/client/systems/blocks/BlockSelection.cpp
    $<TARGET_OBJECTS:java1201_test_motion>
    $<TARGET_OBJECTS:java1201_test_traits>)

set(PERLIN_BLOCK_LIBRARY_SOURCES
    src/client/systems/blocks/BlockLibrary.cpp
    src/client/systems/blocks/BlockTiles.cpp
    src/client/systems/blocks/CustomBlocks.cpp)

set(PERLIN_PHYSICS_SOURCES
    src/world/movement/PlayerPhysics.cpp
    src/world/movement/PlayerCollision.cpp)

set(PERLIN_XBOX_AUTH_SOURCES
    src/network/XboxAuth.cpp
    src/network/XboxRequests.cpp)

set(PERLIN_MOLANG_SOURCES)

set(PERLIN_JSON_UI_SOURCES
    src/client/ui/UiLibrary.cpp)

set(PERLIN_JAVA_INTERACTION_SOURCES
    src/world/movement/java/InteractionRules.cpp
    src/world/movement/java/Placement.cpp)
