find_package(Vulkan 1.4 REQUIRED)
include(CheckCXXSourceCompiles)
block()
    set(CMAKE_REQUIRED_INCLUDES "${Vulkan_INCLUDE_DIRS}")
    check_cxx_source_compiles("
        #include <vulkan/vulkan.h>
        int main() {
            VkShaderEXT shader{};
            VkShaderDescriptorSetAndBindingMappingInfoEXT mapping{};
            VkPushDataInfoEXT push{};
            return 0;
        }" HATSUNE_HAS_MODERN_VULKAN_HEADERS)
    if(NOT HATSUNE_HAS_MODERN_VULKAN_HEADERS)
        message(FATAL_ERROR "Hatsune requires Vulkan 1.4 headers with VK_EXT_descriptor_heap and VK_EXT_shader_object (tested with SDK 1.4.357.1).")
    endif()
endblock()
if(NOT TARGET GPUOpen::VulkanMemoryAllocator)
    find_path(HATSUNE_VMA_INCLUDE_DIR vk_mem_alloc.h HINTS ${Vulkan_INCLUDE_DIRS} PATH_SUFFIXES vma REQUIRED)
    add_library(GPUOpen::VulkanMemoryAllocator INTERFACE IMPORTED)
    target_include_directories(GPUOpen::VulkanMemoryAllocator INTERFACE "${HATSUNE_VMA_INCLUDE_DIR}")
endif()
if(HATSUNE_BUILD_SHADER_MANAGER AND NOT TARGET slang::slang)
    find_package(slang CONFIG REQUIRED HINTS "$ENV{VULKAN_SDK}")
endif()
