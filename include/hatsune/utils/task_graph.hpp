#pragma once

#include <hatsune/hatsune.hpp>
#include <concepts>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "task_graph_types.hpp"

namespace hatsune
{
    struct TaskGraph;
    struct Device;
    struct CommandSubmitInfo;
    struct PresentInfo;

    enum struct TaskResourceLifetimeType
    {
        TRANSIENT,
        PERSISTENT,
        PERSISTENT_DOUBLE_BUFFER,
        EXTERNAL,
    };

    [[nodiscard]] DAXA_EXPORT_CXX auto to_string(TaskResourceLifetimeType lifetime_type) -> std::string_view;

    struct TaskBufferInfo
    {
        u64 size = {};
        TaskResourceLifetimeType lifetime_type = TaskResourceLifetimeType::TRANSIENT;
        std::string_view name = {};
    };

    using TaskBlasInfo = TaskBufferInfo;
    using TaskTlasInfo = TaskBufferInfo;

    struct TaskImageInfo
    {
        u32 dimensions = 2;
        Format format = Format::R8G8B8A8_UNORM;
        Extent3D size = {0, 0, 0};
        u32 mip_level_count = 1;
        u32 array_layer_count = 1;
        u32 sample_count = 1;
        TaskResourceLifetimeType lifetime_type = TaskResourceLifetimeType::TRANSIENT;
        std::string_view name = {};
    };

    struct TaskGraphInfo
    {
        Device device = {};
        /// @brief  Optionally the user can provide a swapchain. This enables the use of present.
        std::optional<Swapchain> swapchain = {};
        /// @brief  Task reordering can drastically improve performance,
        ///         yet is it also nice to have sequential callback execution.
        bool reorder_tasks = true;
        /// @brief  Reorder tasks to reduce total transient resource usage and improve memory aliasing.
        ///         Generally moves tasks touching similar resources closer together.
        ///         Typically moves all clears into batches close to the first use.
        bool optimize_transient_lifetimes = true;
        /// @brief  Allows task graph to alias transient resources memory (ofc only when that wont break the program)
        bool alias_transients = {};
        /// @brief  Task graph will put performance markers that are used by profilers like nsight around each tasks execution by default.
        bool enable_command_labels = true;
        std::array<f32, 4> task_graph_label_color = {0.463f, 0.333f, 0.671f, 1.0f};
        std::array<f32, 4> task_batch_label_color = {0.563f, 0.433f, 0.771f, 1.0f};
        std::array<f32, 4> task_label_color = {0.663f, 0.533f, 0.871f, 1.0f};
        /// @brief  AMD gpus of the generations RDNA3 and RDNA4 have hardware bugs that make image barriers still useful for cache flushes.
        ///         This boolean makes task graph insert image barriers for image sync instead of global barriers to help the drivers out.
        bool amd_rdna3_4_image_barrier_fix = true;
        /// @brief  Sets the size of the linear allocator of device local, host visible memory used by the linear staging allocator.
        ///         This memory is used internally as well as by tasks via the TaskInterface::get_allocator().
        ///         Setting the size to 0, disables a few task list features but also eliminates the memory allocation.
        u32 staging_memory_pool_size = 1u << 17u; // 128kib
        /// @brief  CPU Memory allocated for task data
        u32 task_memory_pool_size = 1u << 19u; // 512kib
        // Useful for debugging tools that are invisible to the graph.
        ImageUsageFlags additional_image_usage_flags = {};
        // Useful for reflection/ debugging.
        std::function<void(TaskInterface)> pre_task_callback = {};
        std::function<void(TaskInterface)> post_task_callback = {};
        Queue default_queue = QUEUE_MAIN;
        std::string_view name = {};
    };

    struct TaskSubmitInfo
    {
        PipelineStageFlags * additional_src_stages = {};
        std::span<ExecutableCommandList> * additional_command_lists = {};
        std::span<BinarySemaphore> * additional_wait_binary_semaphores = {};
        std::span<BinarySemaphore> * additional_signal_binary_semaphores = {};
        std::span<std::pair<TimelineSemaphore, u64>> * additional_wait_timeline_semaphores = {};
        std::span<std::pair<TimelineSemaphore, u64>> * additional_signal_timeline_semaphores = {};
    };

    struct TaskPresentInfo
    {
        Queue queue = QUEUE_MAIN;
        std::span<BinarySemaphore> * additional_binary_semaphores = {};
    };

    struct TaskCompleteInfo
    {
    };

    /// Last submission made by this execution on each queue it used. The indices
    /// can also be passed to CommandSubmitInfo::wait_queue_submit_indices via span().
    struct TaskGraphExecution
    {
        FixedList<std::pair<Queue, u64>, MAX_TOTAL_QUEUE_COUNT> submissions = {};

        void wait(Device const & device) const
        {
            for (auto const & [queue, index] : submissions.span())
            {
                device.wait_on_submit({.queue = queue, .queue_submit_index = index});
            }
        }
    };

    struct ExecutionInfo
    {
        std::span<bool> permutation_condition_values = {};
        bool record_debug_string = {};
    };

