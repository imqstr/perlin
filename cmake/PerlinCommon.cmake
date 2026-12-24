include_guard(GLOBAL)

# Code that both the client and the Perlite server run. Each source is compiled once,
# here, and may use nothing outside src/util, src/network and src/world.
get_filename_component(PERLIN_COMMON_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(PERLIN_COMMON_SOURCES
    src/network/nethernet/LanWire.cpp
    src/network/nethernet/Signal.cpp
    src/network/bedrock/BatchCodec.cpp
    src/network/bedrock/Es384.cpp
    src/network/bedrock/PacketCipher.cpp
    src/network/bedrock/RawDeflate.cpp
    src/util/Json.cpp
    src/util/LevelDat.cpp
    src/util/ModSocket.cpp
    src/util/Nbt.cpp
    src/util/WebSocket.cpp
    src/world/level/block/Blocks.cpp
    src/world/level/block/Harvest.cpp
    src/world/level/block/PlacementState.cpp
    src/world/level/chunk/ChunkCodec.cpp
    src/world/level/chunk/ChunkSection.cpp)
if(EMSCRIPTEN)
    list(APPEND PERLIN_COMMON_SOURCES src/network/http/Web.cpp)
else()
    list(APPEND PERLIN_COMMON_SOURCES src/network/http/CaBundle.cpp src/network/http/Http.cpp)
endif()
list(TRANSFORM PERLIN_COMMON_SOURCES PREPEND "${PERLIN_COMMON_ROOT}/")

add_library(perlin_common STATIC ${PERLIN_COMMON_SOURCES})
target_include_directories(perlin_common PUBLIC "${PERLIN_COMMON_ROOT}/src")
target_compile_features(perlin_common PUBLIC cxx_std_23)
set_target_properties(perlin_common PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(perlin_common PUBLIC glaze::glaze miniz OpenSSL::SSL OpenSSL::Crypto Threads::Threads)
target_link_libraries(perlin_common PRIVATE perlin_deflate)
if(NOT EMSCRIPTEN)
    target_include_directories(perlin_common PUBLIC "${httplib_SOURCE_DIR}")
    # Bedrock's HTTP stack never sends "Expect: 100-continue". Some signaling
    # servers answer such a request early and close it, which cpp-httplib then
    # reports as a read failure instead of the server's response.
    target_compile_definitions(perlin_common PUBLIC CPPHTTPLIB_OPENSSL_SUPPORT CPPHTTPLIB_EXPECT_100_THRESHOLD=0)
endif()
if(WIN32)
    target_compile_definitions(perlin_common PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS _WIN32_WINNT=0x0A00)
    target_link_libraries(perlin_common PUBLIC ws2_32 crypt32 winhttp)
elseif(APPLE)
    target_link_libraries(perlin_common PUBLIC "-framework Security" "-framework CoreFoundation")
    if(NOT PERLIN_IOS)
        target_compile_definitions(perlin_common PUBLIC CPPHTTPLIB_USE_CERTS_FROM_MACOSX_KEYCHAIN)
    endif()
endif()
