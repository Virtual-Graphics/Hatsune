#include "impl_core.hpp"

#include "impl_command_recorder.hpp"
#include "sbt_layout.hpp"

#include <utility>

#include "impl_sync.hpp"
#include "impl_device.hpp"
#include "impl_instance.hpp"

/// --- Begin Helpers ---

static auto recording(ImplCommandRecorder * self) -> ImplCommandRecorder *
{
    if (!self || !self->command_arena)
        check_result(BackendResult::ERROR_CMD_LIST_ALREADY_COMPLETED, "command recorder is empty or has been completed");
    return self;
}

static void flush_barriers(ImplCommandRecorder * self);

// DO NOT VALIDATE RENDER PASS COMMANDS
// VALIDATING THE START OF A RENDERPASS SHOULD ALWAYS BE ENOUGH!
auto validate_queue_type(QueueType recorder_qf, QueueType command_qf) -> BackendResult
{
    BackendResult result = BackendResult::SUCCESS;
    bool const main_on_transfer = command_qf == QueueType::MAIN && recorder_qf == QueueType::TRANSFER;
    bool const comp_on_transfer = command_qf == QueueType::COMPUTE && recorder_qf == QueueType::TRANSFER;
    bool const main_on_comp = command_qf == QueueType::MAIN && recorder_qf == QueueType::COMPUTE;
    result = main_on_transfer ? BackendResult::ERROR_MAIN_TYPE_CMD_ON_TRANSFER_QUEUE_RECORDER : result;
    result = comp_on_transfer ? BackendResult::ERROR_COMPUTE_TYPE_CMD_ON_TRANSFER_QUEUE_RECORDER : result;
    result = main_on_comp ? BackendResult::ERROR_MAIN_TYPE_CMD_ON_COMPUTE_QUEUE_RECORDER : result;
    return result;
}

auto get_vk_image_memory_barrier(ImageBarrierInfo const & image_barrier, ImageMipArraySlice const & image_slice, VkImage vk_image, VkImageAspectFlags aspect_flags) -> VkImageMemoryBarrier2
{
    return VkImageMemoryBarrier2{
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .pNext = nullptr,
        .srcStageMask = image_barrier.src_access.stages.data,
        .srcAccessMask = image_barrier.src_access.type.data,
        .dstStageMask = image_barrier.dst_access.stages.data,
        .dstAccessMask = image_barrier.dst_access.type.data,
        .oldLayout = image_barrier.layout_operation == ImageLayoutOperation::TO_GENERAL ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL,
        .newLayout = image_barrier.layout_operation == ImageLayoutOperation::TO_PRESENT_SRC ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_GENERAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = vk_image,
        .subresourceRange = make_subresource_range(image_slice, aspect_flags),
    };
}

auto get_vk_memory_barrier(BarrierInfo const & memory_barrier) -> VkMemoryBarrier2
{
    return VkMemoryBarrier2{
        .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
        .pNext = nullptr,
        .srcStageMask = memory_barrier.src_access.stages.data,
        .srcAccessMask = memory_barrier.src_access.type.data,
        .dstStageMask = memory_barrier.dst_access.stages.data,
        .dstAccessMask = memory_barrier.dst_access.type.data,
    };
}

auto get_vk_dependency_info(
    std::vector<VkImageMemoryBarrier2> const & vk_image_memory_barriers,
    std::vector<VkMemoryBarrier2> const & vk_memory_barriers) -> VkDependencyInfo
{
    return VkDependencyInfo{
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .pNext = nullptr,
        .dependencyFlags = {},
        .memoryBarrierCount = static_cast<u32>(vk_memory_barriers.size()),
        .pMemoryBarriers = vk_memory_barriers.data(),
        .bufferMemoryBarrierCount = 0,
        .pBufferMemoryBarriers = nullptr,
        .imageMemoryBarrierCount = static_cast<u32>(vk_image_memory_barriers.size()),
        .pImageMemoryBarriers = vk_image_memory_barriers.data(),
    };
}

template <typename Id>
static void track(ImplCommandRecorder * self, Id id)
{
    if constexpr (std::same_as<Id, BufferId>)
    {
        if (!self->device->gpu_sro_table.buffer_slots.is_id_valid(id))
            check_result(BackendResult::INVALID_BUFFER_ID, "invalid buffer used by command recorder");
        self->command_arena->used_buffers.push_back(id);
    }
    if constexpr (std::same_as<Id, ImageId>)
    {
        if (!self->device->gpu_sro_table.image_slots.is_id_valid(id))
            check_result(BackendResult::INVALID_IMAGE_ID, "invalid image used by command recorder");
        self->command_arena->used_images.push_back(id);
    }
    if constexpr (std::same_as<Id, ImageViewId>)
    {
        if (!self->device->gpu_sro_table.image_slots.is_id_valid(id))
            check_result(BackendResult::INVALID_IMAGE_VIEW_ID, "invalid image_view used by command recorder");
        self->command_arena->used_image_views.push_back(id);
    }
    if constexpr (std::same_as<Id, SamplerId>)
    {
        if (!self->device->gpu_sro_table.sampler_slots.is_id_valid(id))
            check_result(BackendResult::INVALID_SAMPLER_ID, "invalid sampler used by command recorder");
        self->command_arena->used_samplers.push_back(id);
    }
    if constexpr (std::same_as<Id, TlasId>)
    {
        if (!self->device->gpu_sro_table.tlas_slots.is_id_valid(id))
            check_result(BackendResult::INVALID_TLAS_ID, "invalid tlas used by command recorder");
        self->command_arena->used_tlass.push_back(id);
    }
    if constexpr (std::same_as<Id, BlasId>)
    {
        if (!self->device->gpu_sro_table.blas_slots.is_id_valid(id))
            check_result(BackendResult::INVALID_BLAS_ID, "invalid blas used by command recorder");
        self->command_arena->used_blass.push_back(id);
    }
}

static auto vk_offset(Offset3D v) -> VkOffset3D { return {v.x, v.y, v.z}; }
static auto vk_extent(Extent3D v) -> VkExtent3D { return {v.x, v.y, v.z}; }
static auto vk_rect(Rect2D v) -> VkRect2D { return {{v.x, v.y}, {v.width, v.height}}; }

