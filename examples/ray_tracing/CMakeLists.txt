add_executable(hatsune_ray_tracing main.cpp)
target_link_libraries(hatsune_ray_tracing PRIVATE hatsune::shader_manager)
target_compile_definitions(hatsune_ray_tracing PRIVATE HATSUNE_SAMPLE_PATH="${CMAKE_CURRENT_SOURCE_DIR}")
