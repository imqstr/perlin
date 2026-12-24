perlin_test_program(perlin_replay_tests SOURCES
    tests/replay/replay_selftest.cpp
    tests/replay/replay_library_test.cpp
    tests/replay/replay_http_codec_test.cpp
    tests/replay/replay_editor_workspace_selftest.cpp
    tests/replay/replay_input_selftest.cpp
    tests/replay/replay_tick_clock_selftest.cpp
    tests/replay/replay_owned_jobs_selftest.cpp
    tests/replay/replay_media_selftest.cpp
    tests/replay/timeline_selftest.cpp
    tests/replay/timeline_editor_selftest.cpp
    tests/replay/editor_layout_selftest.cpp
    tests/replay/export_form_selftest.cpp
    tests/replay/render_plan_selftest.cpp
    tests/replay/local_actor_codec_test.cpp
    tests/replay/ffmpeg_selftest.cpp)
if(PERLIN_LIBAV_FOUND AND NOT CMAKE_CROSSCOMPILING AND NOT PERLIN_UWP)
    target_compile_definitions(perlin_replay_tests PRIVATE PERLIN_TEST_EMBEDDED_FFMPEG)
endif()

add_test(NAME ffmpeg_build_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/replay/ffmpeg_build_selftest.py")