static auto vk_clear_value(ClearValue const & value) -> VkClearValue
{
    VkClearValue result{};
    std::visit([&](auto const & v) {
        using T = std::remove_cvref_t<decltype(v)>;
        if constexpr (std::same_as<T, DepthValue>)
            result.depthStencil = {v.depth, v.stencil};
        else if constexpr (std::same_as<T, std::array<f32, 4>>)
            std::copy(v.begin(), v.end(), result.color.float32);
        else if constexpr (std::same_as<T, std::array<i32, 4>>)
            std::copy(v.begin(), v.end(), result.color.int32);
        else
            std::copy(v.begin(), v.end(), result.color.uint32);
    }, value);
    return result;
}

static void set_samples(ImplCommandRecorder * self, VkSampleCountFlagBits samples)
{
    auto const cmd = self->command_arena->vk_command_buffer;
    constexpr VkSampleMask mask[] = {~0u, ~0u};
    self->device->vkCmdSetRasterizationSamplesEXT(cmd, samples);
    self->device->vkCmdSetSampleMaskEXT(cmd, samples, mask);
}

void RenderCommandRecorder::set_rasterization_samples(RasterizationSamples info)
{
    auto * self = recording(internal);
    if (!self->device->vkCmdSetRasterizationSamplesEXT)
        check_result(BackendResult::ERROR_EXTENSION_NOT_PRESENT, "dynamic rasterization samples unavailable");
    flush_barriers(self);
    self->samples = static_cast<VkSampleCountFlagBits>(info);
    set_samples(self, self->samples);
}

void CommandRecorder::copy_buffer_to_buffer(BufferCopyInfo const & info)
{
    auto * self = recording(internal);
    flush_barriers(self);
    track(self, info.src_buffer);
    track(self, info.dst_buffer);
    VkBufferCopy const region{info.src_offset, info.dst_offset, info.size};
    auto const src_size = self->device->slot(info.src_buffer).info.size;
    auto const dst_size = self->device->slot(info.dst_buffer).info.size;
    if (info.src_offset > src_size || info.size > src_size - info.src_offset ||
        info.dst_offset > dst_size || info.size > dst_size - info.dst_offset)
        check_result(BackendResult::ERROR_COPY_OUT_OF_BOUNDS, "buffer copy exceeds source or destination");
    vkCmdCopyBuffer(
        self->command_arena->vk_command_buffer,
        self->device->hot_slot(info.src_buffer).vk_buffer,
        self->device->hot_slot(info.dst_buffer).vk_buffer,
        1,
        &region);
}

void CommandRecorder::copy_buffer_to_image(BufferImageCopyInfo const & info)
{
    auto * self = recording(internal);
    flush_barriers(self);
    track(self, info.src_buffer);
    track(self, info.dst_image);
    auto const & img_slot = self->device->slot(info.dst_image);
    VkBufferImageCopy const vk_buffer_image_copy{
        .bufferOffset = info.buffer_offset,
        // TODO(general): make sense of these parameters:
        .bufferRowLength = 0u,   // self->image_extent.x,
        .bufferImageHeight = 0u, // self->image_extent.y,
        .imageSubresource = make_subresource_layers(info.image_slice, img_slot.aspect_flags),
        .imageOffset = vk_offset(info.image_offset),
        .imageExtent = vk_extent(info.image_extent),
    };
    vkCmdCopyBufferToImage(
        self->command_arena->vk_command_buffer,
        self->device->hot_slot(info.src_buffer).vk_buffer,
        img_slot.vk_image,
        VK_IMAGE_LAYOUT_GENERAL,
        1,
        &vk_buffer_image_copy);
}

void CommandRecorder::copy_image_to_buffer(ImageBufferCopyInfo const & info)
{
    auto * self = recording(internal);
    flush_barriers(self);
    track(self, info.src_image);
    track(self, info.dst_buffer);
    auto const & img_slot = self->device->slot(info.src_image);
    VkBufferImageCopy const vk_buffer_image_copy{
        .bufferOffset = info.buffer_offset,
        // TODO(general): make sense of these parameters:
        .bufferRowLength = 0u,   // info.image_extent.x,
        .bufferImageHeight = 0u, // info.image_extent.y,
        .imageSubresource = make_subresource_layers(info.image_slice, img_slot.aspect_flags),
        .imageOffset = vk_offset(info.image_offset),
        .imageExtent = vk_extent(info.image_extent),
    };
    vkCmdCopyImageToBuffer(
        self->command_arena->vk_command_buffer,
        img_slot.vk_image,
        VK_IMAGE_LAYOUT_GENERAL,
        self->device->hot_slot(info.dst_buffer).vk_buffer,
        1,
        &vk_buffer_image_copy);
}

void CommandRecorder::copy_image_to_image(ImageCopyInfo const & info)
{
    auto * self = recording(internal);
    flush_barriers(self);
    track(self, info.src_image);
    track(self, info.dst_image);
    auto const & src_slot = self->device->slot(info.src_image);
    auto const & dst_slot = self->device->slot(info.dst_image);
    VkImageCopy const vk_image_copy{
        .srcSubresource = make_subresource_layers(info.src_slice, src_slot.aspect_flags),
        .srcOffset = vk_offset(info.src_offset),
        .dstSubresource = make_subresource_layers(info.dst_slice, dst_slot.aspect_flags),
        .dstOffset = vk_offset(info.dst_offset),
        .extent = vk_extent(info.extent),
    };
    vkCmdCopyImage(
        self->command_arena->vk_command_buffer,
        src_slot.vk_image,
        VK_IMAGE_LAYOUT_GENERAL,
        dst_slot.vk_image,
        VK_IMAGE_LAYOUT_GENERAL,
        1,
        &vk_image_copy);
}

void CommandRecorder::blit_image_to_image(ImageBlitInfo const & info)
{
    auto * self = recording(internal);
    flush_barriers(self);
    track(self, info.src_image);
    track(self, info.dst_image);
    auto const & src_slot = self->device->slot(info.src_image);
    auto const & dst_slot = self->device->slot(info.dst_image);
    VkImageBlit const vk_blit{
        .srcSubresource = make_subresource_layers(info.src_slice, src_slot.aspect_flags),
        .srcOffsets = {vk_offset(info.src_offsets[0]), vk_offset(info.src_offsets[1])},
        .dstSubresource = make_subresource_layers(info.dst_slice, dst_slot.aspect_flags),
        .dstOffsets = {vk_offset(info.dst_offsets[0]), vk_offset(info.dst_offsets[1])},
    };
    vkCmdBlitImage(
        self->command_arena->vk_command_buffer,
        src_slot.vk_image,
        VK_IMAGE_LAYOUT_GENERAL,
        dst_slot.vk_image,
        VK_IMAGE_LAYOUT_GENERAL,
        1,
        &vk_blit,
        static_cast<VkFilter>(info.filter));
}

