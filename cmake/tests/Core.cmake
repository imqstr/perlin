set(PERLIN_CORE_TEST_SOURCES tests/core/web_wgsl_resources_selftest.cpp tools/web/shader-translator/WgslResources.cpp
    tests/core/mobile_import_selftest.cpp)
if(NOT ANDROID AND NOT PERLIN_IOS)
    list(APPEND PERLIN_CORE_TEST_SOURCES src/client/platform/sdl/MobileImport.cpp)
endif()
if(UNIX)
    list(APPEND PERLIN_CORE_TEST_SOURCES tests/core/broken_pipe_selftest.cpp)
endif()
perlin_test_program(perlin_core_tests SOURCES
    tests/core/strings_selftest.cpp
    tests/core/file_io_selftest.cpp
    tests/core/util_selftest.cpp
    tests/core/utc_time_selftest.cpp
    tests/core/level_dat_utf8_selftest.cpp
    tests/core/task_group_selftest.cpp
    tests/core/threading_selftest.cpp
    tests/core/websocket_selftest.cpp
    tests/core/jsonui_value_integration_selftest.cpp
    tests/core/android_performance_selftest.cpp
    tests/core/android_arm32_selftest.cpp
    tests/core/android_frame_budget_selftest.cpp
    tests/core/android_surface_selftest.cpp
    tests/core/uwp_input_policy_selftest.cpp
    tests/core/uwp_playback_ring_selftest.cpp
    tests/core/display_metrics_selftest.cpp
    tests/core/windows_startup_selftest.cpp
    tests/core/window_size_selftest.cpp
    tests/core/surface_resize_selftest.cpp
    tests/core/url_handler_selftest.cpp
    tests/core/launch_overrides_selftest.cpp
    tests/core/connection_target_selftest.cpp
    tests/core/cache_storage_selftest.cpp
    tests/core/linked_world_selftest.cpp
    tests/core/storage_pack_metadata_selftest.cpp
    tests/core/update_package_selftest.cpp
    tests/core/resources_selftest.cpp
    tests/core/benchmark_selftest.cpp
    tests/core/benchmark_driver_difftest.cpp
    tests/core/scene_test_selftest.cpp
    tests/core/profile_settings_selftest.cpp
    tests/core/frame_summary_selftest.cpp
    tests/core/settings_diagnostics_selftest.cpp
    tests/core/visual_defaults_selftest.cpp
    tests/core/fullscreen_resolution_selftest.cpp
    tests/core/device_tuner_selftest.cpp
    tests/core/input_selftest.cpp
    tests/core/touch_input_selftest.cpp
    tests/core/web_frame_schedule_selftest.cpp
    tests/core/web_offer_compatibility_selftest.cpp
    tests/core/web_signaling_route_selftest.cpp
    tests/core/view_clock_selftest.cpp
    tests/core/zoom_selftest.cpp
    tests/core/legacy_world_selftest.cpp
    tests/core/flat_world_selftest.cpp
    tests/core/device_profile_selftest.cpp
    tests/core/asset_data_test.cpp
    tests/core/game_performance_selftest.cpp
    ${PERLIN_CORE_TEST_SOURCES})
target_include_directories(perlin_core_tests PRIVATE tools/web/shader-translator)
perlin_discover_tests(perlin_core_tests FILTER "GamePerformance.*" PREFIX "off/" ENVIRONMENT "PERLIN_GAME_PERFORMANCE=off")

add_test(NAME android_abi_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/android_abi_selftest.py")
add_test(NAME android_signing_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/android_signing_selftest.py")
add_test(NAME gradle_wrapper_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/gradle_wrapper_selftest.py")
add_test(NAME api_contract_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/api_contract_selftest.py" --sdk "${PERLIN_API_DIR}")
add_test(NAME win32_identifiers_selftest COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/core/win32_identifiers_selftest.py)

add_test(NAME mobile_platform_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/mobile_platform_selftest.py")
add_test(NAME android_mouse_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/android_mouse_selftest.py")
add_test(NAME android_storage_migration_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/android_storage_migration_selftest.py")
add_test(NAME uwp_pointer_selftest COMMAND ${CMAKE_COMMAND} -DPERLIN_SOURCE=${CMAKE_CURRENT_SOURCE_DIR} -DTEST_BINARY=${CMAKE_CURRENT_BINARY_DIR}/uwp-pointer-test -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/core/uwp_pointer_selftest.cmake)
add_test(NAME uwp_sdl_standard_selftest COMMAND ${CMAKE_COMMAND} -DPERLIN_SOURCE=${CMAKE_CURRENT_SOURCE_DIR} -DTEST_BINARY=${CMAKE_CURRENT_BINARY_DIR}/uwp-sdl-test -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/core/uwp_sdl_standard_selftest.cmake)
add_test(NAME mimalloc_tls_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/mimalloc_tls_selftest.py")
set_tests_properties(android_mouse_selftest android_storage_migration_selftest PROPERTIES SKIP_RETURN_CODE 77)

find_program(PERLIN_TEST_NODE NAMES node nodejs)
if(PERLIN_TEST_NODE)
    add_test(NAME web_embedded_js_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/web_embedded_js_selftest.mjs")
    add_test(NAME web_nethernet_handshake_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/web_nethernet_handshake_selftest.mjs")
    add_test(NAME web_programmer_art_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/web_programmer_art_selftest.mjs")
    add_test(NAME web_state_save_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/web_state_save_selftest.mjs")
    add_test(NAME web_gpu_startup_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/web_gpu_startup_selftest.mjs")
    add_test(NAME web_gpu_queue_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/web_gpu_queue_selftest.mjs")
    add_test(NAME web_viewport_recovery_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/web_viewport_recovery_selftest.mjs")
    add_test(NAME web_display_density_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/web_display_density_selftest.mjs")
    add_test(NAME bug_report_server_selftest COMMAND "${PERLIN_TEST_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/tests/services/bug_report_server_selftest.mjs")
endif()
add_test(NAME web_signaling_relay_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/web_signaling_relay_selftest.py")
