#pragma once

#include <string_view>
#include <vector>
#include <cstdint>
#include <cstddef>
#include <array>
#include <concepts>
#include <span>
#include <variant>
#include <limits>
#include <utility>

#include <hatsune/core.hpp>

namespace hatsune
{
    inline namespace types
    {
        using u8 = std::uint8_t;
        using u16 = std::uint16_t;
        using u32 = std::uint32_t;
        using u64 = std::uint64_t;
        using usize = std::size_t;
        using b32 = u32;

        using i8 = std::int8_t;
        using i16 = std::int16_t;
        using i32 = std::int32_t;
        using i64 = std::int64_t;
        using isize = std::ptrdiff_t;

        using f32 = float;
        using f64 = double;

        using DeviceAddress = u64;
    } // namespace types

    // Reference operations are instantiated by the owning module, where Impl is complete.
    template <typename Impl>
    struct ManagedPtr
    {
        ManagedPtr() = default;
        ManagedPtr(ManagedPtr const & other) : object{other.object}
        {
            if (object)
                retain(object);
        }
        ManagedPtr(ManagedPtr && other) noexcept : object{std::exchange(other.object, nullptr)} {}
        ~ManagedPtr()
        {
            if (object)
                release(object);
        }

        auto operator=(ManagedPtr other) noexcept -> ManagedPtr &
        {
            std::swap(object, other.object);
            return *this;
        }

        [[nodiscard]] auto is_valid() const -> bool { return object != nullptr; }
        [[nodiscard]] auto get() const -> Impl * { return object; }

      protected:
        Impl * object = nullptr;

      private:
        static void retain(Impl * handle);
        static void release(Impl * handle);
    };

    extern template struct ManagedPtr<ImplInstance>;
    extern template struct ManagedPtr<ImplDevice>;
    extern template struct ManagedPtr<ImplExecutableCommandList>;
    extern template struct ManagedPtr<ImplSwapchain>;
    extern template struct ManagedPtr<ImplMemoryBlock>;
    extern template struct ManagedPtr<ImplTimelineQueryPool>;
    extern template struct ManagedPtr<ImplBinarySemaphore>;
    extern template struct ManagedPtr<ImplTimelineSemaphore>;
    extern template struct ManagedPtr<ImplEvent>;

    struct NoneT
    {
    };
#if defined(None)
#undef None
#endif
    static inline constexpr NoneT None = NoneT{};

    template <typename T>
    struct Optional
    {
      private:
        T m_value = {};
        bool m_has_value = {};

      public:
        Optional() : m_value{}, m_has_value{false} {}
        Optional(Optional<T> const &) = default;
        Optional(T const & v) : m_value{v}, m_has_value{true} {}
        Optional(NoneT const &) : m_value{}, m_has_value{} {}
        auto operator=(Optional<T> const &) -> Optional<T>& = default;
        auto operator=(T const & v) -> Optional<T>&
        {
            this->m_value = v;
            this->m_has_value = true;
            return *this;
        }
       auto operator=(NoneT const &) -> Optional<T> &
        {
            this->m_value = {};
            this->m_has_value = {};
            return *this;
        }

        [[nodiscard]] auto has_value() const -> bool
        {
            return this->m_has_value;
        }

        [[nodiscard]] auto value() -> T &
        {
            HATSUNE_ASSERT(has_value(), "ATTEMPTED TO READ VALUE OF NULL OPTIONAL");
            return this->m_value;
        }

        [[nodiscard]] auto value() const -> T const &
        {
            HATSUNE_ASSERT(has_value(), "ATTEMPTED TO READ VALUE OF NULL OPTIONAL");
            return this->m_value;
        }

        [[nodiscard]] auto value_or(T const & v) const -> T const &
        {
            return has_value() ? value() : v;
        }
    };

    /// NOTE: We never need more then 255 elements in a fixed list.
    using FixedListSizeT = u8;

    template <typename T, FixedListSizeT CAPACITY>
    struct FixedList
    {
        std::array<T, CAPACITY> m_data = {};
        FixedListSizeT m_size = {};

        FixedList() = default;
        FixedList(T const * in_data, usize in_size)
        {
            HATSUNE_ASSERT(static_cast<FixedListSizeT>(in_size) < CAPACITY, "EXCEEDED CAPACITY");
            for (FixedListSizeT i = 0; i < static_cast<FixedListSizeT>(in_size); ++i)
            {
                m_data[i] = in_data[i];
            }
            m_size = static_cast<FixedListSizeT>(in_size);
        }
        template <hatsune::usize IN_SIZE>
            requires(IN_SIZE <= CAPACITY)
        FixedList(std::array<T, IN_SIZE> const & in)
        {
            for (FixedListSizeT i = 0; i < static_cast<FixedListSizeT>(IN_SIZE); ++i)
            {
                m_data[i] = in[i];
            }
            m_size = IN_SIZE;
        }
        FixedList(std::initializer_list<T> const & in)
        {
            auto in_size = std::min<FixedListSizeT>(CAPACITY, static_cast<FixedListSizeT>(in.size()));
            FixedListSizeT i = 0;
            for (auto const & elem : in)
            {
                if (!(i < in_size))
                {
                    break;
                }
                m_data[i] = elem;
                ++i;
            }
            m_size = in_size;
        }
        [[nodiscard]] auto at(FixedListSizeT i) -> T &
        {
            HATSUNE_ASSERT(i < m_size, "INDEX OUT OF RANGE");
            return this->m_data[i];
        }
        [[nodiscard]] auto at(FixedListSizeT i) const -> T const &
        {
            HATSUNE_ASSERT(i < m_size, "INDEX OUT OF RANGE");
            return this->m_data[i];
        }
        [[nodiscard]] auto operator[](FixedListSizeT i) -> T &
        {
            return this->m_data[i];
        }
        [[nodiscard]] auto operator[](FixedListSizeT i) const -> T const &
        {
            return this->m_data[i];
        }
        [[nodiscard]] static constexpr auto capacity() -> FixedListSizeT
        {
            return CAPACITY;
        }
        [[nodiscard]] auto size() const -> FixedListSizeT
        {
            return this->m_size;
        }
        [[nodiscard]] auto data() const -> T const *
        {
            return this->m_data.data();
        }
        [[nodiscard]] auto data() -> T *
        {
            return this->m_data.data();
        }
        [[nodiscard]] auto empty() const -> bool
        {
            return this->m_size == 0;
        }
        void push_back(T v)
        {
            HATSUNE_ASSERT(m_size < CAPACITY, "EXCEEDED CAPACITY");
            this->m_data[this->m_size++] = v;
        }
        void pop_back()
        {
            HATSUNE_ASSERT(m_size > 0, "ALREADY EMPTY");
            this->m_data[this->m_size--].~T();
        }
        [[nodiscard]] auto back() -> T &
        {
            HATSUNE_ASSERT(m_size > 0, "EMPTY");
            return this->m_data[this->m_size - 1];
        }
        [[nodiscard]] auto span() -> std::span<T>
        {
            return {this->m_data.data(), static_cast<usize>(this->m_size)};
        }
        [[nodiscard]] auto span() const -> std::span<T const>
        {
            return {this->m_data.data(), static_cast<usize>(this->m_size)};
        }
    };

