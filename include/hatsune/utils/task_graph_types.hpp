#pragma once

// Disable msvc warning on alignment padding.
#if defined(_MSC_VER)
#pragma warning(disable : 4324)
#endif

#include <array>
#include <string_view>
#include <type_traits>
#include <span>
#include <algorithm>

#include <hatsune/core.hpp>
#include <hatsune/device.hpp>
#include <hatsune/utils/mem.hpp>

namespace hatsune
{
    enum struct TaskAttachmentType : u8
    {
        UNDEFINED,
        BUFFER,
        BLAS,
        TLAS,
        IMAGE,
    };

    struct TaskBufferAttachmentIndex
    {
        u32 value;
    };

    struct TaskBlasAttachmentIndex
    {
        u32 value;
    };

    struct TaskTlasAttachmentIndex
    {
        u32 value;
    };

    struct TaskImageAttachmentIndex
    {
        u32 value;
    };

    enum struct TaskAccessType : u8
    {
        // Concurrent bit: 0
        // Sampled bit: 1
        // Read bit: 2
        // Write bit: 3
        NONE = 0,
        CONCURRENT_BIT = (1 << 0),
        SAMPLE_BIT = (1 << 1),
        READ_BIT = (1 << 2),
        WRITE_BIT = (1 << 3),
        READ = READ_BIT | CONCURRENT_BIT,
        SAMPLE = READ_BIT | CONCURRENT_BIT | SAMPLE_BIT,
        WRITE = WRITE_BIT,
        READ_WRITE = READ_BIT | WRITE_BIT,
        SAMPLE_WRITE = READ_BIT | SAMPLE_BIT | WRITE_BIT,
        WRITE_CONCURRENT = WRITE_BIT | CONCURRENT_BIT,
        READ_WRITE_CONCURRENT = READ_BIT | WRITE_BIT | CONCURRENT_BIT,
        SAMPLE_WRITE_CONCURRENT = READ_BIT | SAMPLE_BIT | WRITE_BIT | CONCURRENT_BIT,
    };

    inline auto is_access_concurrent(TaskAccessType type) -> bool
    {
        return (static_cast<u8>(type) & static_cast<u8>(TaskAccessType::CONCURRENT_BIT)) != 0;
    }

    inline auto are_accesses_compatible(TaskAccessType a, TaskAccessType b) -> bool
    {
        u8 const a_sampled_ignored = static_cast<u8>(a) & ~(static_cast<u8>(TaskAccessType::SAMPLE_BIT));
        u8 const b_sampled_ignored = static_cast<u8>(b) & ~(static_cast<u8>(TaskAccessType::SAMPLE_BIT));
        return (a_sampled_ignored == b_sampled_ignored) && is_access_concurrent(a) && is_access_concurrent(b);
    }

    [[nodiscard]] DAXA_EXPORT_CXX auto to_string(TaskAccessType taccess) -> std::string_view;

    auto to_access_type(TaskAccessType taccess) -> AccessTypeFlags;

