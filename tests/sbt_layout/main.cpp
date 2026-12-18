#include "sbt_layout.hpp"

int main()
{
    using namespace hatsune;
    std::array<ShaderInfo, 2> raygen = {};
    std::array<ShaderInfo, 1> one = {};
    // Stage order: two raygens, callable, closest hit, miss.
    std::array<RayTracingShaderGroupInfo, 5> groups = {{
        {.type = ShaderGroup::GENERAL, .general_shader_index = 4},
        {.type = ShaderGroup::GENERAL, .general_shader_index = 0},
        {.type = ShaderGroup::TRIANGLES_HIT_GROUP, .closest_hit_shader_index = 3},
        {.type = ShaderGroup::GENERAL, .general_shader_index = 2},
        {.type = ShaderGroup::GENERAL, .general_shader_index = 1},
    }};
    RayTracingPipelineInfo info = {
        .ray_gen_shaders = raygen,
        .callable_shaders = one,
        .closest_hit_shaders = one,
        .miss_hit_shaders = one,
        .shader_groups = groups,
    };
    auto layout = detail::make_sbt_layout(info, 24, 32, 64);
    if (!layout || layout->size != 320 || layout->group_offsets != std::vector<u64>{128, 0, 192, 256, 64})
        return 1;
    layout->relocate(1024);
    auto const & table = layout->table;
    if (table.raygen_region.size != 128 || table.raygen_region.stride != 64 || table.miss_region.address != 1152 ||
        table.hit_region.address != 1216 || table.callable_region.address != 1280)
        return 2;
    auto selection = detail::select_sbt_records(table, 1, 0, 0, 0);
    if (!selection || selection->raygen_region.address != 1088 || selection->raygen_region.size != 64 ||
        detail::select_sbt_records(table, 2, 0, 0, 0) || detail::select_sbt_records(table, 0, 1, 0, 0))
        return 6;
    auto two_misses = table;
    two_misses.miss_region = {.address = 2048, .stride = 64, .size = 128};
    selection = detail::select_sbt_records(two_misses, 0, 1, 0, 0);
    if (!selection || selection->miss_region.address != 2112 || selection->miss_region.size != 64)
        return 7;
    info.shader_groups = {groups.data() + 1, 1};
    auto minimal = detail::make_sbt_layout(info, 32, 32, 64);
    if (!minimal || minimal->size != 64)
        return 3;
    minimal->relocate(1024);
    if (minimal->table.miss_region.address || minimal->table.hit_region.size || minimal->table.callable_region.stride)
        return 4;
    groups[1].general_shader_index = 99;
    if (detail::make_sbt_layout(info, 32, 32, 64))
        return 5;
}
