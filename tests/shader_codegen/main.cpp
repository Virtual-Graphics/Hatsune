#include <hatsune_shaders/layout_test.spv.hpp>
#include <hatsune_shaders/buffers.hpp>

#include <string_view>

namespace buffers = hatsune::shaders::buffers;
static_assert(sizeof(buffers::BufferList) == 16);
static_assert(std::is_same_v<decltype(buffers::BufferList::pointer), hatsune::DeviceAddress>);
static_assert(std::is_same_v<decltype(buffers::Basis::rows), hatsune::ShaderMatrix<float, 2, 3, hatsune::MatrixLayout::ROW_MAJOR>>);
namespace shader = hatsune::shaders::layout_test;
using Params = shader::Params;
static_assert(offsetof(Params, output) == 8);
static_assert(std::is_same_v<decltype(Params::output), hatsune::DeviceAddress>);
static_assert(std::is_same_v<decltype(Params::weights), std::array<float, 3>>);
static_assert(std::is_same_v<decltype(Params::offsets), std::array<std::int32_t, 2>>);
static_assert(shader::reflected_size == 36 && shader::push_data_size == 40);
static_assert(shader::thread_group_size == std::array{8u, 1u, 1u});
static_assert(shader::heap_bindings.empty());
static_assert(std::string_view{shader::source_entry} == "fill");

auto main() -> int
{
    auto const info = shader::shader_info();
    return info.entry_point.view() == "main" && info.byte_code_size == shader::spirv.size() &&
                   info.byte_code[0] == 0x07230203u
               ? 0
               : 1;
}
