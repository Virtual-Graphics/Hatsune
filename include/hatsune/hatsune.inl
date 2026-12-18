#ifndef DAXA_DAXA_INL
#define DAXA_DAXA_INL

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