    struct SmallString final : public FixedList<char, hatsune::SMALL_STRING_CAPACITY>
    {
        using FixedList::FixedList;
        constexpr SmallString(char const * c_str)
        {
            while (c_str != nullptr && *c_str != 0 && ((this->m_size + 1) < (this->capacity() - 1)))
            {
                this->m_data[this->m_size++] = *(c_str++);
            }
            this->m_data[this->m_size] = '\0';
            this->m_size += 1;
        }
        constexpr SmallString(std::string_view sw)
        {
            this->m_size = std::min(static_cast<FixedListSizeT>(sw.size()), static_cast<FixedListSizeT>(this->capacity() - 1ull));
            for (FixedListSizeT i = 0; i < this->m_size; ++i)
            {
                this->m_data[i] = sw[i];
            }
            this->m_data[this->m_size] = '\0';
            this->m_size += 1;
        }
        constexpr SmallString(std::string const & stl_str)
        {
            this->m_size = std::min(static_cast<FixedListSizeT>(stl_str.size()), static_cast<FixedListSizeT>(this->capacity() - 1ull));
            for (FixedListSizeT i = 0; i < this->m_size; ++i)
            {
                this->m_data[i] = stl_str[i];
            }
            this->m_data[this->m_size] = '\0';
            this->m_size += 1;
        }
        SmallString(SmallString const & other) = default;
        auto operator=(SmallString const & other) -> SmallString & = default;
        [[nodiscard]] auto view() const -> std::string_view
        {
            // FixedList counts the terminator; a string_view excludes it.
            auto const size = static_cast<usize>(this->m_size);
            return {this->m_data.data(), size && this->m_data[size - 1] == '\0' ? size - 1 : size};
        }
        [[nodiscard]] auto c_str() const -> char const *
        {
            return data();
        }
    };
    static_assert(sizeof(SmallString) == 64);

