#pragma once

#include "detail/bindings.inc"

#define HATSUNE_DETAIL_DECL_STORAGE_BUFFERS [vk::binding(HATSUNE_STORAGE_BUFFER_BINDING, 0)]
#define HATSUNE_DETAIL_DECL_STORAGE_IMAGES [vk::binding(HATSUNE_STORAGE_IMAGE_BINDING, 0)]
#define HATSUNE_DETAIL_DECL_SAMPLED_IMAGES [vk::binding(HATSUNE_SAMPLED_IMAGE_BINDING, 0)]
#define HATSUNE_DETAIL_DECL_SAMPLERS [vk::binding(HATSUNE_SAMPLER_BINDING, 0)]
#define HATSUNE_DETAIL_DECL_ACCELERATION_STRUCTURES [vk::binding(HATSUNE_ACCELERATION_STRUCTURE_BINDING, 0)]

#define HATSUNE_ID_INDEX_BITS 20
#define HATSUNE_ID_INDEX_MASK ((uint64_t(1) << HATSUNE_ID_INDEX_BITS) - uint64_t(1))
#define HATSUNE_ID_VERSION_OFFSET HATSUNE_ID_INDEX_BITS

#define HATSUNE_DETAIL_DECL_VEC_TYPES(SLANG_TYPE, ALIAS) \
    typedef SLANG_TYPE ALIAS;                   \
    typedef SLANG_TYPE ## 1 ALIAS ## vec1;      \
    typedef SLANG_TYPE ## 2 ALIAS ## vec2;      \
    typedef SLANG_TYPE ## 3 ALIAS ## vec3;      \
    typedef SLANG_TYPE ## 4 ALIAS ## vec4;

#define HATSUNE_DETAIL_DECL_MAT_TYPES(SLANG_TYPE, ALIAS)      \
    typedef matrix<SLANG_TYPE, 1, 1> ALIAS ## mat1x1; \
    typedef matrix<SLANG_TYPE, 2, 1> ALIAS ## mat1x2; \
    typedef matrix<SLANG_TYPE, 3, 1> ALIAS ## mat1x3; \
    typedef matrix<SLANG_TYPE, 4, 1> ALIAS ## mat1x4; \
    typedef matrix<SLANG_TYPE, 1, 2> ALIAS ## mat2x1; \
    typedef matrix<SLANG_TYPE, 2, 2> ALIAS ## mat2x2; \
    typedef matrix<SLANG_TYPE, 3, 2> ALIAS ## mat2x3; \
    typedef matrix<SLANG_TYPE, 4, 2> ALIAS ## mat2x4; \
    typedef matrix<SLANG_TYPE, 1, 3> ALIAS ## mat3x1; \
    typedef matrix<SLANG_TYPE, 2, 3> ALIAS ## mat3x2; \
    typedef matrix<SLANG_TYPE, 3, 3> ALIAS ## mat3x3; \
    typedef matrix<SLANG_TYPE, 4, 3> ALIAS ## mat3x4; \
    typedef matrix<SLANG_TYPE, 1, 4> ALIAS ## mat4x1; \
    typedef matrix<SLANG_TYPE, 2, 4> ALIAS ## mat4x2; \
    typedef matrix<SLANG_TYPE, 3, 4> ALIAS ## mat4x3; \
    typedef matrix<SLANG_TYPE, 4, 4> ALIAS ## mat4x4;

