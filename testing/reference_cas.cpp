// reference_cas.cpp | testing/reference_cas.cpp | rev 1.0.0
// Adapted from the scalar filter_c in HolyWu/VapourSynth-CAS, src/cas.cpp.
// Copyright (c) 2020 Holy Wu. MIT license in ../THIRD_PARTY_NOTICES.md.
#include "sharpen_reference.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <new>
#include <stdexcept>
#include <vector>

// Direct evaluation of the 3x3 neighborhood, independent of the optimized
// row and SIMD kernels. The 8-bit CPU variant uses 511 as its doubled limit.
int ReferenceCAS(unsigned char *src, unsigned char *dst, int w, int h,
                 int c, float sharpness) {
    if (!src || !dst || (c != 1 && c != 3) || w < 1 || h < 1 ||
        w > INT_MAX / h / c || !(sharpness >= 0.f && sharpness <= 1.f))
        return 1;

    std::vector<unsigned char> copy;
    if (src == dst) {
        try {
            copy.assign(src, src + w * h * c);
        } catch (const std::bad_alloc &) {
            return 1;
        } catch (const std::length_error &) {
            return 1;
        }
        src = copy.data();
    }

    const float peak = -1.f / (16.f - 11.f * sharpness);
    const auto mirror = [](int p, int size) {
        if (size == 1) return 0;
        if (p < 0) return 1;
        return p == size ? size - 2 : p;
    };
    for (int y = 0; y < h; ++y) {
        const unsigned char *above = src + mirror(y - 1, h) * w * c;
        const unsigned char *row = src + y * w * c;
        const unsigned char *below = src + mirror(y + 1, h) * w * c;
        for (int x = 0; x < w; ++x) {
            for (int k = 0; k < c; ++k) {
                const int left = mirror(x - 1, w) * c + k;
                const int i = x * c + k;
                const int right = mirror(x + 1, w) * c + k;
                const int north = above[i], south = below[i], center = row[i];
                const int west = row[left], east = row[right];
                const int lo = std::min({north, west, center, east, south});
                const int hi = std::max({north, west, center, east, south});
                const int mn = lo + std::min({lo, int(above[left]), int(above[right]),
                                              int(below[left]), int(below[right])});
                const int mx = hi + std::max({hi, int(above[left]), int(above[right]),
                                              int(below[left]), int(below[right])});
                const float ratio = mx == 0 ? 0.f : float(std::min(mn, 511 - mx)) / mx;
                const float weight = peak * std::sqrt(ratio);
                const float result = (center + weight * (north + west + east + south))
                                   / (1.f + 4.f * weight);
                dst[(y * w + x) * c + k] =
                    static_cast<unsigned char>(std::max(0, std::min(255, int(result + .5f))));
            }
        }
    }
    return 0;
}