void CommandRecorder::build_acceleration_structures(BuildAccelerationStructuresInfo const & info)
{
    auto * self = recording(internal);
    check_result(validate_queue_type(self->info.queue_type, QueueType::COMPUTE), "invalid queue for AS build");
    if (!(self->device->properties.implicit_features & ImplicitFeatureFlagBits::ACCELERATION_STRUCTURE))
        check_result(BackendResult::INVALID_WITHOUT_ENABLING_RAY_TRACING, "acceleration structures not enabled");
    if (info.tlas_build_infos.empty() && info.blas_build_infos.empty())
        return;
    for (auto const & tlas : info.tlas_build_infos)
    {
        track(self, tlas.dst_tlas);
        if (!tlas.src_tlas.is_empty())
            track(self, tlas.src_tlas);
    }
    for (auto const & blas : info.blas_build_infos)
    {
        track(self, blas.dst_blas);
        if (!blas.src_blas.is_empty())
            track(self, blas.src_blas);
    }
    flush_barriers(self);
    AccelerationStructureBuildBatch const batch{*self->device, info};
    std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges;
    ranges.reserve(batch.primitive_counts.size());
    for (auto count : batch.primitive_counts)
        ranges.push_back({.primitiveCount = count});
    std::vector<VkAccelerationStructureBuildRangeInfoKHR const *> starts;
    starts.reserve(batch.builds.size());
    for (auto const & build : batch.builds)
        starts.push_back(ranges.data() + (build.pGeometries - batch.geometries.data()));
    self->device->vkCmdBuildAccelerationStructuresKHR(self->command_arena->vk_command_buffer,
        static_cast<u32>(batch.builds.size()), batch.builds.data(), starts.data());
}

void CommandRecorder::clear_buffer(BufferClearInfo const & info)
{
    auto * self = recording(internal);
    flush_barriers(self);
    track(self, info.buffer);
    ImplBufferSlot const & dst_slot = self->device->slot(info.buffer);
    if (info.offset > dst_slot.info.size || info.size > dst_slot.info.size - info.offset)
        check_result(BackendResult::ERROR_COPY_OUT_OF_BOUNDS, "buffer clear exceeds destination");
    vkCmdFillBuffer(
        self->command_arena->vk_command_buffer,
        self->device->hot_slot(info.buffer).vk_buffer,
        static_cast<VkDeviceSize>(info.offset),
        static_cast<VkDeviceSize>(info.size),
        info.clear_value);
}

void CommandRecorder::clear_image(ImageClearInfo const & info)
{
    auto * self = recording(internal);
    flush_barriers(self);
    track(self, info.image);
    auto const & img_slot = self->device->slot(info.image);
    auto const depth_stencil = std::holds_alternative<DepthValue>(info.clear_value);
    if (depth_stencil != is_format_depth_stencil(img_slot.info.format))
        check_result(BackendResult::INVALID_CLEAR_VALUE, "clear value does not match image aspect");
    auto const range = make_subresource_range(info.slice, img_slot.aspect_flags);
    auto const clear = vk_clear_value(info.clear_value);
    auto const cmd = self->command_arena->vk_command_buffer;
    if (depth_stencil)
        vkCmdClearDepthStencilImage(cmd, img_slot.vk_image, VK_IMAGE_LAYOUT_GENERAL, &clear.depthStencil, 1, &range);
    else
        vkCmdClearColorImage(cmd, img_slot.vk_image, VK_IMAGE_LAYOUT_GENERAL, &clear.color, 1, &range);
}

void CommandRecorder::pipeline_barrier(BarrierInfo const & info)
{
    auto * self = recording(internal);
    if (self->memory_barrier_batch_count == COMMAND_RECORDER_BARRIER_MAX_BATCH_SIZE)
    {
        flush_barriers(self);
    }
    self->memory_barrier_batch.at(self->memory_barrier_batch_count++) = get_vk_memory_barrier(info);
}

void CommandRecorder::pipeline_image_barrier(ImageBarrierInfo const & info)
{
    auto * self = recording(internal);
    track(self, info.image);
    if (self->image_barrier_batch_count == COMMAND_RECORDER_BARRIER_MAX_BATCH_SIZE)
    {
        flush_barriers(self);
    }
    auto const & img_slot = self->device->slot(info.image);
    self->image_barrier_batch.at(self->image_barrier_batch_count++) = get_vk_image_memory_barrier(info, img_slot.view_slot.info.slice, img_slot.vk_image, img_slot.aspect_flags);
}
struct EventDependency
{
    std::vector<VkImageMemoryBarrier2> images;
    std::vector<VkMemoryBarrier2> memory;

    auto prepare(ImplCommandRecorder * self, EventSignalInfo const & info) -> VkDependencyInfo
    {
        memory.reserve(info.barriers.size());
        images.reserve(info.image_barriers.size());
        for (auto const & barrier : info.barriers)
            memory.push_back(get_vk_memory_barrier(barrier));
        for (auto const & barrier : info.image_barriers)
        {
            track(self, barrier.image);
            auto const & slot = self->device->slot(barrier.image);
            images.push_back(get_vk_image_memory_barrier(barrier, slot.view_slot.info.slice, slot.vk_image, slot.aspect_flags));
        }
        return get_vk_dependency_info(images, memory);
    }
};

void CommandRecorder::signal_event(EventSignalInfo const & info)
{
    auto * self = recording(internal);
    flush_barriers(self);
    EventDependency storage;
    auto const dependency = storage.prepare(self, info);
    vkCmdSetEvent2(self->command_arena->vk_command_buffer, checked_handle(self->device, info.event)->vk_event, &dependency);
}