    enum struct Format
    {
        UNDEFINED = 0,
        R4G4_UNORM_PACK8 = 1,
        R4G4B4A4_UNORM_PACK16 = 2,
        B4G4R4A4_UNORM_PACK16 = 3,
        R5G6B5_UNORM_PACK16 = 4,
        B5G6R5_UNORM_PACK16 = 5,
        R5G5B5A1_UNORM_PACK16 = 6,
        B5G5R5A1_UNORM_PACK16 = 7,
        A1R5G5B5_UNORM_PACK16 = 8,
        R8_UNORM = 9,
        R8_SNORM = 10,
        R8_USCALED = 11,
        R8_SSCALED = 12,
        R8_UINT = 13,
        R8_SINT = 14,
        R8_SRGB = 15,
        R8G8_UNORM = 16,
        R8G8_SNORM = 17,
        R8G8_USCALED = 18,
        R8G8_SSCALED = 19,
        R8G8_UINT = 20,
        R8G8_SINT = 21,
        R8G8_SRGB = 22,
        R8G8B8_UNORM = 23,
        R8G8B8_SNORM = 24,
        R8G8B8_USCALED = 25,
        R8G8B8_SSCALED = 26,
        R8G8B8_UINT = 27,
        R8G8B8_SINT = 28,
        R8G8B8_SRGB = 29,
        B8G8R8_UNORM = 30,
        B8G8R8_SNORM = 31,
        B8G8R8_USCALED = 32,
        B8G8R8_SSCALED = 33,
        B8G8R8_UINT = 34,
        B8G8R8_SINT = 35,
        B8G8R8_SRGB = 36,
        R8G8B8A8_UNORM = 37,
        R8G8B8A8_SNORM = 38,
        R8G8B8A8_USCALED = 39,
        R8G8B8A8_SSCALED = 40,
        R8G8B8A8_UINT = 41,
        R8G8B8A8_SINT = 42,
        R8G8B8A8_SRGB = 43,
        B8G8R8A8_UNORM = 44,
        B8G8R8A8_SNORM = 45,
        B8G8R8A8_USCALED = 46,
        B8G8R8A8_SSCALED = 47,
        B8G8R8A8_UINT = 48,
        B8G8R8A8_SINT = 49,
        B8G8R8A8_SRGB = 50,
        A8B8G8R8_UNORM_PACK32 = 51,
        A8B8G8R8_SNORM_PACK32 = 52,
        A8B8G8R8_USCALED_PACK32 = 53,
        A8B8G8R8_SSCALED_PACK32 = 54,
        A8B8G8R8_UINT_PACK32 = 55,
        A8B8G8R8_SINT_PACK32 = 56,
        A8B8G8R8_SRGB_PACK32 = 57,
        A2R10G10B10_UNORM_PACK32 = 58,
        A2R10G10B10_SNORM_PACK32 = 59,
        A2R10G10B10_USCALED_PACK32 = 60,
        A2R10G10B10_SSCALED_PACK32 = 61,
        A2R10G10B10_UINT_PACK32 = 62,
        A2R10G10B10_SINT_PACK32 = 63,
        A2B10G10R10_UNORM_PACK32 = 64,
        A2B10G10R10_SNORM_PACK32 = 65,
        A2B10G10R10_USCALED_PACK32 = 66,
        A2B10G10R10_SSCALED_PACK32 = 67,
        A2B10G10R10_UINT_PACK32 = 68,
        A2B10G10R10_SINT_PACK32 = 69,
        R16_UNORM = 70,
        R16_SNORM = 71,
        R16_USCALED = 72,
        R16_SSCALED = 73,
        R16_UINT = 74,
        R16_SINT = 75,
        R16_SFLOAT = 76,
        R16G16_UNORM = 77,
        R16G16_SNORM = 78,
        R16G16_USCALED = 79,
        R16G16_SSCALED = 80,
        R16G16_UINT = 81,
        R16G16_SINT = 82,
        R16G16_SFLOAT = 83,
        R16G16B16_UNORM = 84,
        R16G16B16_SNORM = 85,
        R16G16B16_USCALED = 86,
        R16G16B16_SSCALED = 87,
        R16G16B16_UINT = 88,
        R16G16B16_SINT = 89,
        R16G16B16_SFLOAT = 90,
        R16G16B16A16_UNORM = 91,
        R16G16B16A16_SNORM = 92,
        R16G16B16A16_USCALED = 93,
        R16G16B16A16_SSCALED = 94,
        R16G16B16A16_UINT = 95,
        R16G16B16A16_SINT = 96,
        R16G16B16A16_SFLOAT = 97,
        R32_UINT = 98,
        R32_SINT = 99,
        R32_SFLOAT = 100,
        R32G32_UINT = 101,
        R32G32_SINT = 102,
        R32G32_SFLOAT = 103,
        R32G32B32_UINT = 104,
        R32G32B32_SINT = 105,
        R32G32B32_SFLOAT = 106,
        R32G32B32A32_UINT = 107,
        R32G32B32A32_SINT = 108,
        R32G32B32A32_SFLOAT = 109,
        R64_UINT = 110,
        R64_SINT = 111,
        R64_SFLOAT = 112,
        R64G64_UINT = 113,
        R64G64_SINT = 114,
        R64G64_SFLOAT = 115,
        R64G64B64_UINT = 116,
        R64G64B64_SINT = 117,
        R64G64B64_SFLOAT = 118,
        R64G64B64A64_UINT = 119,
        R64G64B64A64_SINT = 120,
        R64G64B64A64_SFLOAT = 121,
        B10G11R11_UFLOAT_PACK32 = 122,
        E5B9G9R9_UFLOAT_PACK32 = 123,
        D16_UNORM = 124,
        X8_D24_UNORM_PACK32 = 125,
        D32_SFLOAT = 126,
        S8_UINT = 127,
        D16_UNORM_S8_UINT = 128,
        D24_UNORM_S8_UINT = 129,
        D32_SFLOAT_S8_UINT = 130,
        BC1_RGB_UNORM_BLOCK = 131,
        BC1_RGB_SRGB_BLOCK = 132,
        BC1_RGBA_UNORM_BLOCK = 133,
        BC1_RGBA_SRGB_BLOCK = 134,
        BC2_UNORM_BLOCK = 135,
        BC2_SRGB_BLOCK = 136,
        BC3_UNORM_BLOCK = 137,
        BC3_SRGB_BLOCK = 138,
        BC4_UNORM_BLOCK = 139,
        BC4_SNORM_BLOCK = 140,
        BC5_UNORM_BLOCK = 141,
        BC5_SNORM_BLOCK = 142,
        BC6H_UFLOAT_BLOCK = 143,
        BC6H_SFLOAT_BLOCK = 144,
        BC7_UNORM_BLOCK = 145,
        BC7_SRGB_BLOCK = 146,
        ETC2_R8G8B8_UNORM_BLOCK = 147,
        ETC2_R8G8B8_SRGB_BLOCK = 148,
        ETC2_R8G8B8A1_UNORM_BLOCK = 149,
        ETC2_R8G8B8A1_SRGB_BLOCK = 150,
        ETC2_R8G8B8A8_UNORM_BLOCK = 151,
        ETC2_R8G8B8A8_SRGB_BLOCK = 152,
        EAC_R11_UNORM_BLOCK = 153,
        EAC_R11_SNORM_BLOCK = 154,
        EAC_R11G11_UNORM_BLOCK = 155,
        EAC_R11G11_SNORM_BLOCK = 156,
        ASTC_4x4_UNORM_BLOCK = 157,
        ASTC_4x4_SRGB_BLOCK = 158,
        ASTC_5x4_UNORM_BLOCK = 159,
        ASTC_5x4_SRGB_BLOCK = 160,
        ASTC_5x5_UNORM_BLOCK = 161,
        ASTC_5x5_SRGB_BLOCK = 162,
        ASTC_6x5_UNORM_BLOCK = 163,
        ASTC_6x5_SRGB_BLOCK = 164,
        ASTC_6x6_UNORM_BLOCK = 165,
        ASTC_6x6_SRGB_BLOCK = 166,
        ASTC_8x5_UNORM_BLOCK = 167,
        ASTC_8x5_SRGB_BLOCK = 168,
        ASTC_8x6_UNORM_BLOCK = 169,
        ASTC_8x6_SRGB_BLOCK = 170,
        ASTC_8x8_UNORM_BLOCK = 171,
        ASTC_8x8_SRGB_BLOCK = 172,
        ASTC_10x5_UNORM_BLOCK = 173,
        ASTC_10x5_SRGB_BLOCK = 174,
        ASTC_10x6_UNORM_BLOCK = 175,
        ASTC_10x6_SRGB_BLOCK = 176,
        ASTC_10x8_UNORM_BLOCK = 177,
        ASTC_10x8_SRGB_BLOCK = 178,
        ASTC_10x10_UNORM_BLOCK = 179,
        ASTC_10x10_SRGB_BLOCK = 180,
        ASTC_12x10_UNORM_BLOCK = 181,
        ASTC_12x10_SRGB_BLOCK = 182,
        ASTC_12x12_UNORM_BLOCK = 183,
        ASTC_12x12_SRGB_BLOCK = 184,
        G8B8G8R8_422_UNORM = 1000156000,
        B8G8R8G8_422_UNORM = 1000156001,
        G8_B8_R8_3PLANE_420_UNORM = 1000156002,
        G8_B8R8_2PLANE_420_UNORM = 1000156003,
        G8_B8_R8_3PLANE_422_UNORM = 1000156004,
        G8_B8R8_2PLANE_422_UNORM = 1000156005,
        G8_B8_R8_3PLANE_444_UNORM = 1000156006,
        R10X6_UNORM_PACK16 = 1000156007,
        R10X6G10X6_UNORM_2PACK16 = 1000156008,
        R10X6G10X6B10X6A10X6_UNORM_4PACK16 = 1000156009,
        G10X6B10X6G10X6R10X6_422_UNORM_4PACK16 = 1000156010,
        B10X6G10X6R10X6G10X6_422_UNORM_4PACK16 = 1000156011,
        G10X6_B10X6_R10X6_3PLANE_420_UNORM_3PACK16 = 1000156012,
        G10X6_B10X6R10X6_2PLANE_420_UNORM_3PACK16 = 1000156013,
        G10X6_B10X6_R10X6_3PLANE_422_UNORM_3PACK16 = 1000156014,
        G10X6_B10X6R10X6_2PLANE_422_UNORM_3PACK16 = 1000156015,
        G10X6_B10X6_R10X6_3PLANE_444_UNORM_3PACK16 = 1000156016,
        R12X4_UNORM_PACK16 = 1000156017,
        R12X4G12X4_UNORM_2PACK16 = 1000156018,
        R12X4G12X4B12X4A12X4_UNORM_4PACK16 = 1000156019,
        G12X4B12X4G12X4R12X4_422_UNORM_4PACK16 = 1000156020,
        B12X4G12X4R12X4G12X4_422_UNORM_4PACK16 = 1000156021,
        G12X4_B12X4_R12X4_3PLANE_420_UNORM_3PACK16 = 1000156022,
        G12X4_B12X4R12X4_2PLANE_420_UNORM_3PACK16 = 1000156023,
        G12X4_B12X4_R12X4_3PLANE_422_UNORM_3PACK16 = 1000156024,
        G12X4_B12X4R12X4_2PLANE_422_UNORM_3PACK16 = 1000156025,
        G12X4_B12X4_R12X4_3PLANE_444_UNORM_3PACK16 = 1000156026,
        G16B16G16R16_422_UNORM = 1000156027,
        B16G16R16G16_422_UNORM = 1000156028,
        G16_B16_R16_3PLANE_420_UNORM = 1000156029,
        G16_B16R16_2PLANE_420_UNORM = 1000156030,
        G16_B16_R16_3PLANE_422_UNORM = 1000156031,
        G16_B16R16_2PLANE_422_UNORM = 1000156032,
        G16_B16_R16_3PLANE_444_UNORM = 1000156033,
        G8_B8R8_2PLANE_444_UNORM = 1000330000,
        G10X6_B10X6R10X6_2PLANE_444_UNORM_3PACK16 = 1000330001,
        G12X4_B12X4R12X4_2PLANE_444_UNORM_3PACK16 = 1000330002,
        G16_B16R16_2PLANE_444_UNORM = 1000330003,
        A4R4G4B4_UNORM_PACK16 = 1000340000,
        A4B4G4R4_UNORM_PACK16 = 1000340001,
        ASTC_4x4_SFLOAT_BLOCK = 1000066000,
        ASTC_5x4_SFLOAT_BLOCK = 1000066001,
        ASTC_5x5_SFLOAT_BLOCK = 1000066002,
        ASTC_6x5_SFLOAT_BLOCK = 1000066003,
        ASTC_6x6_SFLOAT_BLOCK = 1000066004,
        ASTC_8x5_SFLOAT_BLOCK = 1000066005,
        ASTC_8x6_SFLOAT_BLOCK = 1000066006,
        ASTC_8x8_SFLOAT_BLOCK = 1000066007,
        ASTC_10x5_SFLOAT_BLOCK = 1000066008,
        ASTC_10x6_SFLOAT_BLOCK = 1000066009,
        ASTC_10x8_SFLOAT_BLOCK = 1000066010,
        ASTC_10x10_SFLOAT_BLOCK = 1000066011,
        ASTC_12x10_SFLOAT_BLOCK = 1000066012,
        ASTC_12x12_SFLOAT_BLOCK = 1000066013,
        PVRTC1_2BPP_UNORM_BLOCK_IMG = 1000054000,
        PVRTC1_4BPP_UNORM_BLOCK_IMG = 1000054001,
        PVRTC2_2BPP_UNORM_BLOCK_IMG = 1000054002,
        PVRTC2_4BPP_UNORM_BLOCK_IMG = 1000054003,
        PVRTC1_2BPP_SRGB_BLOCK_IMG = 1000054004,
        PVRTC1_4BPP_SRGB_BLOCK_IMG = 1000054005,
        PVRTC2_2BPP_SRGB_BLOCK_IMG = 1000054006,
        PVRTC2_4BPP_SRGB_BLOCK_IMG = 1000054007,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct FormatFlags : u32
    {
        NONE       = 0,
        DEPTH      = 1 << 0,
        STENCIL    = 1 << 1,
        COMPRESSED = 1 << 2,
        SIGNED     = 1 << 3,  // SNORM, SINT, SFLOAT
        FLOAT      = 1 << 4,  // SFLOAT
        NORM       = 1 << 5,  // UNORM, SNORM
        SRGB       = 1 << 6,
        SCALED     = 1 << 7,  // USCALED, SSCALED
    };
    [[nodiscard]] inline constexpr auto operator|(FormatFlags a, FormatFlags b) -> FormatFlags { return static_cast<FormatFlags>(static_cast<u32>(a) | static_cast<u32>(b)); }
    [[nodiscard]] inline constexpr auto operator&(FormatFlags a, FormatFlags b) -> FormatFlags { return static_cast<FormatFlags>(static_cast<u32>(a) & static_cast<u32>(b)); }
    inline constexpr auto operator|=(FormatFlags & a, FormatFlags b) -> FormatFlags & { a = a | b; return a; }

