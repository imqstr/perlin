cmake_minimum_required(VERSION 3.20)
project(perlin_render CXX)

add_library(perlin_render_chunk STATIC
    chunk/FaceMask.cpp
    chunk/GreedyMesher.cpp
    chunk/Residency.cpp)
target_include_directories(perlin_render_chunk PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(perlin_render_chunk PUBLIC cxx_std_20)