    namespace detail
    {
        // Access declarations accept [stage,] [image view type,] resource(s).
        template <typename... Resources>
        inline constexpr bool task_resources = sizeof...(Resources) > 0 && (TaskResourceViewOrResource<Resources> && ...);

        template <typename... Images>
        inline constexpr bool task_resources<ImageViewType, Images...> = sizeof...(Images) > 0 && (TaskImageViewOrTaskImage<Images> && ...);

        template <typename... Args>
        inline constexpr bool task_access_args = task_resources<Args...>;

        template <typename... Args>
        inline constexpr bool task_access_args<TaskStages, Args...> = task_resources<Args...>;

        template <typename... Args>
        concept TaskAccessArgs = task_access_args<Args...>;

        template <typename... Args>
        concept TaskSampleArgs = TaskAccessArgs<Args...> &&
            ((TaskImageViewOrTaskImage<Args> || std::same_as<Args, TaskStages> || std::same_as<Args, ImageViewType>) && ...);
    }

    /// Declares graph dependencies, not a shader parameter layout. executes() consumes the task.
    struct Task
    {
        explicit Task(std::string_view task_name, TaskType task_type = TaskType::GENERAL) : name{task_name}, type{task_type} {}

        template <typename... Args> requires detail::TaskAccessArgs<Args...>
        auto reads(Args const &... args) -> Task & { return attach(TaskAccessType::READ, args...); }

        template <typename... Args> requires detail::TaskAccessArgs<Args...>
        auto writes(Args const &... args) -> Task & { return attach(TaskAccessType::WRITE, args...); }

        template <typename... Args> requires detail::TaskAccessArgs<Args...>
        auto reads_writes(Args const &... args) -> Task & { return attach(TaskAccessType::READ_WRITE, args...); }

        template <typename... Args> requires detail::TaskAccessArgs<Args...>
        auto writes_concurrent(Args const &... args) -> Task & { return attach(TaskAccessType::WRITE_CONCURRENT, args...); }

        template <typename... Args> requires detail::TaskAccessArgs<Args...>
        auto reads_writes_concurrent(Args const &... args) -> Task & { return attach(TaskAccessType::READ_WRITE_CONCURRENT, args...); }

        template <typename... Args> requires detail::TaskSampleArgs<Args...>
        auto samples(Args const &... args) -> Task & { return attach(TaskAccessType::SAMPLE, args...); }

        template <typename... Args> requires detail::TaskSampleArgs<Args...>
        auto samples_writes(Args const &... args) -> Task & { return attach(TaskAccessType::SAMPLE_WRITE, args...); }

        template <typename... Args> requires detail::TaskSampleArgs<Args...>
        auto samples_writes_concurrent(Args const &... args) -> Task & { return attach(TaskAccessType::SAMPLE_WRITE_CONCURRENT, args...); }

        auto uses_queue(Queue target) -> Task &
        {
            queue = target;
            return *this;
        }

        /// Expose one view per level of the last image's declared mip slice.
        auto as_mip_array() -> Task &
        {
            if (attachments.empty() || attachments.back().type != TaskAttachmentType::IMAGE)
                throw std::invalid_argument("as_mip_array() requires an image attachment");
            attachments.back().value.image.per_mip = true;
            return *this;
        }

        [[nodiscard]] auto executes(std::move_only_function<void(TaskInterface)> action) -> Task
        {
            callback = std::move(action);
            return std::move(*this);
        }

      private:
        friend struct TaskGraph;
        std::string name;
        TaskType type;
        Queue queue = QUEUE_NONE;
        std::vector<TaskAttachmentInfo> attachments;
        std::move_only_function<void(TaskInterface)> callback;

        template <typename... Args>
        auto attach(TaskAccessType mode, Args const &... args) -> Task &
        {
            TaskAccess access{task_type_default_stage(type), mode};
            auto view_type = ImageViewType::MAX_ENUM;
            auto append = [&]<typename T>(T const & arg)
            {
                if constexpr (std::same_as<T, TaskStages>)
                    access.stage = arg;
                else if constexpr (std::same_as<T, ImageViewType>)
                    view_type = arg;
                else if constexpr (TaskBufferViewOrTaskBuffer<T>)
                    attachments.emplace_back(TaskBufferAttachmentInfo{.task_access = access, .view = arg});
                else if constexpr (TaskBlasViewOrTaskBlas<T>)
                    attachments.emplace_back(TaskBlasAttachmentInfo{.task_access = access, .view = arg});
                else if constexpr (TaskTlasViewOrTaskTlas<T>)
                    attachments.emplace_back(TaskTlasAttachmentInfo{.task_access = access, .view = arg});
                else if constexpr (TaskImageViewOrTaskImage<T>)
                    attachments.emplace_back(TaskImageAttachmentInfo{.task_access = access, .view = arg, .view_type = view_type});
            };
            (append(args), ...);
            return *this;
        }
    };

