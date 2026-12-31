// contrast_adaptive.cpp | sharpen/contrast_adaptive.cpp | rev 1.0.0
// Adapted from the scalar filter_c in HolyWu/VapourSynth-CAS, src/cas.cpp.
// Copyright (c) 2020 Holy Wu. MIT license in ../THIRD_PARTY_NOTICES.md.
#include "contrast_adaptive.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <new>
#include <stdexcept>
#include <vector>

#if !defined(IMAGE_FILTER_DISABLE_SIMD) && \
    (defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2))
#define IMAGE_FILTER_CAS_SSE2
#include <emmintrin.h>
#endif

namespace {
using Byte = unsigned char;

// Combine the extrema of the five-sample cross and the full 3x3 window.
// Only the cross contributes to the final weighted average.
Byte sample(const Byte *up, const Byte *row, const Byte *down,
            int left, int i, int right, float peak) {
    const int north = up[i], south = down[i], west = row[left], east = row[right];
    const int center = row[i];
    const int nw = up[left], ne = up[right], sw = down[left], se = down[right];
    const int lo = std::min(center, std::min(std::min(north, south), std::min(west, east)));
    const int hi = std::max(center, std::max(std::max(north, south), std::max(west, east)));
    const int diagonalMin = std::min(std::min(nw, ne), std::min(sw, se));
    const int diagonalMax = std::max(std::max(nw, ne), std::max(sw, se));
    const int mn = lo + std::min(lo, diagonalMin);
    const int mx = hi + std::max(hi, diagonalMax);

    // For byte samples, 0 <= min(mn, 511-mx) <= mx. An all-black window
    // has numerator zero, so raising the denominator to one preserves black.
    const int distance = std::min(mn, 511 - mx);
    const float weight = peak * std::sqrt(float(distance) / std::max(1, mx));
    const int neighbors = north + south + west + east;
    const float value = (center + weight * neighbors) / (1.f + 4.f * weight);
    return static_cast<Byte>(std::max(0, std::min(255, int(value + .5f))));
}

#ifdef IMAGE_FILTER_CAS_SSE2
__m128i load(const Byte *p) {
    return _mm_loadu_si128(reinterpret_cast<const __m128i *>(p));
}

// Process 16 adjacent bytes without deinterleaving color channels. Shifting
// by one pixel preserves each lane's channel even when c does not divide 16.
void sharpen16(const Byte *up, const Byte *row, const Byte *down,
               Byte *dst, int c, float peak) {
    const __m128i north = load(up), south = load(down);
    const __m128i west = load(row - c), center = load(row), east = load(row + c);
    const __m128i nw = load(up - c), ne = load(up + c);
    const __m128i sw = load(down - c), se = load(down + c);
    const __m128i lo = _mm_min_epu8(center, _mm_min_epu8(_mm_min_epu8(north, south),
                                                         _mm_min_epu8(west, east)));
    const __m128i hi = _mm_max_epu8(center, _mm_max_epu8(_mm_max_epu8(north, south),
                                                         _mm_max_epu8(west, east)));
    const __m128i fullLo = _mm_min_epu8(lo, _mm_min_epu8(_mm_min_epu8(nw, ne),
                                                         _mm_min_epu8(sw, se)));
    const __m128i fullHi = _mm_max_epu8(hi, _mm_max_epu8(_mm_max_epu8(nw, ne),
                                                         _mm_max_epu8(sw, se)));
    const __m128i zero = _mm_setzero_si128();
    const auto eight = [&](bool high) -> __m128i {
        const auto words = [&](const __m128i v) {
            return high ? _mm_unpackhi_epi8(v, zero) : _mm_unpacklo_epi8(v, zero);
        };
        const __m128i mn = _mm_add_epi16(words(lo), words(fullLo));
        const __m128i mx = _mm_add_epi16(words(hi), words(fullHi));
        const __m128i distance = _mm_min_epi16(mn, _mm_sub_epi16(_mm_set1_epi16(511), mx));
        const __m128i divisor = _mm_max_epi16(mx, _mm_set1_epi16(1));
        const __m128i neighbors = _mm_add_epi16(_mm_add_epi16(words(north), words(south)),
                                               _mm_add_epi16(words(west), words(east)));
        const auto four = [&](bool upper) -> __m128i {
            const auto floats = [&](const __m128i v) {
                return _mm_cvtepi32_ps(upper ? _mm_unpackhi_epi16(v, zero)
                                             : _mm_unpacklo_epi16(v, zero));
            };
            const __m128 ratio = _mm_div_ps(floats(distance), floats(divisor));
            const __m128 weight = _mm_mul_ps(_mm_set1_ps(peak), _mm_sqrt_ps(ratio));
            const __m128 value = _mm_add_ps(floats(words(center)),
                                            _mm_mul_ps(weight, floats(neighbors)));
            const __m128 scale = _mm_add_ps(_mm_set1_ps(1.f), _mm_mul_ps(_mm_set1_ps(4.f), weight));
            return _mm_cvttps_epi32(_mm_add_ps(_mm_div_ps(value, scale), _mm_set1_ps(.5f)));
        };
        return _mm_packs_epi32(four(false), four(true));
    };
    _mm_storeu_si128(reinterpret_cast<__m128i *>(dst), _mm_packus_epi16(eight(false), eight(true)));
}
#endif

void sharpenRow(const Byte *up, const Byte *row, const Byte *down,
                Byte *dst, int stride, int c, float peak) {
    const int last = stride - c;
    for (int k = 0; k < c; ++k) {
        const int neighbor = last ? c + k : k;
        dst[k] = sample(up, row, down, neighbor, k, neighbor, peak);
    }
    if (!last) return;

    int i = c;
#ifdef IMAGE_FILTER_CAS_SSE2
    for (; i <= last - 16; i += 16)
        sharpen16(up + i, row + i, down + i, dst + i, c, peak);
#endif
    for (; i < last; ++i)
        dst[i] = sample(up, row, down, i - c, i, i + c, peak);
    for (; i < stride; ++i)
        dst[i] = sample(up, row, down, i - c, i, i - c, peak);
}
} // namespace

int ContrastAdaptiveSharpen(Byte *src, Byte *dst, int w, int h, int c, float sharpness) {
    if (!src || !dst || (c != 1 && c != 3) || w < 1 || h < 1 ||
        w > INT_MAX / h / c || !(sharpness >= 0.f && sharpness <= 1.f))
        return 1;

    const int stride = w * c;
    const float peak = -1.f / (16.f - 11.f * sharpness);
    // In place, delay each output row until its last use as input.
    std::vector<Byte> pending;
    if (src == dst) {
        try {
            pending.resize(std::min(2, h) * stride);
        } catch (const std::bad_alloc &) {
            return 1;
        } catch (const std::length_error &) {
            return 1;
        }
    }
    for (int y = 0; y < h; ++y) {
        const Byte *row = src + y * stride;
        const Byte *up = y ? row - stride : (h > 1 ? row + stride : row);
        const Byte *down = y + 1 < h ? row + stride : up;
        Byte *output = src == dst ? pending.data() + (y % 2) * stride : dst + y * stride;
        sharpenRow(up, row, down, output, stride, c, peak);
        if (src == dst && y)
            std::copy_n(pending.data() + ((y - 1) % 2) * stride, stride, dst + (y - 1) * stride);
    }
    if (src == dst)
        std::copy_n(pending.data() + ((h - 1) % 2) * stride, stride, dst + (h - 1) * stride);
    return 0;
}
