add_executable(hatsune_bindless_scene main.cpp)
target_link_libraries(hatsune_bindless_scene PRIVATE hatsune::core)
hatsune_compile_shader(hatsune_bindless_scene NAME scene_vs SOURCE scene.slang ENTRY vertex)
hatsune_compile_shader(hatsune_bindless_scene NAME scene_fs SOURCE scene.slang ENTRY fragment)

if(HATSUNE_BUILD_TESTS)
    add_subdirectory(tests)
endif()
