function(hatsune_gpu_tests)
    # A validation failure may be printed without changing the executable's exit status.
    set_tests_properties(${ARGV} PROPERTIES LABELS gpu SKIP_RETURN_CODE 77 TIMEOUT 60
        FAIL_REGULAR_EXPRESSION "Validation Error;SYNC-HAZARD;VUID-")
endfunction()

add_subdirectory(sbt_layout)
if(TARGET hatsune::task_graph)
    add_subdirectory(task_graph_submission)
endif()
if(TARGET hatsune::shader_manager)
    add_subdirectory(slang_diagnostics)
    add_subdirectory(shader_objects)
    add_subdirectory(ray_tracing)
    if(TARGET hatsune::task_graph)
        add_subdirectory(slang_task_graph)
    endif()
endif()
