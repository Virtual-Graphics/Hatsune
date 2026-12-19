# GLFW only manages the xdg-shell window in this test. Hatsune creates the VkSurfaceKHR.
find_package(glfw3 3.4 QUIET CONFIG)
hatsune_check_glfw_backend(WAYLAND PkgConfig::WAYLAND glfwGetWaylandDisplay)
if(HATSUNE_GLFW_WAYLAND)
    add_executable(hatsune_test_swapchain_wayland main.cpp)
    target_link_libraries(hatsune_test_swapchain_wayland PRIVATE hatsune::core glfw PkgConfig::WAYLAND)
    add_test(NAME swapchain_wayland COMMAND hatsune_test_swapchain_wayland)
    hatsune_wsi_test(swapchain_wayland)
endif()
