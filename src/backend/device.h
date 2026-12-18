#ifndef __DAXA_DEVICE_H__
#define __DAXA_DEVICE_H__

#include "types.h"
#include "sync.h"
#include "gpu_resources.h"
#include "command_recorder.h"
#include "swapchain.h"

typedef struct
{
    daxa_QueueType type;
    daxa_u32 index;
} daxa_Queue;

static daxa_Queue const DAXA_QUEUE_MAIN = {DAXA_QUEUE_TYPE_MAIN, 0};
static daxa_Queue const DAXA_QUEUE_COMPUTE_0 = {DAXA_QUEUE_TYPE_COMPUTE, 0};
static daxa_Queue const DAXA_QUEUE_COMPUTE_1 = {DAXA_QUEUE_TYPE_COMPUTE, 1};
static daxa_Queue const DAXA_QUEUE_COMPUTE_2 = {DAXA_QUEUE_TYPE_COMPUTE, 2};
static daxa_Queue const DAXA_QUEUE_COMPUTE_3 = {DAXA_QUEUE_TYPE_COMPUTE, 3};
static daxa_Queue const DAXA_QUEUE_TRANSFER_0 = {DAXA_QUEUE_TYPE_TRANSFER, 0};
static daxa_Queue const DAXA_QUEUE_TRANSFER_1 = {DAXA_QUEUE_TYPE_TRANSFER, 1};

typedef struct
{
    daxa_Queue queue;
    uint64_t index;
} daxa_QueueSubmitIndexPair;

typedef struct
{
    daxa_Queue queue;
    daxa_ExecutableCommandList const * command_lists;
    uint64_t command_list_count;
    daxa_BinarySemaphore const * wait_binary_semaphores;
    uint64_t wait_binary_semaphore_count;
    daxa_BinarySemaphore const * signal_binary_semaphores;
    uint64_t signal_binary_semaphore_count;
    daxa_TimelinePair const * wait_timeline_semaphores;
    uint64_t wait_timeline_semaphore_count;
    daxa_TimelinePair const * signal_timeline_semaphores;
    uint64_t signal_timeline_semaphore_count;
    daxa_QueueSubmitIndexPair const * wait_queue_submit_indices;
    uint64_t wait_queue_submit_indices_count;
} daxa_CommandSubmitInfo;

static daxa_CommandSubmitInfo const DAXA_DEFAULT_COMMAND_SUBMIT_INFO = DAXA_ZERO_INIT;

typedef struct
{
    daxa_BinarySemaphore const * wait_binary_semaphores;
    uint64_t wait_binary_semaphore_count;
    daxa_Swapchain swapchain;
    daxa_Queue queue;
} daxa_PresentInfo;

static daxa_PresentInfo const DAXA_DEFAULT_PRESENT_INFO = DAXA_ZERO_INIT;

typedef struct
{
    daxa_Queue queue;
    uint64_t queue_submit_index;
    uint64_t timeout;
} daxa_WaitOnSubmitInfo;

static daxa_WaitOnSubmitInfo const DAXA_DEFAULT_WAIT_ON_SUBMIT_INFO = {
    .queue = DAXA_ZERO_INIT,
    .queue_submit_index = DAXA_ZERO_INIT,
    .timeout = ~0ull,
};

typedef struct
{
    daxa_BufferInfo buffer_info;
    daxa_MemoryBlock * memory_block;
    size_t offset;
} daxa_MemoryBlockBufferInfo;

static daxa_MemoryBlockBufferInfo const DAXA_DEFAULT_MEMORY_BLOCK_BUFFER_INFO = DAXA_ZERO_INIT;

typedef struct
{
    daxa_ImageInfo image_info;
    daxa_MemoryBlock * memory_block;
    size_t offset;
} daxa_MemoryBlockImageInfo;

static daxa_MemoryBlockImageInfo const DAXA_DEFAULT_MEMORY_BLOCK_IMAGE_INFO = DAXA_ZERO_INIT;

typedef struct
{
    daxa_TlasInfo tlas_info;
    daxa_BufferId buffer;
    uint64_t offset;
} daxa_BufferTlasInfo;

static daxa_BufferTlasInfo const DAXA_DEFAULT_BUFFER_TLAS_INFO = DAXA_ZERO_INIT;

typedef struct
{
    daxa_BlasInfo blas_info;
    daxa_BufferId buffer;
    uint64_t offset;
} daxa_BufferBlasInfo;

static daxa_BufferBlasInfo const DAXA_DEFAULT_BUFFER_BLAS_INFO = DAXA_ZERO_INIT;

