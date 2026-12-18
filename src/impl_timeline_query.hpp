#pragma once

#include <queue>

#include "impl_core.hpp"
#include <hatsune/sync.hpp>


namespace hatsune
{
    struct TimelineQueryPoolZombie
    {
        VkQueryPool vk_timeline_query_pool = {};
    };
} // namespace hatsune

struct hatsune::ImplTimelineQueryPool final : ImplHandle
{
    ImplDevice * device = {};
    TimelineQueryPoolInfo info = {};
    VkQueryPool vk_timeline_query_pool = {};

    static void zero_ref_callback(ImplHandle const * handle);
};