    enum struct TaskStages : u64
    {
        NONE = (PipelineStageFlagBits::NONE).data,
        INDIRECT_COMMAND_READ = (PipelineStageFlagBits::INDIRECT_COMMAND_READ).data,
        VERTEX_SHADER = (PipelineStageFlagBits::VERTEX_SHADER).data,
        TESSELLATION_CONTROL_SHADER = (PipelineStageFlagBits::TESSELLATION_CONTROL_SHADER).data,
        TESSELLATION_EVALUATION_SHADER = (PipelineStageFlagBits::TESSELLATION_EVALUATION_SHADER).data,
        GEOMETRY_SHADER = (PipelineStageFlagBits::GEOMETRY_SHADER).data,
        FRAGMENT_SHADER = (PipelineStageFlagBits::FRAGMENT_SHADER).data,
        TASK_SHADER = (PipelineStageFlagBits::TASK_SHADER).data,
        MESH_SHADER = (PipelineStageFlagBits::MESH_SHADER).data,
        PRE_RASTERIZATION_SHADERS = (PipelineStageFlagBits::VERTEX_SHADER |
                                     PipelineStageFlagBits::TESSELLATION_CONTROL_SHADER |
                                     PipelineStageFlagBits::TESSELLATION_EVALUATION_SHADER |
                                     PipelineStageFlagBits::GEOMETRY_SHADER |
                                     PipelineStageFlagBits::TASK_SHADER |
                                     PipelineStageFlagBits::MESH_SHADER)
                                        .data,
        RASTER_SHADER = (PipelineStageFlagBits::ALL_RASTER).data,
        COMPUTE_SHADER = (PipelineStageFlagBits::COMPUTE_SHADER).data,
        RAY_TRACING_SHADER = (PipelineStageFlagBits::RAY_TRACING_SHADER).data,
        SHADER = (PipelineStageFlagBits::VERTEX_SHADER |
                  PipelineStageFlagBits::TESSELLATION_CONTROL_SHADER |
                  PipelineStageFlagBits::TESSELLATION_EVALUATION_SHADER |
                  PipelineStageFlagBits::GEOMETRY_SHADER |
                  PipelineStageFlagBits::FRAGMENT_SHADER |
                  PipelineStageFlagBits::TASK_SHADER |
                  PipelineStageFlagBits::MESH_SHADER |
                  PipelineStageFlagBits::COMPUTE_SHADER |
                  PipelineStageFlagBits::RAY_TRACING_SHADER)
                     .data,
        COLOR_ATTACHMENT = (PipelineStageFlagBits::COLOR_ATTACHMENT_OUTPUT).data,
        DEPTH_STENCIL_ATTACHMENT = (hatsune::PipelineStageFlagBits::LATE_FRAGMENT_TESTS |
                                    hatsune::PipelineStageFlagBits::EARLY_FRAGMENT_TESTS |
                                    hatsune::PipelineStageFlagBits::COLOR_ATTACHMENT_OUTPUT)
                                       .data,
        RESOLVE = (PipelineStageFlagBits::RESOLVE).data,
        INDEX_INPUT = (PipelineStageFlagBits::INDEX_INPUT).data,
        TRANSFER = (PipelineStageFlagBits::TRANSFER).data,
        HOST = (PipelineStageFlagBits::HOST).data,
        AS_BUILD = (PipelineStageFlagBits::ACCELERATION_STRUCTURE_BUILD).data,
        ANY_COMMAND = (PipelineStageFlagBits::ALL_COMMANDS).data,
    };

    constexpr inline TaskStages operator|(TaskStages a, TaskStages b)
    {
        return static_cast<TaskStages>(static_cast<u64>(a) | static_cast<u64>(b));
    }

    constexpr inline TaskStages operator&(TaskStages a, TaskStages b)
    {
        return static_cast<TaskStages>(static_cast<u64>(a) & static_cast<u64>(b));
    }

    constexpr inline TaskStages operator~(TaskStages a)
    {
        return static_cast<TaskStages>(~static_cast<u64>(a));
    }

    [[nodiscard]] DAXA_EXPORT_CXX auto to_string(TaskStages stage) -> std::string;

    auto to_pipeline_stage_flags(TaskStages stage) -> PipelineStageFlags;

    struct TaskAccess
    {
        TaskStages stage = {};
        TaskAccessType type = {};
    };

    [[nodiscard]] DAXA_EXPORT_CXX auto to_string(TaskAccess const & access) -> std::string;

    enum struct TaskType : u16
    {
        UNDEFINED,
        GENERAL,
        RASTER,
        COMPUTE,
        RAY_TRACING,
        ACCELERATION_STRUCTURE_BUILD,
        TRANSFER
    };

    [[nodiscard]] DAXA_EXPORT_CXX auto to_string(TaskType task_type) -> std::string_view;

    [[nodiscard]] DAXA_EXPORT_CXX auto to_string(TaskAttachmentType attachment_type) -> std::string_view;

    DAXA_EXPORT_CXX auto task_type_default_stage(TaskType task_type) -> TaskStages;

