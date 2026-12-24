# Tests that a script starts with a server or files it made. The script passes its arguments on, and
# GTEST_FILTER picks the tests.
perlin_test_executable(perlin_scripted_tests SOURCES
    tests/scripted/clientassets_selftest.cpp
    tests/scripted/liquid_mesh_selftest.cpp
    tests/scripted/programmer_art_selftest.cpp
    tests/scripted/java189_connection_selftest.cpp
    tests/scripted/java1122_connection_selftest.cpp
    tests/scripted/java1201_connection_selftest.cpp)
function(perlin_scripted_test name suite script)
    add_test(NAME ${name} COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/scripted/${script}"
        "$<TARGET_FILE:perlin_scripted_tests>" ${ARGN})
    set_tests_properties(${name} PROPERTIES TIMEOUT 60 ENVIRONMENT "GTEST_FILTER=${suite}.*")
endfunction()
perlin_scripted_test(java189_connection Java189Connection java189_connection_fixture.py)
perlin_scripted_test(java1122_connection Java1122Connection java1122_connection_fixture.py)
perlin_scripted_test(java1201_connection Java1201Connection java1201_connection_fixture.py)
perlin_scripted_test(programmer_art ProgrammerArt programmer_art_fixture.py)
perlin_scripted_test(weather_assets ClientAssets weather_assets_fixture.py)
perlin_scripted_test(liquid_mesh LiquidMesh ../world/block_library_golden.py --liquids)
