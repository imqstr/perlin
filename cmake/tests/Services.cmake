set(PERLIN_SERVICES_TEST_SOURCES)
if(TARGET datachannel-static AND UNIX)
    list(APPEND PERLIN_SERVICES_TEST_SOURCES tests/peer_handshake_selftest.cpp)
endif()
perlin_test_program(perlin_services_tests SOURCES
    tests/auth_selftest.cpp
    tests/token_store_selftest.cpp
    tests/client_control_selftest.cpp
    tests/account_service_test.cpp
    tests/server_status_probe_selftest.cpp
    tests/join_http_selftest.cpp
    tests/auth/AccountFixture.cpp
    tests/auth/AccountLifecycle.cpp
    tests/discord_service_difftest.cpp
    ${PERLIN_SERVICES_TEST_SOURCES})

# These replace the network with their own answers.
perlin_test_program(perlin_samples_tests SOURCES tests/samples_refresh_selftest.cpp)

if(TARGET juice-static)
    get_target_property(juice_root juice-static SOURCE_DIR)
    add_executable(ice_binding_selftest tests/ice_binding_selftest.c)
    target_include_directories(ice_binding_selftest PRIVATE "${juice_root}/src" "${juice_root}/include/juice")
    target_link_libraries(ice_binding_selftest PRIVATE juice-static)
    add_test(NAME ice_binding_selftest COMMAND ice_binding_selftest)
endif()

add_test(NAME layering COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_layers.py ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME code_debt COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_code_debt.py ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME libcxx_portability COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_portability.py ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME resource_layout COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_resources.py "${PERLIN_EMBED_SOURCE}")
