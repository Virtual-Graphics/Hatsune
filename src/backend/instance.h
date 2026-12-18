#ifndef __DAXA_INSTANCE_H__
#define __DAXA_INSTANCE_H__

#include "device.h"

typedef daxa_Flags daxa_InstanceFlags;
static const daxa_InstanceFlags DAXA_INSTANCE_FLAG_DEBUG_UTIL = 0x1;
static const daxa_InstanceFlags DAXA_INSTANCE_FLAG_PARENT_MUST_OUTLIVE_CHILD = 0x2;

typedef struct
{
    daxa_InstanceFlags flags;
    daxa_SmallString engine_name;
    daxa_SmallString app_name;
} daxa_InstanceInfo;

DAXA_NO_DISCARD daxa_Result
daxa_create_instance(daxa_InstanceInfo const * info, daxa_Instance * out_instance);

DAXA_NO_DISCARD daxa_Result
daxa_instance_create_device_2(daxa_Instance instance, daxa_DeviceInfo2 const * info, daxa_Device * out_device);

// Returns previous ref count.
uint64_t
daxa_instance_inc_refcnt(daxa_Instance instance);
// Returns previous ref count.
uint64_t
daxa_instance_dec_refcnt(daxa_Instance instance);


VkInstance
daxa_instance_get_vk_instance(daxa_Instance instance);


#endif // #ifndef __DAXA_INSTANCE_H__