    inline auto RasterTask(std::string_view name) -> Task { return Task{name, TaskType::RASTER}; }
    inline auto ComputeTask(std::string_view name) -> Task { return Task{name, TaskType::COMPUTE}; }
    inline auto AccelerationStructureBuildTask(std::string_view name) -> Task { return Task{name, TaskType::ACCELERATION_STRUCTURE_BUILD}; }
    inline auto RayTracingTask(std::string_view name) -> Task { return Task{name, TaskType::RAY_TRACING}; }
    inline auto TransferTask(std::string_view name) -> Task { return Task{name, TaskType::TRANSFER}; }

    struct TaskBufferClearInfo
    {
        TaskBufferView buffer = {};
        u64 offset = {};
        u64 size = ~0ull; // default clears all
        u32 clear_value = {};
        Queue queue = QUEUE_NONE;
        std::string_view name = {};
    };

    struct TaskImageClearInfo
    {
        TaskImageView view = {};
        ClearValue clear_value = std::array{0u, 0u, 0u, 0u};
        Queue queue = QUEUE_NONE;
        std::string_view name = {};
    };

    struct TaskBufferCopyInfo
    {
        TaskBufferView src_buffer = {};
        TaskBufferView dst_buffer = {};
        Queue queue = QUEUE_NONE;
        std::string_view name = {};
    };

    struct TaskImageCopyInfo
    {
        TaskImageView src_image = {};
        TaskImageView dst_image = {};
        Queue queue = QUEUE_NONE;
        std::string_view name = {};
    };

    struct ImplTaskGraph;

    struct TaskGraph : ManagedPtr<TaskGraph, ImplTaskGraph *>
    {
        TaskGraph() = default;

        DAXA_EXPORT_CXX TaskGraph(TaskGraphInfo const & info);
        DAXA_EXPORT_CXX ~TaskGraph();

        DAXA_EXPORT_CXX auto register_buffer(ExternalTaskBuffer const & buffer) -> TaskBufferView;
        DAXA_EXPORT_CXX auto register_blas(ExternalTaskBlas const & blas) -> TaskBlasView;
        DAXA_EXPORT_CXX auto register_tlas(ExternalTaskTlas const & tlas) -> TaskTlasView;
        DAXA_EXPORT_CXX auto register_image(ExternalTaskImage const & image) -> TaskImageView;

        DAXA_EXPORT_CXX auto create_task_buffer(TaskBufferInfo info) -> TaskBufferView;
        /// Also declare a BLAS read in every task that traverses a TLAS referencing it.
        /// The graph cannot infer that lifetime from the GPU address stored in the instance.
        DAXA_EXPORT_CXX auto create_task_blas(TaskBlasInfo info) -> TaskBlasView;
        DAXA_EXPORT_CXX auto create_task_tlas(TaskTlasInfo info) -> TaskTlasView;
        DAXA_EXPORT_CXX auto create_task_image(TaskImageInfo info) -> TaskImageView;

        DAXA_EXPORT_CXX auto task_buffer_info(TaskBufferView const & task_buffer) -> TaskBufferInfo;
        DAXA_EXPORT_CXX auto task_blas_info(TaskBlasView const & task_blas) -> TaskBlasInfo;
        DAXA_EXPORT_CXX auto task_tlas_info(TaskTlasView const & task_tlas) -> TaskTlasInfo;
        DAXA_EXPORT_CXX auto task_image_info(TaskImageView const & task_image) -> TaskImageInfo;

        DAXA_EXPORT_CXX void clear_buffer(TaskBufferClearInfo const & info);
        DAXA_EXPORT_CXX void clear_image(TaskImageClearInfo const & info);

        DAXA_EXPORT_CXX void copy_buffer_to_buffer(TaskBufferCopyInfo const & info);
        DAXA_EXPORT_CXX void copy_image_to_image(TaskImageCopyInfo const & info);

        void add_task(Task task);

        DAXA_EXPORT_CXX void submit(TaskSubmitInfo const & info);
        DAXA_EXPORT_CXX void present(TaskPresentInfo const & info);

        // TODO: make move only. Return ExecutableTaskGraph.
        DAXA_EXPORT_CXX void complete(TaskCompleteInfo const & info);

        /// Submits asynchronously. Wait on the returned execution before reading results on the CPU.
        DAXA_EXPORT_CXX auto execute(ExecutionInfo const & info) -> TaskGraphExecution;

        // Alternative to clear_buffer and clear_image, these functions are only for persistent resources and they can only be called AFTER recording.
        // Persistent buffers and images are zeroed before first use. BLAS/TLAS must be built explicitly.
        DAXA_EXPORT_CXX void request_persistent_buffer_clear(TaskBufferView const & task_buffer);
        DAXA_EXPORT_CXX void request_persistent_image_clear(TaskImageView const & task_image);

        DAXA_EXPORT_CXX auto get_resource_memory_block_size() -> usize;

      protected:
        template <typename T, typename H_T>
        friend struct ManagedPtr;
        DAXA_EXPORT_CXX static auto inc_refcnt(ImplHandle const * object) -> u64;
        DAXA_EXPORT_CXX static auto dec_refcnt(ImplHandle const * object) -> u64;
    };

} // namespace hatsune
