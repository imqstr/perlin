cmake_minimum_required(VERSION 3.28)
project(perlin_java_shader_preflight LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(PERLIN_PREFLIGHT_TRANSFORM_ONLY "Build only dependency-free translator and cache tests" OFF)
get_filename_component(PERLIN_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(JSHADER "${PERLIN_ROOT}/src/client/systems/javashaders")
file(GLOB TRANSFORM_SOURCES CONFIGURE_DEPENDS "${JSHADER}/Transform*.cpp")
list(APPEND TRANSFORM_SOURCES "${JSHADER}/Cond.cpp" "${JSHADER}/GlslTokens.cpp" "${JSHADER}/SamplerRename.cpp")
include(CTest)
add_library(preflight_transform STATIC ${TRANSFORM_SOURCES})
target_include_directories(preflight_transform PUBLIC "${PERLIN_ROOT}/src")
include("${PERLIN_ROOT}/cmake/GoogleTest.cmake")
include(GoogleTest)
set(SHADER_TESTS "${PERLIN_ROOT}/tests/gpu/java_tessellation_selftest.cpp" "${PERLIN_ROOT}/tests/gpu/java_geometry_selftest.cpp")
add_executable(preflight_tests ${SHADER_TESTS}
    "${PERLIN_ROOT}/tests/renderer/java_program_cache_selftest.cpp"
    "${PERLIN_ROOT}/tests/java/java_sampler_params_selftest.cpp"
    "${PERLIN_ROOT}/tests/renderer/sampler_rename_selftest.cpp"
    "${PERLIN_ROOT}/src/client/systems/renderer/gpu/pack/JavaProgramCache.cpp")
target_link_libraries(preflight_tests PRIVATE preflight_transform GTest::gmock_main)
gtest_discover_tests(preflight_tests)
if(PERLIN_PREFLIGHT_TRANSFORM_ONLY)
    return()
endif()

# Use exactly the versions pinned by Perlin's game build. Existing local source
# trees can be passed as FETCHCONTENT_SOURCE_DIR_GLSLANG, SPIRV_CROSS and MINIZ.
include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glslang GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
    GIT_TAG e2bb10631198bc9d73daf752d9170608d5e2c8bd SOURCE_SUBDIR _preflight_download_only)
FetchContent_Declare(spirv_cross GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Cross.git
    GIT_TAG 300681bbcb8365a8d1eacdacdbdd0249bbf1d6b1 SOURCE_SUBDIR _preflight_download_only)
FetchContent_Declare(miniz GIT_REPOSITORY https://github.com/richgel999/miniz.git GIT_TAG 3.0.2)
FetchContent_MakeAvailable(glslang spirv_cross miniz)
set(SPIRV-Cross_SOURCE_DIR "${spirv_cross_SOURCE_DIR}")
set(PERLIN_BUILD_TESTS ON)
set(PERLIN_SPIRV_OPT OFF)
include("${PERLIN_ROOT}/cmake/PerlinJavaShaders.cmake")
find_package(Threads REQUIRED)
set(NATIVE_SOURCES Biomes BlockStates CustomUniforms GlslangBridge Include PackSource PackSourceZip
    PipelineConfig ProgramSet Properties RhiBackend ShaderScreens ShaderUsage UniformTable WebGpuTranslator)
list(TRANSFORM NATIVE_SOURCES PREPEND "${JSHADER}/")
list(TRANSFORM NATIVE_SOURCES APPEND ".cpp")
add_library(preflight_native STATIC ${NATIVE_SOURCES})
target_link_libraries(preflight_native PUBLIC preflight_transform perlin_glslang perlin_spirv_cross miniz Threads::Threads)
if(WIN32)
    target_link_libraries(preflight_native PUBLIC d3dcompiler)
endif()
add_executable(jshader_check "${PERLIN_ROOT}/tools/jshader_check.cpp")
target_link_libraries(jshader_check PRIVATE preflight_native)
# Use the real compiler and preprocessor in the same synthetic regression test.
add_executable(preflight_native_tests ${SHADER_TESTS})
target_compile_definitions(preflight_native_tests PRIVATE PERLIN_TESS_TEST_NATIVE=1)
target_link_libraries(preflight_native_tests PRIVATE preflight_native GTest::gmock_main)
gtest_discover_tests(preflight_native_tests TEST_PREFIX "native/")
