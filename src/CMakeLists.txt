# The backend and optional libraries include the same private Vulkan headers.
# Do not export VMA, the SDK or platform compile flags to user code.
add_library(hatsune_backend INTERFACE)
target_link_libraries(hatsune_backend INTERFACE Vulkan::Headers GPUOpen::VulkanMemoryAllocator)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(X11 QUIET)
    if(X11_FOUND)
        target_compile_definitions(hatsune_backend INTERFACE HATSUNE_BUILT_WITH_X11=1)
        target_link_libraries(hatsune_backend INTERFACE "$<COMPILE_ONLY:X11::X11>")
    endif()
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(WAYLAND QUIET IMPORTED_TARGET GLOBAL wayland-client)
        if(WAYLAND_FOUND)
            target_compile_definitions(hatsune_backend INTERFACE HATSUNE_BUILT_WITH_WAYLAND=1)
            target_link_libraries(hatsune_backend INTERFACE "$<COMPILE_ONLY:PkgConfig::WAYLAND>")
        endif()
    endif()
endif()

add_library(hatsune_core STATIC
    impl_command_recorder.cpp
    impl_core.cpp
    impl_dependencies.cpp
    impl_device.cpp
    impl_features.cpp
    impl_gpu_resources.cpp
    impl_instance.cpp
    impl_pipeline.cpp
    impl_queue.cpp
    impl_swapchain.cpp
    impl_sync.cpp
    impl_timeline_query.cpp
    impl_types.cpp
    impl_result.cpp
)
add_library(hatsune::core ALIAS hatsune_core)
target_compile_features(hatsune_core PUBLIC cxx_std_23)
target_include_directories(hatsune_core PUBLIC "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>")
# Surface creation uses Vulkan entry points, not native window library calls.
# VMA is compiled into core. Only the Vulkan loader is needed by an installed core.
target_link_libraries(hatsune_core PRIVATE Vulkan::Vulkan "$<BUILD_LOCAL_INTERFACE:hatsune_backend>")
add_subdirectory(utils)
