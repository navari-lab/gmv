# A small engine that uses gmv from outside. tests/check_package.cmake builds it.
cmake_minimum_required(VERSION 3.15)
project(engine LANGUAGES CXX)

if(GMV_SOURCE)
    add_subdirectory("${GMV_SOURCE}" gmv)
else()
    find_package(gmv 1.0 CONFIG REQUIRED)
endif()

# The engine uses fast math and the game does not. Both get gmv through the engine.
add_library(engine STATIC engine.cc)
target_link_libraries(engine PUBLIC gmv::gmv)
set_target_properties(engine PROPERTIES GMV_FAST_MATH ON)
target_compile_options(engine PRIVATE $<IF:$<BOOL:${MSVC}>,/fp:fast,-ffast-math>)
add_executable(game game.cc)
target_link_libraries(game PRIVATE engine)
if(GMV_EXPECTED_BACKEND)
    target_compile_definitions(game PRIVATE "GMV_EXPECTED_BACKEND=\"${GMV_EXPECTED_BACKEND}\"")
endif()
add_custom_command(TARGET game POST_BUILD COMMAND game)

# An exported library may have gmv in its interface.
install(TARGETS engine EXPORT engine DESTINATION lib)
install(EXPORT engine DESTINATION lib/cmake/engine)
