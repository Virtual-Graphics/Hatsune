#include "impl_core.hpp"

#include "impl_instance.hpp"
#include "impl_device.hpp"
#include "impl_features.hpp"

#include <hatsune/profiling.hpp>

#include <algorithm>
#include <vector>

static auto initialize_instance(ImplInstance & ret) -> BackendResult
{
    std::vector<char const *> explicit_extensions{};
    if ((ret.info.flags & InstanceFlagBits::DEBUG_UTILS) != InstanceFlagBits::NONE)
    {
        explicit_extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    std::vector<char const *> implicit_extensions{};
    implicit_extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    implicit_extensions.push_back("VK_KHR_win32_surface");
    implicit_extensions.push_back("VK_KHR_xlib_surface");
    implicit_extensions.push_back("VK_KHR_wayland_surface");
    implicit_extensions.push_back("VK_EXT_swapchain_colorspace");

    // Check existence of extensions:
    std::vector<VkExtensionProperties> instance_extensions = {};
    uint32_t instance_extension_count = {};
    BackendResult result;
    {
        HATSUNE_PROFILE_SCOPE("vkEnumerateInstanceExtensionProperties");
        result = static_cast<BackendResult>(vkEnumerateInstanceExtensionProperties(nullptr, &instance_extension_count, nullptr));
        if (result != BackendResult::SUCCESS)
            return result;
    }

    instance_extensions.resize(instance_extension_count);
    {
        HATSUNE_PROFILE_SCOPE("vkEnumerateInstanceExtensionProperties");
        result = static_cast<BackendResult>(vkEnumerateInstanceExtensionProperties(nullptr, &instance_extension_count, instance_extensions.data()));
        if (result != BackendResult::SUCCESS)
            return result;
    }

    std::vector<char const *> enabled_extensions{};
    enabled_extensions.reserve(implicit_extensions.size() + explicit_extensions.size());

    for (auto const * req_ext : explicit_extensions)
    {
        bool found = false;
        for (auto & instance_extension : instance_extensions)
        {
            if (std::strcmp(req_ext, instance_extension.extensionName) == 0)
            {
                found = true;
                break;
            }
        }
        if (!found)
        {
            return BackendResult::ERROR_EXTENSION_NOT_PRESENT;
        }
        enabled_extensions.push_back(req_ext);
    }

    for (auto const * ext : implicit_extensions)
    {
        bool found = false;
        for (auto & instance_extension : instance_extensions)
        {
            if (std::strcmp(ext, instance_extension.extensionName) == 0)
            {
                found = true;
                break;
            }
        }
        if (found)
        {
            enabled_extensions.push_back(ext);
        }
    }
    VkApplicationInfo const app_info = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pNext = nullptr,
        .pApplicationName = ret.info.app_name.c_str(),
        .applicationVersion = 0,
        .pEngineName = ret.info.engine_name.c_str(),
        .engineVersion = 1,
        .apiVersion = VK_API_VERSION_1_4,
    };
    VkInstanceCreateInfo const instance_ci = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pNext = nullptr,
        .flags = {},
        .pApplicationInfo = &app_info,
        .enabledLayerCount = 0u,
        .ppEnabledLayerNames = nullptr,
        .enabledExtensionCount = static_cast<uint32_t>(enabled_extensions.size()),
        .ppEnabledExtensionNames = enabled_extensions.data(),
    };
    {
        HATSUNE_PROFILE_SCOPE("vkCreateInstance");
        result = static_cast<BackendResult>(vkCreateInstance(&instance_ci, nullptr, &ret.vk_instance));
    }
    if (result != BackendResult::SUCCESS)
        return result;

    result = ret.initialize_physical_devices();
    if (result != BackendResult::SUCCESS)
    {
        vkDestroyInstance(ret.vk_instance, nullptr);
    }
    if (result != BackendResult::SUCCESS)
        return result;

    return BackendResult::SUCCESS;
}

namespace hatsune
{
    auto create_instance(InstanceInfo const & info) -> Instance
    {
        auto storage = std::make_unique<ImplInstance>();
        storage->info = info;
        check_result(initialize_instance(*storage), "failed to create instance");
        Instance instance;
        instance.object = storage.release();
        return instance;
    }
}

