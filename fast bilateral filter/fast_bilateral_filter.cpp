// fast_bilateral_filter.cpp | fast bilateral filter/fast_bilateral_filter.cpp | rev 1.0.0
#include "fast_bilateral_filter.h"

#include "bilateral_grid.h"
#include "geom.h"
#include "mixed_vector.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <new>
#include <stdexcept>
#include <vector>

namespace {

using Byte = unsigned char;
using Color = Geometry::Vec3d;

void accumulate(double& sum, const Byte* src) {
    sum += *src;
}

void accumulate(Color& sum, const Byte* src) {
    for (int i = 0; i < 3; ++i)
        sum[i] += src[i];
}

void writePixel(Byte* dst, double sum, double weight) {
    *dst = static_cast<Byte>(sum / weight + 0.5);
}

void writePixel(Byte* dst, const Color& sum, double weight) {
    for (int i = 0; i < 3; ++i)
        writePixel(dst + i, sum[i], weight);
}

template<std::size_t Channels, class Value>
void filter(const Byte* src, const Byte* guide, Byte* dst, std::size_t width,
            std::size_t height, double spatial, double range) {
    using Cell = Mixed_vector<Value, double>;
    using Grid = Image_filter::detail::Grid<Channels + 2, Cell>;
    using Coordinate = typename Grid::Coordinate;

    // Read the packed image directly. Only the grid and reusable coordinate
    // tables need storage, even when the output aliases the input or guide.
    std::array<Byte, Channels> low;
    std::array<Byte, Channels> high{};
    low.fill(255);
    for (std::size_t i = 0; i < width * height * Channels; i += Channels) {
        for (std::size_t c = 0; c < Channels; ++c) {
            low[c] = std::min(low[c], guide[i + c]);
            high[c] = std::max(high[c], guide[i + c]);
        }
    }

    // Keep RGB grid axis order for compatibility with the original BGR API.
    std::array<double, Channels + 2> maximum{{(width - 1) / spatial, (height - 1) / spatial}};
    for (std::size_t c = 0; c < Channels; ++c)
        maximum[Channels + 1 - c] = (high[c] - low[c]) / range;

    Grid grid(maximum);
    std::array<std::array<Coordinate, 256>, Channels> table;
    for (std::size_t c = 0; c < Channels; ++c)
        for (int v = low[c]; v <= high[c]; ++v)
            table[c][v] = grid.coordinate(Channels + 1 - c, (v - low[c]) / range);

    std::vector<Coordinate> columns(width);
    for (std::size_t x = 0; x < width; ++x)
        columns[x] = grid.coordinate(0, x / spatial);

    typename Grid::Point point;
    for (std::size_t y = 0; y < height; ++y) {
        point[1] = grid.coordinate(1, y / spatial);
        for (std::size_t x = 0; x < width; ++x) {
            const std::size_t i = (y * width + x) * Channels;
            point[0] = columns[x];
            for (std::size_t c = 0; c < Channels; ++c)
                point[Channels + 1 - c] = table[c][guide[i + c]];

            Cell& cell = grid.nearest(point);
            accumulate(cell.first, src + i);
            cell.second += 1;
        }
    }
    grid.blur();

    for (std::size_t y = 0; y < height; ++y) {
        point[1] = grid.coordinate(1, y / spatial);
        for (std::size_t x = 0; x < width; ++x) {
            const std::size_t i = (y * width + x) * Channels;
            point[0] = columns[x];
            for (std::size_t c = 0; c < Channels; ++c)
                point[Channels + 1 - c] = table[c][guide[i + c]];

            const Cell cell = grid.slice(point);
            writePixel(dst + i, cell.first, cell.second);
        }
    }
}

} // namespace

int FastBilateralFilter(Byte* src, Byte* guidance, Byte* dst,
                        int w, int h, int c, float sigma_s, float sigma_r) {
    if (!src || !dst || (c == 1 && !guidance) || (c != 1 && c != 3) ||
        w <= 0 || h <= 0 || w > INT_MAX / h / c ||
        !std::isfinite(sigma_s) || sigma_s <= 0 ||
        !std::isfinite(sigma_r) || sigma_r <= 0)
        return 1;

    // Preserve the public wrapper's single-precision range scaling.
    const float range = 65025.0f * sigma_r;
    if (!std::isfinite(range))
        return 1;
    try {
        if (c == 1)
            filter<1, double>(src, guidance, dst, w, h, sigma_s, range);
        else
            filter<3, Color>(src, src, dst, w, h, sigma_s, range);
    } catch (const std::bad_alloc&) {
        return 1;
    } catch (const std::length_error&) {
        return 1;
    }
    return 0;
}
