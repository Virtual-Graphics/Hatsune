#pragma once

#include "impl_core.hpp"

struct SemaphoreZombie
{
    VkSemaphore vk_semaphore = {};
};

struct EventZombie
{
    VkEvent vk_event = {};
};

struct hatsune::ImplBinarySemaphore final : ImplHandle
{
    ImplDevice * device = {};
    BinarySemaphoreInfo info = {};
    VkSemaphore vk_semaphore = {};

    static auto create(ImplDevice * device, BinarySemaphoreInfo const & info) -> BinarySemaphore;
    static void zero_ref_callback(ImplHandle const * handle);
};

struct hatsune::ImplTimelineSemaphore final : ImplHandle
{
    ImplDevice * device = {};
    TimelineSemaphoreInfo info = {};
    VkSemaphore vk_semaphore = {};

    static void zero_ref_callback(ImplHandle const * handle);
};

struct hatsune::ImplEvent final : ImplHandle
{
    ImplDevice * device = {};
    EventInfo info = {};
    VkEvent vk_event = {};

    static void zero_ref_callback(ImplHandle const * handle);
};
