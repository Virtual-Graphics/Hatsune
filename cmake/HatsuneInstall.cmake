include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# Keep the same cmake/ and tools/ relationship as in the source tree.
set(package_dir "${CMAKE_INSTALL_DATADIR}/Hatsune")
set(config_dir "${package_dir}/cmake")
target_include_directories(hatsune_core PUBLIC "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
foreach(component IN ITEMS core task_graph shader_manager)
    if(TARGET hatsune_${component})
        set_target_properties(hatsune_${component} PROPERTIES EXPORT_NAME ${component})
        install(TARGETS hatsune_${component} EXPORT Hatsune_${component}
            ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
        install(EXPORT Hatsune_${component} NAMESPACE hatsune:: DESTINATION "${config_dir}")
    endif()
endforeach()

install(DIRECTORY include/hatsune DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}" PATTERN utils EXCLUDE)
if(HATSUNE_BUILD_TASK_GRAPH)
    install(FILES include/hatsune/utils/mem.hpp include/hatsune/utils/task_graph.hpp
        include/hatsune/utils/task_graph_types.hpp DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/hatsune/utils")
endif()
if(HATSUNE_BUILD_SHADER_MANAGER)
    install(FILES include/hatsune/utils/pipeline_manager.hpp DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/hatsune/utils")
endif()
install(FILES LICENSE UPSTREAM.md DESTINATION "${package_dir}")
install(FILES tools/slang_codegen.py DESTINATION "${package_dir}/tools")

configure_package_config_file(cmake/HatsuneConfig.cmake.in "${PROJECT_BINARY_DIR}/HatsuneConfig.cmake"
    INSTALL_DESTINATION "${config_dir}")
write_basic_package_version_file("${PROJECT_BINARY_DIR}/HatsuneConfigVersion.cmake" COMPATIBILITY ExactVersion)
install(FILES "${PROJECT_BINARY_DIR}/HatsuneConfig.cmake" "${PROJECT_BINARY_DIR}/HatsuneConfigVersion.cmake"
    cmake/HatsuneShaders.cmake DESTINATION "${config_dir}")
