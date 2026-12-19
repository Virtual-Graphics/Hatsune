#pragma once

#include <cstdint>
#include <fstream>
#include <span>
#include <stdexcept>

namespace sample
{
    inline void write_ppm(char const * path, std::uint32_t width, std::uint32_t height, std::span<std::uint8_t const> rgba)
    {
        if (rgba.size() != std::size_t(width) * height * 4)
            throw std::invalid_argument("Expected one RGBA8 pixel per texel");
        std::ofstream out(path, std::ios::binary);
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out << "P6\n"
            << width << ' ' << height << "\n255\n";
        for (std::size_t i = 0; i < rgba.size(); i += 4)
            out.write(reinterpret_cast<char const *>(rgba.data() + i), 3);
        out.close();
    }
} // namespace sample
