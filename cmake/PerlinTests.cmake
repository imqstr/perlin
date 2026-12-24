# The client without its main function. A test program takes what it uses out of it, so every source is
# compiled once, with the options of the game.
add_library(perlin_client STATIC
    "$<FILTER:$<TARGET_OBJECTS:Perlin>,EXCLUDE,/src/main[.]cpp[.]|[.]res$>"
    $<TARGET_OBJECTS:perlin_gpu>)
set_target_properties(perlin_client PROPERTIES LINKER_LANGUAGE CXX)
foreach(property IN ITEMS INCLUDE_DIRECTORIES COMPILE_DEFINITIONS LINK_LIBRARIES)
    get_target_property(perlin_${property} Perlin ${property})
endforeach()
target_include_directories(perlin_client INTERFACE ${perlin_INCLUDE_DIRECTORIES})
target_compile_definitions(perlin_client INTERFACE ${perlin_COMPILE_DEFINITIONS})
target_link_libraries(perlin_client INTERFACE ${perlin_LINK_LIBRARIES})

set(PERLIN_TEST_LIBRARY perlin_client)
include(cmake/TestProgram.cmake)

include(cmake/tests/Core.cmake)
include(cmake/tests/Movement.cmake)
include(cmake/tests/Java.cmake)
include(cmake/tests/Bedrock.cmake)
include(cmake/tests/World.cmake)
include(cmake/tests/Entity.cmake)
include(cmake/tests/Interface.cmake)
include(cmake/tests/Renderer.cmake)
include(cmake/tests/Gpu.cmake)
include(cmake/tests/Replay.cmake)
include(cmake/tests/Services.cmake)
include(cmake/tests/Mods.cmake)
include(cmake/tests/Scripted.cmake)
include(cmake/tests/Client.cmake)