void CommandRecorder::wait_events(std::span<EventWaitInfo const> infos)
{
    auto * self = recording(internal);
    if (infos.empty())
        return;
    flush_barriers(self);
    std::vector<EventDependency> storage(infos.size());
    std::vector<VkDependencyInfo> dependencies(infos.size());
    std::vector<VkEvent> events(infos.size());
    for (usize i = 0; i < infos.size(); ++i)
    {
        events[i] = checked_handle(self->device, infos[i].event)->vk_event;
        dependencies[i] = storage[i].prepare(self, infos[i]);
    }
    vkCmdWaitEvents2(self->command_arena->vk_command_buffer, static_cast<u32>(events.size()), events.data(), dependencies.data());
}

void CommandRecorder::wait_event(EventWaitInfo const & info)
{
    wait_events({&info, 1});
}

void CommandRecorder::reset_event(ResetEventInfo const & info)
{
    auto * self = recording(internal);
    flush_barriers(self);
    vkCmdResetEvent2(self->command_arena->vk_command_buffer, checked_handle(self->device, info.event)->vk_event, info.stage.data);
}

static auto record_push_data(ImplCommandRecorder * self, PushDataInfo const & info) -> BackendResult
{
    recording(self);
    BackendResult result = BackendResult::SUCCESS;
    result = validate_queue_type(self->info.queue_type, QueueType::COMPUTE);
    if (result != BackendResult::SUCCESS)
        return result;
    flush_barriers(self);
    if (self->current_pipeline.bind_point == VK_PIPELINE_BIND_POINT_MAX_ENUM)
        return BackendResult::NO_PIPELINE_SET;
    auto const current_pipeline_push_data_size = self->current_pipeline.push_data_size;
    if (info.size > current_pipeline_push_data_size)
        return BackendResult::PUSH_DATA_RANGE_EXCEEDED;
    if (current_pipeline_push_data_size != 0)
    {
        std::array<std::byte, hatsune::MAX_PUSH_DATA_SIZE> data = {};
        if (info.size != 0)
            std::memcpy(data.data(), info.data, info.size);
        VkPushDataInfoEXT const push{.sType = VK_STRUCTURE_TYPE_PUSH_DATA_INFO_EXT, .data = {data.data(), current_pipeline_push_data_size}};
        self->device->gpu_sro_table.push_data(self->command_arena->vk_command_buffer, &push);
    }
    return BackendResult::SUCCESS;
}

static auto record_pipeline(ImplCommandRecorder * self, ImplRayTracingPipeline const * pipeline) -> BackendResult
{
    recording(self);
    BackendResult result = BackendResult::SUCCESS;
    result = validate_queue_type(self->info.queue_type, QueueType::COMPUTE);
    if (result != BackendResult::SUCCESS)
        return result;
    flush_barriers(self);
    self->current_pipeline = {VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR, pipeline->info.push_data_size, pipeline->sbt_id};
    vkCmdBindPipeline(self->command_arena->vk_command_buffer, VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR, pipeline->vk_pipeline);
    return BackendResult::SUCCESS;
}

static auto record_pipeline(ImplCommandRecorder * self, ImplComputePipeline const * pipeline) -> BackendResult
{
    recording(self);
    BackendResult result = BackendResult::SUCCESS;
    result = validate_queue_type(self->info.queue_type, QueueType::COMPUTE);
    if (result != BackendResult::SUCCESS)
        return result;
    flush_barriers(self);
    self->current_pipeline = {VK_PIPELINE_BIND_POINT_COMPUTE, pipeline->info.push_data_size};
    constexpr VkShaderStageFlagBits stage = VK_SHADER_STAGE_COMPUTE_BIT;
    self->device->vkCmdBindShadersEXT(self->command_arena->vk_command_buffer, 1, &stage, pipeline->shader_objects.data());
    return BackendResult::SUCCESS;
}

