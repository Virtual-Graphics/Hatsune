add_executable(hatsune_test_ray_tracing_reload main.cpp)
target_link_libraries(hatsune_test_ray_tracing_reload PRIVATE hatsune::shader_manager)
target_compile_definitions(hatsune_test_ray_tracing_reload PRIVATE
    HATSUNE_SAMPLE_PATH="${CMAKE_CURRENT_SOURCE_DIR}"
    HATSUNE_RELOAD_PATH="${CMAKE_CURRENT_BINARY_DIR}/changed.slang")
hatsune_compile_shader(hatsune_test_ray_tracing_reload NAME reload_marker SOURCE marker.slang ENTRY raygen)
add_test(NAME ray_tracing_reload COMMAND hatsune_test_ray_tracing_reload)
hatsune_gpu_tests(ray_tracing_reload)
set_property(TEST ray_tracing_reload APPEND PROPERTY LABELS rt)
