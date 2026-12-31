// domain_transform.cpp | sharpen/domain_transform.cpp | rev 1.0.0
// Gastal and Oliveira, Domain Transform for Edge-Aware Image and Video
// Processing (2011), doi:10.1145/2010324.1964964. Adapted from OpenCV 3.4.20
// detailEnhance and Domain_Filter (modules/photo/src/npr.cpp and npr.hpp).
// Copyright (C) 2013, OpenCV Foundation. See ../THIRD_PARTY_NOTICES.md.
#include "domain_transform.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstring>
#include <new>
#include <stdexcept>
#include <vector>

namespace {
using Byte = unsigned char;

// Iterate the same edge-aware recursive filter in both directions. The guide
// always comes from the original image, including after the first iteration.
void smooth(float *base, const Byte *guide, int width, int count,
            double sigma_s, double sigma_r) {
    for (int step : {4, 2, 1}) {
        // Three iterations: sigma_i = sigma_s * sqrt(3) * step / sqrt(4^3 - 1).
        // Use double for the exponents, even for extreme finite float sigmas.
        const double decay = -std::sqrt(42.0) / (sigma_s * step);
        const double scale = sigma_s / (255.0 * sigma_r);
        std::array<float, 256> weights;
        for (int d = 0; d <= 255; ++d)
            weights[d] = static_cast<float>(std::exp(decay * (1.0 + d * scale)));

        if (width > 1) {
            for (int y = 0; y < count; y += width) {
                float *row = base + y;
                const Byte *g = guide + y;
                float prev = row[0];
                for (int x = 1; x < width; ++x) {
                    const float weight = weights[std::abs(g[x] - g[x - 1])];
                    prev = row[x] += weight * (prev - row[x]);
                }
                for (int x = width - 2; x >= 0; --x) {
                    const float weight = weights[std::abs(g[x] - g[x + 1])];
                    prev = row[x] += weight * (prev - row[x]);
                }
            }
        }

        // A vertical sweep in row-major order avoids transposes or column
        // buffers. Each column depends only on its already processed neighbor.
        for (int i = width; i < count; ++i) {
            const float weight = weights[std::abs(guide[i] - guide[i - width])];
            base[i] += weight * (base[i - width] - base[i]);
        }
        for (int i = count - width - 1; i >= 0; --i) {
            const float weight = weights[std::abs(guide[i] - guide[i + width])];
            base[i] += weight * (base[i + width] - base[i]);
        }
    }
}
} // namespace

int DomainTransformSharpen(unsigned char *src, unsigned char *dst, int w, int h,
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

    std::vector<Byte> luma;
    std::vector<float> base;
    const Byte *guide = src;
    try {
        if (c == 3) {
            luma.resize(count);
            for (int i = 0; i < count; ++i) {
                const Byte *p = src + 3 * i;
                luma[i] = static_cast<Byte>((77 * p[2] + 150 * p[1] + 29 * p[0] + 128) >> 8);
            }
            guide = luma.data();
        }
        base.assign(guide, guide + count);
    } catch (const std::bad_alloc &) {
        return 1;
    } catch (const std::length_error &) {
        return 1;
    }
    smooth(base.data(), guide, w, count, sigma_s, sigma_r);

    // Limit one rounded luma correction to the common channel headroom.
    // Applying that same delta to B, G and R preserves their differences.
    for (int i = 0; i < count; ++i) {
        const int delta = static_cast<int>(std::round(amount * (guide[i] - base[i])));
        if (c == 1) {
            dst[i] = static_cast<Byte>(std::max(0, std::min(255, src[i] + delta)));
        } else {
            const Byte *p = src + 3 * i;
            const int lo = std::min({p[0], p[1], p[2]});
            const int hi = std::max({p[0], p[1], p[2]});
            const int shift = std::max(-lo, std::min(255 - hi, delta));
            for (int k = 0; k < 3; ++k)
                dst[3 * i + k] = static_cast<Byte>(p[k] + shift);
        }
    }
    return 0;
}
