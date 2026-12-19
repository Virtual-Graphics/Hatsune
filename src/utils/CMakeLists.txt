if(HATSUNE_BUILD_TASK_GRAPH)
    add_library(hatsune_task_graph STATIC impl_mem.cpp impl_task_graph.cpp)
    add_library(hatsune::task_graph ALIAS hatsune_task_graph)
    target_link_libraries(hatsune_task_graph PUBLIC hatsune::core PRIVATE "$<BUILD_LOCAL_INTERFACE:hatsune_backend>")
endif()

if(HATSUNE_BUILD_SHADER_MANAGER)
    add_library(hatsune_shader_manager STATIC impl_pipeline_manager.cpp)
    add_library(hatsune::shader_manager ALIAS hatsune_shader_manager)
    target_link_libraries(hatsune_shader_manager PUBLIC hatsune::core PRIVATE "$<BUILD_LOCAL_INTERFACE:hatsune_backend>" slang::slang)
    # Resolve this in the consuming project, never inside the static archive.
    target_compile_definitions(hatsune_shader_manager INTERFACE
        HATSUNE_SHADER_INCLUDE_DIR="$<TARGET_PROPERTY:hatsune::core,INTERFACE_INCLUDE_DIRECTORIES>")
endif()
