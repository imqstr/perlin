# The headers of the session, the player and the mods take longer to compile than most of the files that
# include them. Clang reads only the parts it needs from a precompiled header. GCC loads all of it into every
# compiler process, which is slower than no header at all.
option(PERLIN_PRECOMPILED_HEADER "Precompile the largest client headers (Clang only)" OFF)
if(NOT PERLIN_PRECOMPILED_HEADER)
    return()
endif()
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR MSVC)
    message(WARNING "PERLIN_PRECOMPILED_HEADER needs Clang; building without it")
    return()
endif()

foreach(target IN ITEMS Perlin perlin_client_tests)
    if(TARGET ${target})
        target_precompile_headers(${target} PRIVATE
            "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/cmake/PrecompiledHeader.hpp>")
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-fpch-instantiate-templates>")
    endif()
endforeach()

# A precompiled header only fits files with the same options, so files with options of their own (strict
# math above all) are compiled without it.
get_target_property(perlin_all_sources Perlin SOURCES)
foreach(source IN LISTS perlin_all_sources)
    if(source MATCHES "^\\$<")
        continue()
    endif()
    get_source_file_property(options "${source}" COMPILE_OPTIONS)
    get_source_file_property(definitions "${source}" COMPILE_DEFINITIONS)
    # Every source has an option for Debug builds only. It is the same for all of them.
    string(REGEX REPLACE "\\$<\\$<CONFIG:Debug>:[^>]*>" "" options "${options}")
    string(REPLACE "NOTFOUND" "" options "${options}")
    if(options OR definitions)
        set_source_files_properties("${source}" PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    endif()
endforeach()