static auto record_pipeline(ImplCommandRecorder * self, ImplRasterPipeline const * pipeline) -> BackendResult
{
    recording(self);
    BackendResult result = BackendResult::SUCCESS;
    result = validate_queue_type(self->info.queue_type, QueueType::MAIN);
    if (result != BackendResult::SUCCESS)
        return result;
    flush_barriers(self);
    self->current_pipeline = {.bind_point = VK_PIPELINE_BIND_POINT_GRAPHICS, .push_data_size = pipeline->info.push_data_size,
                              .mesh = pipeline->info.mesh_shader_info.has_value()};
    auto const cmd = self->command_arena->vk_command_buffer;
    auto & d = *self->device;
    auto const & state = pipeline->info;
    auto const & raster = state.raster;
    auto const features = d.properties.implicit_features;
    u32 const count = (features & ImplicitFeatureFlagBits::MESH_SHADER) ? 6 : 4;
    d.vkCmdBindShadersEXT(cmd, count, ImplRasterPipeline::stages.data(), pipeline->shader_objects.data());
    if (state.vertex_shader_info.has_value())
    {
        d.vkCmdSetVertexInputEXT(cmd, 0, nullptr, 0, nullptr);
        vkCmdSetPrimitiveTopology(cmd, static_cast<VkPrimitiveTopology>(raster.primitive_topology));
        vkCmdSetPrimitiveRestartEnable(cmd, raster.primitive_restart_enable);
    }
    if (state.tesselation_control_shader_info.has_value())
    {
        auto const tess = state.tesselation.value_or(TesselationInfo{});
        d.vkCmdSetPatchControlPointsEXT(cmd, tess.control_points);
        d.vkCmdSetTessellationDomainOriginEXT(cmd, static_cast<VkTessellationDomainOrigin>(tess.origin));
    }
    vkCmdSetRasterizerDiscardEnable(cmd, raster.rasterizer_discard_enable);
    vkCmdSetCullMode(cmd, raster.face_culling.data);
    vkCmdSetFrontFace(cmd, static_cast<VkFrontFace>(raster.front_face_winding));
    vkCmdSetDepthBiasEnable(cmd, raster.depth_bias_enable);
    if (raster.depth_bias_enable)
        vkCmdSetDepthBias(cmd, raster.depth_bias_constant_factor, raster.depth_bias_clamp, raster.depth_bias_slope_factor);
    vkCmdSetLineWidth(cmd, raster.line_width);
    d.vkCmdSetPolygonModeEXT(cmd, static_cast<VkPolygonMode>(raster.polygon_mode));
    d.vkCmdSetDepthClampEnableEXT(cmd, raster.depth_clamp_enable);
    if (features & ImplicitFeatureFlagBits::CONSERVATIVE_RASTERIZATION)
    {
        auto const conservative = raster.conservative_raster_info.value_or(ConservativeRasterInfo{});
        d.vkCmdSetConservativeRasterizationModeEXT(cmd, static_cast<VkConservativeRasterizationModeEXT>(conservative.mode));
        d.vkCmdSetExtraPrimitiveOverestimationSizeEXT(cmd, conservative.size);
    }
    if (features & ImplicitFeatureFlagBits::LINE_RASTERIZATION)
    {
        auto const line = raster.line_raster_info.value_or(LineRasterInfo{});
        d.vkCmdSetLineRasterizationModeEXT(cmd, static_cast<VkLineRasterizationMode>(line.mode));
        d.vkCmdSetLineStippleEnableEXT(cmd, line.stippled);
        if (line.stippled)
            vkCmdSetLineStipple(cmd, line.stipple_factor, line.stipple_pattern);
    }
    auto const samples = raster.static_state_sample_count.has_value() ? static_cast<VkSampleCountFlagBits>(raster.static_state_sample_count.value()) : self->samples;
    set_samples(self, samples);
    d.vkCmdSetAlphaToCoverageEnableEXT(cmd, VK_FALSE);
    d.vkCmdSetAlphaToOneEnableEXT(cmd, VK_FALSE);
    d.vkCmdSetLogicOpEnableEXT(cmd, VK_FALSE);
    auto const depth = state.depth_test.value_or(DepthTestInfo{});
    vkCmdSetDepthTestEnable(cmd, state.depth_test.has_value());
    vkCmdSetDepthWriteEnable(cmd, depth.enable_depth_write);
    vkCmdSetDepthCompareOp(cmd, static_cast<VkCompareOp>(depth.depth_test_compare_op));
    vkCmdSetDepthBoundsTestEnable(cmd, VK_FALSE);
    vkCmdSetStencilTestEnable(cmd, VK_FALSE);
    constexpr float constants[] = {1, 1, 1, 1};
    vkCmdSetBlendConstants(cmd, constants);
    for (u32 i = 0; i < state.color_attachments.size(); ++i)
    {
        auto const & attachment = state.color_attachments[i];
        VkBool32 const enable = attachment.blend.has_value();
        auto const blend = attachment.blend.value_or(BlendInfo{});
        VkColorBlendEquationEXT const equation{
            static_cast<VkBlendFactor>(blend.src_color_blend_factor), static_cast<VkBlendFactor>(blend.dst_color_blend_factor),
            static_cast<VkBlendOp>(blend.color_blend_op), static_cast<VkBlendFactor>(blend.src_alpha_blend_factor),
            static_cast<VkBlendFactor>(blend.dst_alpha_blend_factor), static_cast<VkBlendOp>(blend.alpha_blend_op),
        };
        VkColorComponentFlags const mask = blend.color_write_mask.data;
        d.vkCmdSetColorBlendEnableEXT(cmd, i, 1, &enable);
        d.vkCmdSetColorBlendEquationEXT(cmd, i, 1, &equation);
        d.vkCmdSetColorWriteMaskEXT(cmd, i, 1, &mask);
    }
    return BackendResult::SUCCESS;
}

void RenderCommandRecorder::push_data_vptr(PushDataInfo const & info)
{
    check_result(record_push_data(internal, info), "failed to push raster data");
}

void CommandRecorder::push_data_vptr(PushDataInfo const & info)
{
    check_result(record_push_data(internal, info), "failed to push data");
}

void RenderCommandRecorder::set_pipeline(RasterPipeline const & pipeline)
{
    check_result(record_pipeline(internal, pipeline.get()), "failed to bind raster pipeline");
}

void CommandRecorder::set_pipeline(ComputePipeline const & pipeline)
{
    check_result(record_pipeline(internal, pipeline.get()), "failed to bind compute pipeline");
}

void CommandRecorder::set_pipeline(RayTracingPipeline const & pipeline)
{
    check_result(record_pipeline(internal, pipeline.get()), "failed to bind ray tracing pipeline");
}

namespace hatsune::detail
{
    template <typename Info>
    static auto record_trace(ImplCommandRecorder * self, Info const & info) -> BackendResult
    {
        recording(self);
        auto const result = validate_queue_type(self->info.queue_type, QueueType::COMPUTE);
        if (result != BackendResult::SUCCESS)
            return result;
        if (self->current_pipeline.bind_point != VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR)
            return BackendResult::NO_RAYTRACING_PIPELINE_SET;
        auto const source_id = info.shader_binding_table.source_pipeline_id;
        if (source_id != 0 && source_id != self->current_pipeline.sbt_id)
            return BackendResult::SBT_PIPELINE_MISMATCH;

        auto const table = select_sbt_records(info.shader_binding_table, info.raygen_shader_binding_table_offset,
                                              info.miss_shader_binding_table_offset, info.hit_shader_binding_table_offset,
                                              info.callable_shader_binding_table_offset);
        if (!table)
            return BackendResult::RANGE_OUT_OF_BOUNDS;

        auto const raygen = std::bit_cast<VkStridedDeviceAddressRegionKHR>(table->raygen_region);
        auto const miss = std::bit_cast<VkStridedDeviceAddressRegionKHR>(table->miss_region);
        auto const hit = std::bit_cast<VkStridedDeviceAddressRegionKHR>(table->hit_region);
        auto const callable = std::bit_cast<VkStridedDeviceAddressRegionKHR>(table->callable_region);
        flush_barriers(self);
        auto const cmd = self->command_arena->vk_command_buffer;
        if constexpr (std::same_as<Info, TraceRaysInfo>)
            self->device->vkCmdTraceRaysKHR(cmd, &raygen, &miss, &hit, &callable, info.width, info.height, info.depth);
        else
            self->device->vkCmdTraceRaysIndirectKHR(cmd, &raygen, &miss, &hit, &callable, info.indirect_device_address);
        return BackendResult::SUCCESS;
    }

    auto record_trace_rays(ImplCommandRecorder * self, TraceRaysInfo const & info) -> BackendResult
    {
        return record_trace(self, info);
    }