    static constexpr u32 INVALID_TASK_GRAPH_INDEX = (std::numeric_limits<u32>::max() >> 1u);

    struct DAXA_EXPORT_CXX TaskGPUResourceView
    {
        u32 task_graph_index : 31 = {};
        u32 double_buffer_index : 1 = {};
        u32 index = {};

        auto current() const -> TaskGPUResourceView
        {
            auto ret = *this;
            ret.double_buffer_index = 0;
            return ret;
        };
        auto previous() const -> TaskGPUResourceView
        {
            auto ret = *this;
            ret.double_buffer_index = 1;
            return ret;
        };
        auto is_empty() const -> bool { return index == 0u && task_graph_index == 0u; }
        auto is_external() const -> bool { return task_graph_index == INVALID_TASK_GRAPH_INDEX && !is_null(); }
        auto is_null() const -> bool { return task_graph_index == INVALID_TASK_GRAPH_INDEX && index == ~0u; }

        auto operator<=>(TaskGPUResourceView const & other) const = default;
    };
    static_assert(std::is_standard_layout_v<TaskGPUResourceView>);

    [[nodiscard]] DAXA_EXPORT_CXX auto to_string(TaskGPUResourceView const & id) -> std::string;

    struct DAXA_EXPORT_CXX TaskBufferView
    {
        u32 task_graph_index : 31 = {};
        u32 double_buffer_index : 1 = {};
        u32 index = {};

        auto current() const -> TaskBufferView
        {
            auto ret = *this;
            ret.double_buffer_index = 0;
            return ret;
        };
        auto previous() const -> TaskBufferView
        {
            auto ret = *this;
            ret.double_buffer_index = 1;
            return ret;
        };
        auto is_empty() const -> bool { return index == 0u && task_graph_index == 0u; }
        auto is_external() const -> bool { return task_graph_index == INVALID_TASK_GRAPH_INDEX && !is_null(); }
        auto is_null() const -> bool { return task_graph_index == INVALID_TASK_GRAPH_INDEX && index == ~0u; }

        auto operator<=>(TaskGPUResourceView const & other) const = delete;
        auto operator<=>(TaskBufferView const & other) const = default;
    };
    static_assert(std::is_standard_layout_v<TaskBufferView>);
#ifndef __clang__ // MSVC STL does not implement these for clang :/
    static_assert(std::is_layout_compatible_v<TaskGPUResourceView, TaskBufferView>);
#endif

    struct DAXA_EXPORT_CXX TaskBlasView
    {
        u32 task_graph_index : 31 = {};
        u32 double_buffer_index : 1 = {};
        u32 index = {};

        auto current() const -> TaskBlasView
        {
            auto ret = *this;
            ret.double_buffer_index = 0;
            return ret;
        };
        auto previous() const -> TaskBlasView
        {
            auto ret = *this;
            ret.double_buffer_index = 1;
            return ret;
        };
        auto is_empty() const -> bool { return index == 0u && task_graph_index == 0u; }
        auto is_external() const -> bool { return task_graph_index == INVALID_TASK_GRAPH_INDEX && !is_null(); }
        auto is_null() const -> bool { return task_graph_index == INVALID_TASK_GRAPH_INDEX && index == ~0u; }

        auto operator<=>(TaskGPUResourceView const & other) const = delete;
        auto operator<=>(TaskBlasView const & other) const = default;
    };
    static_assert(std::is_standard_layout_v<TaskBlasView>);
#ifndef __clang__ // MSVC STL does not implement these for clang :/
    static_assert(std::is_layout_compatible_v<TaskGPUResourceView, TaskBlasView>);
#endif

    struct DAXA_EXPORT_CXX TaskTlasView
    {
        u32 task_graph_index : 31 = {};
        u32 double_buffer_index : 1 = {};
        u32 index = {};

