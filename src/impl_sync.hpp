#pragma once

#include "impl_core.hpp"
#include "backend/device.h"
#include "backend/sync.h"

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
    daxa_Device device = {};
    BinarySemaphoreInfo info = {};
    VkSemaphore vk_semaphore = {};

    static auto create(ImplDevice * device, BinarySemaphoreInfo const & info) -> BinarySemaphore;
    static void zero_ref_callback(ImplHandle const * handle);
};

struct hatsune::ImplTimelineSemaphore final : ImplHandle
{
    daxa_Device device = {};
    TimelineSemaphoreInfo info = {};
    VkSemaphore vk_semaphore = {};

    static void zero_ref_callback(ImplHandle const * handle);
};

struct hatsune::ImplEvent final : ImplHandle
{
    daxa_Device device = {};
    EventInfo info = {};
    VkEvent vk_event = {};

    static void zero_ref_callback(ImplHandle const * handle);
};
