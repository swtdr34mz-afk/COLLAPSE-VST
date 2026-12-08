# COLLAPSE's engine tests (no JUCE): cmake -S tests -B build-tests && cmake --build build-tests && build-tests/engine_tests
cmake_minimum_required(VERSION 3.22)
project(CollapseTests LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
# the FM-1 original (dsp/fm1, one C unit as on the device) renders the reference the plugin's engine must match
add_executable(fm1_render fm1_render.c ../dsp/fm1/engine.c ../dsp/fm1/patterns.c)
target_include_directories(fm1_render PRIVATE ../dsp/fm1 fm1shim)
if(NOT MSVC)
    target_link_libraries(fm1_render PRIVATE m)
endif()
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/ref0.raw ${CMAKE_BINARY_DIR}/ref7.raw
    COMMAND fm1_render ${CMAKE_BINARY_DIR} 0 COMMAND fm1_render ${CMAKE_BINARY_DIR} 7 DEPENDS fm1_render)
add_custom_target(fm1_refs DEPENDS ${CMAKE_BINARY_DIR}/ref0.raw ${CMAKE_BINARY_DIR}/ref7.raw)
add_executable(engine_tests engine_tests.cpp ../dsp/tables.cpp ../dsp/patterns.cpp)
target_include_directories(engine_tests PRIVATE ../dsp)
target_compile_definitions(engine_tests PRIVATE REF_DIR="${CMAKE_BINARY_DIR}")
add_dependencies(engine_tests fm1_refs)
add_executable(render_demo render_demo.cpp ../dsp/tables.cpp ../dsp/patterns.cpp)
target_include_directories(render_demo PRIVATE ../dsp)
