#pragma once

#include <hatsune/types.hpp>
#include <hatsune/gpu_resources.hpp>

namespace hatsune
{
    struct Device;

    struct BarrierInfo
    {
        Access src_access = AccessConsts::NONE;
        Access dst_access = AccessConsts::NONE;
    };

    [[nodiscard]] auto to_string(BarrierInfo const & info) -> std::string;

    enum struct ImageLayoutOperation
    {
        NONE = 0,
        TO_GENERAL = 1,
        TO_PRESENT_SRC = 2,
    };

    struct ImageBarrierInfo
    {
        Access src_access = AccessConsts::NONE;
        Access dst_access = AccessConsts::NONE;
        ImageId image = {};
        ImageLayoutOperation layout_operation = {};
    };

    [[nodiscard]] auto to_string(ImageBarrierInfo const & info) -> std::string;

    struct BinarySemaphoreInfo
    {
        SmallString name = {};
    };

    struct BinarySemaphore final : ManagedPtr<ImplBinarySemaphore>
    {
        friend struct Device;
        friend struct ImplBinarySemaphore;
        BinarySemaphore() = default;

        /// THREADSAFETY:
        /// * reference MUST NOT be read after the device is destroyed.
        /// @return reference to info of object.
        [[nodiscard]] auto info() const -> BinarySemaphoreInfo const &;
    };

    struct TimelineSemaphoreInfo
    {
        u64 initial_value = {};
        SmallString name = {};
    };

    struct TimelineSemaphore final : ManagedPtr<ImplTimelineSemaphore>
    {
        friend struct Device;
        TimelineSemaphore() = default;

        /// THREADSAFETY:
        /// * reference MUST NOT be read after the object is destroyed.
        /// @return reference to info of object.
        [[nodiscard]] auto info() const -> TimelineSemaphoreInfo const &;

        [[nodiscard]] auto value() const -> u64;
        [[nodiscard]] auto wait_for_value(u64 value, u64 timeout_nanos = ~0ull) -> bool;
        void signal_value(u64 value);
    };

    struct EventInfo
    {
        SmallString name = {};
    };

    struct Event final : ManagedPtr<ImplEvent>
    {
        friend struct Device;
        Event() = default;

        /// THREADSAFETY:
        /// * reference MUST NOT be read after the object is destroyed.
        /// @return reference to info of object.
        [[nodiscard]] auto info() const -> EventInfo const &;
    };

    struct EventSignalInfo
    {
        hatsune::Span<BarrierInfo const> barriers = {};
        hatsune::Span<ImageBarrierInfo const> image_barriers = {};
        Event & event;
    };

    using EventWaitInfo = EventSignalInfo;
} // namespace hatsune
