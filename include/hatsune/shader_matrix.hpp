#pragma once

#include <array>
#include <cstddef>

namespace hatsune
{
    enum class MatrixLayout
    {
        ROW_MAJOR,
        COLUMN_MAJOR,
    };

    // Scalar-layout storage, not a math library. Index in Slang order regardless of storage order.
    template <typename T, std::size_t Rows, std::size_t Columns, MatrixLayout Layout>
    struct ShaderMatrix
    {
        std::array<T, Rows * Columns> elements{};

        static constexpr auto index(std::size_t row, std::size_t column) -> std::size_t
        {
            return Layout == MatrixLayout::ROW_MAJOR ? row * Columns + column : column * Rows + row;
        }
        constexpr auto operator()(std::size_t row, std::size_t column) -> T & { return elements[index(row, column)]; }
        constexpr auto operator()(std::size_t row, std::size_t column) const -> T const & { return elements[index(row, column)]; }
    };
} // namespace hatsune
