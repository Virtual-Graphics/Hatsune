#pragma once

#include <hatsune/pipeline.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <vector>

namespace hatsune::detail
{
    struct SbtLayout
    {
        // Until relocated, region addresses and group offsets are relative to the aligned base.
        RayTracingShaderBindingTable table = {};
        std::vector<u64> group_offsets;
        u64 size = 0;

        void relocate(DeviceAddress base)
        {
            for (auto region : {&table.raygen_region, &table.miss_region, &table.hit_region, &table.callable_region})
            {
                if (region->size != 0)
                    region->address += base;
            }
        }
    };

    // Groups need not be submitted in SBT order. Keep their relative order within each region.
    inline auto make_sbt_layout(RayTracingPipelineInfo const & info, u64 handle_size, u64 handle_alignment, u64 base_alignment)
        -> std::optional<SbtLayout>
    {
        auto const raygen_end = info.ray_gen_shaders.size();
        auto const callable_begin = raygen_end + info.intersection_shaders.size() + info.any_hit_shaders.size();
        auto const callable_end = callable_begin + info.callable_shaders.size();
        auto const miss_begin = callable_end + info.closest_hit_shaders.size();
        auto const miss_end = miss_begin + info.miss_hit_shaders.size();
        enum Region : usize
        {
            RAYGEN,
            MISS,
            HIT,
            CALLABLE,
            COUNT
        };
        std::array<std::vector<usize>, COUNT> groups;
        for (usize i = 0; i < info.shader_groups.size(); ++i)
        {
            auto const & group = info.shader_groups[i];
            auto const stage = group.general_shader_index;
            if (group.type == ShaderGroup::TRIANGLES_HIT_GROUP || group.type == ShaderGroup::PROCEDURAL_HIT_GROUP)
                groups[HIT].push_back(i);
            else if (group.type != ShaderGroup::GENERAL)
                return std::nullopt;
            else if (stage < raygen_end)
                groups[RAYGEN].push_back(i);
            else if (stage >= miss_begin && stage < miss_end)
                groups[MISS].push_back(i);
            else if (stage >= callable_begin && stage < callable_end)
                groups[CALLABLE].push_back(i);
            else
                return std::nullopt;
        }
        if (groups[RAYGEN].empty())
            return std::nullopt;

        // Align every record so a command may select an arbitrary starting record.
        auto const alignment = std::max(handle_alignment, base_alignment);
        auto const stride = (handle_size + alignment - 1) & ~(alignment - 1);
        SbtLayout result;
        result.group_offsets.resize(info.shader_groups.size());
        auto & table = result.table;
        auto const regions = std::array{&table.raygen_region, &table.miss_region, &table.hit_region, &table.callable_region};
        for (usize i = 0; i < COUNT; ++i)
        {
            if (groups[i].empty())
                continue;
            *regions[i] = {.address = result.size, .stride = stride, .size = stride * groups[i].size()};
            for (auto group : groups[i])
            {
                result.group_offsets[group] = result.size;
                result.size += stride;
            }
        }
        return result;
    }

    // Offsets count records, not bytes. Advance the address and shorten the range together.
    inline auto select_sbt_records(RayTracingShaderBindingTable table, u32 raygen, u32 miss, u32 hit, u32 callable)
        -> std::optional<RayTracingShaderBindingTable>
    {
        auto advance = [](StridedDeviceAddressRegion & region, u32 offset)
        {
            if (region.size == 0)
                return offset == 0;
            if (region.stride == 0 || offset >= region.size / region.stride)
                return false;
            auto const bytes = region.stride * offset;
            region.address += bytes;
            region.size -= bytes;
            return true;
        };
        if (table.raygen_region.size == 0 || !advance(table.raygen_region, raygen) || !advance(table.miss_region, miss) ||
            !advance(table.hit_region, hit) || !advance(table.callable_region, callable))
            return std::nullopt;
        table.raygen_region.size = table.raygen_region.stride;
        return table;
    }
} // namespace hatsune::detail
