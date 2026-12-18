#pragma once

#include "impl_core.hpp"
#include "impl_features.hpp"

struct ImplPhysicalDevice
{
    PhysicalDeviceExtensionsStruct extensions = {};
    PhysicalDeviceFeaturesStruct features = {};
    VkPhysicalDevice vk_handle = {};
};

struct hatsune::ImplInstance final : ImplHandle
{
    InstanceInfo info = {};
    VkInstance vk_instance = {};

    std::vector<ImplPhysicalDevice> device_internals = {};
    std::vector<DeviceProperties> device_properties = {};

    static void zero_ref_callback(ImplHandle const * handle);

    auto initialize_physical_devices() -> BackendResult;
};
