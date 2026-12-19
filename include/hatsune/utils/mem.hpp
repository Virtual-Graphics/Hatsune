#pragma once

#include <hatsune/core.hpp>
#include <hatsune/device.hpp>

#include <cstring>
#include <deque>
#include <memory>
#include <type_traits>

namespace hatsune
{
    struct RingBufferInfo
    {
        Device device = {};
        u32 capacity = 1 << 25;
        bool prefer_device_memory = true;
        std::string name = {};
    };

    using TransferMemoryPoolInfo = RingBufferInfo;

    /// @brief Ring buffer based transfer memory allocator for easy and efficient cpu gpu communication.
    struct RingBuffer
    {
        RingBuffer(RingBufferInfo a_info);
        RingBuffer(RingBuffer && other);
        RingBuffer & operator=(RingBuffer && other);
        ~RingBuffer();

        struct Allocation
        {
            hatsune::DeviceAddress device_address = {};
            void * host_address = {};
            u32 buffer_offset = {};
            usize size = {};
        };
        /// Nonblocking. Returns nullopt for zero size/alignment or insufficient contiguous space.
        auto allocate(u32 size, u32 alignment_requirement = 16) -> std::optional<Allocation>;

        template <typename T>
            requires std::is_trivially_copyable_v<T>
        auto allocate_fill(T const & value, u32 alignment_requirement = alignof(T)) -> std::optional<Allocation>
        {
            static_assert(sizeof(T) <= UINT32_MAX);
            auto allocation = allocate(sizeof(T), alignment_requirement);
            if (allocation)
                std::memcpy(allocation->host_address, std::addressof(value), sizeof(T));
            return allocation;
        }

        auto buffer() const -> hatsune::BufferId;
        /// THREADSAFETY:
        /// * reference MUST NOT be read after the object is destroyed.
        /// @return reference to info of object.
        auto info() const -> RingBufferInfo const &;

        /// Call after submitting the last consumer of the current batch. Its bytes (including
        /// padding) remain reserved until all queues reach their submit indices at this call.
        /// Allocations made after this call belong to a new, independent batch.
        void reuse_memory_after_pending_submits();

      private:
        void swap(RingBuffer & other);
        void reclaim_memory();
        struct Batch
        {
            FixedList<std::pair<Queue, u64>, MAX_TOTAL_QUEUE_COUNT> submissions = {};
            u32 size = {};
        };

        RingBufferInfo m_info = {};
        std::deque<Batch> pending = {};
        u32 unsubmitted_size = {};
        BufferId m_buffer = {};
        hatsune::DeviceAddress buffer_device_address = {};
        void * buffer_host_address = {};
        u32 claimed_start = {};
        u32 claimed_size = {};
    };

    using TransferMemoryPool = RingBuffer;
} // namespace hatsune
