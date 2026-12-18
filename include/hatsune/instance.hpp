#pragma once

#include <hatsune/core.hpp>
#include <hatsune/device.hpp>

namespace hatsune
{
    struct InstanceFlagsProperties
    {
        using Data = u64;
    };
    using InstanceFlags = Flags<InstanceFlagsProperties>;
    struct InstanceFlagBits
    {
        static inline constexpr InstanceFlags NONE = {0x00000000};
        static inline constexpr InstanceFlags DEBUG_UTILS = {0x00000001};
        static inline constexpr InstanceFlags PARENT_MUST_OUTLIVE_CHILD = {0x00000002};
    };

    struct InstanceInfo
    {
        InstanceFlags flags =
            InstanceFlagBits::DEBUG_UTILS |
            InstanceFlagBits::PARENT_MUST_OUTLIVE_CHILD;
        SmallString engine_name = "hatsune";
        SmallString app_name = "hatsune app";
    };

    struct DAXA_EXPORT_CXX Instance final : ManagedPtr<Instance, daxa_ImplInstance *>
    {
        Instance() = default;

        [[nodiscard]] auto create_device(DeviceInfo const & device_info) -> Device;

        /// Returns nullopt instead of aborting when no device meets the requirements.
        [[nodiscard]] auto try_choose_device(ImplicitFeatureFlags required, DeviceInfo base = {}) const -> std::optional<DeviceInfo>;

        /// Convenience function to pick a physical device.
        /// Picks first supported device that satisfies the given device info and desired implicit features.
        [[nodiscard]] auto choose_device(ImplicitFeatureFlags desired_features, DeviceInfo const & base_info = {}) const -> DeviceInfo;

        [[nodiscard]] auto list_devices_properties() const -> std::span<DeviceProperties const>;

        /// THREADSAFETY:
        /// * reference MUST NOT be read after the object is destroyed.
        /// @return reference to info of object.
        [[nodiscard]] auto info() const -> InstanceInfo const &;

      protected:
        friend auto create_instance(InstanceInfo const & info) -> Instance;
        template <typename T, typename H_T>
        friend struct ManagedPtr;
        static auto inc_refcnt(ImplHandle const * object) -> u64;
        static auto dec_refcnt(ImplHandle const * object) -> u64;
    };

    [[nodiscard]] DAXA_EXPORT_CXX auto create_instance(InstanceInfo const & info) -> Instance;
} // namespace hatsune
