include_guard(GLOBAL)
include(cmake/GoogleTest.cmake)
include(GoogleTest)

# What every test program links. The caller sets PERLIN_TEST_LIBRARY to the library under test.
add_library(perlin_test_main OBJECT tests/support/Main.cpp)
target_include_directories(perlin_test_main PRIVATE src)
target_compile_features(perlin_test_main PRIVATE cxx_std_23)
target_compile_definitions(perlin_test_main PRIVATE PERLIN_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(perlin_test_main PRIVATE GTest::gmock)

# A program with the tests of one area. Its tests are not registered with ctest.
function(perlin_test_executable name)
    cmake_parse_arguments(arg "STRICT_MATH" "" "SOURCES;LIBRARIES" ${ARGN})
    add_executable(${name} ${arg_SOURCES} $<TARGET_OBJECTS:perlin_test_main>)
    target_compile_features(${name} PRIVATE cxx_std_23)
    target_link_libraries(${name} PRIVATE ${arg_LIBRARIES} ${PERLIN_TEST_LIBRARY} GTest::gmock Threads::Threads)
    if(arg_STRICT_MATH)
        if(MSVC)
            target_compile_options(${name} PRIVATE /fp:strict)
        else()
            target_compile_options(${name} PRIVATE -fno-fast-math -ffp-contract=off)
        endif()
    endif()
endfunction()

# Lists the tests of a program in ctest, each under its own name. FILTER, PREFIX and ENVIRONMENT run a part
# of the program again in another environment.
function(perlin_discover_tests name)
    cmake_parse_arguments(arg "" "FILTER;PREFIX;ENVIRONMENT;TIMEOUT" "" ${ARGN})
    if(NOT arg_TIMEOUT)
        set(arg_TIMEOUT 120)
    endif()
    set(properties TIMEOUT ${arg_TIMEOUT} LABELS ${name})
    if(arg_ENVIRONMENT)
        list(APPEND properties ENVIRONMENT "${arg_ENVIRONMENT}")
    endif()
    gtest_discover_tests(${name} TEST_FILTER "${arg_FILTER}" TEST_PREFIX "${arg_PREFIX}"
        TEST_LIST "${name}${arg_PREFIX}_TESTS" DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60
        PROPERTIES ${properties})
endfunction()

function(perlin_test_program name)
    cmake_parse_arguments(arg "" "TIMEOUT" "" ${ARGN})
    perlin_test_executable(${name} ${arg_UNPARSED_ARGUMENTS})
    perlin_discover_tests(${name} TIMEOUT "${arg_TIMEOUT}")
endfunction()
