// fast_color_bf.h | fast bilateral filter/fast_color_bf.h | rev 1.0.0
#ifndef IMAGE_FILTER_FAST_COLOR_BF_H
#define IMAGE_FILTER_FAST_COLOR_BF_H

#include "array.h"
#include "bilateral_grid.h"
#include "geom.h"
#include "mixed_vector.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace Image_filter {

// The generic array interface also supports a separate three-channel guide.
template<class BaseArray, class DataArray, class WeightArray, class Real>
void fast_color_BF(const DataArray& input, const BaseArray& base,
                   Real space_sigma, Real range_sigma, WeightArray* weight, DataArray* result) {
    using Cell = Mixed_vector<typename DataArray::value_type, double>;
    using Grid = detail::Grid<5, Cell>;
    const std::size_t width = input.x_size();
    const std::size_t height = input.y_size();
    if (!result || !weight || !width || !height ||
        width != base.x_size() || height != base.y_size() ||
        !(space_sigma > 0 && std::isfinite(space_sigma)) ||
        !(range_sigma > 0 && std::isfinite(range_sigma)))
        throw std::invalid_argument("Invalid color bilateral filter arguments");

    std::array<double, 3> low, high;
    for (int c = 0; c < 3; ++c)
        low[c] = high[c] = base(0, 0)[c];
    for (const auto& pixel : base) {
        for (int c = 0; c < 3; ++c) {
            const double v = pixel[c];
            if (!std::isfinite(v))
                throw std::invalid_argument("Invalid color guide value");
            low[c] = std::min(low[c], v);
            high[c] = std::max(high[c], v);
        }
    }
    std::array<double, 5> maximum{{(width - 1) / double(space_sigma),
                                   (height - 1) / double(space_sigma)}};
    for (int c = 0; c < 3; ++c)
        maximum[c + 2] = (high[c] - low[c]) / range_sigma;

    Grid grid(maximum);
    const auto position = [&](std::size_t x, std::size_t y) -> typename Grid::Point {
        typename Grid::Point p;
        p[0] = grid.coordinate(0, x / double(space_sigma));
        p[1] = grid.coordinate(1, y / double(space_sigma));
        for (int c = 0; c < 3; ++c)
            p[c + 2] = grid.coordinate(c + 2, (base(x, y)[c] - low[c]) / range_sigma);
        return p;
    };
    for (std::size_t x = 0; x < width; ++x) {
        for (std::size_t y = 0; y < height; ++y) {
            Cell& cell = grid.nearest(position(x, y));
            cell.first += input(x, y);
            cell.second += 1;
        }
    }
    grid.blur();

    weight->resize(width, height);
    result->resize(width, height);
    for (std::size_t x = 0; x < width; ++x) {
        for (std::size_t y = 0; y < height; ++y) {
            const Cell cell = grid.slice(position(x, y));
            (*weight)(x, y) = cell.second;
            (*result)(x, y) = cell.first / cell.second;
        }
    }
}

template<class DataArray, class Real>
void fast_color_BF(const DataArray& input, Real space_sigma, Real range_sigma, DataArray* result) {
    Array_2D<Real> weight;
    fast_color_BF(input, input, space_sigma, range_sigma, &weight, result);
}

} // namespace Image_filter

#endif