    auto record_trace_rays(ImplCommandRecorder * self, TraceRaysIndirectInfo const & info) -> BackendResult
    {
        if (!(self->device->properties.implicit_features & ImplicitFeatureFlagBits::TRACE_RAYS_INDIRECT))
            return BackendResult::ERROR_FEATURE_NOT_PRESENT;
        return record_trace(self, info);
    }
} // namespace hatsune::detail

void CommandRecorder::dispatch(DispatchInfo const & info)
{
    auto * self = recording(internal);
    check_result(validate_queue_type(self->info.queue_type, QueueType::COMPUTE), "invalid queue for dispatch");
    // TODO: Check if those offsets are in range?
    if (self->current_pipeline.bind_point != VK_PIPELINE_BIND_POINT_COMPUTE)
    {
        check_result(BackendResult::NO_COMPUTE_PIPELINE_SET, "failed to dispatch");
    }
    flush_barriers(self);
    vkCmdDispatch(self->command_arena->vk_command_buffer, info.x, info.y, info.z);
}

void CommandRecorder::dispatch_indirect(DispatchIndirectInfo const & info)
{
    auto * self = recording(internal);
    check_result(validate_queue_type(self->info.queue_type, QueueType::COMPUTE), "invalid queue for dispatch_indirect");
    track(self, info.indirect_buffer);
    if (self->current_pipeline.bind_point != VK_PIPELINE_BIND_POINT_COMPUTE)
    {
        check_result(BackendResult::NO_COMPUTE_PIPELINE_SET, "failed to dispatch_indirect");
    }
    flush_barriers(self);
    vkCmdDispatchIndirect(self->command_arena->vk_command_buffer, self->device->hot_slot(info.indirect_buffer).vk_buffer, info.offset);
}

void CommandRecorder::destroy_buffer_deferred(BufferId buffer)
{
    auto * self = recording(internal);
    track(self, buffer);
    self->command_arena->deferred_destructions.emplace_back(buffer);
}

void CommandRecorder::destroy_image_deferred(ImageId image)
{
    auto * self = recording(internal);
    track(self, image);
    self->command_arena->deferred_destructions.emplace_back(image);
}

void CommandRecorder::destroy_image_view_deferred(ImageViewId image_view)
{
    auto * self = recording(internal);
    track(self, image_view);
    self->command_arena->deferred_destructions.emplace_back(image_view);
}

void CommandRecorder::destroy_sampler_deferred(SamplerId sampler)
{
    auto * self = recording(internal);
    track(self, sampler);
    self->command_arena->deferred_destructions.emplace_back(sampler);
}

auto CommandRecorder::begin_renderpass(RenderPassBeginInfo const & info) && -> RenderCommandRecorder
{
    auto * self = recording(internal);
    check_result(validate_queue_type(self->info.queue_type, QueueType::MAIN), "invalid queue for begin_renderpass");
    flush_barriers(self);

    auto view = [&](ImageViewId id) {
        track(self, id);
        auto const & slot = self->device->slot(id);
        track(self, slot.info.image);
        return slot.vk_image_view;
    };
    auto attachment = [&](RenderAttachmentInfo const & in) {
        VkRenderingAttachmentInfo out{
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .imageView = view(in.image_view),
            .imageLayout = VK_IMAGE_LAYOUT_GENERAL,
            .loadOp = static_cast<VkAttachmentLoadOp>(in.load_op),
            .storeOp = static_cast<VkAttachmentStoreOp>(in.store_op),
            .clearValue = vk_clear_value(in.clear_value),
        };
        if (in.resolve.has_value())
        {
            out.resolveMode = static_cast<VkResolveModeFlagBits>(in.resolve.value().mode);
            out.resolveImageView = view(in.resolve.value().image);
            out.resolveImageLayout = VK_IMAGE_LAYOUT_GENERAL;
        }
        return out;
    };
    std::array<VkRenderingAttachmentInfo, COMMAND_LIST_COLOR_ATTACHMENT_MAX> vk_color_attachments{};
    for (u8 i = 0; i < info.color_attachments.size(); ++i)
        vk_color_attachments[i] = attachment(info.color_attachments[i]);
    VkRenderingAttachmentInfo depth_attachment_info{}, stencil_attachment_info{};
    if (info.depth_attachment.has_value())
        depth_attachment_info = attachment(info.depth_attachment.value());
    if (info.stencil_attachment.has_value())
        stencil_attachment_info = attachment(info.stencil_attachment.value());

    VkRenderingInfo const vk_rendering_info{
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO_KHR,
        .pNext = nullptr,
        .flags = {},
        .renderArea = vk_rect(info.render_area),
        .layerCount = 1,
        .viewMask = {},
        .colorAttachmentCount = info.color_attachments.size(),
        .pColorAttachments = vk_color_attachments.data(),
        .pDepthAttachment = info.depth_attachment.has_value() ? &depth_attachment_info : nullptr,
        .pStencilAttachment = info.stencil_attachment.has_value() ? &stencil_attachment_info : nullptr,
    };
    vkCmdSetScissorWithCount(self->command_arena->vk_command_buffer, 1, &vk_rendering_info.renderArea);
    VkViewport const vk_viewport = {
        .x = static_cast<f32>(info.render_area.x),
        .y = static_cast<f32>(info.render_area.y),
        .width = static_cast<f32>(info.render_area.width),
        .height = static_cast<f32>(info.render_area.height),
        .minDepth = 0.0f,
        .maxDepth = 1.0f,
    };
    vkCmdSetViewportWithCount(self->command_arena->vk_command_buffer, 1, &vk_viewport);
    vkCmdBeginRendering(self->command_arena->vk_command_buffer, &vk_rendering_info);
    self->samples = VK_SAMPLE_COUNT_1_BIT;
    self->in_renderpass = true;
    RenderCommandRecorder render;
    render.internal = std::exchange(internal, nullptr);
    return render;
}

auto RenderCommandRecorder::end_renderpass() && -> CommandRecorder
{
    auto * self = recording(internal);
    flush_barriers(self);
    vkCmdEndRendering(self->command_arena->vk_command_buffer);
    self->in_renderpass = false;
    CommandRecorder commands;
    commands.internal = std::exchange(internal, nullptr);
    return commands;
}

