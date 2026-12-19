add_executable(hatsune_hello_slang main.cpp)
target_link_libraries(hatsune_hello_slang PRIVATE hatsune::core)
hatsune_compile_shader(hatsune_hello_slang NAME mandelbrot SOURCE mandelbrot.slang ENTRY paint)

if(HATSUNE_BUILD_TESTS)
    add_subdirectory(tests)
endif()
