perlin_selftest(nethernet_signal_selftest
    tests/nethernet_signal_selftest.cpp
    src/network/nethernet/Signal.cpp)

perlin_selftest(server_status_probe_selftest tests/server_status_probe_selftest.cpp)
target_link_libraries(server_status_probe_selftest PRIVATE Threads::Threads)

perlin_selftest(lan_signaling_selftest
    tests/lan_signaling_selftest.cpp
    src/network/nethernet/LanWire.cpp)
target_link_libraries(lan_signaling_selftest PRIVATE OpenSSL::Crypto)

perlin_selftest(web_offer_compatibility_selftest tests/web_offer_compatibility_selftest.cpp)
perlin_selftest(web_frame_schedule_selftest tests/web_frame_schedule_selftest.cpp)
perlin_selftest(web_signaling_route_selftest tests/web_signaling_route_selftest.cpp)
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
add_test(NAME webgpu_skin_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/webgpu_skin_selftest.py")
add_test(NAME web_signaling_relay_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_signaling_relay_selftest.py")

perlin_selftest(url_handler_selftest
    tests/url_handler_selftest.cpp
    src/util/UrlHandlerRegistration.cpp)

perlin_selftest(screen_manager_selftest
    tests/screen_manager_selftest.cpp
    src/client/screen/ScreenManager.cpp)

perlin_selftest(launch_overrides_selftest
    tests/launch_overrides_selftest.cpp
    src/client/application/LaunchOverrides.cpp
    src/client/systems/bindings/KeyMapping.cpp
    src/client/systems/bindings/Keys.cpp)

perlin_selftest(visual_defaults_selftest
    tests/visual_defaults_selftest.cpp
    src/client/systems/bindings/KeyMapping.cpp
    src/client/systems/bindings/Keys.cpp)

add_test(NAME mod_catalog_resolve_selftest COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/mod_catalog_resolve_selftest.py)
add_test(NAME layering COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_layers.py ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME code_debt COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_code_debt.py ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME libcxx_portability COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_portability.py ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME resource_layout COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_resources.py "${PERLIN_EMBED_SOURCE}")

add_executable(resources_selftest tests/resources_selftest.cpp src/util/Resources.cpp src/util/Paths.cpp
    src/client/platform/EmbeddedProvider.cpp ${PERLIN_EMBED_SOURCE} ${PERLIN_EMBED_NAMES_SOURCE})
target_include_directories(resources_selftest PRIVATE src)
target_compile_features(resources_selftest PRIVATE cxx_std_23)
add_test(NAME resources_selftest COMMAND resources_selftest "${CMAKE_CURRENT_SOURCE_DIR}/resources")
if(TARGET Perlin AND NOT CMAKE_CROSSCOMPILING AND NOT APPLE)
    set(PERLIN_BEHAVIOR_SELFTESTS handler_dispatch armor_packets recipe_packets server_ui_packets audio_packets input_reporting movement_protocol movement_effects attribute_replay status_effect_replay ranged_item item_use_packets creative_inventory camera_effects_packets session_codec_context chunk_pipeline title_controller pack_manager server_browser audio_director light_band_cache debug_overlay player_interaction hud_screen hud_screen_preview container_screen server_block_items studio worldview worldview_preview connection_controllers connection_controllers_preview title_ports)
    foreach(selftest IN LISTS PERLIN_BEHAVIOR_SELFTESTS)
        add_test(NAME ${selftest}_selftest COMMAND Perlin --selftest ${selftest})
        set(selftest_env "PERLIN_DATA_DIR=${CMAKE_BINARY_DIR}/selftest_data")
        if(selftest MATCHES "_preview$")
            list(APPEND selftest_env "PERLIN_PREVIEW=1")
        endif()
        if(selftest STREQUAL "connection_controllers_preview")
            list(APPEND selftest_env "PERLIN_PREVIEW_DISCONNECT=b" "PERLIN_PREVIEW_LOADING=1")
        endif()
        set_tests_properties(${selftest}_selftest PROPERTIES PASS_REGULAR_EXPRESSION "${selftest}_test: ok"
                             ENVIRONMENT "${selftest_env}")
    endforeach()
    add_test(NAME executable_boot_resources COMMAND Perlin --help)
    set_tests_properties(executable_boot_resources PROPERTIES FAIL_REGULAR_EXPRESSION "required resource missing"
        PASS_REGULAR_EXPRESSION "Perlin options")
endif()

add_executable(asset_data_test tests/asset_data_test.cpp
    src/client/systems/entity/CapeGeometry.cpp
    src/client/systems/text/FontProviderTables.cpp
    src/client/systems/attachable/Geometry.cpp
    src/util/JsonValue.cpp src/util/Resources.cpp src/util/Paths.cpp
    src/client/platform/EmbeddedProvider.cpp ${PERLIN_EMBED_SOURCE} ${PERLIN_EMBED_NAMES_SOURCE})
target_include_directories(asset_data_test PRIVATE src "${glm_SOURCE_DIR}")
target_compile_features(asset_data_test PRIVATE cxx_std_23)
add_test(NAME asset_data_test COMMAND asset_data_test "${CMAKE_CURRENT_SOURCE_DIR}/resources"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/legacy")

perlin_selftest(cache_storage_selftest
    tests/cache_storage_selftest.cpp
    src/client/systems/storage/CacheStorage.cpp)

perlin_selftest(window_size_selftest tests/window_size_selftest.cpp)

perlin_selftest(linked_world_selftest
    tests/linked_world_selftest.cpp
    src/client/systems/storage/LinkedWorld.cpp)

add_executable(storage_pack_metadata_selftest tests/storage_pack_metadata_selftest.cpp
    src/client/systems/storage/CacheStorage.cpp src/client/systems/storage/StoragePackMetadata.cpp
    src/client/systems/resources/PackInfo.cpp src/client/systems/resources/TextureLoader.cpp
    src/util/JsonValue.cpp src/util/Json.cpp)
target_include_directories(storage_pack_metadata_selftest PRIVATE src "${stb_SOURCE_DIR}")
target_link_libraries(storage_pack_metadata_selftest PRIVATE glaze::glaze miniz)
target_compile_features(storage_pack_metadata_selftest PRIVATE cxx_std_23)
add_test(NAME storage_pack_metadata_selftest COMMAND storage_pack_metadata_selftest "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/storage")

perlin_selftest(mod_card_layout_selftest tests/mod_card_layout_selftest.cpp)

perlin_selftest(entity_visibility_selftest tests/entity_visibility_selftest.cpp)

perlin_selftest(join_recovery_selftest tests/join_recovery_selftest.cpp
    src/client/systems/multiplayer/SessionPolicy.cpp)

add_executable(session_policy_selftest
    tests/session_policy_selftest.cpp
    src/network/nethernet/Join.cpp
    src/client/systems/multiplayer/SessionPolicy.cpp)
target_link_libraries(session_policy_selftest PRIVATE glaze::glaze)
target_include_directories(session_policy_selftest PRIVATE src)
target_compile_features(session_policy_selftest PRIVATE cxx_std_23)
add_test(NAME session_policy_selftest COMMAND session_policy_selftest)

perlin_selftest(world_transition_selftest tests/world_transition_selftest.cpp)

add_executable(frame_tracker_selftest
    tests/frame_tracker_selftest.cpp
    src/client/systems/javashaders/FrameTracker.cpp
    src/client/systems/javashaders/Biomes.cpp)
target_include_directories(frame_tracker_selftest PRIVATE src "${glm_SOURCE_DIR}")
target_compile_features(frame_tracker_selftest PRIVATE cxx_std_23)
add_test(NAME frame_tracker_selftest COMMAND frame_tracker_selftest)

add_executable(pack_sky_mesh_selftest
    tests/pack_sky_mesh_selftest.cpp
    src/client/systems/renderer/gpu/pack/PackSkyMesh.cpp)
target_include_directories(pack_sky_mesh_selftest PRIVATE src "${glm_SOURCE_DIR}")
target_compile_features(pack_sky_mesh_selftest PRIVATE cxx_std_23)
add_test(NAME pack_sky_mesh_selftest COMMAND pack_sky_mesh_selftest)

add_executable(pack_target_policy_selftest tests/pack_target_policy_selftest.cpp)
target_include_directories(pack_target_policy_selftest PRIVATE src)
target_link_libraries(pack_target_policy_selftest PRIVATE conduit::conduit)
target_compile_features(pack_target_policy_selftest PRIVATE cxx_std_23)
add_test(NAME pack_target_policy_selftest COMMAND pack_target_policy_selftest)

perlin_selftest(shader_usage_selftest
    tests/shader_usage_selftest.cpp
    src/client/systems/javashaders/ShaderUsage.cpp
    src/client/systems/javashaders/GlslTokens.cpp)

add_executable(pack_convert_selftest
    tests/pack_convert_selftest.cpp
    src/client/systems/renderer/gpu/pack/PackConvert.cpp)
target_include_directories(pack_convert_selftest PRIVATE src "${glm_SOURCE_DIR}")
target_compile_features(pack_convert_selftest PRIVATE cxx_std_23)
add_test(NAME pack_convert_selftest COMMAND pack_convert_selftest)

perlin_selftest(pack_thin_face_selftest tests/pack_thin_face_selftest.cpp
    src/client/systems/renderer/gpu/pack/PackConvert.cpp)

perlin_selftest(pack_texture_util_selftest
    tests/pack_texture_util_selftest.cpp
    src/client/systems/javashaders/PackTextureUtil.cpp)

perlin_selftest(general_performance_selftest tests/general_performance_selftest.cpp
    src/client/systems/multiplayer/ModChannelQueue.cpp
    src/client/systems/renderer/gpu/passes/PostEffectPlan.cpp)
add_test(NAME renderer_startup_options_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/renderer_startup_options_selftest.py")

perlin_selftest(post_effects_selftest
    tests/post_effects_selftest.cpp
    src/client/systems/renderer/gpu/passes/PostEffectPlan.cpp)

add_executable(pack_mip_validity_selftest tests/pack_mip_validity_selftest.cpp)
target_include_directories(pack_mip_validity_selftest PRIVATE src)
target_link_libraries(pack_mip_validity_selftest PRIVATE conduit::conduit)
target_compile_features(pack_mip_validity_selftest PRIVATE cxx_std_23)
add_test(NAME pack_mip_validity_selftest COMMAND pack_mip_validity_selftest)

perlin_selftest(winter_rendering_selftest
    tests/winter_rendering_selftest.cpp
    src/world/level/chunk/ChunkCodec.cpp
    src/client/systems/javashaders/Biomes.cpp
    src/client/systems/javashaders/ShaderUsage.cpp
    src/client/systems/javashaders/GlslTokens.cpp)
perlin_selftest(pack_path_selftest tests/pack_path_selftest.cpp)

if(TARGET juice-static)
    get_target_property(juice_root juice-static SOURCE_DIR)
    add_executable(ice_binding_selftest tests/ice_binding_selftest.c)
    target_include_directories(ice_binding_selftest PRIVATE "${juice_root}/src" "${juice_root}/include/juice")
    target_link_libraries(ice_binding_selftest PRIVATE juice-static)
    add_test(NAME ice_binding_selftest COMMAND ice_binding_selftest)
endif()

if(TARGET datachannel-static AND UNIX AND NOT ANDROID AND NOT EMSCRIPTEN AND NOT PERLIN_IOS)
    perlin_selftest(peer_handshake_selftest tests/peer_handshake_selftest.cpp)
    target_link_libraries(peer_handshake_selftest PRIVATE datachannel-static)
endif()

if(NOT ANDROID AND NOT EMSCRIPTEN)
    perlin_selftest(join_http_selftest tests/join_http_selftest.cpp src/network/http/Http.cpp src/network/http/CaBundle.cpp)
    target_include_directories(join_http_selftest PRIVATE "${httplib_SOURCE_DIR}")
    target_compile_definitions(join_http_selftest PRIVATE CPPHTTPLIB_OPENSSL_SUPPORT OPENSSL_SUPPRESS_DEPRECATED)
    target_link_libraries(join_http_selftest PRIVATE OpenSSL::SSL OpenSSL::Crypto Threads::Threads)
    if(WIN32)
        target_link_libraries(join_http_selftest PRIVATE ws2_32 crypt32 winhttp)
    elseif(APPLE)
        target_link_libraries(join_http_selftest PRIVATE "-framework Security" "-framework CoreFoundation")
        target_compile_definitions(join_http_selftest PRIVATE CPPHTTPLIB_USE_CERTS_FROM_MACOSX_KEYCHAIN)
    endif()
endif()
