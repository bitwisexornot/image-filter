// reference_domain.cpp | testing/reference_domain.cpp | rev 1.0.0
// Scalar reference for Gastal and Oliveira's recursive domain transform.
// Based on OpenCV 3.4.20 modules/photo/src/npr.cpp and npr.hpp.
// Copyright (C) 2013, OpenCV Foundation. See ../THIRD_PARTY_NOTICES.md.

#include "sharpen_reference.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <new>
#include <stdexcept>
#include <vector>

// Evaluate the exponential directly at each edge and reuse that weight on
// the reverse pass. Use ordinary strided lines for both axes.
int ReferenceDomain(unsigned char *src, unsigned char *dst, int w, int h,
                    int c, float sigma_s, float sigma_r, float amount) {
    if (!src || !dst || w <= 0 || h <= 0 || (c != 1 && c != 3) ||
        w > INT_MAX / h / c || !(sigma_s > 0.f && std::isfinite(sigma_s)) ||
        !(sigma_r > 0.f && sigma_r <= 1.f) || !(amount >= 0.f && amount <= 4.f))
        return 1;

    const int count = w * h;
    if (amount == 0.f || count == 1) {
        if (src != dst) std::memmove(dst, src, count * c);
        return 0;
    }

    std::vector<float> guide, base, weight;
    try {
        guide.resize(count);
        for (int i = 0; i < count; ++i) {
            const unsigned char *p = src + i * c;
            guide[i] = c == 1 ? p[0] : (29 * p[0] + 150 * p[1] + 77 * p[2] + 128) / 256;
        }
        base = guide;
        weight.resize(std::max(w, h));
    } catch (const std::bad_alloc &) {
        return 1;
    } catch (const std::length_error &) {
        return 1;
    }

    for (int iteration = 0; iteration < 3; ++iteration) {
        const double sigma = sigma_s * std::sqrt(3.0) * (4 >> iteration) / std::sqrt(63.0);
        const double decay = -std::sqrt(2.0) / sigma;
        const double range = sigma_s / (255.0 * sigma_r);
        const auto filterLine = [&](int first, int length, int stride) {
            for (int j = 1; j < length; ++j) {
                const int p = first + j * stride;
                const double distance = 1.0 + range * std::abs(guide[p] - guide[p - stride]);
                weight[j] = static_cast<float>(std::exp(decay * distance));
                base[p] += weight[j] * (base[p - stride] - base[p]);
            }
            for (int j = length - 1; j > 0; --j) {
                const int p = first + j * stride;
                base[p - stride] += weight[j] * (base[p] - base[p - stride]);
            }
        };
        for (int y = 0; y < h; ++y) filterLine(y * w, w, 1);
        for (int x = 0; x < w; ++x) filterLine(x, h, w);
    }

    for (int i = 0; i < count; ++i) {
        int delta = static_cast<int>(std::round((guide[i] - base[i]) * amount));
        for (int k = 0; k < c; ++k) {
            const int value = src[c * i + k];
            delta = std::min(255 - value, std::max(-value, delta));
        }
        for (int k = 0; k < c; ++k)
            dst[c * i + k] = static_cast<unsigned char>(src[c * i + k] + delta);
    }
    return 0;
}
