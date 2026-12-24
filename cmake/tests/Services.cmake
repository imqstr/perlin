set(PERLIN_SERVICES_TEST_SOURCES)
if(TARGET datachannel-static AND UNIX)
    list(APPEND PERLIN_SERVICES_TEST_SOURCES
        tests/services/join_wire_selftest.cpp
        tests/services/peer_handshake_selftest.cpp
        tests/services/peer_wire_selftest.cpp)
endif()
perlin_test_program(perlin_services_tests SOURCES
    tests/services/auth_selftest.cpp
    tests/services/token_store_selftest.cpp
    tests/services/client_control_selftest.cpp
    tests/services/account_service_test.cpp
    tests/services/server_status_probe_selftest.cpp
    tests/services/join_http_selftest.cpp
    tests/services/AccountFixture.cpp
    tests/services/AccountLifecycle.cpp
    tests/services/discord_service_difftest.cpp
    tests/services/report_content_test.cpp
    tests/services/report_sender_test.cpp
    tests/services/report_history_test.cpp
    tests/services/crash_report_test.cpp
    tests/services/crash_handler_test.cpp
    ${PERLIN_SERVICES_TEST_SOURCES})

# These replace the network with their own answers.
perlin_test_program(perlin_samples_tests SOURCES tests/services/samples_refresh_selftest.cpp)

# Reads the packets under the encryption, which needs the headers behind the public ones.
if(TARGET datachannel-static)
    perlin_test_program(perlin_sctp_tests SOURCES tests/services/sctp_wire_selftest.cpp
        LIBRARIES datachannel-static)
    target_include_directories(perlin_sctp_tests PRIVATE
        $<TARGET_PROPERTY:datachannel-static,INCLUDE_DIRECTORIES>)
    target_compile_definitions(perlin_sctp_tests PRIVATE
        $<TARGET_PROPERTY:datachannel-static,COMPILE_DEFINITIONS>)
endif()

if(TARGET juice-static)
    get_target_property(juice_root juice-static SOURCE_DIR)
    add_executable(ice_binding_selftest tests/services/ice_binding_selftest.c)
    target_include_directories(ice_binding_selftest PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/ice"
        "${juice_root}/include/juice")
    target_link_libraries(ice_binding_selftest PRIVATE juice-static)
    add_test(NAME ice_binding_selftest COMMAND ice_binding_selftest)
endif()

add_test(NAME layering COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_layers.py ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME code_debt COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_code_debt.py ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME libcxx_portability COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_portability.py ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME resource_layout COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_resources.py "${PERLIN_EMBED_SOURCE}")
