perlin_test_program(perlin_replay_tests SOURCES
    tests/replay_selftest.cpp
    tests/replay_library_test.cpp
    tests/replay_http_codec_test.cpp
    tests/replay_editor_workspace_selftest.cpp
    tests/replay_input_selftest.cpp
    tests/replay_tick_clock_selftest.cpp
    tests/replay_owned_jobs_selftest.cpp
    tests/replay_media_selftest.cpp
    tests/timeline_selftest.cpp
    tests/timeline_editor_selftest.cpp
    tests/editor_layout_selftest.cpp
    tests/export_form_selftest.cpp
    tests/render_plan_selftest.cpp
    tests/local_actor_codec_test.cpp
    tests/ffmpeg_selftest.cpp)
if(PERLIN_LIBAV_FOUND AND NOT CMAKE_CROSSCOMPILING AND NOT PERLIN_UWP)
    target_compile_definitions(perlin_replay_tests PRIVATE PERLIN_TEST_EMBEDDED_FFMPEG)
endif()

add_test(NAME ffmpeg_build_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/ffmpeg_build_selftest.py")