    struct FormatInfo
    {
        u8 channel_count = {};
        u8 channel_bits = {};  // bits per channel (0 if channels differ or block-compressed)
        u8 element_bits = {};  // total bits per texel (0 if block-compressed)
        FormatFlags flags = {};
    };

    [[nodiscard]] auto to_string(Format format) -> std::string_view;

    [[nodiscard]] auto format_info(Format format) -> FormatInfo;
    [[nodiscard]] auto is_format_depth(Format format) -> bool;
    [[nodiscard]] auto is_format_stencil(Format format) -> bool;
    [[nodiscard]] auto is_format_depth_stencil(Format format) -> bool;
    [[nodiscard]] auto is_format_float(Format format) -> bool;
    [[nodiscard]] auto is_format_int(Format format) -> bool;

    template <typename Properties>
    struct Flags final
    {
        typename Properties::Data data;
        inline constexpr auto operator|=(Flags const & other) -> Flags &
        {
            data |= other.data;
            return *this;
        }
        inline constexpr auto operator&=(Flags const & other) -> Flags &
        {
            data &= other.data;
            return *this;
        }
        inline constexpr auto operator^=(Flags const & other) -> Flags &
        {
            data ^= other.data;
            return *this;
        }
        [[nodiscard]] inline constexpr auto operator~() const -> Flags
        {
            return {~data};
        }
        [[nodiscard]] inline constexpr auto operator|(Flags const & other) const -> Flags
        {
            return {data | other.data};
        }
        [[nodiscard]] inline constexpr auto operator&(Flags const & other) const -> Flags
        {
            return {data & other.data};
        }
        [[nodiscard]] inline constexpr auto operator^(Flags const & other) const -> Flags
        {
            return {data ^ other.data};
        }
        [[nodiscard]] inline constexpr auto operator<=>(Flags const & other) const = default;

        constexpr operator bool() const
        {
            return data != 0;
        }
    };

