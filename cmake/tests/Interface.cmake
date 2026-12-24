perlin_test_program(perlin_interface_tests SOURCES
    tests/ui_label_selftest.cpp
    tests/ui_library_selftest.cpp
    tests/ui_bounds_selftest.cpp
    tests/ui_mesh_lifetime_selftest.cpp
    tests/ui_fractional_text_selftest.cpp
    tests/chat_mention_selftest.cpp
    tests/format_codes_selftest.cpp
    tests/form_entrance_selftest.cpp
    tests/form_interaction_selftest.cpp
    tests/json_chest_parity_selftest.cpp
    tests/hud_text_background_selftest.cpp
    tests/hud_feed_selftest.cpp
    tests/scrollbar_selftest.cpp
    tests/font_cache_selftest.cpp
    tests/ten_font_metrics_selftest.cpp
    tests/glyph_page_shadow_selftest.cpp
    tests/screen_animation_selftest.cpp
    tests/crosshair_selftest.cpp
    tests/lang_selftest.cpp
    tests/connection_messages_selftest.cpp
    tests/account_panel_selftest.cpp
    tests/wardrobe_panel_selftest.cpp
    tests/settings_panel_selftest.cpp
    tests/screen_manager_selftest.cpp
    tests/mod_card_layout_selftest.cpp
    tests/mod_menu_scene_selftest.cpp
    tests/mod_color_selftest.cpp
    tests/panorama_selftest.cpp
    tests/panorama_blur_selftest.cpp
    tests/material_selftest.cpp
    tests/input_press_selftest.cpp
    tests/notification_selftest.cpp)
perlin_discover_tests(perlin_interface_tests FILTER "InputPress.*:Notification.*" PREFIX "experiments/"
    ENVIRONMENT "PERLIN_UI_EXPERIMENTS=1")

# These replace the fonts, or the network, with their own.
perlin_test_program(perlin_ui_layout_tests SOURCES tests/ui_layout_selftest.cpp)
perlin_test_program(perlin_ui_canvas_tests SOURCES tests/ui_canvas_selftest.cpp)
perlin_discover_tests(perlin_ui_canvas_tests PREFIX "experiments/" ENVIRONMENT "PERLIN_UI_EXPERIMENTS=1")
perlin_test_program(perlin_theme_font_tests SOURCES tests/theme_font_cache_selftest.cpp)

foreach(tool IN ITEMS hud_dump screen_dump ui_conformance)
    add_executable(${tool} tests/${tool}.cpp)
    target_link_libraries(${tool} PRIVATE perlin_client)
endforeach()
add_test(NAME hud_boss_bindings COMMAND hud_dump --boss-selftest)
add_test(NAME hud_backdrop_rendering COMMAND hud_dump --backdrop-selftest)
foreach(size small normal large extra_large)
    add_test(NAME ui_font_${size} COMMAND screen_dump "font_sizes.${size}_screen" 320 240
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/ui_font_sizes")
    set_tests_properties(ui_font_${size} PROPERTIES ENVIRONMENT "SCREEN_TREE=1")
endforeach()
set_tests_properties(ui_font_small PROPERTIES PASS_REGULAR_EXPRESSION "sample .*12.0x4.0")
set_tests_properties(ui_font_normal PROPERTIES PASS_REGULAR_EXPRESSION "sample .*24.0x8.0")
set_tests_properties(ui_font_large PROPERTIES PASS_REGULAR_EXPRESSION "sample .*48.0x16.0")
set_tests_properties(ui_font_extra_large PROPERTIES PASS_REGULAR_EXPRESSION "sample .*96.0x32.0")
add_test(NAME ui_repeated_routes COMMAND screen_dump routes.routing_screen 320 240
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/ui_routes")
set_tests_properties(ui_repeated_routes PROPERTIES ENVIRONMENT "SCREEN_TREE=1;SCREEN_VARS={\"#title_text\":\"middle\"}"
    PASS_REGULAR_EXPRESSION "text=EXPECTED_MIDDLE_ROUTE"
    FAIL_REGULAR_EXPRESSION "text=WRONG_FIRST_ROUTE;text=WRONG_LAST_ROUTE")
add_test(NAME ui_stack_vertical COMMAND screen_dump stack_regression.vertical_screen 320 240
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/ui_stack")
set_tests_properties(ui_stack_vertical PROPERTIES ENVIRONMENT "SCREEN_TREE=1"
    PASS_REGULAR_EXPRESSION "content.*320[.]0x221[.]0")
add_test(NAME ui_stack_horizontal COMMAND screen_dump stack_regression.horizontal_screen 320 240
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/ui_stack")
set_tests_properties(ui_stack_horizontal PROPERTIES ENVIRONMENT "SCREEN_TREE=1"
    PASS_REGULAR_EXPRESSION "content.*301[.]0x240[.]0")
add_test(NAME ui_deferred_text COMMAND screen_dump regression.deferred_screen 320 240
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/ui_deferred")
set_tests_properties(ui_deferred_text PROPERTIES ENVIRONMENT "SCREEN_TREE=1"
    PASS_REGULAR_EXPRESSION "text=deferred-label-correct")

add_test(NAME ui_screen_discovery COMMAND ui_conformance
    "regression:${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/ui_deferred")
set_tests_properties(ui_screen_discovery PROPERTIES
    PASS_REGULAR_EXPRESSION "screens=2 +built=2 +failed=0 +missing=0")