void RenderCommandRecorder::set_viewport(ViewportInfo const & info)
{
    VkViewport const viewport{info.x, info.y, info.width, info.height, info.min_depth, info.max_depth};
    vkCmdSetViewportWithCount(recording(internal)->command_arena->vk_command_buffer, 1, &viewport);
}

void RenderCommandRecorder::set_scissor(Rect2D const & info)
{
    auto const rect = vk_rect(info);
    vkCmdSetScissorWithCount(recording(internal)->command_arena->vk_command_buffer, 1, &rect);
}

void RenderCommandRecorder::set_depth_bias(DepthBiasInfo const & info)
{
    auto * self = recording(internal);
    flush_barriers(self);
    vkCmdSetDepthBias(self->command_arena->vk_command_buffer, info.constant_factor, info.clamp, info.slope_factor);
}

void RenderCommandRecorder::set_index_buffer(SetIndexBufferInfo const & info)
{
    auto * self = recording(internal);
    track(self, info.buffer);
    vkCmdBindIndexBuffer(self->command_arena->vk_command_buffer, self->device->hot_slot(info.buffer).vk_buffer, info.offset, static_cast<VkIndexType>(info.index_type));
}

void RenderCommandRecorder::draw(DrawInfo const & info)
{
    auto * self = recording(internal);
    vkCmdDraw(self->command_arena->vk_command_buffer, info.vertex_count, info.instance_count, info.first_vertex, info.first_instance);
}

void RenderCommandRecorder::draw_indexed(DrawIndexedInfo const & info)
{
    auto * self = recording(internal);
    vkCmdDrawIndexed(self->command_arena->vk_command_buffer, info.index_count, info.instance_count, info.first_index, info.vertex_offset, info.first_instance);
}

void RenderCommandRecorder::draw_indirect(DrawIndirectInfo const & info)
{
    auto * self = recording(internal);
    track(self, info.indirect_buffer);
    if (info.is_indexed != 0)
    {
        vkCmdDrawIndexedIndirect(
            self->command_arena->vk_command_buffer,
            self->device->hot_slot(info.indirect_buffer).vk_buffer,
            info.indirect_buffer_offset,
            info.draw_count,
            info.draw_command_stride);
    }
    else
    {
        vkCmdDrawIndirect(
            self->command_arena->vk_command_buffer,
            self->device->hot_slot(info.indirect_buffer).vk_buffer,
            info.indirect_buffer_offset,
            info.draw_count,
            info.draw_command_stride);
    }
}

void RenderCommandRecorder::draw_indirect_count(DrawIndirectCountInfo const & info)
{
    auto * self = recording(internal);
    track(self, info.indirect_buffer);
    track(self, info.count_buffer);
    if (info.is_indexed != 0)
    {
        vkCmdDrawIndexedIndirectCount(
            self->command_arena->vk_command_buffer,
            self->device->hot_slot(info.indirect_buffer).vk_buffer,
            info.indirect_buffer_offset,
            self->device->hot_slot(info.count_buffer).vk_buffer,
            info.count_buffer_offset,
            info.max_draw_count,
            info.draw_command_stride);
    }
    else
    {
        vkCmdDrawIndirectCount(
            self->command_arena->vk_command_buffer,
            self->device->hot_slot(info.indirect_buffer).vk_buffer,
            info.indirect_buffer_offset,
            self->device->hot_slot(info.count_buffer).vk_buffer,
            info.count_buffer_offset,
            info.max_draw_count,
            info.draw_command_stride);
    }
}

static auto mesh_recorder(ImplCommandRecorder * recorder) -> ImplCommandRecorder *
{
    if (!recording(recorder)->current_pipeline.mesh)
        check_result(BackendResult::NO_PIPELINE_SET, "mesh draw requires a bound mesh shader");
    return recorder;
}

void RenderCommandRecorder::draw_mesh_tasks(DrawMeshTasksInfo const & info)
{
    auto * self = mesh_recorder(internal);
    self->device->vkCmdDrawMeshTasksEXT(self->command_arena->vk_command_buffer, info.x, info.y, info.z);
}

void RenderCommandRecorder::draw_mesh_tasks_indirect(DrawMeshTasksIndirectInfo const & info)
{
    auto * self = mesh_recorder(internal);
    track(self, info.indirect_buffer);
    self->device->vkCmdDrawMeshTasksIndirectEXT(
        self->command_arena->vk_command_buffer,
        self->device->hot_slot(info.indirect_buffer).vk_buffer,
        info.offset,
        info.draw_count,
        info.stride);
}

void RenderCommandRecorder::draw_mesh_tasks_indirect_count(DrawMeshTasksIndirectCountInfo const & info)
{
    auto * self = mesh_recorder(internal);
    track(self, info.indirect_buffer);
    track(self, info.count_buffer);
    self->device->vkCmdDrawMeshTasksIndirectCountEXT(
        self->command_arena->vk_command_buffer,
        self->device->hot_slot(info.indirect_buffer).vk_buffer,
        info.offset,
        self->device->hot_slot(info.count_buffer).vk_buffer,
        info.count_offset,
        info.max_count,
        info.stride);
}

void CommandRecorder::write_timestamp(WriteTimestampInfo const & info)
{
    auto * self = recording(internal);
    auto * pool = checked_handle(self->device, info.query_pool);
    if (info.query_index >= pool->info.query_count)
        check_result(BackendResult::RANGE_OUT_OF_BOUNDS, "invalid timestamp index");
    flush_barriers(self);
    vkCmdWriteTimestamp2(self->command_arena->vk_command_buffer, info.pipeline_stage.data, pool->vk_timeline_query_pool, info.query_index);
}

void CommandRecorder::reset_timestamps(ResetTimestampsInfo const & info)
{
    auto * self = recording(internal);
    auto * pool = checked_handle(self->device, info.query_pool);
    if (info.count == 0)
        return;
    if (info.start_index >= pool->info.query_count || info.count > pool->info.query_count - info.start_index)
        check_result(BackendResult::RANGE_OUT_OF_BOUNDS, "invalid timestamp range");
    flush_barriers(self);
    vkCmdResetQueryPool(self->command_arena->vk_command_buffer, pool->vk_timeline_query_pool, info.start_index, info.count);
}

