add_executable(hatsune_test_shader_codegen main.cpp)
target_link_libraries(hatsune_test_shader_codegen PRIVATE hatsune::core)
hatsune_compile_shader(hatsune_test_shader_codegen NAME layout_test SOURCE layout.slang ENTRY fill DEFINES GROUP_SIZE=8)
hatsune_generate_shader_types(hatsune_test_shader_codegen SOURCE buffers.slang TYPES BufferList Basis)
add_test(NAME shader_codegen_layout COMMAND hatsune_test_shader_codegen)

find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
add_test(NAME shader_codegen_diagnostics COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics.py" "${PROJECT_SOURCE_DIR}/tools"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/hatsune_test_shader_codegen/hatsune_shaders/buffers")
