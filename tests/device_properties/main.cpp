#include <hatsune/hatsune.hpp>

#include <iostream>

namespace hs = hatsune;
using Features = hs::ImplicitFeatureFlagBits;

static auto valid_properties(hs::DeviceProperties const & props) -> bool
{
    auto has = [&](hs::ImplicitFeatureFlags feature) { return (props.implicit_features & feature) == feature; };
    if (has(Features::RAY_TRACING_PIPELINE) != props.ray_tracing_properties.has_value() ||
        has(Features::ACCELERATION_STRUCTURE) != props.acceleration_structure_properties.has_value() ||
        has(Features::MESH_SHADER) != props.mesh_shading_properties.has_value() ||
        has(Features::RAY_TRACING_INVOCATION_REORDER) != props.invocation_reorder_properties.has_value() ||
        has(Features::HOST_IMAGE_COPY) != props.host_image_copy_properties.has_value())
        return false;
    if (props.ray_tracing_properties && !props.ray_tracing_properties->shader_group_handle_size)
        return false;
    if (props.acceleration_structure_properties && !props.acceleration_structure_properties->min_acceleration_structure_scratch_offset_alignment)
        return false;
    if (props.mesh_shading_properties && !props.mesh_shading_properties->max_mesh_work_group_size[0])
        return false;
    return props.device_name[0] && props.limits.max_image_dimension2d && props.limits.max_compute_work_group_size[0] &&
           props.limits.non_coherent_atom_size && props.compute_queue_count <= hs::MAX_COMPUTE_QUEUE_COUNT &&
           props.transfer_queue_count <= hs::MAX_TRANSFER_QUEUE_COUNT;
}

auto main() -> int
{
    auto instance = hs::create_instance({.engine_name = "Hatsune", .app_name = "properties"});
    if (instance.info().app_name.view() != "properties" || instance.info().engine_name.view() != "Hatsune")
        return 1;
    auto const devices = instance.list_devices_properties();
    for (auto const & props : devices)
    {
        if (!valid_properties(props))
        {
            std::cerr << "Invalid capabilities for " << props.device_name << '\n';
            return 1;
        }
    }
    auto const selected = instance.try_choose_device({}, {.max_allowed_buffers = 7, .name = "selected"});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    auto const & expected = devices[selected->physical_device_index];
    auto const & actual = device.properties();
    std::cout << "Device: " << actual.device_name << ", RT: " << actual.ray_tracing_properties.has_value() << '\n';
    if (!valid_properties(actual) || actual.vendor_id != expected.vendor_id || actual.device_id != expected.device_id ||
        actual.compute_queue_count != device.queue_count(hs::QueueType::COMPUTE) ||
        actual.transfer_queue_count != device.queue_count(hs::QueueType::TRANSFER) ||
        device.info().physical_device_index != selected->physical_device_index || device.info().max_allowed_buffers != 7 ||
        device.info().name.view() != "selected")
        return 1;
    return 0;
}
