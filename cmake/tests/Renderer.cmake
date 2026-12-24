perlin_test_program(perlin_renderer_tests SOURCES
    tests/render_capture_policy_selftest.cpp
    tests/render_prepare_selftest.cpp
    tests/render_workers_selftest.cpp
    tests/render_hotpath_selftest.cpp
    tests/renderer_cost_selftest.cpp
    tests/renderer_round7_selftest.cpp
    tests/renderer_round8_selftest.cpp
    tests/renderer_round9_selftest.cpp
    tests/renderer_round10_selftest.cpp
    tests/renderer_round11_selftest.cpp
    tests/renderer_round12_selftest.cpp
    tests/fps_v4_selftest.cpp
    tests/fps_v5_selftest.cpp
    tests/fps_v6_selftest.cpp
    tests/fps_v7_selftest.cpp
    tests/fps_v8_selftest.cpp
    tests/fps_v11_selftest.cpp
    tests/fps_v13_selftest.cpp
    tests/fps_v14_selftest.cpp
    tests/frustum_header_selftest.cpp
    tests/terrain_lossless_selftest.cpp
    tests/terrain_upload_fastpath_selftest.cpp
    tests/terrain_work_selftest.cpp
    tests/terrain_bucket_bounds_selftest.cpp
    tests/near_stream_plan_selftest.cpp
    tests/streaming_pacer_selftest.cpp
    tests/streaming_work_selftest.cpp
    tests/cull_work_policy_selftest.cpp
    tests/indexed_atlas_selftest.cpp
    tests/translucent_sort_selftest.cpp
    tests/atlas_dirty_rect_selftest.cpp
    tests/atlas_grid_selftest.cpp
    tests/menu_blur_selftest.cpp
    tests/cpu_terrain_indices_selftest.cpp
    tests/distant_terrain_order_selftest.cpp
    tests/occlusion_stability_selftest.cpp
    tests/mesh_job_lease_selftest.cpp
    tests/metal_presentation_selftest.cpp
    tests/framegen_pacer_selftest.cpp
    tests/frame_tracker_selftest.cpp
    tests/post_effects_selftest.cpp
    tests/general_performance_selftest.cpp
    tests/custom_sky_selftest.cpp
    tests/cloud_cull_selftest.cpp
    tests/texture_scatter_selftest.cpp
    tests/winter_rendering_selftest.cpp
    tests/shader_usage_selftest.cpp
    tests/sampler_rename_selftest.cpp
    tests/glsl_image_decl_selftest.cpp
    tests/java_program_cache_selftest.cpp
    tests/java_shader_capability_selftest.cpp
    tests/builtin_shader_settings_selftest.cpp
    tests/block_states_selftest.cpp
    tests/ray_materials_selftest.cpp
    tests/software_ray_volume_selftest.cpp
    tests/iris_pass_policy_selftest.cpp
    tests/pack_hand_selftest.cpp
    tests/pack_shadow_policy_selftest.cpp
    tests/pack_target_policy_selftest.cpp
    tests/pack_mip_validity_selftest.cpp
    tests/pack_convert_selftest.cpp
    tests/pack_sky_mesh_selftest.cpp
    tests/pack_thin_face_selftest.cpp
    tests/pack_texture_util_selftest.cpp
    tests/pack_path_selftest.cpp
    tests/pack_frame_work_selftest.cpp
    tests/pack_stability_selftest.cpp
    tests/pack_visibility_selftest.cpp
    tests/pack_terrain_color_selftest.cpp
    tests/mod_presentation_selftest.cpp
    tests/mod_binding_cache_selftest.cpp)
if(NOT WIN32)
    set_source_files_properties(tests/frustum_header_selftest.cpp PROPERTIES
        COMPILE_DEFINITIONS "near=;far=;small=char")
endif()

# These replace the block library or the shader pack with their own.
perlin_test_program(perlin_shader_pack_tests SOURCES tests/shaderpack_selftest.cpp tests/BundledShaderStub.cpp)
add_executable(perlin_render_memory_tests tests/render_memory_selftest.cpp src/client/systems/gfx/Tessellator.cpp
    $<TARGET_OBJECTS:perlin_test_main>)
target_include_directories(perlin_render_memory_tests PRIVATE tests/render_memory_stubs src "${glm_SOURCE_DIR}")
target_link_libraries(perlin_render_memory_tests PRIVATE jsonui::jsonui molang::molang GTest::gmock Threads::Threads)
perlin_discover_tests(perlin_render_memory_tests)
add_executable(perlin_uniform_store_tests tests/fps_v3_selftest.cpp $<TARGET_OBJECTS:perlin_test_main>)
target_include_directories(perlin_uniform_store_tests PRIVATE tests/fps_v3_stubs src "${glm_SOURCE_DIR}")
target_link_libraries(perlin_uniform_store_tests PRIVATE jsonui::jsonui molang::molang GTest::gmock Threads::Threads)
perlin_discover_tests(perlin_uniform_store_tests)

add_test(NAME world_clear_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/world_clear_selftest.py")
add_test(NAME gpu_followup_math_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/gpu_followup_math_selftest.py")
add_test(NAME hiz_batch_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/hiz_batch_selftest.py")
add_test(NAME shader_filter_math_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/shader_filter_math_selftest.py")
add_test(NAME shader_fast_paths_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/shader_fast_paths_selftest.py")
add_test(NAME screen_tint_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/screen_tint_selftest.py")
add_test(NAME performance_gate_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/performance_gate_selftest.py")
add_test(NAME java_to_slang_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/java_to_slang_selftest.py")
add_test(NAME terrain_atlas_sampling_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/terrain_atlas_sampling_selftest.py")
add_test(NAME software_ray_traversal_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/software_ray_traversal_selftest.py")
add_test(NAME cloud_transport_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/cloud_transport_selftest.py")
add_test(NAME graphics_backends COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/graphics_backends.cmake")
add_test(NAME framegen_reprojection_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/framegen_reprojection_selftest.py")
add_test(NAME terrain_history_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/terrain_history_selftest.py")
add_test(NAME terrain_coarse_reuse_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/terrain_coarse_reuse_selftest.py")
add_test(NAME taa_history_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/taa_history_selftest.py")
add_test(NAME webgpu_skin_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/webgpu_skin_selftest.py")
add_test(NAME renderer_startup_options_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/renderer_startup_options_selftest.py")
