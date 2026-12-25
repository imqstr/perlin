perlin_test_program(perlin_entity_tests SOURCES
    tests/entity/body_seams_selftest.cpp
    tests/entity/skin_lifetime_selftest.cpp
    tests/entity/skin_palette_selftest.cpp
    tests/entity/skin_history_selftest.cpp
    tests/entity/actor_lerp_selftest.cpp
    tests/entity/actor_lifecycle_selftest.cpp
    tests/entity/actor_look_selftest.cpp
    tests/entity/actor_motion_selftest.cpp
    tests/entity/parallel_snapshot_selftest.cpp
    tests/entity/projectile_motion_selftest.cpp
    tests/entity/entity_visibility_selftest.cpp
    tests/entity/entity_render_selftest.cpp
    tests/entity/item_tumble_selftest.cpp
    tests/entity/entity_animation_selftest.cpp
    tests/entity/animal_pose_selftest.cpp
    tests/entity/entity_decodes_selftest.cpp
    tests/entity/entity_geometry_policy_selftest.cpp
    tests/entity/molang_query_selftest.cpp
    tests/entity/emote_selftest.cpp
    tests/entity/damage_selftest.cpp
    tests/entity/bedrock_animation_selftest.cpp
    tests/entity/player_walk_selftest.cpp
    tests/entity/player_item_pose_selftest.cpp
    tests/entity/player_states_selftest.cpp
    tests/entity/server_animation_selftest.cpp
    tests/entity/animation_set_selftest.cpp
    tests/entity/hand_style_selftest.cpp
    tests/entity/hand_anim_selftest.cpp
    tests/entity/first_person_hand_selftest.cpp
    tests/entity/screen_fire_selftest.cpp
    tests/entity/actor_matrices_selftest.cpp
    tests/entity/animation_playback_selftest.cpp
    tests/entity/attachable_selftest.cpp
    tests/entity/particle_selftest.cpp
    tests/entity/particle_batch_selftest.cpp
    tests/entity/custom_item_visual_selftest.cpp
    tests/entity/special_item_model_selftest.cpp
    tests/entity/block_entity_meshes_difftest.cpp
    tests/entity/cape_physics_selftest.cpp
    tests/entity/crowd_render_selftest.cpp
    tests/entity/player_pack_selftest.cpp
    tests/entity/vanilla_mob_animation_selftest.cpp
    tests/entity/classic_visuals_selftest.cpp
    tests/entity/camera_effects_selftest.cpp
    tests/entity/audio_selftest.cpp
    tests/entity/movement_sounds_difftest.cpp
    tests/entity/sound_pack_quality_selftest.cpp)

add_executable(perlin_entity_scene tools/scene_test/Entities.cpp)
target_link_libraries(perlin_entity_scene PRIVATE perlin_client)
add_test(NAME entity_scene_smoke COMMAND perlin_entity_scene)
set_tests_properties(entity_scene_smoke PROPERTIES ENVIRONMENT "PERLIN_SCENE_TEST_ENTITIES=256;PERLIN_SCENE_TEST_STEPS=3")

add_executable(perlin_armor_scene tools/scene_test/Armor.cpp)
target_link_libraries(perlin_armor_scene PRIVATE perlin_client)
add_test(NAME armor_scene_smoke COMMAND perlin_armor_scene)
set_tests_properties(armor_scene_smoke PROPERTIES ENVIRONMENT "PERLIN_SCENE_TEST_ENTITIES=1000;PERLIN_SCENE_TEST_STEPS=3")