#define HATSUNE_DETAIL_DECL_VEC_MAT_8_16_32_64_TYPES(SLANG_TYPE, ALIAS)\
    HATSUNE_DETAIL_DECL_VEC_TYPES(SLANG_TYPE ## 8_t, ALIAS ## 8)\
    HATSUNE_DETAIL_DECL_VEC_TYPES(SLANG_TYPE ## 16_t, ALIAS ## 16)\
    HATSUNE_DETAIL_DECL_VEC_TYPES(SLANG_TYPE ## 32_t, ALIAS ## 32)\
    HATSUNE_DETAIL_DECL_VEC_TYPES(SLANG_TYPE ## 64_t, ALIAS ## 64)\
    HATSUNE_DETAIL_DECL_MAT_TYPES(SLANG_TYPE ## 8_t, ALIAS ## 8)\
    HATSUNE_DETAIL_DECL_MAT_TYPES(SLANG_TYPE ## 16_t, ALIAS ## 16)\
    HATSUNE_DETAIL_DECL_MAT_TYPES(SLANG_TYPE ## 32_t, ALIAS ## 32)\
    HATSUNE_DETAIL_DECL_MAT_TYPES(SLANG_TYPE ## 64_t, ALIAS ## 64)

namespace hatsune
{
    HATSUNE_DETAIL_DECL_VEC_MAT_8_16_32_64_TYPES(uint, u)
    HATSUNE_DETAIL_DECL_VEC_MAT_8_16_32_64_TYPES(int, i)
    HATSUNE_DETAIL_DECL_VEC_TYPES(half, f16)
    HATSUNE_DETAIL_DECL_VEC_TYPES(float, f32)
    HATSUNE_DETAIL_DECL_VEC_TYPES(double, f64)
    HATSUNE_DETAIL_DECL_MAT_TYPES(half, f16)
    HATSUNE_DETAIL_DECL_MAT_TYPES(float, f32)
    HATSUNE_DETAIL_DECL_MAT_TYPES(double, f64)
    HATSUNE_DETAIL_DECL_VEC_TYPES(bool, b32)
    HATSUNE_DETAIL_DECL_MAT_TYPES(bool, b32)

    HATSUNE_DETAIL_DECL_STORAGE_BUFFERS __DynamicResource buffers[];
    HATSUNE_DETAIL_DECL_STORAGE_BUFFERS coherent __DynamicResource buffers_coherent[];
    HATSUNE_DETAIL_DECL_STORAGE_IMAGES __DynamicResource storage_images[];
    HATSUNE_DETAIL_DECL_STORAGE_IMAGES coherent __DynamicResource storage_images_coherent[];
    HATSUNE_DETAIL_DECL_SAMPLED_IMAGES __DynamicResource sampled_images[];
    HATSUNE_DETAIL_DECL_SAMPLED_IMAGES coherent __DynamicResource sampled_images_coherent[];
    HATSUNE_DETAIL_DECL_SAMPLERS SamplerState samplers[];
    HATSUNE_DETAIL_DECL_ACCELERATION_STRUCTURES RaytracingAccelerationStructure acceleration_structures[];

    [[vk::binding(HATSUNE_BUFFER_DEVICE_ADDRESS_BUFFER_BINDING, 0)]] StructuredBuffer<u64> buffer_addresses;
    struct BufferId
    {
        u64 value;
        u32 index()
        {
            return u32(HATSUNE_ID_INDEX_MASK & value);
        }
        u64 version()
        {
            return (value >> HATSUNE_ID_VERSION_OFFSET);
        }
        b32 is_empty()
        {
            return value == 0;
        }
        u64 device_address()
        {
            return buffer_addresses[index()];
        }
    };

    struct ImageViewId
    {
        u64 value;
        u32 index()
        {
            return u32(HATSUNE_ID_INDEX_MASK & value);
        }
        u64 version()
        {
            return (value >> HATSUNE_ID_VERSION_OFFSET);
        }
        b32 is_empty()
        {
            return value == 0;
        }
    };

    struct ImageViewIndex
    {
        u32 value;
        u32 index()
        {
            return value;
        }
        b32 is_empty()
        {
            return value == 0;
        }
    };

    struct SamplerId
    {
        u64 value;
        u32 index()
        {
            return u32(HATSUNE_ID_INDEX_MASK & value);
        }
        u64 version()
        {
            return (value >> HATSUNE_ID_VERSION_OFFSET);
        }
        b32 is_empty()
        {
            return value == 0;
        }
        SamplerState get()
        {
            return samplers[index()];
        }
    };

    extension RaytracingAccelerationStructure
    {
        static RaytracingAccelerationStructure get(hatsune::u64 address)
        {
            return spirv_asm {
                result:$$RaytracingAccelerationStructure = OpConvertUToAccelerationStructureKHR $address
            };
        }
    }

    struct TlasId
    {
        u64 value;
        u32 index()
        {
            return u32(HATSUNE_ID_INDEX_MASK & value);
        }
        u64 version()
        {
            return (value >> HATSUNE_ID_VERSION_OFFSET);
        }
        b32 is_empty()
        {
            return value == 0;
        }
        RaytracingAccelerationStructure get()
        {
            return acceleration_structures[index()];
        }
    };

    extension ByteAddressBuffer
    {
        static ByteAddressBuffer get(hatsune::BufferId i) { return buffers[i.index()]; }
        static ByteAddressBuffer get_coherent(hatsune::BufferId i) { return buffers_coherent[i.index()]; }
    };

    extension RWByteAddressBuffer
    {
        static RWByteAddressBuffer get(hatsune::BufferId i) { return buffers[i.index()]; }
        static RWByteAddressBuffer get_coherent(hatsune::BufferId i) { return buffers_coherent[i.index()]; }
    };

    extension SamplerState
    {
        static SamplerState get(hatsune::SamplerId i) { return samplers[i.index()]; }
    }

} // namespace hatsune

#define HATSUNE_DETAIL_DECL_TEX_EXTENSION_FORMAT(TYPE)\
namespace hatsune\
{ \
    HATSUNE_DETAIL_DECL_STORAGE_IMAGES [[vk::image_format("r32ui")]] coherent TYPE<u32> TYPE ## u32_table[];\
    HATSUNE_DETAIL_DECL_STORAGE_IMAGES [[vk::image_format("r64ui")]] coherent TYPE<u64> TYPE ## u64_table[];\
} \
extension TYPE<hatsune::u32>\
{\
    static TYPE<hatsune::u32> get_formatted(hatsune::ImageViewId i) { return hatsune::TYPE ## u32_table[NonUniformResourceIndex(i.index())]; }\
    static TYPE<hatsune::u32> get_formatted(hatsune::ImageViewIndex i) { return hatsune::TYPE ## u32_table[NonUniformResourceIndex(i.index())]; }\
}\
extension TYPE<hatsune::u64>\
{\
    static TYPE<hatsune::u64> get_formatted(hatsune::ImageViewId i) { return hatsune::TYPE ## u64_table[NonUniformResourceIndex(i.index())]; }\
    static TYPE<hatsune::u64> get_formatted(hatsune::ImageViewIndex i) { return hatsune::TYPE ## u64_table[NonUniformResourceIndex(i.index())]; }\
}\
namespace hatsune {\
    extension TYPE ## Id<hatsune::u32>\
    {\
        TYPE<u32> get_formatted() { return TYPE<u32>::get_formatted(id); }\
    }\
    extension TYPE ## Id<hatsune::u64>\
    {\
        TYPE<u64> get_formatted() { return TYPE<u64>::get_formatted(id); }\
    }\
    extension TYPE ## Index<hatsune::u32>\
    {\
        TYPE<u32> get_formatted() { return TYPE<u32>::get_formatted(index); }\
    }\
    extension TYPE ## Index<hatsune::u64>\
    {\
        TYPE<u64> get_formatted() { return TYPE<u64>::get_formatted(index); }\
    }\
}

#define HATSUNE_DETAIL_DECL_TEX_EXTENSION(TYPE, TABLE)\
__generic<T : ITexelElement> extension TYPE<T>\
{\
    static TYPE<T> get(hatsune::ImageViewId i) { return TABLE[NonUniformResourceIndex(i.index())]; }\
    static TYPE<T> get(hatsune::ImageViewIndex i) { return TABLE[NonUniformResourceIndex(i.index())]; }\
    static TYPE<T> get_coherent(hatsune::ImageViewId i) { return TABLE ## _coherent[NonUniformResourceIndex(i.index())]; }\
    static TYPE<T> get_coherent(hatsune::ImageViewIndex i) { return TABLE ## _coherent[NonUniformResourceIndex(i.index())]; }\
}\
namespace hatsune\
{\
    __generic<T : ITexelElement>\
    struct TYPE ## Id\
    {\
        ImageViewId id;\
        TYPE<T> get() { return TYPE<T>::get(id); }\
        TYPE<T> get_coherent() { return TYPE<T>::get_coherent(id); }\
    };    \
    __generic<T : ITexelElement>\
    struct TYPE ## Index\
    {\
        ImageViewIndex index;\
        TYPE<T> get() { return TYPE<T>::get(index); }\
        TYPE<T> get_coherent() { return TYPE<T>::get_coherent(index); }\
    };\
}

HATSUNE_DETAIL_DECL_TEX_EXTENSION(RWTexture1D, hatsune::storage_images)
HATSUNE_DETAIL_DECL_TEX_EXTENSION(RWTexture2D, hatsune::storage_images)
HATSUNE_DETAIL_DECL_TEX_EXTENSION(RWTexture3D, hatsune::storage_images)
HATSUNE_DETAIL_DECL_TEX_EXTENSION(RWTexture1DArray, hatsune::storage_images)
HATSUNE_DETAIL_DECL_TEX_EXTENSION(RWTexture2DArray, hatsune::storage_images)
HATSUNE_DETAIL_DECL_TEX_EXTENSION_FORMAT(RWTexture1D)
HATSUNE_DETAIL_DECL_TEX_EXTENSION_FORMAT(RWTexture2D)
HATSUNE_DETAIL_DECL_TEX_EXTENSION_FORMAT(RWTexture3D)
HATSUNE_DETAIL_DECL_TEX_EXTENSION_FORMAT(RWTexture1DArray)
HATSUNE_DETAIL_DECL_TEX_EXTENSION_FORMAT(RWTexture2DArray)

HATSUNE_DETAIL_DECL_TEX_EXTENSION(Texture1D, hatsune::sampled_images)
HATSUNE_DETAIL_DECL_TEX_EXTENSION(Texture2D, hatsune::sampled_images)
HATSUNE_DETAIL_DECL_TEX_EXTENSION(Texture3D, hatsune::sampled_images)
HATSUNE_DETAIL_DECL_TEX_EXTENSION(Texture1DArray, hatsune::sampled_images)
HATSUNE_DETAIL_DECL_TEX_EXTENSION(Texture2DArray, hatsune::sampled_images)
HATSUNE_DETAIL_DECL_TEX_EXTENSION(TextureCube, hatsune::sampled_images)
HATSUNE_DETAIL_DECL_TEX_EXTENSION(TextureCubeArray, hatsune::sampled_images)
HATSUNE_DETAIL_DECL_TEX_EXTENSION(Texture2DMS, hatsune::sampled_images)

#undef HATSUNE_DETAIL_DECL_STORAGE_BUFFERS
#undef HATSUNE_DETAIL_DECL_STORAGE_IMAGES
#undef HATSUNE_DETAIL_DECL_SAMPLED_IMAGES
#undef HATSUNE_DETAIL_DECL_SAMPLERS
#undef HATSUNE_DETAIL_DECL_ACCELERATION_STRUCTURES
#undef HATSUNE_ID_INDEX_BITS
#undef HATSUNE_ID_INDEX_MASK
#undef HATSUNE_ID_VERSION_OFFSET
#undef HATSUNE_DETAIL_DECL_VEC_TYPES
#undef HATSUNE_DETAIL_DECL_MAT_TYPES
#undef HATSUNE_DETAIL_DECL_VEC_MAT_8_16_32_64_TYPES
#undef HATSUNE_DETAIL_DECL_TEX_EXTENSION_FORMAT
#undef HATSUNE_DETAIL_DECL_TEX_EXTENSION
