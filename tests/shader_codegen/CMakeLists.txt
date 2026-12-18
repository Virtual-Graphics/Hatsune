add_executable(hatsune_test_shader_codegen main.cpp)
target_link_libraries(hatsune_test_shader_codegen PRIVATE hatsune::core)
hatsune_compile_shader(hatsune_test_shader_codegen NAME layout_test SOURCE layout.slang ENTRY fill DEFINES GROUP_SIZE=8)
add_test(NAME shader_codegen_layout COMMAND hatsune_test_shader_codegen)

find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
add_test(NAME shader_codegen_diagnostics COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics.py" "${PROJECT_SOURCE_DIR}/tools")
