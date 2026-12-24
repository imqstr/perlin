perlin_test_program(perlin_mods_tests SOURCES
    tests/mods/mod_support_selftest.cpp
    tests/mods/mod_timing_selftest.cpp
    tests/mods/mod_target_selftest.cpp
    tests/mods/mod_selftest.cpp
    tests/mods/mod_scope_test.cpp
    tests/mods/native_code_selftest.cpp)
if(PERLIN_WASM3)
    target_compile_definitions(perlin_mods_tests PRIVATE PERLIN_TEST_WASM32_ONLY)
endif()

# This one replaces the plugin runtime with its own.
perlin_test_program(perlin_mod_host_tests SOURCES tests/mods/mod_rev4_host_test.cpp)

add_test(NAME mod_catalog_resolve_selftest COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/mods/mod_catalog_resolve_selftest.py)
