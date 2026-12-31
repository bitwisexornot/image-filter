// bilateral_grid.h | fast bilateral filter/bilateral_grid.h | rev 1.0.0
#ifndef IMAGE_FILTER_BILATERAL_GRID_H
#define IMAGE_FILTER_BILATERAL_GRID_H

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace Image_filter {
namespace detail {

// Paris & Durand's discretized bilateral grid. Each cell contains both
// the sum of the input values and the number of samples contributing.
template<std::size_t Dimensions, class Cell>
class Grid {
    static_assert(Dimensions == 3 || Dimensions == 5, "Expected gray or color guidance");
    using Index = std::size_t;
    std::array<Index, Dimensions> length_;
    std::array<Index, Dimensions> stride_;

    static Cell smooth(const Cell& left, const Cell& center, const Cell& right) {
        return (left + right + 2.0 * center) / 4.0;
    }

    // Fuse the two [1,2,1]/4 convolutions in place. The original padded
    // grid has one extra computed cell on the left (-1) and a zero cell
    // on the right (length). No other halo cells affect interpolation.
    static void blurLine(Cell* line, Index length, Index stride) {
        const Cell zero{};
        Cell previous = line[0] / 4.0;
        Cell current = smooth(zero, line[0], line[stride]);
        for (Index i = 0; i + 1 < length; ++i) {
            const Cell next = smooth(line[0], line[stride],
                                     i + 2 < length ? line[2 * stride] : zero);
            line[0] = smooth(previous, current, next);
            previous = current;
            current = next;
            line += stride;
        }
        line[0] = smooth(previous, current, zero);
    }

public:
    struct Coordinate {
        Index nearest; // offset when accumulating a sample
        Index lower;   // offset for interpolation, upper = lower + stride
        float weight[2];
    };
    using Point = std::array<Coordinate, Dimensions>;
    std::vector<Cell> cells;

    explicit Grid(const std::array<double, Dimensions>& maximum) {
        Index count = 1;
        constexpr Index limit = INT_MAX / sizeof(Cell);
        for (Index d = 0; d < Dimensions; ++d) {
            // One node for each integer position and its upper neighbor.
            const double m = maximum[d];
            if (!(m >= 0 && m <= limit))
                throw std::length_error("Invalid bilateral grid extent");
            length_[d] = static_cast<Index>(m) + 2;
            stride_[d] = count;
            if (length_[d] > limit / count)
                throw std::length_error("Bilateral grid exceeds INT_MAX bytes");
            count *= length_[d];
        }
        cells.resize(count);
    }

    Coordinate coordinate(Index d, double value) const {
        // Match the historical rounding of padded coordinates. The color
        // implementation converted to float *before* taking the fraction.
        const double pos = Dimensions == 5 ? static_cast<float>(value + 2.0) : value + 2.0;
        const Index lower = std::min(static_cast<Index>(pos) - 2, length_[d] - 2);
        const float fraction = std::min(1.0f, static_cast<float>(pos - (lower + 2)));
        const Index nearest = static_cast<Index>(value + 0.5);
        return {nearest * stride_[d], lower * stride_[d],
                {1.0f - fraction, Dimensions == 5 ? 1.0f - (1.0f - fraction) : fraction}};
    }

    Cell& nearest(const Point& p) {
        Index offset = 0;
        for (const auto& axis : p)
            offset += axis.nearest;
        return cells[offset];
    }

    void blur() {
        for (Index d = 0; d < Dimensions; ++d) {
            const Index stride = stride_[d];
            const Index block = length_[d] * stride;
            for (Index base = 0; base < cells.size(); base += block)
                for (Index i = 0; i < stride; ++i)
                    blurLine(&cells[base + i], length_[d], stride);
        }
    }

    Cell slice(const Point& p) const {
        Index base = 0;
        for (const auto& axis : p)
            base += axis.lower;

        // Traverse the 8/32 corners in the original accumulation order.
        // Reuse the four spatial products across all range corners.
        const float xy[4] = {
            p[0].weight[0] * p[1].weight[0], p[0].weight[1] * p[1].weight[0],
            p[0].weight[0] * p[1].weight[1], p[0].weight[1] * p[1].weight[1]
        };
        Cell sum{};
        for (Index corner = 0; corner < (1u << (Dimensions - 2)); ++corner) {
            Index offset = base;
            float w[4] = {xy[0], xy[1], xy[2], xy[3]};
            for (Index d = 2; d < Dimensions; ++d) {
                const Index side = (corner >> (d - 2)) & 1u;
                offset += side * stride_[d];
                for (float& weight : w)
                    weight *= p[d].weight[side];
            }
            sum += cells[offset] * w[0];
            sum += cells[offset + 1] * w[1];
            sum += cells[offset + stride_[1]] * w[2];
            sum += cells[offset + stride_[1] + 1] * w[3];
        }
        return sum;
    }
};

} // namespace detail
} // namespace Image_filter

#endif