        auto current() const -> TaskTlasView
        {
            auto ret = *this;
            ret.double_buffer_index = 0;
            return ret;
        };
        auto previous() const -> TaskTlasView
        {
            auto ret = *this;
            ret.double_buffer_index = 1;
            return ret;
        };
        auto is_empty() const -> bool { return index == 0u && task_graph_index == 0u; }
        auto is_external() const -> bool { return task_graph_index == INVALID_TASK_GRAPH_INDEX && !is_null(); }
        auto is_null() const -> bool { return task_graph_index == INVALID_TASK_GRAPH_INDEX && index == ~0u; }

        auto operator<=>(TaskGPUResourceView const & other) const = delete;
        auto operator<=>(TaskTlasView const & other) const = default;
    };
    static_assert(std::is_standard_layout_v<TaskTlasView>);
#ifndef __clang__ // MSVC STL does not implement these for clang :/
    static_assert(std::is_layout_compatible_v<TaskGPUResourceView, TaskTlasView>);
#endif

    struct TaskAttachmentInfo;

    struct DAXA_EXPORT_CXX TaskImageView
    {
        u32 task_graph_index : 31 = {};
        u32 double_buffer_index : 1 = {};
        u32 index = {};
        ImageMipArraySlice slice = {};

        auto current() const -> TaskImageView
        {
            auto ret = *this;
            ret.double_buffer_index = 0;
            return ret;
        };
        auto previous() const -> TaskImageView
        {
            auto ret = *this;
            ret.double_buffer_index = 1;
            return ret;
        };
        auto mips(u32 base_mip_level, u32 level_count = 1) const -> TaskImageView
        {
            auto ret = *this;
            ret.slice.base_mip_level = base_mip_level;
            ret.slice.level_count = level_count;
            return ret;
        }
        auto layers(u32 base_array_layer, u32 layer_count = 1) const -> TaskImageView
        {
            auto ret = *this;
            ret.slice.base_array_layer = base_array_layer;
            ret.slice.layer_count = layer_count;
            return ret;
        }
        auto operator<=>(TaskGPUResourceView const & other) const = delete;
        auto operator<=>(TaskImageView const & other) const = default;

        auto is_empty() const -> bool { return index == 0u && task_graph_index == 0u; }
        auto is_external() const -> bool { return task_graph_index == INVALID_TASK_GRAPH_INDEX && !is_null(); }
        auto is_null() const -> bool { return task_graph_index == INVALID_TASK_GRAPH_INDEX && index == ~0u; }
    };

#ifndef __clang__ // MSVC STL does not implement these for clang :/
    static_assert(std::is_standard_layout_v<TaskImageView>);
#endif

#ifndef __clang__ // MSVC STL does not implement these for clang :/
    // The TaskImageView::operator TaskGPUResourceView const&() const are only valid IF AND ONLY IF:
    // * TaskGPUResourceView and TaskImageView are standard layout
    // * TaskGPUResourceView and TaskImageView share a common initial sequence for all fields in TaskGPUResourceView
    static_assert(std::is_standard_layout_v<TaskGPUResourceView>);
    static_assert(std::is_standard_layout_v<TaskImageView>);
#endif

    static constexpr inline TaskBufferView NullTaskBuffer = []()
    {
        TaskBufferView ret = {};
        ret.task_graph_index = INVALID_TASK_GRAPH_INDEX;
        ret.index = ~0u;
        return ret;
    }();

    static constexpr inline TaskBlasView NullTaskBlas = []()
    {
        TaskBlasView ret = {};
        ret.task_graph_index = INVALID_TASK_GRAPH_INDEX;
        ret.index = ~0u;
        return ret;
    }();

    static constexpr inline TaskTlasView NullTaskTlas = []()
    {
        TaskTlasView ret = {};
        ret.task_graph_index = INVALID_TASK_GRAPH_INDEX;
        ret.index = ~0u;
        return ret;
    }();

    static constexpr inline TaskImageView NullTaskImage = []()
    {
        TaskImageView ret = {};
        ret.task_graph_index = INVALID_TASK_GRAPH_INDEX;
        ret.index = ~0u;
        return ret;
    }();