typedef struct
{
    uint64_t acceleration_structure_size;
    uint64_t update_scratch_size;
    uint64_t build_scratch_size;
} daxa_AccelerationStructureBuildSizesInfo;

typedef struct
{
    daxa_BufferId buffer;
    daxa_u64 size;
    daxa_Bool8 block_allocated;
} daxa_BufferIdDeviceMemorySizePair;

typedef struct
{
    daxa_ImageId image;
    daxa_u64 size;
    daxa_Bool8 block_allocated;
} daxa_ImageIdDeviceMemorySizePair;

typedef struct
{
    daxa_TlasId tlas;
    daxa_u64 size;
    // NOTE: All tlas are aliased allocations into buffers
} daxa_TlasIdDeviceMemorySizePair;

typedef struct
{
    daxa_BlasId blas;
    daxa_u64 size;
    // NOTE: All tlas are aliased allocations into buffers
} daxa_BlasIdDeviceMemorySizePair;

typedef struct
{
    daxa_MemoryBlock handle;
    daxa_u64 size;
} daxa_MemoryBlockDeviceMemorySizePair;

typedef struct
{
    daxa_u64 total_device_memory_use;
    daxa_u64 total_buffer_device_memory_use;
    daxa_u64 total_image_device_memory_use;
    daxa_u64 total_aliased_tlas_device_memory_use;
    daxa_u64 total_aliased_blas_device_memory_use;
    daxa_u64 total_memory_block_device_memory_use;
    daxa_u32 buffer_count;
    daxa_u32 image_count;
    daxa_u32 tlas_count;
    daxa_u32 blas_count;
    daxa_u32 memory_block_count;
    daxa_BufferIdDeviceMemorySizePair * buffer_list;
    daxa_ImageIdDeviceMemorySizePair * image_list;
    daxa_TlasIdDeviceMemorySizePair * tlas_list;
    daxa_BlasIdDeviceMemorySizePair * blas_list;
    daxa_MemoryBlockDeviceMemorySizePair * memory_block_list;
} daxa_DeviceMemoryReport;

static daxa_DeviceMemoryReport const DAXA_DEFAULT_DEVICE_MEMORY_REPORT_INFO = DAXA_ZERO_INIT;

typedef enum
{
    DAXA_MEMORY_TO_IMAGE_COPY_FLAG_NONE = 0x0,
    DAXA_MEMORY_TO_IMAGE_COPY_FLAG_MEMCPY = 0x1,
} daxa_MemoryImageCopyFlagBits;

typedef struct
{
    daxa_MemoryImageCopyFlagBits flags;
    uint8_t const * memory_ptr;
    daxa_ImageId image;
    daxa_ImageArraySlice image_slice;
    VkOffset3D image_offset;
    VkExtent3D image_extent;

} daxa_MemoryToImageCopyInfo;

static daxa_MemoryToImageCopyInfo const DAXA_DEFAULT_MEMORY_TO_IMAGE_COPY_INFO = DAXA_ZERO_INIT;

typedef struct
{
    daxa_MemoryImageCopyFlagBits flags;
    daxa_ImageId image;
    daxa_ImageArraySlice image_slice;
    VkOffset3D image_offset;
    VkExtent3D image_extent;
    uint8_t * memory_ptr;
} daxa_ImageToMemoryCopyInfo;

static daxa_ImageToMemoryCopyInfo const DAXA_DEFAULT_IMAGE_TO_MEMORY_COPY_INFO = DAXA_ZERO_INIT;

typedef struct
{
    daxa_ImageId image;
    daxa_ImageLayoutOperation layout_operation;
} daxa_HostImageLayoutOperationInfo;

static daxa_HostImageLayoutOperationInfo const DAXA_DEFAULT_HOST_IMAGE_LAYOUT_OPERATION_INFO = DAXA_ZERO_INIT;

typedef struct
{
    daxa_BufferId buffer;
    daxa_u64 offset;
} daxa_BufferOffsetPair;

static daxa_BufferOffsetPair const DAXA_DEFAULT_BUFFER_OFFSET_PAIR_INFO = DAXA_ZERO_INIT;

typedef struct
{
    daxa_NativeWindowInfo native_window_info;
    // Leave this span completely empty for daxa to select a surface format.
    // For each preferred format, set color space to VK_COLOR_SPACE_MAX_ENUM_KHR for daxa to select it.
    daxa_SpanToConst(VkSurfaceFormatKHR) preferred_formats;
} daxa_ChooseSwapchainSurfaceFormatInfo;

