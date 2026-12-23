#include <hatsune/utils/task_graph.hpp>

#include <iostream>
#include <memory>

namespace hs = hatsune;

template <typename... Args>
concept CanRead = requires(hs::Task & task, Args... args) { task.reads(args...); };
template <typename... Args>
concept CanSample = requires(hs::Task & task, Args... args) { task.samples(args...); };
static_assert(CanRead<hs::TaskBlasView, hs::TaskTlasView, hs::TaskBufferView>);
static_assert(!CanRead<> && !CanRead<hs::TaskStages> && !CanRead<hs::TaskBufferView, hs::TaskStages>);
static_assert(CanSample<hs::TaskStages, hs::ImageViewType, hs::TaskImageView>);
static_assert(!CanSample<hs::TaskBufferView> && !CanRead<hs::ImageViewType, hs::TaskBufferView>);
static_assert(std::movable<hs::Task> && !std::copyable<hs::Task>);

struct Capture
{
    int & destructions;
    int calls = 0;
    ~Capture() { ++destructions; }
};

auto main() -> int
{
    auto instance = hs::create_instance({});
    auto const selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    auto const queue = device.queue_count(hs::QueueType::COMPUTE) ? hs::QUEUE_COMPUTE_0 : hs::QUEUE_MAIN;
    auto const info = hs::ImageInfo{.size = {8, 8, 1}, .mip_level_count = 4, .usage = hs::ImageUsageFlagBits::SHADER_SAMPLED};
    auto const images = std::array{device.create_image(info), device.create_image(info)};
    auto external = hs::ExternalTaskImage({.image = images[0], .name = "source"});
    std::array<hs::ImageViewId, 2> previous{};
    int destructions = 0;
    int calls = 0;
    bool valid = true;
    {
        // Force arena growth while recording. Names and attachment records from
        // earlier blocks must survive compilation and all three executions.
        auto graph = hs::TaskGraph({.device = device, .task_memory_pool_size = 32, .default_queue = queue, .name = "mip replay"});
        auto const slice = graph.register_image(external).mips(1, 2);
        auto task = hs::ComputeTask(std::string{"mips"});
        task.samples(hs::ImageViewType::REGULAR_2D, slice).as_mip_array();
        graph.add_task(task.executes([&, slice, state = std::make_unique<Capture>(destructions)](hs::TaskInterface ti)
        {
            valid &= ti.queue == queue && ti.task_name == "mips" && ti.id(slice) == external.id();
            valid &= ++state->calls == ++calls;
            valid &= ti.get(slice).view_ids.size() == previous.size();
            for (hs::u32 mip = 0; mip < previous.size(); ++mip)
            {
                hs::ImageViewId view{};
                ti.bind(view, slice, mip);
                auto const current = ti.image_view_info(slice, mip).value();
                valid &= current.image == external.id() && current.slice.base_mip_level == mip + 1 && current.slice.level_count == 1;
                if (calls == 2)
                    valid &= view == previous[mip];
                if (calls == 3)
                    valid &= view != previous[mip] && !device.is_id_valid(previous[mip]);
                previous[mip] = view;
            }
        }));
        graph.submit();
        graph.complete();
        // Reject future dependencies before recording any callbacks or mutating replay state.
        try
        {
            graph.execute(std::array{std::pair{queue, device.latest_queue_submit_index(queue) + 1}});
            valid = false;
        }
        catch (std::invalid_argument const &)
        {
            valid &= calls == 0;
        }
        auto first = graph.execute();
        graph.execute(first.submissions.span()).wait(device);
        external.set_image(images[1]);
        graph.execute().wait(device);
        valid &= calls == 3 && destructions == 0;
    }
    valid &= destructions == 1;
    for (auto view : previous)
        valid &= !device.is_id_valid(view);
    for (auto image : images)
    {
        valid &= device.is_id_valid(image.default_view());
        device.destroy_image(image);
    }
    device.collect_garbage();
    if (!valid)
        std::cerr << "Invalid mip view, queue or callback lifetime: " << calls << " recordings, " << destructions << " destructions\n";
    return valid ? 0 : 1;
}
