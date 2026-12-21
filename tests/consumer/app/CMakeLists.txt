add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE hatsune::core)
hatsune_compile_shader(consumer NAME probe SOURCE probe.slang ENTRY run
    DEFINES OFFSET=7 INCLUDE_DIRECTORIES include)
hatsune_generate_shader_types(consumer NAME shared_records SOURCE types.slang TYPES ConsumerRecord
    DEFINES OFFSET=7 INCLUDE_DIRECTORIES include)
if(TARGET hatsune::task_graph)
    target_link_libraries(consumer PRIVATE hatsune::task_graph)
    target_compile_definitions(consumer PRIVATE WITH_GRAPH)
endif()
if(TARGET hatsune::shader_manager)
    target_link_libraries(consumer PRIVATE hatsune::shader_manager)
    target_compile_definitions(consumer PRIVATE WITH_MANAGER SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
endif()
add_test(NAME consumer COMMAND consumer)
set_tests_properties(consumer PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60
    FAIL_REGULAR_EXPRESSION "Validation Error;SYNC-HAZARD;VUID-")
