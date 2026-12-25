# Android sets the commit and the number of the build in a file (platforms/android/app/build.gradle).
if(PERLIN_BUILD_NUMBERS)
    include("${PERLIN_BUILD_NUMBERS}")
endif()
# CI supplies a monotonic build identifier separately from the public version.
if(NOT PERLIN_BUNDLE_VERSION)
    set(PERLIN_BUNDLE_VERSION "${PROJECT_VERSION}")
endif()
# Only the files named below depend on the revision.
set(PERLIN_BUILD_CHANNEL "" CACHE STRING "Window title ref override")
set(PERLIN_TITLE_COMMIT "" CACHE STRING "Window title commit override")
set(_perlin_channel "${PERLIN_BUILD_CHANNEL}")
set(_perlin_commit "${PERLIN_TITLE_COMMIT}")
if(_perlin_commit STREQUAL "" AND DEFINED PERLIN_BUILD_COMMIT)
    set(_perlin_commit "${PERLIN_BUILD_COMMIT}")
endif()
if(_perlin_channel STREQUAL "")
    set(_perlin_channel "$ENV{GITHUB_REF_NAME}")
endif()
if(_perlin_commit STREQUAL "")
    set(_perlin_commit "$ENV{GITHUB_SHA}")
endif()
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    if(_perlin_commit STREQUAL "")
        execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" OUTPUT_VARIABLE _perlin_commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    endif()
    if(_perlin_channel STREQUAL "")
        execute_process(COMMAND "${GIT_EXECUTABLE}" describe --exact-match --tags HEAD WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" OUTPUT_VARIABLE _perlin_channel OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(_perlin_channel STREQUAL "")
            execute_process(COMMAND "${GIT_EXECUTABLE}" symbolic-ref --short HEAD WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" OUTPUT_VARIABLE _perlin_channel OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        endif()
    endif()
endif()
if(_perlin_channel STREQUAL "")
    set(_perlin_channel "dev")
endif()
string(REGEX REPLACE "[^a-zA-Z0-9._+/-]" "_" _perlin_channel "${_perlin_channel}")
string(SUBSTRING "${_perlin_channel}" 0 64 _perlin_channel)
if(_perlin_commit MATCHES "^[0-9a-fA-F]+$")
    string(SUBSTRING "${_perlin_commit}" 0 12 _perlin_report_commit)
    string(SUBSTRING "${_perlin_commit}" 0 6 _perlin_commit)
else()
    set(_perlin_report_commit "")
    set(_perlin_commit "")
endif()
set_property(SOURCE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/client/platform/sdl/SdlAppPlatform.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/client/screen/screens/title/TitleController.cpp"
    APPEND PROPERTY COMPILE_DEFINITIONS
    "PERLIN_BUILD_CHANNEL=\"${_perlin_channel}\"" "PERLIN_TITLE_COMMIT=\"${_perlin_commit}\"")

set(PERLIN_BUG_REPORT_URL "https://perlin-reports.pages.dev/report" CACHE STRING "Address that takes the reports of players (tools/bug-report)")
set(PERLIN_REPORT_ANSWERS_URL "https://perlin-reports.pages.dev/answers.json"
    CACHE STRING "File with the answers to the reports of players (tools/bug-report/answer.mjs)")
set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src/client/services/reports/Reports.cpp" APPEND PROPERTY COMPILE_DEFINITIONS
    "PERLIN_BUG_REPORT_URL=\"${PERLIN_BUG_REPORT_URL}\"" "PERLIN_REPORT_ANSWERS_URL=\"${PERLIN_REPORT_ANSWERS_URL}\"" "PERLIN_REPORT_COMMIT=\"${_perlin_report_commit}\"")

# Optional upstream snapshot hint. No network access is required for local builds.
# The running client still verifies HEAD asynchronously; this is just an instant
# comparison on startup and never a reason to invalidate an offline cache.
set(PERLIN_SAMPLES_REVISION "" CACHE STRING "Bedrock Samples commit known at build time")
set(_perlin_samples_revision "${PERLIN_SAMPLES_REVISION}")
if(_perlin_samples_revision STREQUAL "" AND GIT_FOUND AND "$ENV{GITHUB_ACTIONS}" STREQUAL "true")
    execute_process(COMMAND "${GIT_EXECUTABLE}" ls-remote https://github.com/Mojang/bedrock-samples.git refs/heads/main
        TIMEOUT 5 RESULT_VARIABLE _samples_result OUTPUT_VARIABLE _samples_ref ERROR_QUIET)
    if(_samples_result STREQUAL "0")
        string(REGEX MATCH "^[0-9a-f]+" _perlin_samples_revision "${_samples_ref}")
    endif()
endif()
string(LENGTH "${_perlin_samples_revision}" _samples_revision_length)
if(NOT _samples_revision_length EQUAL 40 OR NOT _perlin_samples_revision MATCHES "^[0-9a-f]+$")
    set(_perlin_samples_revision "")
endif()
set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src/client/systems/resources/BedrockSamples.cpp" APPEND PROPERTY COMPILE_DEFINITIONS
    "PERLIN_SAMPLES_REVISION=\"${_perlin_samples_revision}\"")