static daxa_ChooseSwapchainSurfaceFormatInfo const DAXA_DEFAULT_CHOOSE_SWAPCHAIN_SURFACE_INFO = DAXA_ZERO_INIT;

DAXA_NO_DISCARD daxa_Result
daxa_dvc_device_memory_report(daxa_Device device, daxa_DeviceMemoryReport * report);
DAXA_NO_DISCARD VkMemoryRequirements
daxa_dvc_buffer_memory_requirements(daxa_Device device, daxa_BufferInfo const * info);
DAXA_NO_DISCARD VkMemoryRequirements
daxa_dvc_image_memory_requirements(daxa_Device device, daxa_ImageInfo const * info);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_memory(daxa_Device device, daxa_MemoryBlockInfo const * info, daxa_MemoryBlock * out_memory_block);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_get_tlas_build_sizes(daxa_Device device, daxa_TlasBuildInfo const * build_info, daxa_AccelerationStructureBuildSizesInfo * out);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_get_blas_build_sizes(daxa_Device device, daxa_BlasBuildInfo const * build_info, daxa_AccelerationStructureBuildSizesInfo * out);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_buffer(daxa_Device device, daxa_BufferInfo const * info, daxa_BufferId * out_id);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_image(daxa_Device device, daxa_ImageInfo const * info, daxa_ImageId * out_id);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_buffer_from_memory_block(daxa_Device device, daxa_MemoryBlockBufferInfo const * info, daxa_BufferId * out_id);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_image_from_block(daxa_Device device, daxa_MemoryBlockImageInfo const * info, daxa_ImageId * out_id);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_image_view(daxa_Device device, daxa_ImageViewInfo const * info, daxa_ImageViewId * out_id);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_sampler(daxa_Device device, daxa_SamplerInfo const * info, daxa_SamplerId * out_id);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_tlas(daxa_Device device, daxa_TlasInfo const * info, daxa_TlasId * out_id);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_blas(daxa_Device device, daxa_BlasInfo const * info, daxa_BlasId * out_id);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_tlas_from_buffer(daxa_Device device, daxa_BufferTlasInfo const * info, daxa_TlasId * out_id);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_blas_from_buffer(daxa_Device device, daxa_BufferBlasInfo const * info, daxa_BlasId * out_id);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_inc_refcnt_buffer(daxa_Device device, daxa_BufferId buffer);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_inc_refcnt_image(daxa_Device device, daxa_ImageId image);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_inc_refcnt_image_view(daxa_Device device, daxa_ImageViewId image_view);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_inc_refcnt_sampler(daxa_Device device, daxa_SamplerId sampler);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_inc_refcnt_tlas(daxa_Device device, daxa_TlasId tlas);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_inc_refcnt_blas(daxa_Device device, daxa_BlasId blas);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_destroy_buffer(daxa_Device device, daxa_BufferId buffer);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_destroy_image(daxa_Device device, daxa_ImageId image);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_destroy_image_view(daxa_Device device, daxa_ImageViewId image_view);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_destroy_sampler(daxa_Device device, daxa_SamplerId sampler);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_destroy_tlas(daxa_Device device, daxa_TlasId tlas);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_destroy_blas(daxa_Device device, daxa_BlasId blas);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_info_buffer(daxa_Device device, daxa_BufferId buffer, daxa_BufferInfo * out_info);
daxa_Result
daxa_dvc_info_image(daxa_Device device, daxa_ImageId image, daxa_ImageInfo * out_info);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_info_image_view(daxa_Device device, daxa_ImageViewId image_view, daxa_ImageViewInfo * out_info);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_info_sampler(daxa_Device device, daxa_SamplerId sampler, daxa_SamplerInfo * out_info);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_info_tlas(daxa_Device device, daxa_TlasId acceleration_structure, daxa_TlasInfo * out_info);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_info_blas(daxa_Device device, daxa_BlasId acceleration_structure, daxa_BlasInfo * out_info);

