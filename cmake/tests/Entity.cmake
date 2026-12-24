perlin_test_program(perlin_entity_tests SOURCES
    tests/skin_lifetime_selftest.cpp
    tests/skin_palette_selftest.cpp
    tests/skin_history_selftest.cpp
    tests/actor_lerp_selftest.cpp
    tests/actor_lifecycle_selftest.cpp
    tests/actor_look_selftest.cpp
    tests/parallel_snapshot_selftest.cpp
    tests/projectile_motion_selftest.cpp
    tests/entity_visibility_selftest.cpp
    tests/entity_render_selftest.cpp
    tests/entity_animation_selftest.cpp
    tests/entity_decodes_selftest.cpp
    tests/entity_geometry_policy_selftest.cpp
    tests/molang_query_selftest.cpp
    tests/emote_selftest.cpp
    tests/damage_selftest.cpp
    tests/bedrock_animation_selftest.cpp
    tests/animation_set_selftest.cpp
    tests/hand_style_selftest.cpp
    tests/hand_anim_selftest.cpp
    tests/attachable_selftest.cpp
    tests/particle_selftest.cpp
    tests/particle_batch_selftest.cpp
    tests/custom_item_visual_selftest.cpp
    tests/special_item_model_selftest.cpp
    tests/block_entity_meshes_difftest.cpp
    tests/crowd_render_selftest.cpp
    tests/classic_visuals_selftest.cpp
    tests/camera_effects_selftest.cpp
    tests/audio_selftest.cpp
    tests/movement_sounds_difftest.cpp
    tests/sound_pack_quality_selftest.cpp)

add_executable(perlin_entity_scene tools/scene_test/Entities.cpp)
target_link_libraries(perlin_entity_scene PRIVATE perlin_client)
add_test(NAME entity_scene_smoke COMMAND perlin_entity_scene)
set_tests_properties(entity_scene_smoke PROPERTIES ENVIRONMENT "PERLIN_SCENE_TEST_ENTITIES=256;PERLIN_SCENE_TEST_STEPS=3")

add_executable(perlin_armor_scene tools/scene_test/Armor.cpp)
target_link_libraries(perlin_armor_scene PRIVATE perlin_client)
add_test(NAME armor_scene_smoke COMMAND perlin_armor_scene)
set_tests_properties(armor_scene_smoke PROPERTIES ENVIRONMENT "PERLIN_SCENE_TEST_ENTITIES=1000;PERLIN_SCENE_TEST_STEPS=3")
