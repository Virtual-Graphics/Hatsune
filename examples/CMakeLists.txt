if(TARGET hatsune::shader_manager OR HATSUNE_BUILD_OFFLINE)
    add_subdirectory(ray_tracing)
endif()
