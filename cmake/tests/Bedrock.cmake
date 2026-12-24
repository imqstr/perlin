perlin_test_program(perlin_bedrock_tests SOURCES
    tests/bedrock/entity_state_selftest.cpp
    tests/bedrock/packet_selftest.cpp
    tests/bedrock/wire_selftest.cpp
    tests/bedrock/packet_header_selftest.cpp
    tests/bedrock/move_input_selftest.cpp
    tests/bedrock/inventory_slots_selftest.cpp
    tests/bedrock/inventory_transactions_selftest.cpp
    tests/bedrock/item_cooldown_selftest.cpp
    tests/bedrock/item_use_wire_selftest.cpp
    tests/bedrock/chunk_wire_selftest.cpp
    tests/bedrock/title_text_state_selftest.cpp
    tests/bedrock/gui_data_selftest.cpp
    tests/bedrock/status_effect_selftest.cpp
    tests/bedrock/armor_damage_selftest.cpp
    tests/bedrock/item_nbt_selftest.cpp
    tests/bedrock/book_screen_selftest.cpp
    tests/bedrock/builtin_camera_presets_selftest.cpp
    tests/bedrock/creative_catalog_order_smoke.cpp
    tests/bedrock/creative_scroll_selftest.cpp
    tests/bedrock/creative_catalog_selftest.cpp
    tests/bedrock/recipe_unlocks_selftest.cpp
    tests/bedrock/bridge2193_selftest.cpp
    tests/bedrock/sound_packets_wire_selftest.cpp
    tests/bedrock/camera_wire_selftest.cpp
    tests/bedrock/blob_cache_selftest.cpp
    tests/bedrock/scoreboard_ranking_selftest.cpp
    tests/bedrock/game_mode_selftest.cpp
    tests/bedrock/subchunk_queue_selftest.cpp
    tests/bedrock/ddui_state_selftest.cpp
    tests/bedrock/join_recovery_selftest.cpp
    tests/bedrock/session_policy_selftest.cpp
    tests/bedrock/nethernet_signal_selftest.cpp
    tests/bedrock/lan_signaling_selftest.cpp
    tests/bedrock/batch_codec_selftest.cpp
    tests/bedrock/network_latency_selftest.cpp
    tests/bedrock/offhand_parity_selftest.cpp
    tests/bedrock/bedrock_identity_uuid_selftest.cpp
    tests/bedrock/login_packet_selftest.cpp
    tests/bedrock/world_transition_selftest.cpp
    ${PERLIN_PROTOCOL_ROUNDTRIP})

perlin_test_program(perlin_pack_download_tests SOURCES tests/bedrock/pack_download_retry_selftest.cpp)

add_test(NAME book_protocol_selftest COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/bedrock/book_protocol_selftest.py)
add_test(NAME protocol_audit_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/bedrock/protocol_audit_selftest.py")
add_test(NAME bedrock_update_selftest COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/bedrock/bedrock_update_selftest.py")
