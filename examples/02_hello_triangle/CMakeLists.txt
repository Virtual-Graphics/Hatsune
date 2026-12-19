add_executable(hatsune_hello_triangle main.cpp)
target_link_libraries(hatsune_hello_triangle PRIVATE hatsune::core hatsune_examples::glfw)
hatsune_compile_shader(hatsune_hello_triangle NAME triangle_vs SOURCE triangle.slang ENTRY vertex)
hatsune_compile_shader(hatsune_hello_triangle NAME triangle_fs SOURCE triangle.slang ENTRY fragment)

if(HATSUNE_BUILD_TESTS)
    add_subdirectory(tests)
endif()
