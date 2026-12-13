cmake_minimum_required(VERSION 3.28)
project(perlin_ui_engine CXX)

# The JSON UI engine is dependency free apart from GLM and the standard library.
# Keeping it in its own static library means a test, a tool or another target can
# drive authored screens without linking the client.
if(NOT DEFINED PERLIN_GLM_DIR OR PERLIN_GLM_DIR STREQUAL "")
    find_package(glm CONFIG REQUIRED)
    set(PERLIN_GLM_DIR "${glm_INCLUDE_DIRS}")
elseif(NOT TARGET glm::glm)
    find_package(glm CONFIG REQUIRED)
endif()

file(GLOB_RECURSE PERLIN_UI_ENGINE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(perlin_ui_engine STATIC ${PERLIN_UI_ENGINE_SOURCES})
target_include_directories(perlin_ui_engine PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../../.."
    "${PERLIN_GLM_DIR}")
target_link_libraries(perlin_ui_engine PUBLIC glm::glm)
target_compile_features(perlin_ui_engine PUBLIC cxx_std_23)

# TrueType outlines are rasterized with stb_truetype, which the client already
# vendors. The implementation lives in the client (McFont.cpp); the engine only
# needs the declarations.
if(DEFINED stb_SOURCE_DIR AND NOT stb_SOURCE_DIR STREQUAL "")
    target_include_directories(perlin_ui_engine PRIVATE "${stb_SOURCE_DIR}")
elseif(DEFINED STB_INCLUDE_DIR AND NOT STB_INCLUDE_DIR STREQUAL "")
    target_include_directories(perlin_ui_engine PRIVATE "${STB_INCLUDE_DIR}")
else()
    find_path(PERLIN_STB_INCLUDE_DIR stb_truetype.h)
    if(PERLIN_STB_INCLUDE_DIR)
        target_include_directories(perlin_ui_engine PRIVATE "${PERLIN_STB_INCLUDE_DIR}")
    endif()
endif()