void CommandRecorder::begin_label(CommandLabelInfo const & info)
{
    auto * self = recording(internal);
    flush_barriers(self);
    VkDebugUtilsLabelEXT const vk_debug_label_info{
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT,
        .pNext = {},
        .pLabelName = info.name.c_str(),
        .color = {
            info.label_color[0],
            info.label_color[1],
            info.label_color[2],
            info.label_color[3]},
    };

    if ((self->device->instance->info.flags & InstanceFlagBits::DEBUG_UTILS) != InstanceFlagBits::NONE)
    {
        self->device->vkCmdBeginDebugUtilsLabelEXT(self->command_arena->vk_command_buffer, &vk_debug_label_info);
    }
}

void CommandRecorder::end_label()
{
    auto * self = recording(internal);
    flush_barriers(self);
    if ((self->device->instance->info.flags & InstanceFlagBits::DEBUG_UTILS) != InstanceFlagBits::NONE)
    {
        self->device->vkCmdEndDebugUtilsLabelEXT(self->command_arena->vk_command_buffer);
    }
}

static void flush_barriers(ImplCommandRecorder * self)
{
    if (self->memory_barrier_batch_count > 0 || self->image_barrier_batch_count > 0)
    {
        VkDependencyInfo const vk_dependency_info{
            .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
            .pNext = nullptr,
            .dependencyFlags = {},
            .memoryBarrierCount = static_cast<u32>(self->memory_barrier_batch_count),
            .pMemoryBarriers = self->memory_barrier_batch.data(),
            .bufferMemoryBarrierCount = 0,
            .pBufferMemoryBarriers = nullptr,
            .imageMemoryBarrierCount = static_cast<u32>(self->image_barrier_batch_count),
            .pImageMemoryBarriers = self->image_barrier_batch.data(),
        };

        vkCmdPipelineBarrier2(self->command_arena->vk_command_buffer, &vk_dependency_info);

        self->memory_barrier_batch_count = 0;
        self->image_barrier_batch_count = 0;
    }
}

auto CommandRecorder::complete_current_commands() -> ExecutableCommandList
{
    auto * self = recording(internal);
    flush_barriers(self);
    auto list = std::make_unique<ImplExecutableCommandList>();
    check_result(static_cast<BackendResult>(vkEndCommandBuffer(self->command_arena->vk_command_buffer)), "failed to finish command buffer");
    list->device = self->device;
    list->info = self->info;
    list->command_arena = std::exchange(self->command_arena, nullptr);
    self->device->inc_child_refcnt();
    ExecutableCommandList result;
    result.object = list.release();
    return result;
}

auto CommandRecorder::info() const -> CommandRecorderInfo const & { return internal->info; }

auto Device::create_command_recorder(CommandRecorderInfo const & info) -> CommandRecorder
{
    if (queue_count(info.queue_type) == 0)
        check_result(BackendResult::ERROR_INVALID_QUEUE, "no queue of requested type");
    auto impl = std::make_unique<ImplCommandRecorder>();
    impl->device = object;
    impl->info = info;
    auto const family = object->queue_families[static_cast<u32>(info.queue_type)].vk_queue_type_index;
    check_result(object->commands.get_arena(object->vk_device, info.queue_type, family, impl->command_arena), "failed to allocate command arena");
    auto const cmd = impl->command_arena->vk_command_buffer;
    VkCommandBufferBeginInfo const begin{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    check_result(static_cast<BackendResult>(vkBeginCommandBuffer(cmd, &begin)), "failed to begin command buffer");
    if (info.queue_type != QueueType::TRANSFER)
        object->gpu_sro_table.bind(cmd);
    object->name_object(VK_OBJECT_TYPE_COMMAND_BUFFER, std::bit_cast<u64>(cmd), info.name);
    object->inc_child_refcnt();
    CommandRecorder recorder;
    recorder.internal = impl.release();
    return recorder;
}

void CommandRecorder::trace_rays(TraceRaysInfo const & info)
{
    check_result(detail::record_trace_rays(recording(internal), info), "failed to trace rays");
}

void CommandRecorder::trace_rays_indirect(TraceRaysIndirectInfo const & info)
{
    check_result(detail::record_trace_rays(recording(internal), info), "failed to trace rays indirectly");
}

CommandRecorder::CommandRecorder(CommandRecorder && other) : internal(std::exchange(other.internal, nullptr)) {}

auto CommandRecorder::operator=(CommandRecorder && other) -> CommandRecorder &
{
    CommandRecorder temp(std::move(other));
    std::swap(internal, temp.internal);
    return *this;
}

CommandRecorder::~CommandRecorder()
{
    if (internal)
        internal->dec_refcnt(ImplCommandRecorder::zero_ref_callback, internal->device->instance);
}

RenderCommandRecorder::RenderCommandRecorder(RenderCommandRecorder && other) : internal(std::exchange(other.internal, nullptr)) {}

auto RenderCommandRecorder::operator=(RenderCommandRecorder && other) -> RenderCommandRecorder &
{
    RenderCommandRecorder temp(std::move(other));
    std::swap(internal, temp.internal);
    return *this;
}

RenderCommandRecorder::~RenderCommandRecorder()
{
    if (internal)
        internal->dec_refcnt(ImplCommandRecorder::zero_ref_callback, internal->device->instance);
}

void ImplCommandRecorder::zero_ref_callback(ImplHandle const * handle)
{
    auto * self = static_cast<ImplCommandRecorder const *>(handle);
    u64 const submit_timeline = self->device->global_submit_timeline.load(std::memory_order::relaxed);
    if (self->command_arena)
    {
        std::unique_lock const lock{self->device->zombies_mtx};
        self->device->command_zombies.emplace_front(
            submit_timeline,
            self->command_arena);
    }
    self->device->dec_child_refcnt(
        &ImplDevice::zero_ref_callback,
        self->device->instance);
    delete self;
}

void ImplExecutableCommandList::zero_ref_callback(ImplHandle const * handle)
{
    auto * self = static_cast<ImplExecutableCommandList const *>(handle);
    u64 const submit_timeline = self->device->global_submit_timeline.load(std::memory_order::relaxed);
    {
        std::unique_lock const lock{self->device->zombies_mtx};
        self->device->command_zombies.emplace_front(
            submit_timeline,
            self->command_arena);
    }
    self->device->dec_child_refcnt(
        &ImplDevice::zero_ref_callback,
        self->device->instance);
    delete self;
}

// --- End Internals ---