auto ImplInstance::initialize_physical_devices() -> BackendResult
{
    HATSUNE_PROFILE_SCOPE(__FUNCTION__);
    u32 device_count = {};
    BackendResult result = static_cast<BackendResult>(vkEnumeratePhysicalDevices(this->vk_instance, &device_count, nullptr));
    if (result != BackendResult::SUCCESS)
        return result;

    std::vector<VkPhysicalDevice> vk_physical_devices = {};
    this->device_internals.resize(device_count);
    this->device_properties.resize(device_count);
    vk_physical_devices.resize(device_count);
    result = static_cast<BackendResult>(vkEnumeratePhysicalDevices(this->vk_instance, &device_count, vk_physical_devices.data()));
    if (result != BackendResult::SUCCESS)
        return result;

    for (u32 i = 0; i < device_count; ++i)
    {
        HATSUNE_PROFILE_SCOPE("query physical device");
        auto & internals = this->device_internals[i];
        auto & properties = this->device_properties[i];
        internals.vk_handle = vk_physical_devices[i];

        // Init extensions:
        result = internals.extensions.initialize(internals.vk_handle);
        if (result != BackendResult::SUCCESS)
            return result;

        // Init features:
        internals.features.initialize(internals.extensions);
        vkGetPhysicalDeviceFeatures2(internals.vk_handle, &internals.features.physical_device_features_2);

        // Init properties:
        properties = query_device_properties(internals.features, internals.vk_handle);
    }

    return BackendResult::SUCCESS;
}

auto hatsune::Instance::try_choose_device(ImplicitFeatureFlags required, DeviceInfo base) const -> std::optional<DeviceInfo>
{
    auto const devices = list_devices_properties();
    for (u32 i = 0; i < devices.size(); ++i)
    {
        auto const & props = devices[i];
        if (props.missing_required_feature != MissingRequiredVkFeature::NONE ||
            (props.implicit_features & required) != required ||
            (props.explicit_features & base.explicit_features) != base.explicit_features)
        {
            continue;
        }
        base.physical_device_index = i;
        DescriptorHeapLayout layout = {};
        if (layout.plan(object, base) != BackendResult::SUCCESS)
            continue;
        return base;
    }
    return std::nullopt;
}

auto Instance::create_device(DeviceInfo const & info) -> Device
{
    auto const index = info.physical_device_index;
    if (index >= object->device_properties.size())
        check_result(BackendResult::ERROR_INVALID_DEVICE_INDEX, "invalid physical device index");
    auto const & properties = object->device_properties[index];
    if (properties.missing_required_feature != MissingRequiredVkFeature::NONE)
        check_result(BackendResult::ERROR_DEVICE_NOT_SUPPORTED, "missing required device feature");
    if ((info.explicit_features & properties.explicit_features) != info.explicit_features)
        check_result(BackendResult::ERROR_FEATURE_NOT_PRESENT, "unsupported explicit device feature");

    auto storage = std::make_unique<ImplDevice>();
    check_result(ImplDevice::initialize(object, info, object->device_internals[index], properties, storage.get()), "failed to create device");
    object->inc_child_refcnt();
    Device device;
    device.object = storage.release();
    return device;
}

auto Instance::list_devices_properties() const -> std::span<DeviceProperties const>
{
    return object->device_properties;
}

auto Instance::info() const -> InstanceInfo const &
{
    return object->info;
}

void ImplInstance::zero_ref_callback(ImplHandle const * handle)
{
    auto const * self = static_cast<ImplInstance const *>(handle);
    vkDestroyInstance(self->vk_instance, nullptr);
    delete self;
}

namespace hatsune
{
    auto Instance::choose_device(ImplicitFeatureFlags required, DeviceInfo const & base) const -> DeviceInfo
    {
        auto selected = try_choose_device(required, base);
        if (!selected)
        {
            check_result(BackendResult::ERROR_NO_SUITABLE_DEVICE_FOUND, "No Vulkan 1.4 device satisfies the required features and limits");
        }
        return *selected;
    }
} // namespace hatsune
