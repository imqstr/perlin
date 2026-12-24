set(PERLIN_CORE_TEST_SOURCES tests/web_wgsl_resources_selftest.cpp tools/web/shader-translator/WgslResources.cpp
    tests/mobile_import_selftest.cpp)
if(NOT ANDROID AND NOT PERLIN_IOS)
    list(APPEND PERLIN_CORE_TEST_SOURCES src/client/platform/sdl/MobileImport.cpp)
endif()
if(UNIX)
    list(APPEND PERLIN_CORE_TEST_SOURCES tests/broken_pipe_selftest.cpp)
endif()
perlin_test_program(perlin_core_tests SOURCES
    tests/strings_selftest.cpp
    tests/file_io_selftest.cpp
    tests/util_selftest.cpp
    tests/utc_time_selftest.cpp
    tests/level_dat_utf8_selftest.cpp
    tests/task_group_selftest.cpp
    tests/threading_selftest.cpp
    tests/websocket_selftest.cpp
    tests/jsonui_value_integration_selftest.cpp
    tests/android_performance_selftest.cpp
    tests/android_arm32_selftest.cpp
    tests/android_frame_budget_selftest.cpp
    tests/android_surface_selftest.cpp
    tests/uwp_input_policy_selftest.cpp
    tests/uwp_playback_ring_selftest.cpp
    tests/display_metrics_selftest.cpp
    tests/windows_startup_selftest.cpp
    tests/window_size_selftest.cpp
    tests/surface_resize_selftest.cpp
    tests/url_handler_selftest.cpp
    tests/launch_overrides_selftest.cpp
    tests/connection_target_selftest.cpp
    tests/cache_storage_selftest.cpp
    tests/linked_world_selftest.cpp
    tests/storage_pack_metadata_selftest.cpp
    tests/update_package_selftest.cpp
    tests/resources_selftest.cpp
    tests/benchmark_selftest.cpp
    tests/benchmark_driver_difftest.cpp
    tests/scene_test_selftest.cpp
    tests/profile_settings_selftest.cpp
    tests/settings_diagnostics_selftest.cpp
    tests/visual_defaults_selftest.cpp
    tests/fullscreen_resolution_selftest.cpp
    tests/device_tuner_selftest.cpp
    tests/input_selftest.cpp
    tests/touch_input_selftest.cpp
    tests/web_frame_schedule_selftest.cpp
    tests/web_offer_compatibility_selftest.cpp
    tests/web_signaling_route_selftest.cpp
    tests/view_clock_selftest.cpp
    tests/zoom_selftest.cpp
    tests/legacy_world_selftest.cpp
    tests/flat_world_selftest.cpp
    tests/device_profile_selftest.cpp
    tests/asset_data_test.cpp
    tests/game_performance_selftest.cpp
    ${PERLIN_CORE_TEST_SOURCES})
target_include_directories(perlin_core_tests PRIVATE tools/web/shader-translator)
perlin_discover_tests(perlin_core_tests FILTER "GamePerformance.*" PREFIX "off/" ENVIRONMENT "PERLIN_GAME_PERFORMANCE=off")

add_test(NAME android_abi_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/android_abi_selftest.py")
add_test(NAME android_signing_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/android_signing_selftest.py")
add_test(NAME gradle_wrapper_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/gradle_wrapper_selftest.py")
add_test(NAME api_contract_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/api_contract_selftest.py" --sdk "${PERLIN_API_DIR}")
add_test(NAME win32_identifiers_selftest COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/win32_identifiers_selftest.py)

add_test(NAME mobile_platform_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/mobile_platform_selftest.py")
add_test(NAME android_mouse_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/android_mouse_selftest.py")
add_test(NAME android_storage_migration_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/android_storage_migration_selftest.py")
add_test(NAME uwp_pointer_selftest COMMAND ${CMAKE_COMMAND} -DPERLIN_SOURCE=${CMAKE_CURRENT_SOURCE_DIR} -DTEST_BINARY=${CMAKE_CURRENT_BINARY_DIR}/uwp-pointer-test -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/uwp_pointer_selftest.cmake)
add_test(NAME uwp_sdl_standard_selftest COMMAND ${CMAKE_COMMAND} -DPERLIN_SOURCE=${CMAKE_CURRENT_SOURCE_DIR} -DTEST_BINARY=${CMAKE_CURRENT_BINARY_DIR}/uwp-sdl-test -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/uwp_sdl_standard_selftest.cmake)
add_test(NAME mimalloc_tls_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/mimalloc_tls_selftest.py")
set_tests_properties(android_mouse_selftest android_storage_migration_selftest PROPERTIES SKIP_RETURN_CODE 77)

find_program(PERLIN_TEST_NODE NAMES node nodejs)
if(PERLIN_TEST_NODE)
    add_test(NAME web_embedded_js_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_embedded_js_selftest.mjs")
    add_test(NAME web_nethernet_handshake_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_nethernet_handshake_selftest.mjs")
    add_test(NAME web_programmer_art_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_programmer_art_selftest.mjs")
    add_test(NAME web_gpu_startup_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_gpu_startup_selftest.mjs")
    add_test(NAME web_gpu_queue_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_gpu_queue_selftest.mjs")
    add_test(NAME web_viewport_recovery_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_viewport_recovery_selftest.mjs")
    add_test(NAME web_display_density_selftest COMMAND "${PERLIN_TEST_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_display_density_selftest.mjs")
endif()
add_test(NAME web_signaling_relay_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_signaling_relay_selftest.py")