    struct ImageSliceState
    {
        Access latest_access = {};
        ImageLayout latest_layout = {};
        ImageMipArraySlice slice = {};
    };

    template <typename T>
    concept TaskBufferIndexOrView = std::is_same_v<T, TaskBufferAttachmentIndex> || std::is_same_v<T, TaskBufferView>;
    template <typename T>
    concept TaskBlasIndexOrView = std::is_same_v<T, TaskBlasAttachmentIndex> || std::is_same_v<T, TaskBlasView>;
    template <typename T>
    concept TaskTlasIndexOrView = std::is_same_v<T, TaskTlasAttachmentIndex> || std::is_same_v<T, TaskTlasView>;
    template <typename T>
    concept TaskImageIndexOrView = std::is_same_v<T, TaskImageAttachmentIndex> || std::is_same_v<T, TaskImageView>;
    template <typename T>
    concept TaskIndexOrView = TaskBufferIndexOrView<T> || TaskBlasIndexOrView<T> || TaskTlasIndexOrView<T> || TaskImageIndexOrView<T>;
    template <typename T>
    concept TaskBufferBlasOrTlasIndexOrView = TaskBufferIndexOrView<T> || TaskBlasIndexOrView<T> || TaskTlasIndexOrView<T>;

    struct TaskBufferAttachmentInfo
    {
        char const * name = "";
        TaskAccess task_access = {};
        BufferId id = {};

        TaskBufferView view = {};
        TaskBufferView translated_view = {};
    };
    static_assert(std::is_standard_layout_v<TaskBufferAttachmentInfo>);

    struct TaskBlasAttachmentInfo
    {
        char const * name = "";
        TaskAccess task_access = {};
        BlasId id = {};

        TaskBlasView view = {};
        TaskBlasView translated_view = {};
    };
    static_assert(std::is_standard_layout_v<TaskBlasAttachmentInfo>);

    struct TaskTlasAttachmentInfo
    {
        char const * name = "";
        TaskAccess task_access = {};
        TlasId id = {};

        TaskTlasView view = {};
        TaskTlasView translated_view = {};
    };
    static_assert(std::is_standard_layout_v<TaskTlasAttachmentInfo>);

    struct TaskImageAttachmentInfo
    {
        char const * name = "";
        TaskAccess task_access = {};
        ImageId id = {};

        TaskImageView view = {};
        TaskImageView translated_view = {};
        std::span<ImageViewId const> view_ids = {};
        ImageViewType view_type = ImageViewType::MAX_ENUM;
        bool per_mip = false;
    };
    static_assert(std::is_standard_layout_v<TaskImageAttachmentInfo>);

    struct TaskCommonAttachmentInfo
    {
        char const * name = "";
        TaskAccess task_access = {};
    };
    static_assert(std::is_standard_layout_v<TaskCommonAttachmentInfo>);

    struct TaskAttachmentInfo
    {
        TaskAttachmentType type = TaskAttachmentType::UNDEFINED;
        union Value
        {
            TaskBufferAttachmentInfo buffer;
            TaskBlasAttachmentInfo blas;
            TaskTlasAttachmentInfo tlas;
            TaskImageAttachmentInfo image;
            TaskCommonAttachmentInfo common;
        } value = {.common = {}};

        constexpr TaskAttachmentInfo() = default;

        constexpr TaskAttachmentInfo(TaskBufferAttachmentInfo const & buffer)
            : type{TaskAttachmentType::BUFFER}, value{.buffer = buffer}
        {
        }

        constexpr TaskAttachmentInfo(TaskBlasAttachmentInfo const & blas)
            : type{TaskAttachmentType::BLAS}, value{.blas = blas}
        {
        }

        constexpr TaskAttachmentInfo(TaskTlasAttachmentInfo const & tlas)
            : type{TaskAttachmentType::TLAS}, value{.tlas = tlas}
        {
        }

        constexpr TaskAttachmentInfo(TaskImageAttachmentInfo const & image)
            : type{TaskAttachmentType::IMAGE}, value{.image = image}
        {
        }
    };
    static_assert(std::is_standard_layout_v<TaskAttachmentInfo>);

