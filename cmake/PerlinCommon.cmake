include_guard(GLOBAL)

# Code that both the client and the Perlite server run. Each source is compiled once,
# here, and may use nothing outside src/util, src/network and src/world.
get_filename_component(PERLIN_COMMON_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(PERLIN_COMMON_SOURCES
    src/util/ModSocket.cpp
    src/util/WebSocket.cpp)
list(TRANSFORM PERLIN_COMMON_SOURCES PREPEND "${PERLIN_COMMON_ROOT}/")

add_library(perlin_common STATIC ${PERLIN_COMMON_SOURCES})
target_include_directories(perlin_common PUBLIC "${PERLIN_COMMON_ROOT}/src")
target_compile_features(perlin_common PUBLIC cxx_std_23)
set_target_properties(perlin_common PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(perlin_common PUBLIC OpenSSL::SSL OpenSSL::Crypto)
if(WIN32)
    target_compile_definitions(perlin_common PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(perlin_common PUBLIC ws2_32 crypt32)
endif()
