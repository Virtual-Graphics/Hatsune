#ifndef DAXA_DAXA_INL
#define DAXA_DAXA_INL

#define DAXA_GPU_TABLE_SET_BINDING 0
#define DAXA_STORAGE_BUFFER_BINDING 0
#define DAXA_STORAGE_IMAGE_BINDING 1
#define DAXA_SAMPLED_IMAGE_BINDING 2
#define DAXA_SAMPLER_BINDING 3
#define DAXA_BUFFER_DEVICE_ADDRESS_BUFFER_BINDING 4
#define DAXA_ACCELERATION_STRUCTURE_BINDING 5

#if defined(__cplusplus)
#define DAXA_SHADER 0
#include <hatsune/hatsune.hpp>
/// @brief Buffer ptr enable is ignored in c++.
#define DAXA_FWD_DECL_BUFFER_PTR(STRUCT_TYPE)
#define DAXA_DECL_BUFFER_PTR(STRUCT_TYPE)
#define DAXA_DECL_BUFFER_PTR_ALIGN(STRUCT_TYPE, ALIGN)
/// @brief Buffer ptr types map to the buffer device address type in hatsune.
#define daxa_RWBufferPtr(x) hatsune::types::DeviceAddress
/// @brief Buffer ptr types map to the buffer device address type in hatsune.
#define daxa_BufferPtr(x) hatsune::types::DeviceAddress

#else // SLANG

#define DAXA_SHADER 1
#include "hatsune/hatsune.slang"

#endif
#endif