    struct DAXA_EXPORT_CXX TaskInterface
    {
        Device & device;
        CommandRecorder & recorder;
        std::span<TaskAttachmentInfo const> attachment_infos = {};
        // optional:
        TransferMemoryPool * allocator = {};
        std::string_view task_name = {};
        usize task_index = {};
        Queue queue = {};

        auto get(TaskBufferAttachmentIndex index) const -> TaskBufferAttachmentInfo const &;
        auto get(TaskBufferView view) const -> TaskBufferAttachmentInfo const &;
        auto get(TaskBlasAttachmentIndex index) const -> TaskBlasAttachmentInfo const &;
        auto get(TaskBlasView view) const -> TaskBlasAttachmentInfo const &;
        auto get(TaskTlasAttachmentIndex index) const -> TaskTlasAttachmentInfo const &;
        auto get(TaskTlasView view) const -> TaskTlasAttachmentInfo const &;
        auto get(TaskImageAttachmentIndex index) const -> TaskImageAttachmentInfo const &;
        auto get(TaskImageView view) const -> TaskImageAttachmentInfo const &;
        auto get(usize index) const -> TaskAttachmentInfo const &;

        auto info(TaskIndexOrView auto tresource) const
        {
            return this->device.info(this->get(tresource).id);
        }
        auto image_view_info(TaskImageIndexOrView auto timage, u32 mip_index = 0u) const -> Optional<ImageViewInfo>
        {
            return this->device.image_view_info(view(timage, mip_index));
        }
        auto device_address(TaskBufferBlasOrTlasIndexOrView auto tresource) const -> Optional<DeviceAddress>
        {
            return this->device.device_address(this->get(tresource).id);
        }
        auto host_address(TaskBufferIndexOrView auto tbuffer) const -> Optional<std::byte *>
        {
            return this->device.buffer_host_address(this->get(tbuffer).id);
        }
        auto id(TaskIndexOrView auto tresource) const
        {
            return this->get(tresource).id;
        }
        auto view(TaskImageIndexOrView auto timg, u32 mip_index = 0u) const
        {
            auto const views = this->get(timg).view_ids;
            auto const v = mip_index < views.size() ? views[mip_index] : ImageViewId{};
            DAXA_DBG_ASSERT_TRUE_M(
                !v.is_empty(),
                "Missing image view: check the declared image slice and use as_mip_array() for per-mip access.");
            return v;
        }

        // Resolve one Slang parameter at recording time, including on graph replay.
        // The task must still declare its accesses with reads(), writes(), etc.
        void bind(BufferId & field, TaskBufferIndexOrView auto buffer) const { field = id(buffer); }
        void bind(DeviceAddress & field, TaskBufferIndexOrView auto buffer) const { field = device_address(buffer).value(); }
        void bind(TlasId & field, TaskTlasIndexOrView auto tlas) const { field = id(tlas); }
        void bind(ImageViewId & field, TaskImageIndexOrView auto image, u32 mip_index = 0u) const { field = view(image, mip_index); }
    };

    struct ExternalTaskBufferInfo
    {
        hatsune::BufferId buffer = {};
        std::string_view name = {};
    };

    struct ImplExternalResource;
    using ImplExternalTaskBufferBlasTlas = ImplExternalResource;

    struct DAXA_EXPORT_CXX ExternalTaskBuffer : ManagedPtr<ExternalTaskBuffer, ImplExternalTaskBufferBlasTlas *>
    {
        ExternalTaskBuffer() = default;
        ExternalTaskBuffer(ExternalTaskBufferInfo const & info);

        operator TaskBufferView() const;

        auto view() const -> TaskBufferView;
        auto info() const -> ExternalTaskBufferInfo;

        void set_buffer(BufferId buffer);
        void swap_buffers(ExternalTaskBuffer & other);
        auto id() const -> BufferId;

