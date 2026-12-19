# Share the actual scene and render graph with the headless pixel regression.
# Neither this private example library nor the regression needs a window system.
add_library(hatsune_orrery STATIC renderer.cpp scene.cpp)
target_include_directories(hatsune_orrery PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(hatsune_orrery PUBLIC hatsune::task_graph hatsune::shader_manager)
target_compile_definitions(hatsune_orrery PRIVATE HATSUNE_SAMPLE_PATH="${CMAKE_CURRENT_SOURCE_DIR}")
hatsune_compile_shader(hatsune_orrery NAME orrery SOURCE scene.slang ENTRY vertex)
hatsune_compile_shader(hatsune_orrery NAME tonemap SOURCE tonemap.slang ENTRY tonemap)
hatsune_compile_shader(hatsune_orrery NAME composite SOURCE composite.slang ENTRY composite)

set(target hatsune_realtime_renderer)
add_executable(${target} main.cpp)
target_link_libraries(${target} PRIVATE hatsune_orrery hatsune_examples::ppm)
if(has_window)
    target_sources(${target} PRIVATE window.cpp)
    target_link_libraries(${target} PRIVATE hatsune_examples::glfw)
    target_compile_definitions(${target} PRIVATE HATSUNE_SAMPLE_WINDOW)
else()
    message(STATUS "Hatsune realtime_renderer: headless only (no supported GLFW 3.4+ native backend)")
endif()

if(HATSUNE_BUILD_TESTS)
    add_subdirectory(tests)
endif()
