// fast_lbf.h | fast bilateral filter/fast_lbf.h | rev 1.0.0
#ifndef IMAGE_FILTER_FAST_LBF_H
#define IMAGE_FILTER_FAST_LBF_H

#include "array.h"
#include "bilateral_grid.h"
#include "mixed_vector.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace Image_filter {

// Array API for callers with floating-point samples or a separate weight map.
// The byte wrapper uses the same grid with precomputed coordinate tables.
template<class BaseArray, class DataArray, class Real>
void fast_LBF(const DataArray& input, const BaseArray& base, Real space_sigma,
              Real range_sigma, bool early_division, BaseArray* weight, DataArray* result) {
    using Scalar = typename BaseArray::value_type;
    using Cell = Mixed_vector<typename DataArray::value_type, Scalar>;
    using Grid = detail::Grid<3, Cell>;
    const std::size_t width = input.x_size();
    const std::size_t height = input.y_size();
    if (!result || (!early_division && !weight) || !width || !height ||
        width != base.x_size() || height != base.y_size() ||
        !(space_sigma > 0 && std::isfinite(space_sigma)) ||
        !(range_sigma > 0 && std::isfinite(range_sigma)))
        throw std::invalid_argument("Invalid grayscale bilateral filter arguments");

    const auto bounds = std::minmax_element(base.begin(), base.end());
    const double minimum = *bounds.first;
    const std::array<double, 3> maximum{{
        (width - 1) / double(space_sigma), (height - 1) / double(space_sigma),
        (*bounds.second - minimum) / range_sigma
    }};
    Grid grid(maximum);
    const auto position = [&](std::size_t x, std::size_t y) -> typename Grid::Point {
        const double z = (base(x, y) - minimum) / range_sigma;
        if (!(z >= 0 && z <= maximum[2]))
            throw std::invalid_argument("Invalid grayscale guide value");
        return typename Grid::Point{{grid.coordinate(0, x / double(space_sigma)),
                                     grid.coordinate(1, y / double(space_sigma)),
                                     grid.coordinate(2, z)}};
    };
    for (std::size_t x = 0; x < width; ++x) {
        for (std::size_t y = 0; y < height; ++y) {
            Cell& cell = grid.nearest(position(x, y));
            cell.first += input(x, y);
            cell.second += 1;
        }
    }
    grid.blur();

    result->resize(width, height);
    if (early_division) {
        for (auto& cell : grid.cells)
            if (cell.second != 0)
                cell /= cell.second;
    } else {
        weight->resize(width, height);
    }
    for (std::size_t x = 0; x < width; ++x) {
        for (std::size_t y = 0; y < height; ++y) {
            const Cell cell = grid.slice(position(x, y));
            if (early_division) {
                (*result)(x, y) = cell.first;
            } else {
                (*weight)(x, y) = cell.second;
                (*result)(x, y) = cell.first / cell.second;
            }
        }
    }
}

template<class DataArray, class Real>
void fast_LBF(const DataArray& input, Real space_sigma, Real range_sigma, DataArray* result) {
    fast_LBF(input, input, space_sigma, range_sigma, true, result, result);
}

} // namespace Image_filter

#endif