    enum struct MsgSeverity
    {
        VERBOSE = 0x00000001,
        INFO = 0x00000010,
        WARNING = 0x00000100,
        FAILURE = 0x00001000,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct MsgType
    {
        GENERAL = 0x00000001,
        VALIDATION = 0x00000002,
        PERFORMANCE = 0x00000004,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct PresentMode
    {
        IMMEDIATE = 0,
        MAILBOX = 1,
        FIFO = 2,
        FIFO_RELAXED = 3,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct PresentOp
    {
        IDENTITY = 0x00000001,
        ROTATE_90 = 0x00000002,
        ROTATE_180 = 0x00000004,
        ROTATE_270 = 0x00000008,
        HORIZONTAL_MIRROR = 0x00000010,
        HORIZONTAL_MIRROR_ROTATE_90 = 0x00000020,
        HORIZONTAL_MIRROR_ROTATE_180 = 0x00000040,
        HORIZONTAL_MIRROR_ROTATE_270 = 0x00000080,
        INHERIT = 0x00000100,
        MAX_ENUM = 0x7fffffff,
    };

    struct ImageUsageFlagsProperties
    {
        using Data = u32;
    };
    using ImageUsageFlags = Flags<ImageUsageFlagsProperties>;
    struct ImageUsageFlagBits
    {
        static inline constexpr ImageUsageFlags NONE = {0x00000000};
        static inline constexpr ImageUsageFlags TRANSFER_SRC = {0x00000001};
        static inline constexpr ImageUsageFlags TRANSFER_DST = {0x00000002};
        static inline constexpr ImageUsageFlags SHADER_SAMPLED = {0x00000004};
        static inline constexpr ImageUsageFlags SHADER_STORAGE = {0x00000008};
        static inline constexpr ImageUsageFlags COLOR_ATTACHMENT = {0x00000010};
        static inline constexpr ImageUsageFlags DEPTH_STENCIL_ATTACHMENT = {0x00000020};
        static inline constexpr ImageUsageFlags TRANSIENT_ATTACHMENT = {0x00000040};
        static inline constexpr ImageUsageFlags FRAGMENT_DENSITY_MAP = {0x00000200};
        static inline constexpr ImageUsageFlags FRAGMENT_SHADING_RATE_ATTACHMENT = {0x00000100};
        static inline constexpr ImageUsageFlags HOST_TRANSFER = {0x00400000};
    };

    [[nodiscard]] auto to_string(ImageUsageFlags const &) -> std::string;

    struct MemoryFlagsProperties
    {
        using Data = u32;
    };
    using MemoryFlags = Flags<MemoryFlagsProperties>;
    struct MemoryFlagBits
    {
        static inline constexpr MemoryFlags NONE = {0x00000000};
        static inline constexpr MemoryFlags HOST_ACCESS_SEQUENTIAL_WRITE = {0x00000400};
        static inline constexpr MemoryFlags HOST_ACCESS_RANDOM = {0x00000800};
    };

    [[nodiscard]] auto to_string(MemoryFlags flags) -> std::string_view;

    enum struct ColorSpace
    {
        SRGB_NONLINEAR = 0,
        DISPLAY_P3_NONLINEAR = 1000104001,
        EXTENDED_SRGB_LINEAR = 1000104002,
        DISPLAY_P3_LINEAR = 1000104003,
        DCI_P3_NONLINEAR = 1000104004,
        BT709_LINEAR = 1000104005,
        BT709_NONLINEAR = 1000104006,
        BT2020_LINEAR = 1000104007,
        HDR10_ST2084 = 1000104008,
        DOLBYVISION = 1000104009,
        HDR10_HLG = 1000104010,
        ADOBERGB_LINEAR = 1000104011,
        ADOBERGB_NONLINEAR = 1000104012,
        PASS_THROUGH = 1000104013,
        EXTENDED_SRGB_NONLINEAR = 1000104014,
        DISPLAY_NATIVE_AMD = 1000213000,
        MAX_ENUM = 0x7fffffff,
    };

    [[nodiscard]] auto to_string(ColorSpace color_space) -> std::string_view;

    enum struct ImageLayout
    {
        UNDEFINED = 0,
        GENERAL = 1,
        PRESENT_SRC = 1000001002,
        MAX_ENUM = 0x7fffffff,
    };

    [[nodiscard]] auto to_string(ImageLayout layout) -> std::string_view;

    struct ImageMipArraySlice
    {
        u32 base_mip_level = 0;
        u32 level_count = 1;
        u32 base_array_layer = 0;
        u32 layer_count = 1;

        friend auto operator<=>(ImageMipArraySlice const &, ImageMipArraySlice const &) = default;

        [[nodiscard]] auto contains(ImageMipArraySlice const & slice) const -> bool;
        [[nodiscard]] auto intersects(ImageMipArraySlice const & slice) const -> bool;
        [[nodiscard]] auto intersect(ImageMipArraySlice const & slice) const -> ImageMipArraySlice;
        [[nodiscard]] auto subtract(ImageMipArraySlice const & slice) const -> std::tuple<std::array<ImageMipArraySlice, 4>, usize>;
    };

    [[nodiscard]] auto to_string(ImageMipArraySlice image_mip_array_slice) -> std::string;

    struct ImageArraySlice
    {
        u32 mip_level = 0;
        u32 base_array_layer = 0;
        u32 layer_count = 1;

        friend auto operator<=>(ImageArraySlice const &, ImageArraySlice const &) = default;

        [[nodiscard]] static auto slice(ImageMipArraySlice const & mip_array_slice, u32 mip_level = 0) -> ImageArraySlice;

        [[nodiscard]] auto contained_in(ImageMipArraySlice const & slice) const -> bool;
    };

    [[nodiscard]] auto to_string(ImageArraySlice image_array_slice) -> std::string;

    struct ImageSlice
    {
        u32 mip_level = 0;
        u32 array_layer = 0;

        [[nodiscard]] friend auto operator<=>(ImageSlice const &, ImageSlice const &) = default;

        [[nodiscard]] static auto slice(ImageArraySlice const & mip_array_slice, u32 array_layer = 0) -> ImageSlice;

        [[nodiscard]] auto contained_in(ImageMipArraySlice const & slice) const -> bool;
        [[nodiscard]] auto contained_in(ImageArraySlice const & slice) const -> bool;
    };

    [[nodiscard]] auto to_string(ImageSlice image_slice) -> std::string;

    enum struct Filter
    {
        NEAREST = 0,
        LINEAR = 1,
        CUBIC_IMG = 1000015000,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct ReductionMode
    {
        WEIGHTED_AVERAGE = 0,
        MIN = 1,
        MAX = 2,
        MAX_ENUM = 0x7fffffff,
    };

    struct Offset3D
    {
        i32 x = {};
        i32 y = {};
        i32 z = {};

        friend auto operator<=>(Offset3D const &, Offset3D const &) = default;
    };

    struct Extent2D
    {
        u32 x = {};
        u32 y = {};

        friend auto operator<=>(Extent2D const &, Extent2D const &) = default;
    };

    struct Extent3D
    {
        u32 x = {};
        u32 y = {};
        u32 z = {};

        friend auto operator<=>(Extent3D const &, Extent3D const &) = default;
    };

    struct DepthValue
    {
        f32 depth;
        u32 stencil;

        friend auto operator<=>(DepthValue const &, DepthValue const &) = default;
    };

    using ClearValue = std::variant<std::array<f32, 4>, std::array<i32, 4>, std::array<u32, 4>, DepthValue>;

    struct AccessTypeFlagsProperties
    {
        using Data = u64;
    };
    using AccessTypeFlags = Flags<AccessTypeFlagsProperties>;
    struct AccessTypeFlagBits
    {
        static inline constexpr AccessTypeFlags NONE = {0x00000000};
        static inline constexpr AccessTypeFlags READ = {0x00008000};
        static inline constexpr AccessTypeFlags WRITE = {0x00010000};
        static inline constexpr AccessTypeFlags READ_WRITE = READ | WRITE;
    };

    [[nodiscard]] auto to_string(AccessTypeFlags flags) -> std::string;

    struct PipelineStageFlagsProperties
    {
        using Data = u64;
    };
    using PipelineStageFlags = Flags<PipelineStageFlagsProperties>;
    struct PipelineStageFlagBits
    {
        static inline constexpr PipelineStageFlags NONE = {0x00000000ull};

        static inline constexpr PipelineStageFlags TOP_OF_PIPE = {0x00000001ull};
        static inline constexpr PipelineStageFlags INDIRECT_COMMAND_READ = {0x00000002ull};
        static inline constexpr PipelineStageFlags VERTEX_SHADER = {0x00000008ull};
        static inline constexpr PipelineStageFlags TESSELLATION_CONTROL_SHADER = {0x00000010ull};
        static inline constexpr PipelineStageFlags TESSELLATION_EVALUATION_SHADER = {0x00000020ull};
        static inline constexpr PipelineStageFlags GEOMETRY_SHADER = {0x00000040ull};
        static inline constexpr PipelineStageFlags FRAGMENT_SHADER = {0x00000080ull};
        static inline constexpr PipelineStageFlags EARLY_FRAGMENT_TESTS = {0x00000100ull};
        static inline constexpr PipelineStageFlags LATE_FRAGMENT_TESTS = {0x00000200ull};
        static inline constexpr PipelineStageFlags COLOR_ATTACHMENT_OUTPUT = {0x00000400ull};
        static inline constexpr PipelineStageFlags COMPUTE_SHADER = {0x00000800ull};
        static inline constexpr PipelineStageFlags TRANSFER = {0x00001000ull};
        static inline constexpr PipelineStageFlags BOTTOM_OF_PIPE = {0x00002000ull};
        static inline constexpr PipelineStageFlags HOST = {0x00004000ull};
        static inline constexpr PipelineStageFlags ALL_RASTER = {0x00008000ull};
        static inline constexpr PipelineStageFlags ALL_COMMANDS = {0x00010000ull};
        static inline constexpr PipelineStageFlags COPY = {0x100000000ull};
        static inline constexpr PipelineStageFlags RESOLVE = {0x200000000ull};
        static inline constexpr PipelineStageFlags BLIT = {0x400000000ull};
        static inline constexpr PipelineStageFlags CLEAR = {0x800000000ull};
        static inline constexpr PipelineStageFlags INDEX_INPUT = {0x1000000000ull};
        static inline constexpr PipelineStageFlags PRE_RASTERIZATION_SHADERS = {0x4000000000ull};
        static inline constexpr PipelineStageFlags TASK_SHADER = {0x00080000ull};
        static inline constexpr PipelineStageFlags MESH_SHADER = {0x00100000ull};
        static inline constexpr PipelineStageFlags ACCELERATION_STRUCTURE_BUILD = {0x02000000ull};
        static inline constexpr PipelineStageFlags RAY_TRACING_SHADER = {0x00200000ull};
    };

    [[nodiscard]] auto to_string(PipelineStageFlags flags) -> std::string;

    struct Access
    {
        PipelineStageFlags stages = PipelineStageFlagBits::NONE;
        AccessTypeFlags type = AccessTypeFlagBits::NONE;

        friend auto operator<=>(Access const &, Access const &) = default;
    };

    [[nodiscard]] auto operator|(Access const & a, Access const & b) -> Access;
    [[nodiscard]] auto operator&(Access const & a, Access const & b) -> Access;

    [[nodiscard]] auto to_string(Access access) -> std::string;

    namespace AccessConsts
    {
        static inline constexpr Access NONE = {.stages = PipelineStageFlagBits::NONE, .type = AccessTypeFlagBits::NONE};

        static inline constexpr Access TOP_OF_PIPE_READ = {.stages = PipelineStageFlagBits::TOP_OF_PIPE, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access INDIRECT_COMMAND_READ = {.stages = PipelineStageFlagBits::INDIRECT_COMMAND_READ, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access VERTEX_SHADER_READ = {.stages = PipelineStageFlagBits::VERTEX_SHADER, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access TESSELLATION_CONTROL_SHADER_READ = {.stages = PipelineStageFlagBits::TESSELLATION_CONTROL_SHADER, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access TESSELLATION_EVALUATION_SHADER_READ = {.stages = PipelineStageFlagBits::TESSELLATION_EVALUATION_SHADER, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access GEOMETRY_SHADER_READ = {.stages = PipelineStageFlagBits::GEOMETRY_SHADER, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access FRAGMENT_SHADER_READ = {.stages = PipelineStageFlagBits::FRAGMENT_SHADER, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access EARLY_FRAGMENT_TESTS_READ = {.stages = PipelineStageFlagBits::EARLY_FRAGMENT_TESTS, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access LATE_FRAGMENT_TESTS_READ = {.stages = PipelineStageFlagBits::LATE_FRAGMENT_TESTS, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access COLOR_ATTACHMENT_OUTPUT_READ = {.stages = PipelineStageFlagBits::COLOR_ATTACHMENT_OUTPUT, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access COMPUTE_SHADER_READ = {.stages = PipelineStageFlagBits::COMPUTE_SHADER, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access TRANSFER_READ = {.stages = PipelineStageFlagBits::TRANSFER, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access BOTTOM_OF_PIPE_READ = {.stages = PipelineStageFlagBits::BOTTOM_OF_PIPE, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access HOST_READ = {.stages = PipelineStageFlagBits::HOST, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access ALL_RASTER_READ = {.stages = PipelineStageFlagBits::ALL_RASTER, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access READ = {.stages = PipelineStageFlagBits::ALL_COMMANDS, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access COPY_READ = {.stages = PipelineStageFlagBits::COPY, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access RESOLVE_READ = {.stages = PipelineStageFlagBits::RESOLVE, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access BLIT_READ = {.stages = PipelineStageFlagBits::BLIT, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access CLEAR_READ = {.stages = PipelineStageFlagBits::CLEAR, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access INDEX_INPUT_READ = {.stages = PipelineStageFlagBits::INDEX_INPUT, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access PRE_RASTERIZATION_SHADERS_READ = {.stages = PipelineStageFlagBits::PRE_RASTERIZATION_SHADERS, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access TASK_SHADER_READ = {.stages = PipelineStageFlagBits::TASK_SHADER, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access MESH_SHADER_READ = {.stages = PipelineStageFlagBits::MESH_SHADER, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access ACCELERATION_STRUCTURE_BUILD_READ = {.stages = PipelineStageFlagBits::ACCELERATION_STRUCTURE_BUILD, .type = AccessTypeFlagBits::READ};
        static inline constexpr Access RAY_TRACING_SHADER_READ = {.stages = PipelineStageFlagBits::RAY_TRACING_SHADER, .type = AccessTypeFlagBits::READ};

        static inline constexpr Access TOP_OF_PIPE_WRITE = {.stages = PipelineStageFlagBits::TOP_OF_PIPE, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access VERTEX_SHADER_WRITE = {.stages = PipelineStageFlagBits::VERTEX_SHADER, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access TESSELLATION_CONTROL_SHADER_WRITE = {.stages = PipelineStageFlagBits::TESSELLATION_CONTROL_SHADER, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access TESSELLATION_EVALUATION_SHADER_WRITE = {.stages = PipelineStageFlagBits::TESSELLATION_EVALUATION_SHADER, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access GEOMETRY_SHADER_WRITE = {.stages = PipelineStageFlagBits::GEOMETRY_SHADER, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access FRAGMENT_SHADER_WRITE = {.stages = PipelineStageFlagBits::FRAGMENT_SHADER, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access EARLY_FRAGMENT_TESTS_WRITE = {.stages = PipelineStageFlagBits::EARLY_FRAGMENT_TESTS, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access LATE_FRAGMENT_TESTS_WRITE = {.stages = PipelineStageFlagBits::LATE_FRAGMENT_TESTS, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access COLOR_ATTACHMENT_OUTPUT_WRITE = {.stages = PipelineStageFlagBits::COLOR_ATTACHMENT_OUTPUT, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access COMPUTE_SHADER_WRITE = {.stages = PipelineStageFlagBits::COMPUTE_SHADER, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access TRANSFER_WRITE = {.stages = PipelineStageFlagBits::TRANSFER, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access BOTTOM_OF_PIPE_WRITE = {.stages = PipelineStageFlagBits::BOTTOM_OF_PIPE, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access HOST_WRITE = {.stages = PipelineStageFlagBits::HOST, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access ALL_RASTER_WRITE = {.stages = PipelineStageFlagBits::ALL_RASTER, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access WRITE = {.stages = PipelineStageFlagBits::ALL_COMMANDS, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access COPY_WRITE = {.stages = PipelineStageFlagBits::COPY, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access RESOLVE_WRITE = {.stages = PipelineStageFlagBits::RESOLVE, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access BLIT_WRITE = {.stages = PipelineStageFlagBits::BLIT, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access CLEAR_WRITE = {.stages = PipelineStageFlagBits::CLEAR, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access INDEX_INPUT_WRITE = {.stages = PipelineStageFlagBits::INDEX_INPUT, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access PRE_RASTERIZATION_SHADERS_WRITE = {.stages = PipelineStageFlagBits::PRE_RASTERIZATION_SHADERS, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access TASK_SHADER_WRITE = {.stages = PipelineStageFlagBits::TASK_SHADER, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access MESH_SHADER_WRITE = {.stages = PipelineStageFlagBits::MESH_SHADER, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access ACCELERATION_STRUCTURE_BUILD_WRITE = {.stages = PipelineStageFlagBits::ACCELERATION_STRUCTURE_BUILD, .type = AccessTypeFlagBits::WRITE};
        static inline constexpr Access RAY_TRACING_SHADER_WRITE = {.stages = PipelineStageFlagBits::RAY_TRACING_SHADER, .type = AccessTypeFlagBits::WRITE};

        static inline constexpr Access TOP_OF_PIPE_READ_WRITE = {.stages = PipelineStageFlagBits::TOP_OF_PIPE, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access VERTEX_SHADER_READ_WRITE = {.stages = PipelineStageFlagBits::VERTEX_SHADER, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access TESSELLATION_CONTROL_SHADER_READ_WRITE = {.stages = PipelineStageFlagBits::TESSELLATION_CONTROL_SHADER, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access TESSELLATION_EVALUATION_SHADER_READ_WRITE = {.stages = PipelineStageFlagBits::TESSELLATION_EVALUATION_SHADER, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access GEOMETRY_SHADER_READ_WRITE = {.stages = PipelineStageFlagBits::GEOMETRY_SHADER, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access FRAGMENT_SHADER_READ_WRITE = {.stages = PipelineStageFlagBits::FRAGMENT_SHADER, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access EARLY_FRAGMENT_TESTS_READ_WRITE = {.stages = PipelineStageFlagBits::EARLY_FRAGMENT_TESTS, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access LATE_FRAGMENT_TESTS_READ_WRITE = {.stages = PipelineStageFlagBits::LATE_FRAGMENT_TESTS, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access COLOR_ATTACHMENT_OUTPUT_READ_WRITE = {.stages = PipelineStageFlagBits::COLOR_ATTACHMENT_OUTPUT, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access COMPUTE_SHADER_READ_WRITE = {.stages = PipelineStageFlagBits::COMPUTE_SHADER, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access TRANSFER_READ_WRITE = {.stages = PipelineStageFlagBits::TRANSFER, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access BOTTOM_OF_PIPE_READ_WRITE = {.stages = PipelineStageFlagBits::BOTTOM_OF_PIPE, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access HOST_READ_WRITE = {.stages = PipelineStageFlagBits::HOST, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access ALL_RASTER_READ_WRITE = {.stages = PipelineStageFlagBits::ALL_RASTER, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access READ_WRITE = {.stages = PipelineStageFlagBits::ALL_COMMANDS, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access COPY_READ_WRITE = {.stages = PipelineStageFlagBits::COPY, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access RESOLVE_READ_WRITE = {.stages = PipelineStageFlagBits::RESOLVE, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access BLIT_READ_WRITE = {.stages = PipelineStageFlagBits::BLIT, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access CLEAR_READ_WRITE = {.stages = PipelineStageFlagBits::CLEAR, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access INDEX_INPUT_READ_WRITE = {.stages = PipelineStageFlagBits::INDEX_INPUT, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access PRE_RASTERIZATION_SHADERS_READ_WRITE = {.stages = PipelineStageFlagBits::PRE_RASTERIZATION_SHADERS, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access TASK_SHADER_READ_WRITE = {.stages = PipelineStageFlagBits::TASK_SHADER, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access MESH_SHADER_READ_WRITE = {.stages = PipelineStageFlagBits::MESH_SHADER, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access ACCELERATION_STRUCTURE_BUILD_READ_WRITE = {.stages = PipelineStageFlagBits::ACCELERATION_STRUCTURE_BUILD, .type = AccessTypeFlagBits::READ_WRITE};
        static inline constexpr Access RAY_TRACING_SHADER_READ_WRITE = {.stages = PipelineStageFlagBits::RAY_TRACING_SHADER, .type = AccessTypeFlagBits::READ_WRITE};
    } // namespace AccessConsts

    enum struct SamplerAddressMode
    {
        REPEAT = 0,
        MIRRORED_REPEAT = 1,
        CLAMP_TO_EDGE = 2,
        CLAMP_TO_BORDER = 3,
        MIRROR_CLAMP_TO_EDGE = 4,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct BorderColor
    {
        FLOAT_TRANSPARENT_BLACK = 0,
        INT_TRANSPARENT_BLACK = 1,
        FLOAT_OPAQUE_BLACK = 2,
        INT_OPAQUE_BLACK = 3,
        FLOAT_OPAQUE_WHITE = 4,
        INT_OPAQUE_WHITE = 5,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct CompareOp
    {
        NEVER = 0,
        LESS = 1,
        EQUAL = 2,
        LESS_OR_EQUAL = 3,
        GREATER = 4,
        NOT_EQUAL = 5,
        GREATER_OR_EQUAL = 6,
        ALWAYS = 7,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct BlendFactor
    {
        ZERO = 0,
        ONE = 1,
        SRC_COLOR = 2,
        ONE_MINUS_SRC_COLOR = 3,
        DST_COLOR = 4,
        ONE_MINUS_DST_COLOR = 5,
        SRC_ALPHA = 6,
        ONE_MINUS_SRC_ALPHA = 7,
        DST_ALPHA = 8,
        ONE_MINUS_DST_ALPHA = 9,
        CONSTANT_COLOR = 10,
        ONE_MINUS_CONSTANT_COLOR = 11,
        CONSTANT_ALPHA = 12,
        ONE_MINUS_CONSTANT_ALPHA = 13,
        SRC_ALPHA_SATURATE = 14,
        SRC1_COLOR = 15,
        ONE_MINUS_SRC1_COLOR = 16,
        SRC1_ALPHA = 17,
        ONE_MINUS_SRC1_ALPHA = 18,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct BlendOp
    {
        ADD = 0,
        SUBTRACT = 1,
        REVERSE_SUBTRACT = 2,
        MIN = 3,
        MAX = 4,
        MAX_ENUM = 0x7fffffff,
    };

    struct ColorComponentFlagsProperties
    {
        using Data = u32;
    };
    using ColorComponentFlags = Flags<ColorComponentFlagsProperties>;
    struct ColorComponentFlagBits
    {
        static inline constexpr ColorComponentFlags NONE = {0x00000000};
        static inline constexpr ColorComponentFlags R = {0x00000001};
        static inline constexpr ColorComponentFlags G = {0x00000002};
        static inline constexpr ColorComponentFlags B = {0x00000004};
        static inline constexpr ColorComponentFlags A = {0x00000008};
    };

    struct BlendInfo
    {
        BlendFactor src_color_blend_factor = BlendFactor::ONE;
        BlendFactor dst_color_blend_factor = BlendFactor::ZERO;
        BlendOp color_blend_op = BlendOp::ADD;
        BlendFactor src_alpha_blend_factor = BlendFactor::ONE;
        BlendFactor dst_alpha_blend_factor = BlendFactor::ZERO;
        BlendOp alpha_blend_op = BlendOp::ADD;
        ColorComponentFlags color_write_mask = ColorComponentFlagBits::R | ColorComponentFlagBits::G | ColorComponentFlagBits::B | ColorComponentFlagBits::A;

        friend auto operator<=>(BlendInfo const &, BlendInfo const &) = default;
    };

    enum struct TesselationDomainOrigin
    {
        LOWER_LEFT = 0,
        UPPER_LEFT = 1,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct ConservativeRasterizationMode
    {
        DISABLED = 0,
        OVERESTIMATE = 1,
        UNDERESTIMATE = 2,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct LineRasterizationMode
    {
        DEFAULT = 0,
        RECTANGULAR = 1,
        BRESENHAM = 2,
        RECTANGULAR_SMOOTH = 3,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct PrimitiveTopology
    {
        POINT_LIST = 0,
        LINE_LIST = 1,
        LINE_STRIP = 2,
        TRIANGLE_LIST = 3,
        TRIANGLE_STRIP = 4,
        TRIANGLE_FAN = 5,
        LINE_LIST_WITH_ADJACENCY = 6,
        LINE_STRIP_WITH_ADJACENCY = 7,
        TRIANGLE_LIST_WITH_ADJACENCY = 8,
        TRIANGLE_STRIP_WITH_ADJACENCY = 9,
        PATCH_LIST = 10,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct PolygonMode
    {
        FILL = 0,
        LINE = 1,
        POINT = 2,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct FrontFaceWinding
    {
        COUNTER_CLOCKWISE = 0,
        CLOCKWISE = 1,
        MAX_ENUM = 0x7fffffff,
    };

    struct FaceCullFlagsProperties
    {
        using Data = u32;
    };
    using FaceCullFlags = Flags<FaceCullFlagsProperties>;
    struct FaceCullFlagBits
    {
        static inline constexpr FaceCullFlags NONE = {0x00000000};
        static inline constexpr FaceCullFlags FRONT_BIT = {0x00000001};
        static inline constexpr FaceCullFlags BACK_BIT = {0x00000002};
        static inline constexpr FaceCullFlags FRONT_AND_BACK = {0x00000003};
    };

    enum struct AttachmentLoadOp
    {
        LOAD = 0,
        CLEAR = 1,
        DONT_CARE = 2,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct AttachmentStoreOp
    {
        STORE = 0,
        DONT_CARE = 1,
        MAX_ENUM = 0x7fffffff,
    };

    struct ViewportInfo
    {
        f32 x = {};
        f32 y = {};
        f32 width = {};
        f32 height = {};
        f32 min_depth = {};
        f32 max_depth = {};
    };

    struct Rect2D
    {
        i32 x = {};
        i32 y = {};
        u32 width = {};
        u32 height = {};
    };
    struct MemoryRequirements
    {
        u64 size = {};
        u64 alignment = {};
        u32 memory_type_bits = {};
    };

    struct MemoryBlockInfo
    {
        MemoryRequirements requirements = {};
        MemoryFlags flags = {};
    };

    struct MemoryBlock : ManagedPtr<ImplMemoryBlock>
    {
        friend struct Device;
        MemoryBlock() = default;

        /// THREADSAFETY:
        /// * reference MUST NOT be read after the object is destroyed.
        /// @return reference to info of object.
        [[nodiscard]] auto info() const -> MemoryBlockInfo const &;
    };

    struct TimelineQueryPoolInfo
    {
        u32 query_count = {};
        SmallString name = {};
    };

    struct TimelineQueryPool : ManagedPtr<ImplTimelineQueryPool>
    {
        friend struct Device;
        TimelineQueryPool() = default;

        /// THREADSAFETY:
        /// * reference MUST NOT be read after the object is destroyed.
        /// @return reference to info of object.
        [[nodiscard]] auto info() const -> TimelineQueryPoolInfo const &;

        /// Interleaved (timestamp, availability) pairs. Ignore timestamps with zero availability.
        [[nodiscard]] auto get_query_results(u32 start_index, u32 count) const -> std::vector<u64>;
    };

    enum struct IndexType
    {
        uint16 = 0,
        uint32 = 1,
        uint8 = 1000265000,
        none = 1000165000,
    };

    // TODO: distinguish between GENERAL(raygen, miss & callable) cause shader handles must be set in order (raygen, miss, hit, callable)?
    enum struct ShaderGroup
    {
        GENERAL = 0,
        TRIANGLES_HIT_GROUP = 1,
        PROCEDURAL_HIT_GROUP = 2,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct InvocationReorderMode
    {
        NO_REORDER = 0,
        ALLOW_REORDER = 1,
        MAX_ENUM = 0x7fffffff,
    };

    enum struct QueueType
    {
        MAIN,
        COMPUTE,
        TRANSFER,
        MAX_ENUM = 0x7fffffff,
    };

    [[nodiscard]] auto to_string(QueueType type) -> std::string_view;

    template <typename T>
    auto constexpr align_up(T value, T align) -> T
    {
        if (value == 0 || align == 0)
            return 0;
        return (value + align - static_cast<T>(1)) / align * align;
    }
} // namespace hatsune
