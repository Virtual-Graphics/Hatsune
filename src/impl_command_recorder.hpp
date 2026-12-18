#pragma once

#include "impl_core.hpp"

#include <hatsune/command_recorder.hpp>
#include <mutex>

using namespace hatsune;

static inline constexpr usize MAX_COMMAND_POOLS = 128u;

static inline constexpr usize COMMAND_RECORDER_BARRIER_MAX_BATCH_SIZE = 16u;
static inline constexpr usize COMMAND_LIST_COLOR_ATTACHMENT_MAX = 8u;

struct ImplTransientCommandArena
{
    VkCommandPool vk_command_pool = {};
    VkCommandBuffer vk_command_buffer = {};
    QueueType queue_type = {};
    u32 vk_queue_type_index = {};

    /// TODO: Replace these with arena dynamic arrays
    /// TODO: Add Automatically growing memory arena (when writing this i like the idea of having a per device pool of slabs (maybe 1-128kib) that the arenas can source their memory from)
    std::vector<std::variant<BufferId, ImageId, ImageViewId, SamplerId>> deferred_destructions = {};
    std::vector<BufferId> used_buffers = {};
    std::vector<ImageId> used_images = {};
    std::vector<ImageViewId> used_image_views = {};
    std::vector<SamplerId> used_samplers = {};
    std::vector<TlasId> used_tlass = {};
    std::vector<BlasId> used_blass = {};
};

struct ImplTransientCommandArenas
{
    std::pair<std::array<ImplTransientCommandArena, MAX_COMMAND_POOLS>, u32> transient_command_arenas = {};
    std::array<std::deque<u32>, 3> available_arenas = {};
    std::mutex mtx = {};

    void initialize()
    {

    }

    void cleanup(VkDevice vk_device)
    {
        for (u32 i = 0; i < transient_command_arenas.second; ++i)
        {
            vkDestroyCommandPool(vk_device, transient_command_arenas.first[i].vk_command_pool, nullptr);
        }
    }

    auto get_arena(VkDevice vk_device, QueueType queue_type, u32 queue_type_index, ImplTransientCommandArena*& out, std::unique_lock<std::mutex>* lock = {}) -> BackendResult
    {
        std::unique_lock<std::mutex> local_lock = lock == nullptr ? std::unique_lock(mtx) : std::unique_lock<std::mutex>{};

        out = {};
        BackendResult result = BackendResult::SUCCESS;
        std::deque<u32>& available_command_pools = available_arenas[static_cast<u32>(queue_type)];

        if (available_command_pools.size() == 0)
        {
            // Get new Pool in array
            if (transient_command_arenas.second >= MAX_COMMAND_POOLS)
            {
                result = BackendResult::ERROR_EXCEEDED_MAX_COMMAND_POOLS;
            }
            if (result != BackendResult::SUCCESS)
                return result;
            u32 const command_arena_index = transient_command_arenas.second++;
            ImplTransientCommandArena& transient_cmd_arena = transient_command_arenas.first[command_arena_index];
            defer
            {
                if (result != BackendResult::SUCCESS)
                {
                    --transient_command_arenas.second;
                }
            };

            // Create Command Pool
            VkCommandPoolCreateInfo const vk_command_pool_create_info{
                .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                .pNext = nullptr,
                .flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
                .queueFamilyIndex = queue_type_index,
            };
            result = static_cast<BackendResult>(vkCreateCommandPool(vk_device, &vk_command_pool_create_info, nullptr, &transient_cmd_arena.vk_command_pool));
            if (result != BackendResult::SUCCESS)
                return result;
            defer
            {
                if (result != BackendResult::SUCCESS)
                {
                    vkDestroyCommandPool(vk_device, transient_cmd_arena.vk_command_pool, nullptr);
                }
            };

            // Create Command Buffer
            VkCommandBufferAllocateInfo const vk_command_buffer_allocate_info{
                .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                .pNext = nullptr,
                .commandPool = transient_cmd_arena.vk_command_pool,
                .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                .commandBufferCount = 1u,
            };
            result = static_cast<BackendResult>(vkAllocateCommandBuffers(vk_device, &vk_command_buffer_allocate_info, &transient_cmd_arena.vk_command_buffer));
            if (result != BackendResult::SUCCESS)
                return result;

            transient_cmd_arena.queue_type = queue_type;
            transient_cmd_arena.vk_queue_type_index = queue_type_index;

            // Append pool to available list
            available_command_pools.push_back(command_arena_index);
        }

        // Determine command pool and buffer index and fill the out variable
        u32 const command_arena_index = available_command_pools.back();
        available_command_pools.pop_back();
        out = &transient_command_arenas.first[command_arena_index];

        return result;
    }

    auto retire_arena(VkDevice vk_device, ImplTransientCommandArena * cmd_arena, std::unique_lock<std::mutex>* lock = {}) -> BackendResult
    {
        std::unique_lock<std::mutex> local_lock = lock == nullptr ? std::unique_lock(mtx) : std::unique_lock<std::mutex>{};
        BackendResult result = BackendResult::SUCCESS;

        u32 const cmd_arena_index = static_cast<u32>(cmd_arena - transient_command_arenas.first.data());

        result = static_cast<BackendResult>(vkResetCommandPool(vk_device, cmd_arena->vk_command_pool, {}));
        if (result != BackendResult::SUCCESS)
            return result;

        cmd_arena->used_buffers.clear();
        cmd_arena->used_images.clear();
        cmd_arena->used_image_views.clear();
        cmd_arena->used_samplers.clear();
        cmd_arena->used_tlass.clear();
        cmd_arena->used_blass.clear();
        cmd_arena->deferred_destructions.clear();

        available_arenas[static_cast<u32>(cmd_arena->queue_type)].push_front(cmd_arena_index);

        return result;
    }
};

struct hatsune::ImplCommandRecorder final : ImplHandle
{
    ImplDevice * device = {};
    bool in_renderpass = {};
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    CommandRecorderInfo info = {};
    std::array<VkMemoryBarrier2, COMMAND_RECORDER_BARRIER_MAX_BATCH_SIZE> memory_barrier_batch = {};
    std::array<VkImageMemoryBarrier2, COMMAND_RECORDER_BARRIER_MAX_BATCH_SIZE> image_barrier_batch = {};
    usize image_barrier_batch_count = {};
    usize memory_barrier_batch_count = {};
    // Recording only needs this snapshot, not a borrowed pointer to the pipeline wrapper.
    struct BoundPipeline
    {
        VkPipelineBindPoint bind_point = VK_PIPELINE_BIND_POINT_MAX_ENUM;
        u32 push_data_size = {};
        u64 sbt_id = {};
        bool mesh = {};
    } current_pipeline;

    ImplTransientCommandArena* command_arena = {};

    static void zero_ref_callback(ImplHandle const * handle);
};

struct hatsune::ImplExecutableCommandList final : ImplHandle
{
    ImplDevice * device = {};
    CommandRecorderInfo info = {};
    ImplTransientCommandArena* command_arena = {};

    static void zero_ref_callback(ImplHandle const * handle);
};
