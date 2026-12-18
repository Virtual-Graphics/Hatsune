#include "impl_core.hpp"
#include "impl_managed_ptr.hpp"

#include "impl_instance.hpp"
#include "impl_device.hpp"
#include "impl_swapchain.hpp"

// --- Begin Helpers ---

// clang-format off
auto hatsune::format_info(Format format) -> FormatInfo
{
    switch (static_cast<VkFormat>(format))
    {
    // --- Undefined ---
    case VK_FORMAT_UNDEFINED:                       return FormatInfo{0, 0, 0, FormatFlags::NONE};
    // --- 8-bit packed ---
    case VK_FORMAT_R4G4_UNORM_PACK8:                return FormatInfo{2, 4, 8, FormatFlags::NORM};
    // --- 16-bit packed ---
    case VK_FORMAT_R4G4B4A4_UNORM_PACK16:           return FormatInfo{4, 4, 16, FormatFlags::NORM};
    case VK_FORMAT_B4G4R4A4_UNORM_PACK16:           return FormatInfo{4, 4, 16, FormatFlags::NORM};
    case VK_FORMAT_R5G6B5_UNORM_PACK16:             return FormatInfo{3, 0, 16, FormatFlags::NORM};
    case VK_FORMAT_B5G6R5_UNORM_PACK16:             return FormatInfo{3, 0, 16, FormatFlags::NORM};
    case VK_FORMAT_R5G5B5A1_UNORM_PACK16:           return FormatInfo{4, 0, 16, FormatFlags::NORM};
    case VK_FORMAT_B5G5R5A1_UNORM_PACK16:           return FormatInfo{4, 0, 16, FormatFlags::NORM};
    case VK_FORMAT_A1R5G5B5_UNORM_PACK16:           return FormatInfo{4, 0, 16, FormatFlags::NORM};
    // --- R8 ---
    case VK_FORMAT_R8_UNORM:                        return FormatInfo{1, 8, 8, FormatFlags::NORM};
    case VK_FORMAT_R8_SNORM:                        return FormatInfo{1, 8, 8, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_R8_USCALED:                      return FormatInfo{1, 8, 8, FormatFlags::SCALED};
    case VK_FORMAT_R8_SSCALED:                      return FormatInfo{1, 8, 8, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_R8_UINT:                         return FormatInfo{1, 8, 8, FormatFlags::NONE};
    case VK_FORMAT_R8_SINT:                         return FormatInfo{1, 8, 8, FormatFlags::SIGNED};
    case VK_FORMAT_R8_SRGB:                         return FormatInfo{1, 8, 8, FormatFlags::SRGB};
    // --- R8G8 ---
    case VK_FORMAT_R8G8_UNORM:                      return FormatInfo{2, 8, 16, FormatFlags::NORM};
    case VK_FORMAT_R8G8_SNORM:                      return FormatInfo{2, 8, 16, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_R8G8_USCALED:                    return FormatInfo{2, 8, 16, FormatFlags::SCALED};
    case VK_FORMAT_R8G8_SSCALED:                    return FormatInfo{2, 8, 16, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_R8G8_UINT:                       return FormatInfo{2, 8, 16, FormatFlags::NONE};
    case VK_FORMAT_R8G8_SINT:                       return FormatInfo{2, 8, 16, FormatFlags::SIGNED};
    case VK_FORMAT_R8G8_SRGB:                       return FormatInfo{2, 8, 16, FormatFlags::SRGB};
    // --- R8G8B8 ---
    case VK_FORMAT_R8G8B8_UNORM:                    return FormatInfo{3, 8, 24, FormatFlags::NORM};
    case VK_FORMAT_R8G8B8_SNORM:                    return FormatInfo{3, 8, 24, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_R8G8B8_USCALED:                  return FormatInfo{3, 8, 24, FormatFlags::SCALED};
    case VK_FORMAT_R8G8B8_SSCALED:                  return FormatInfo{3, 8, 24, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_R8G8B8_UINT:                     return FormatInfo{3, 8, 24, FormatFlags::NONE};
    case VK_FORMAT_R8G8B8_SINT:                     return FormatInfo{3, 8, 24, FormatFlags::SIGNED};
    case VK_FORMAT_R8G8B8_SRGB:                     return FormatInfo{3, 8, 24, FormatFlags::SRGB};
    // --- B8G8R8 ---
    case VK_FORMAT_B8G8R8_UNORM:                    return FormatInfo{3, 8, 24, FormatFlags::NORM};
    case VK_FORMAT_B8G8R8_SNORM:                    return FormatInfo{3, 8, 24, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_B8G8R8_USCALED:                  return FormatInfo{3, 8, 24, FormatFlags::SCALED};
    case VK_FORMAT_B8G8R8_SSCALED:                  return FormatInfo{3, 8, 24, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_B8G8R8_UINT:                     return FormatInfo{3, 8, 24, FormatFlags::NONE};
    case VK_FORMAT_B8G8R8_SINT:                     return FormatInfo{3, 8, 24, FormatFlags::SIGNED};
    case VK_FORMAT_B8G8R8_SRGB:                     return FormatInfo{3, 8, 24, FormatFlags::SRGB};
    // --- R8G8B8A8 ---
    case VK_FORMAT_R8G8B8A8_UNORM:                  return FormatInfo{4, 8, 32, FormatFlags::NORM};
    case VK_FORMAT_R8G8B8A8_SNORM:                  return FormatInfo{4, 8, 32, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_R8G8B8A8_USCALED:                return FormatInfo{4, 8, 32, FormatFlags::SCALED};
    case VK_FORMAT_R8G8B8A8_SSCALED:                return FormatInfo{4, 8, 32, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_R8G8B8A8_UINT:                   return FormatInfo{4, 8, 32, FormatFlags::NONE};
    case VK_FORMAT_R8G8B8A8_SINT:                   return FormatInfo{4, 8, 32, FormatFlags::SIGNED};
    case VK_FORMAT_R8G8B8A8_SRGB:                   return FormatInfo{4, 8, 32, FormatFlags::SRGB};
    // --- B8G8R8A8 ---
    case VK_FORMAT_B8G8R8A8_UNORM:                  return FormatInfo{4, 8, 32, FormatFlags::NORM};
    case VK_FORMAT_B8G8R8A8_SNORM:                  return FormatInfo{4, 8, 32, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_B8G8R8A8_USCALED:                return FormatInfo{4, 8, 32, FormatFlags::SCALED};
    case VK_FORMAT_B8G8R8A8_SSCALED:                return FormatInfo{4, 8, 32, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_B8G8R8A8_UINT:                   return FormatInfo{4, 8, 32, FormatFlags::NONE};
    case VK_FORMAT_B8G8R8A8_SINT:                   return FormatInfo{4, 8, 32, FormatFlags::SIGNED};
    case VK_FORMAT_B8G8R8A8_SRGB:                   return FormatInfo{4, 8, 32, FormatFlags::SRGB};
    // --- A8B8G8R8 packed ---
    case VK_FORMAT_A8B8G8R8_UNORM_PACK32:           return FormatInfo{4, 8, 32, FormatFlags::NORM};
    case VK_FORMAT_A8B8G8R8_SNORM_PACK32:           return FormatInfo{4, 8, 32, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_A8B8G8R8_USCALED_PACK32:         return FormatInfo{4, 8, 32, FormatFlags::SCALED};
    case VK_FORMAT_A8B8G8R8_SSCALED_PACK32:         return FormatInfo{4, 8, 32, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_A8B8G8R8_UINT_PACK32:            return FormatInfo{4, 8, 32, FormatFlags::NONE};
    case VK_FORMAT_A8B8G8R8_SINT_PACK32:            return FormatInfo{4, 8, 32, FormatFlags::SIGNED};
    case VK_FORMAT_A8B8G8R8_SRGB_PACK32:            return FormatInfo{4, 8, 32, FormatFlags::SRGB};
    // --- A2R10G10B10 / A2B10G10R10 packed ---
    case VK_FORMAT_A2R10G10B10_UNORM_PACK32:        return FormatInfo{4, 0, 32, FormatFlags::NORM};
    case VK_FORMAT_A2R10G10B10_SNORM_PACK32:        return FormatInfo{4, 0, 32, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_A2R10G10B10_USCALED_PACK32:      return FormatInfo{4, 0, 32, FormatFlags::SCALED};
    case VK_FORMAT_A2R10G10B10_SSCALED_PACK32:      return FormatInfo{4, 0, 32, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_A2R10G10B10_UINT_PACK32:         return FormatInfo{4, 0, 32, FormatFlags::NONE};
    case VK_FORMAT_A2R10G10B10_SINT_PACK32:         return FormatInfo{4, 0, 32, FormatFlags::SIGNED};
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32:        return FormatInfo{4, 0, 32, FormatFlags::NORM};
    case VK_FORMAT_A2B10G10R10_SNORM_PACK32:        return FormatInfo{4, 0, 32, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_A2B10G10R10_USCALED_PACK32:      return FormatInfo{4, 0, 32, FormatFlags::SCALED};
    case VK_FORMAT_A2B10G10R10_SSCALED_PACK32:      return FormatInfo{4, 0, 32, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_A2B10G10R10_UINT_PACK32:         return FormatInfo{4, 0, 32, FormatFlags::NONE};
    case VK_FORMAT_A2B10G10R10_SINT_PACK32:         return FormatInfo{4, 0, 32, FormatFlags::SIGNED};
    // --- R16 ---
    case VK_FORMAT_R16_UNORM:                       return FormatInfo{1, 16, 16, FormatFlags::NORM};
    case VK_FORMAT_R16_SNORM:                       return FormatInfo{1, 16, 16, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_R16_USCALED:                     return FormatInfo{1, 16, 16, FormatFlags::SCALED};
    case VK_FORMAT_R16_SSCALED:                     return FormatInfo{1, 16, 16, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_R16_UINT:                        return FormatInfo{1, 16, 16, FormatFlags::NONE};
    case VK_FORMAT_R16_SINT:                        return FormatInfo{1, 16, 16, FormatFlags::SIGNED};
    case VK_FORMAT_R16_SFLOAT:                      return FormatInfo{1, 16, 16, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- R16G16 ---
    case VK_FORMAT_R16G16_UNORM:                    return FormatInfo{2, 16, 32, FormatFlags::NORM};
    case VK_FORMAT_R16G16_SNORM:                    return FormatInfo{2, 16, 32, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_R16G16_USCALED:                  return FormatInfo{2, 16, 32, FormatFlags::SCALED};
    case VK_FORMAT_R16G16_SSCALED:                  return FormatInfo{2, 16, 32, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_R16G16_UINT:                     return FormatInfo{2, 16, 32, FormatFlags::NONE};
    case VK_FORMAT_R16G16_SINT:                     return FormatInfo{2, 16, 32, FormatFlags::SIGNED};
    case VK_FORMAT_R16G16_SFLOAT:                   return FormatInfo{2, 16, 32, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- R16G16B16 ---
    case VK_FORMAT_R16G16B16_UNORM:                 return FormatInfo{3, 16, 48, FormatFlags::NORM};
    case VK_FORMAT_R16G16B16_SNORM:                 return FormatInfo{3, 16, 48, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_R16G16B16_USCALED:               return FormatInfo{3, 16, 48, FormatFlags::SCALED};
    case VK_FORMAT_R16G16B16_SSCALED:               return FormatInfo{3, 16, 48, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_R16G16B16_UINT:                  return FormatInfo{3, 16, 48, FormatFlags::NONE};
    case VK_FORMAT_R16G16B16_SINT:                  return FormatInfo{3, 16, 48, FormatFlags::SIGNED};
    case VK_FORMAT_R16G16B16_SFLOAT:                return FormatInfo{3, 16, 48, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- R16G16B16A16 ---
    case VK_FORMAT_R16G16B16A16_UNORM:              return FormatInfo{4, 16, 64, FormatFlags::NORM};
    case VK_FORMAT_R16G16B16A16_SNORM:              return FormatInfo{4, 16, 64, FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_R16G16B16A16_USCALED:            return FormatInfo{4, 16, 64, FormatFlags::SCALED};
    case VK_FORMAT_R16G16B16A16_SSCALED:            return FormatInfo{4, 16, 64, FormatFlags::SCALED | FormatFlags::SIGNED};
    case VK_FORMAT_R16G16B16A16_UINT:               return FormatInfo{4, 16, 64, FormatFlags::NONE};
    case VK_FORMAT_R16G16B16A16_SINT:               return FormatInfo{4, 16, 64, FormatFlags::SIGNED};
    case VK_FORMAT_R16G16B16A16_SFLOAT:             return FormatInfo{4, 16, 64, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- R32 ---
    case VK_FORMAT_R32_UINT:                        return FormatInfo{1, 32, 32, FormatFlags::NONE};
    case VK_FORMAT_R32_SINT:                        return FormatInfo{1, 32, 32, FormatFlags::SIGNED};
    case VK_FORMAT_R32_SFLOAT:                      return FormatInfo{1, 32, 32, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- R32G32 ---
    case VK_FORMAT_R32G32_UINT:                     return FormatInfo{2, 32, 64, FormatFlags::NONE};
    case VK_FORMAT_R32G32_SINT:                     return FormatInfo{2, 32, 64, FormatFlags::SIGNED};
    case VK_FORMAT_R32G32_SFLOAT:                   return FormatInfo{2, 32, 64, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- R32G32B32 ---
    case VK_FORMAT_R32G32B32_UINT:                  return FormatInfo{3, 32, 96, FormatFlags::NONE};
    case VK_FORMAT_R32G32B32_SINT:                  return FormatInfo{3, 32, 96, FormatFlags::SIGNED};
    case VK_FORMAT_R32G32B32_SFLOAT:                return FormatInfo{3, 32, 96, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- R32G32B32A32 ---
    case VK_FORMAT_R32G32B32A32_UINT:               return FormatInfo{4, 32, 128, FormatFlags::NONE};
    case VK_FORMAT_R32G32B32A32_SINT:               return FormatInfo{4, 32, 128, FormatFlags::SIGNED};
    case VK_FORMAT_R32G32B32A32_SFLOAT:             return FormatInfo{4, 32, 128, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- R64 ---
    case VK_FORMAT_R64_UINT:                        return FormatInfo{1, 64, 64, FormatFlags::NONE};
    case VK_FORMAT_R64_SINT:                        return FormatInfo{1, 64, 64, FormatFlags::SIGNED};
    case VK_FORMAT_R64_SFLOAT:                      return FormatInfo{1, 64, 64, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- R64G64 ---
    case VK_FORMAT_R64G64_UINT:                     return FormatInfo{2, 64, 128, FormatFlags::NONE};
    case VK_FORMAT_R64G64_SINT:                     return FormatInfo{2, 64, 128, FormatFlags::SIGNED};
    case VK_FORMAT_R64G64_SFLOAT:                   return FormatInfo{2, 64, 128, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- R64G64B64 (element_bits overflows u8; stored as 0) ---
    case VK_FORMAT_R64G64B64_UINT:                  return FormatInfo{3, 64, 0, FormatFlags::NONE};
    case VK_FORMAT_R64G64B64_SINT:                  return FormatInfo{3, 64, 0, FormatFlags::SIGNED};
    case VK_FORMAT_R64G64B64_SFLOAT:                return FormatInfo{3, 64, 0, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- R64G64B64A64 ---
    case VK_FORMAT_R64G64B64A64_UINT:               return FormatInfo{4, 64, 0, FormatFlags::NONE};
    case VK_FORMAT_R64G64B64A64_SINT:               return FormatInfo{4, 64, 0, FormatFlags::SIGNED};
    case VK_FORMAT_R64G64B64A64_SFLOAT:             return FormatInfo{4, 64, 0, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- Special packed ---
    case VK_FORMAT_B10G11R11_UFLOAT_PACK32:         return FormatInfo{3, 0, 32, FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_E5B9G9R9_UFLOAT_PACK32:          return FormatInfo{3, 0, 32, FormatFlags::FLOAT | FormatFlags::SIGNED};
    // --- Depth/stencil ---
    case VK_FORMAT_D16_UNORM:                       return FormatInfo{1, 16, 16, FormatFlags::DEPTH | FormatFlags::NORM};
    case VK_FORMAT_X8_D24_UNORM_PACK32:             return FormatInfo{1, 24, 32, FormatFlags::DEPTH | FormatFlags::NORM};
    case VK_FORMAT_D32_SFLOAT:                      return FormatInfo{1, 32, 32, FormatFlags::DEPTH | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_S8_UINT:                         return FormatInfo{1, 8, 8, FormatFlags::STENCIL | FormatFlags::NONE};
    case VK_FORMAT_D16_UNORM_S8_UINT:               return FormatInfo{2, 0, 24, FormatFlags::DEPTH | FormatFlags::STENCIL};
    case VK_FORMAT_D24_UNORM_S8_UINT:               return FormatInfo{2, 0, 32, FormatFlags::DEPTH | FormatFlags::STENCIL};
    case VK_FORMAT_D32_SFLOAT_S8_UINT:              return FormatInfo{2, 0, 0, FormatFlags::DEPTH | FormatFlags::STENCIL};
    // --- Block-compressed (BCn) ---
    case VK_FORMAT_BC1_RGB_UNORM_BLOCK:             return FormatInfo{3, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_BC1_RGB_SRGB_BLOCK:              return FormatInfo{3, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:            return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:             return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_BC2_UNORM_BLOCK:                 return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_BC2_SRGB_BLOCK:                  return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_BC3_UNORM_BLOCK:                 return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_BC3_SRGB_BLOCK:                  return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_BC4_UNORM_BLOCK:                 return FormatInfo{1, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_BC4_SNORM_BLOCK:                 return FormatInfo{1, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_BC5_UNORM_BLOCK:                 return FormatInfo{2, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_BC5_SNORM_BLOCK:                 return FormatInfo{2, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_BC6H_UFLOAT_BLOCK:               return FormatInfo{3, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_BC6H_SFLOAT_BLOCK:               return FormatInfo{3, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_BC7_UNORM_BLOCK:                 return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_BC7_SRGB_BLOCK:                  return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    // --- ETC2 / EAC ---
    case VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK:         return FormatInfo{3, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ETC2_R8G8B8_SRGB_BLOCK:          return FormatInfo{3, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK:       return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK:        return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK:       return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK:        return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_EAC_R11_UNORM_BLOCK:             return FormatInfo{1, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_EAC_R11_SNORM_BLOCK:             return FormatInfo{1, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM | FormatFlags::SIGNED};
    case VK_FORMAT_EAC_R11G11_UNORM_BLOCK:          return FormatInfo{2, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_EAC_R11G11_SNORM_BLOCK:          return FormatInfo{2, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM | FormatFlags::SIGNED};
    // --- ASTC (all blocks, UNORM/SRGB/SFLOAT) ---
    case VK_FORMAT_ASTC_4x4_UNORM_BLOCK:            return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_4x4_SRGB_BLOCK:             return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_5x4_UNORM_BLOCK:            return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_5x4_SRGB_BLOCK:             return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_5x5_UNORM_BLOCK:            return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_5x5_SRGB_BLOCK:             return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_6x5_UNORM_BLOCK:            return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_6x5_SRGB_BLOCK:             return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_6x6_UNORM_BLOCK:            return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_6x6_SRGB_BLOCK:             return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_8x5_UNORM_BLOCK:            return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_8x5_SRGB_BLOCK:             return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_8x6_UNORM_BLOCK:            return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_8x6_SRGB_BLOCK:             return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_8x8_UNORM_BLOCK:            return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_8x8_SRGB_BLOCK:             return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_10x5_UNORM_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_10x5_SRGB_BLOCK:            return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_10x6_UNORM_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_10x6_SRGB_BLOCK:            return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_10x8_UNORM_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_10x8_SRGB_BLOCK:            return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_10x10_UNORM_BLOCK:          return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_10x10_SRGB_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_12x10_UNORM_BLOCK:          return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_12x10_SRGB_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    case VK_FORMAT_ASTC_12x12_UNORM_BLOCK:          return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::NORM};
    case VK_FORMAT_ASTC_12x12_SRGB_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::SRGB};
    // --- ASTC HDR (SFLOAT) ---
    case VK_FORMAT_ASTC_4x4_SFLOAT_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_5x4_SFLOAT_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_5x5_SFLOAT_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_6x5_SFLOAT_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_6x6_SFLOAT_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_8x5_SFLOAT_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_8x6_SFLOAT_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_8x8_SFLOAT_BLOCK:           return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_10x5_SFLOAT_BLOCK:          return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_10x6_SFLOAT_BLOCK:          return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_10x8_SFLOAT_BLOCK:          return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_10x10_SFLOAT_BLOCK:         return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_12x10_SFLOAT_BLOCK:         return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    case VK_FORMAT_ASTC_12x12_SFLOAT_BLOCK:         return FormatInfo{4, 0, 0, FormatFlags::COMPRESSED | FormatFlags::FLOAT | FormatFlags::SIGNED};
    default: return FormatInfo{0, 0, 0, FormatFlags::NONE};
    }
}
// clang-format on

auto hatsune::is_format_depth(Format format) -> bool
{
    return (format_info(format).flags & FormatFlags::DEPTH) != FormatFlags::NONE;
}

auto hatsune::is_format_stencil(Format format) -> bool
{
    return (format_info(format).flags & FormatFlags::STENCIL) != FormatFlags::NONE;
}

auto hatsune::is_format_depth_stencil(Format format) -> bool
{
    return (format_info(format).flags & (FormatFlags::DEPTH | FormatFlags::STENCIL)) != FormatFlags::NONE;
}

auto hatsune::is_format_float(Format format) -> bool
{
    return (format_info(format).flags & FormatFlags::FLOAT) != FormatFlags::NONE;
}

auto hatsune::is_format_int(Format format) -> bool
{
    FormatFlags const flags = format_info(format).flags;
    FormatFlags const non_int = FormatFlags::FLOAT | FormatFlags::NORM | FormatFlags::SRGB | FormatFlags::SCALED;
    return (flags & non_int) == FormatFlags::NONE && flags != FormatFlags::NONE;
}

auto infer_aspect_from_format(Format format) -> VkImageAspectFlags
{
    if (is_format_depth_stencil(format))
    {
        return (is_format_depth(format) ? VK_IMAGE_ASPECT_DEPTH_BIT : 0u) | (is_format_stencil(format) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0u);
    }
    return VK_IMAGE_ASPECT_COLOR_BIT;
}

auto make_subresource_range(ImageMipArraySlice const & slice, VkImageAspectFlags aspect) -> VkImageSubresourceRange
{
    return VkImageSubresourceRange{
        .aspectMask = aspect,
        .baseMipLevel = slice.base_mip_level,
        .levelCount = slice.level_count,
        .baseArrayLayer = slice.base_array_layer,
        .layerCount = slice.layer_count,
    };
}

auto make_subresource_layers(ImageArraySlice const & slice, VkImageAspectFlags aspect) -> VkImageSubresourceLayers
{
    return VkImageSubresourceLayers{
        .aspectMask = aspect,
        .mipLevel = slice.mip_level,
        .baseArrayLayer = slice.base_array_layer,
        .layerCount = slice.layer_count,
    };
}

AccelerationStructureBuildBatch::AccelerationStructureBuildBatch(ImplDevice const & device, BuildAccelerationStructuresInfo const & info)
{
    // Reserve once before storing pointers into the geometry vector.
    usize count = 0;
    for (auto const & tlas : info.tlas_build_infos)
        count += tlas.instances.size();
    for (auto const & blas : info.blas_build_infos)
        count += std::visit([](auto entries) { return entries.size(); }, blas.geometries);
    geometries.reserve(count);
    primitive_counts.reserve(count);
    builds.reserve(info.tlas_build_infos.size() + info.blas_build_infos.size());

    auto append = [&](auto const & build, auto src, auto dst, auto entries, VkAccelerationStructureTypeKHR type)
    {
        if (entries.empty() || (type == VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR && entries.size() != 1))
            check_result(BackendResult::RANGE_OUT_OF_BOUNDS, "expected one instance geometry per TLAS and at least one geometry per BLAS");
        auto const start = geometries.size();
        for (auto const & entry : entries)
        {
            VkAccelerationStructureGeometryKHR geometry{.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
            geometry.flags = entry.flags.data;
            using Entry = std::remove_cvref_t<decltype(entry)>;
            if constexpr (std::same_as<Entry, TlasInstanceInfo>)
            {
                geometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
                geometry.geometry.instances = {
                    .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR,
                    .arrayOfPointers = entry.is_data_array_of_pointers,
                    .data = {.deviceAddress = entry.data},
                };
            }
            else if constexpr (std::same_as<Entry, BlasTriangleGeometryInfo>)
            {
                geometry.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
                geometry.geometry.triangles = {
                    .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR,
                    .vertexFormat = static_cast<VkFormat>(entry.vertex_format),
                    .vertexData = {.deviceAddress = entry.vertex_data},
                    .vertexStride = entry.vertex_stride,
                    .maxVertex = entry.max_vertex,
                    .indexType = static_cast<VkIndexType>(entry.index_type),
                    .indexData = {.deviceAddress = entry.index_data},
                    .transformData = {.deviceAddress = entry.transform_data},
                };
            }
            else
            {
                geometry.geometryType = VK_GEOMETRY_TYPE_AABBS_KHR;
                geometry.geometry.aabbs = {
                    .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_AABBS_DATA_KHR,
                    .data = {.deviceAddress = entry.data},
                    .stride = entry.stride,
                };
            }
            geometries.push_back(geometry);
            primitive_counts.push_back(entry.count);
        }
        builds.push_back({
            .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR,
            .type = type,
            .flags = build.flags.data,
            .mode = build.update ? VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR : VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR,
            .srcAccelerationStructure = src.is_empty() ? nullptr : device.hot_slot(src).vk_acceleration_structure,
            .dstAccelerationStructure = dst.is_empty() ? nullptr : device.hot_slot(dst).vk_acceleration_structure,
            .geometryCount = static_cast<u32>(entries.size()),
            .pGeometries = geometries.data() + start,
            .scratchData = {.deviceAddress = build.scratch_data},
        });
    };
    for (auto const & tlas : info.tlas_build_infos)
        append(tlas, tlas.src_tlas, tlas.dst_tlas, tlas.instances, VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR);
    for (auto const & blas : info.blas_build_infos)
        std::visit([&](auto entries) { append(blas, blas.src_blas, blas.dst_blas, entries, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR); }, blas.geometries);
}

// --- End Helpers ---

// --- Begin ImplHandle ---

auto ImplHandle::inc_refcnt() const -> u64
{
    return std::atomic_ref{this->ref_count}.fetch_add(1, std::memory_order::relaxed);
}

auto ImplHandle::dec_refcnt(void (*zero_ref_callback)(ImplHandle const *), ImplInstance const * instance) const -> u64
{
    bool const validate_children = instance != nullptr && (instance->info.flags & InstanceFlagBits::PARENT_MUST_OUTLIVE_CHILD) != InstanceFlagBits::NONE;
    // Must be read before the decrement, after it the object may already be destroyed by another thread.
    auto const child_refs = validate_children ? std::atomic_ref{this->child_ref_count}.load(std::memory_order::acquire) : 0ull;
    // acq_rel: the destroying thread must see all writes made while other references were alive.
    auto const prev = std::atomic_ref{this->ref_count}.fetch_sub(1, std::memory_order::acq_rel);
    if (prev == 1)
    {
        zero_ref_callback(this);
    }
    else if (validate_children)
    {
        // User handles = ref_count - child_ref_count. The two counters are separate atomics, so this is not an exact
        // snapshot under concurrent child changes, which is fine for validation.
        // Fires when the last user handle is gone but children still keep the object alive.
        [[maybe_unused]] bool const last_user_handle_dropped = prev - 1 <= child_refs;
        HATSUNE_ASSERT(!last_user_handle_dropped, "not all children have been destroyed prior to destroying object");
    }
    return prev;
}

auto ImplHandle::get_refcnt() const -> u64
{
    return std::atomic_ref{this->ref_count}.load(std::memory_order::relaxed);
}

auto ImplHandle::impl_inc_child_refcnt([[maybe_unused]] char const * callsite) const -> u64
{
    // Owning count first, so the child count is never observed larger than the owning count.
    std::atomic_ref{this->ref_count}.fetch_add(1, std::memory_order::relaxed);
    return std::atomic_ref{this->child_ref_count}.fetch_add(1, std::memory_order::relaxed);
}

auto ImplHandle::impl_dec_child_refcnt(void (*zero_ref_callback)(ImplHandle const *), ImplInstance * /*unused*/, [[maybe_unused]] char const * callsite) const -> u64
{
    // Child count first, so it is never observed larger than the owning count.
    auto const prev_child_refs = std::atomic_ref{this->child_ref_count}.fetch_sub(1, std::memory_order::relaxed);
    auto const prev = std::atomic_ref{this->ref_count}.fetch_sub(1, std::memory_order::acq_rel);
    if (prev == 1)
    {
        zero_ref_callback(this);
    }
    return prev_child_refs;
}

auto ImplHandle::get_child_refcnt() const -> u64
{
    return std::atomic_ref{this->child_ref_count}.load(std::memory_order::relaxed);
}

// --- End ImplHandle ---

// --- Begin ImplMemoryBlock ---

auto Device::create_memory(MemoryBlockInfo const & info) -> MemoryBlock
{
    auto const & req = info.requirements;
    if (req.memory_type_bits == 0)
        check_result(BackendResult::ERROR_ZERO_REQUIRED_MEMORY_TYPE_BITS, "no compatible memory type");
    VkMemoryRequirements const requirements{req.size, req.alignment, req.memory_type_bits};
    VmaAllocationCreateInfo create{
        .flags = info.flags.data,
        .usage = VMA_MEMORY_USAGE_UNKNOWN,
        .requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        .memoryTypeBits = req.memory_type_bits,
        .priority = 0.5f,
    };
    if ((info.flags & (MemoryFlagBits::HOST_ACCESS_RANDOM | MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE)) != MemoryFlagBits::NONE)
    {
        create.flags |= VMA_ALLOCATION_CREATE_MAPPED_BIT;
        create.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        if ((info.flags & MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE) != MemoryFlagBits::NONE)
            create.preferredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    }
    auto impl = std::make_unique<ImplMemoryBlock>();
    impl->device = object;
    impl->info = info;
    check_result(static_cast<BackendResult>(vmaAllocateMemory(object->vma_allocator, &requirements, &create, &impl->allocation, &impl->alloc_info)),
                 "failed to allocate memory block");
    object->inc_child_refcnt();
    MemoryBlock block;
    block.object = impl.release();
    return block;
}

auto MemoryBlock::info() const -> MemoryBlockInfo const & { return object->info; }

void ImplMemoryBlock::zero_ref_callback(ImplHandle const * handle)
{
    auto const * self = static_cast<ImplMemoryBlock const *>(handle);
    {
        // The lock must be released before dropping the device reference:
        // destroying the device collects garbage, which locks zombies_mtx again.
        std::unique_lock const lock{self->device->zombies_mtx};
        u64 const submit_timeline_value = self->device->global_submit_timeline.load(std::memory_order::relaxed);
        self->device->memory_block_zombies.emplace_front(
            submit_timeline_value,
            MemoryBlockZombie{
                .allocation = self->allocation,
            });
    }
    self->device->dec_child_refcnt(
        ImplDevice::zero_ref_callback,
        self->device->instance);
    delete self;
}

// --- End ImplMemoryBlock ---

template struct hatsune::ManagedPtr<hatsune::ImplInstance>;
template struct hatsune::ManagedPtr<hatsune::ImplDevice>;
template struct hatsune::ManagedPtr<hatsune::ImplExecutableCommandList>;
template struct hatsune::ManagedPtr<hatsune::ImplSwapchain>;
template struct hatsune::ManagedPtr<hatsune::ImplMemoryBlock>;
template struct hatsune::ManagedPtr<hatsune::ImplTimelineQueryPool>;
template struct hatsune::ManagedPtr<hatsune::ImplBinarySemaphore>;
template struct hatsune::ManagedPtr<hatsune::ImplTimelineSemaphore>;
template struct hatsune::ManagedPtr<hatsune::ImplEvent>;
