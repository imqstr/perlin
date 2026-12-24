perlin_test_program(perlin_bedrock_tests SOURCES
    tests/entity_state_selftest.cpp
    tests/packet_selftest.cpp
    tests/wire_selftest.cpp
    tests/packet_header_selftest.cpp
    tests/move_input_selftest.cpp
    tests/inventory_slots_selftest.cpp
    tests/inventory_transactions_selftest.cpp
    tests/item_cooldown_selftest.cpp
    tests/item_use_wire_selftest.cpp
    tests/chunk_wire_selftest.cpp
    tests/title_text_state_selftest.cpp
    tests/gui_data_selftest.cpp
    tests/status_effect_selftest.cpp
    tests/armor_damage_selftest.cpp
    tests/item_nbt_selftest.cpp
    tests/book_screen_selftest.cpp
    tests/builtin_camera_presets_selftest.cpp
    tests/creative_catalog_order_smoke.cpp
    tests/creative_scroll_selftest.cpp
    tests/creative_catalog_selftest.cpp
    tests/recipe_unlocks_selftest.cpp
    tests/bridge2193_selftest.cpp
    tests/sound_packets_wire_selftest.cpp
    tests/camera_wire_selftest.cpp
    tests/blob_cache_selftest.cpp
    tests/scoreboard_ranking_selftest.cpp
    tests/game_mode_selftest.cpp
    tests/subchunk_queue_selftest.cpp
    tests/ddui_state_selftest.cpp
    tests/join_recovery_selftest.cpp
    tests/session_policy_selftest.cpp
    tests/nethernet_signal_selftest.cpp
    tests/lan_signaling_selftest.cpp
    tests/batch_codec_selftest.cpp
    tests/network_latency_selftest.cpp
    tests/offhand_parity_selftest.cpp
    tests/bedrock_identity_uuid_selftest.cpp
    tests/world_transition_selftest.cpp
    ${PERLIN_PROTOCOL_ROUNDTRIP})

perlin_test_program(perlin_pack_download_tests SOURCES tests/pack_download_retry_selftest.cpp)

add_test(NAME book_protocol_selftest COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/book_protocol_selftest.py)
add_test(NAME protocol_audit_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/protocol_audit_selftest.py")
add_test(NAME bedrock_update_selftest COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/bedrock_update_selftest.py")