daxa_Bool8
daxa_dvc_is_buffer_valid(daxa_Device device, daxa_BufferId buffer);
daxa_Bool8
daxa_dvc_is_image_valid(daxa_Device device, daxa_ImageId image);
daxa_Bool8
daxa_dvc_is_image_view_valid(daxa_Device device, daxa_ImageViewId image_view);
daxa_Bool8
daxa_dvc_is_sampler_valid(daxa_Device device, daxa_SamplerId sampler);
daxa_Bool8
daxa_dvc_is_tlas_valid(daxa_Device device, daxa_TlasId tlas);
daxa_Bool8
daxa_dvc_is_blas_valid(daxa_Device device, daxa_BlasId blas);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_get_vk_buffer(daxa_Device device, daxa_BufferId buffer, VkBuffer * out_vk_handle);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_get_vk_image(daxa_Device device, daxa_ImageId image, VkImage * out_vk_handle);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_get_vk_image_view(daxa_Device device, daxa_ImageViewId image_view, VkImageView * out_vk_handle);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_get_vk_sampler(daxa_Device device, daxa_SamplerId sampler, VkSampler * out_vk_handle);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_get_vk_tlas(daxa_Device device, daxa_TlasId tlas, VkAccelerationStructureInstanceKHR * out_vk_handle);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_get_vk_blas(daxa_Device device, daxa_BlasId blas, VkAccelerationStructureInstanceKHR * out_vk_handle);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_buffer_device_address(daxa_Device device, daxa_BufferId buffer, daxa_DeviceAddress * out_addr);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_buffer_host_address(daxa_Device device, daxa_BufferId buffer, void ** out_addr);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_tlas_device_address(daxa_Device device, daxa_TlasId tlas, daxa_DeviceAddress * out_addr);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_blas_device_address(daxa_Device device, daxa_BlasId blas, daxa_DeviceAddress * out_addr);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_buffer_device_address_to_buffer(daxa_Device device, daxa_DeviceAddress address, daxa_BufferOffsetPair * out_buffer_offset_pair);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_swapchain(daxa_Device device, daxa_SwapchainInfo const * info, daxa_Swapchain * out_swapchain);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_command_recorder(daxa_Device device, daxa_CommandRecorderInfo const * info, daxa_CommandRecorder * out_command_list);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_binary_semaphore(daxa_Device device, daxa_BinarySemaphoreInfo const * info, daxa_BinarySemaphore * out_binary_semaphore);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_timeline_semaphore(daxa_Device device, daxa_TimelineSemaphoreInfo const * info, daxa_TimelineSemaphore * out_timeline_semaphore);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_event(daxa_Device device, daxa_EventInfo const * info, daxa_Event * out_event);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_create_timeline_query_pool(daxa_Device device, daxa_TimelineQueryPoolInfo const * info, daxa_TimelineQueryPool * out_timeline_query_pool);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_copy_memory_to_image(daxa_Device device, daxa_MemoryToImageCopyInfo const * info);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_copy_image_to_memory(daxa_Device device, daxa_ImageToMemoryCopyInfo const * info);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_image_layout_operation(daxa_Device device, daxa_HostImageLayoutOperationInfo const * info);

daxa_Result
daxa_dvc_get_vk_queue(daxa_Device self, daxa_Queue queue, VkQueue* vk_queue, uint32_t* vk_queue_type_index);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_queue_wait_idle(daxa_Device device, daxa_Queue queue);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_queue_count(daxa_Device device, daxa_QueueType queue_type, daxa_u32 * out_value);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_wait_idle(daxa_Device device);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_submit_commands(daxa_Device device, daxa_CommandSubmitInfo const * info, daxa_u64 * out_submit_index);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_latest_submit_index(daxa_Device device, daxa_u64 * submit_index);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_oldest_pending_submit_index(daxa_Device device, daxa_u64 * submit_index);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_latest_queue_submit_index(daxa_Device device, daxa_Queue queue, daxa_u64 * submit_index);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_wait_on_submit(daxa_Device device, daxa_WaitOnSubmitInfo const * info);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_present_frame(daxa_Device device, daxa_PresentInfo const * info);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_collect_garbage(daxa_Device device);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_get_calibrated_timestamps(daxa_Device device, uint64_t * out_device_timestamp, uint64_t * out_host_timestamp, uint64_t * out_max_deviation);

DAXA_NO_DISCARD daxa_Result
daxa_dvc_report_supported_present_modes(daxa_Device device, daxa_NativeWindowInfo native_window, uint32_t * out_present_mode_count, VkPresentModeKHR * out_present_modes);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_report_supported_image_formats(daxa_Device device, daxa_NativeWindowInfo native_window, uint32_t * out_format_count, VkSurfaceFormatKHR * out_formats);
DAXA_NO_DISCARD daxa_Result
daxa_dvc_choose_swapchain_surface_format(
    daxa_Device device,
    daxa_ChooseSwapchainSurfaceFormatInfo const * info,
    VkSurfaceFormatKHR * out_format);

#endif // #ifndef __DAXA_DEVICE_H__
