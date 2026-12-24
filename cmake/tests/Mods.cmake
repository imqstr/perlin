perlin_test_program(perlin_mods_tests SOURCES
    tests/mod_support_selftest.cpp
    tests/mod_block_state_selftest.cpp
    tests/mod_timing_selftest.cpp
    tests/mod_target_selftest.cpp
    tests/mod_selftest.cpp
    tests/mod_scope_test.cpp)
if(PERLIN_WASM3)
    target_compile_definitions(perlin_mods_tests PRIVATE PERLIN_TEST_WASM32_ONLY)
endif()

# This one replaces the plugin runtime with its own.
perlin_test_program(perlin_mod_host_tests SOURCES tests/mod_rev4_host_test.cpp)

add_test(NAME mod_catalog_resolve_selftest COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/mod_catalog_resolve_selftest.py)