      protected:
        template <typename T, typename H_T>
        friend struct ManagedPtr;
        static auto inc_refcnt(ImplHandle const * object) -> u64;
        static auto dec_refcnt(ImplHandle const * object) -> u64;
    };

    struct ExternalTaskBlasInfo
    {
        BlasId blas = {};
        std::string_view name = {};
    };

    struct DAXA_EXPORT_CXX ExternalTaskBlas : ManagedPtr<ExternalTaskBlas, ImplExternalTaskBufferBlasTlas *>
    {
        ExternalTaskBlas() = default;
        ExternalTaskBlas(ExternalTaskBlasInfo const & info);

        operator TaskBlasView() const;

        auto view() const -> TaskBlasView;
        auto info() const -> ExternalTaskBlasInfo;
        auto id() const -> BlasId;
        void set_blas(BlasId blas);
        void swap_blas(ExternalTaskBlas & other);

      protected:
        template <typename T, typename H_T>
        friend struct ManagedPtr;
        static auto inc_refcnt(ImplHandle const * object) -> u64;
        static auto dec_refcnt(ImplHandle const * object) -> u64;
    };

    struct ExternalTaskTlasInfo
    {
        TlasId tlas = {};
        std::string_view name = {};
    };

    struct DAXA_EXPORT_CXX ExternalTaskTlas : ManagedPtr<ExternalTaskTlas, ImplExternalTaskBufferBlasTlas *>
    {
        ExternalTaskTlas() = default;
        ExternalTaskTlas(ExternalTaskTlasInfo const & info);

        operator TaskTlasView() const;

        auto view() const -> TaskTlasView;
        auto info() const -> ExternalTaskTlasInfo;
        auto id() const -> TlasId;
        void set_tlas(TlasId tlas);
        void swap_tlas(ExternalTaskTlas & other);

      protected:
        template <typename T, typename H_T>
        friend struct ManagedPtr;
        static auto inc_refcnt(ImplHandle const * object) -> u64;
        static auto dec_refcnt(ImplHandle const * object) -> u64;
    };

    struct ExternalTaskImageInfo
    {
        ImageId image = {};
        bool is_general_layout = {};
        bool is_swapchain_image = {};
        std::string_view name = {};
    };

    struct ImplExternalResource;
    using ImplExternalTaskImage = ImplExternalResource;

    struct DAXA_EXPORT_CXX ExternalTaskImage : ManagedPtr<ExternalTaskImage, ImplExternalTaskImage *>
    {
        ExternalTaskImage() = default;
        ExternalTaskImage(ExternalTaskImageInfo const & info);

        operator TaskImageView() const;

        auto view() const -> TaskImageView;
        auto info() const -> ExternalTaskImageInfo;
        auto id() const -> ImageId;
        void set_image(ImageId image, bool is_general_layout = false);
        void swap_images(ExternalTaskImage & other);

      protected:
        template <typename T, typename H_T>
        friend struct ManagedPtr;
        static auto inc_refcnt(ImplHandle const * object) -> u64;
        static auto dec_refcnt(ImplHandle const * object) -> u64;
    };

    template <typename T>
    concept TaskBufferViewOrTaskBuffer = std::is_same_v<T, TaskBufferView> || std::is_same_v<T, ExternalTaskBuffer>;

    template <typename T>
    concept TaskBlasViewOrTaskBlas = std::is_same_v<T, TaskBlasView> || std::is_same_v<T, ExternalTaskBlas>;

    template <typename T>
    concept TaskTlasViewOrTaskTlas = std::is_same_v<T, TaskTlasView> || std::is_same_v<T, ExternalTaskTlas>;

    template <typename T>
    concept TaskImageViewOrTaskImage = std::is_same_v<T, TaskImageView> || std::is_same_v<T, ExternalTaskImage>;

    template <typename T>
    concept TaskResourceViewOrResource =
        TaskBufferViewOrTaskBuffer<T> || TaskBlasViewOrTaskBlas<T> || TaskTlasViewOrTaskTlas<T> || TaskImageViewOrTaskImage<T>;

} // namespace hatsune
