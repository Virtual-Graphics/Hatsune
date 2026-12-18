# GLFW only manages the xdg-shell window in this test. Hatsune creates the VkSurfaceKHR.
find_package(glfw3 3.4 QUIET CONFIG)
if(TARGET glfw)
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_LIBRARIES glfw PkgConfig::WAYLAND)
    check_cxx_source_compiles("
        #define GLFW_INCLUDE_NONE
        #define GLFW_EXPOSE_NATIVE_WAYLAND
        #include <GLFW/glfw3.h>
        #include <GLFW/glfw3native.h>
        int main() { return glfwGetWaylandDisplay() == nullptr; }
    " HATSUNE_GLFW_WAYLAND)
    if(HATSUNE_GLFW_WAYLAND)
        add_executable(hatsune_test_swapchain_wayland main.cpp)
        target_link_libraries(hatsune_test_swapchain_wayland PRIVATE hatsune::core glfw PkgConfig::WAYLAND)
        add_test(NAME swapchain_wayland COMMAND hatsune_test_swapchain_wayland)
        hatsune_gpu_tests(swapchain_wayland)
        set_property(TEST swapchain_wayland APPEND PROPERTY LABELS wsi)
    endif()
endif()
