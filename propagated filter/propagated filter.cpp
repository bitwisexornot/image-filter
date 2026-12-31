// propagated filter.cpp | propagated filter/propagated filter.cpp | rev 1.0.0
#include "propagated filter.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>
#include <vector>

namespace {

// Chang and Wang, "Propagated Image Filtering", CVPR 2015, section 3.3.
// Keep this implementation's original path order, 255² scaling and quadratic
// approximation of exp(logWeight) to preserve byte-level rounding.
using Byte = unsigned char;
constexpr int stripWidth = 32;
constexpr float scale = 255.0f * 255.0f;

#if use_fixed_type
#ifndef flt2intFactor
#define flt2intFactor 10
#endif
static_assert(flt2intFactor > 0, "flt2intFactor must be positive");
using Distance = int;
using Log = std::int64_t;
using Sum = std::uint64_t;
// The original fixed kernel adds one center sample to the numerator,
// but ten units to the denominator. Retain this mode's truncation.
constexpr Sum centerWeight = 10;

int denominator(float sigma)
{
    // For all larger values integer division truncates to zero even at the
    // maximum three-channel distance (3 * 255²). Bound before squaring.
    const int s = static_cast<int>(std::min(313.0f, sigma * scale * flt2intFactor));
    return 2 * s * s;
}

bool addWeight(Log logWeight, Sum &weight, Sum &total)
{
    constexpr float inv = 1.0f / flt2intFactor;
    const float x = static_cast<float>(logWeight);
    const float value = (1 + inv * x + 0.5f * inv * inv * x * x) * flt2intFactor;
    if (!(value < static_cast<float>(std::numeric_limits<int>::max())))
        return false;
    weight = static_cast<Sum>(value);
    total += weight;
    return total <= std::numeric_limits<Sum>::max() / 255;
}

Byte normalize(Sum sum, Sum total)
{
    return static_cast<Byte>(sum / total);
}

#else
using Distance = float;
using Log = float;
using Sum = float;
constexpr Sum centerWeight = 1.0f;

float denominator(float sigma)
{
    const float s = sigma * scale;
    return 2 * s * s;
}

bool addWeight(Log logWeight, Sum &weight, Sum &total)
{
    weight = 1 + logWeight + 0.5f * logWeight * logWeight;
    total += weight;
    return true;
}

Byte normalize(Sum sum, Sum total)
{
    return static_cast<Byte>(std::min(255.0f, sum * (1.0f / total) + 0.5f));
}
#endif

template<int channels>
Distance squaredDistance(const Byte *a, const Byte *b, int pixels)
{
    Distance distance = 0;
    for (int c = 0; c < channels; ++c) {
        const Distance delta = static_cast<Distance>(a[c * pixels]) - b[c * pixels];
        distance += delta * delta;
    }
    return distance;
}

// On a diamond of known radius, one coordinate and the sign of the other
// identify each point. Index by the shorter dimension to bound scratch space
// even for a one-pixel-wide image and a very large radius.
struct Ring {
    struct Path {
        Log value[stripWidth];
    };

    const bool byRow;
    const int span;
    std::vector<Path> paths;

    Ring(int w, int h, int radius)
        : byRow(h <= w), span(std::min(radius, std::min(w, h) - 1)),
          paths(4 * span + 2) {}

    Path &at(int x, int y)
    {
        return byRow ? paths[2 * (span + y) + (x > 0)]
                     : paths[2 * (span + x) + (y > 0)];
    }
};

template<int channels>
int filter(const Byte *src, Byte *dst, int w, int h, int radius, float sigmaS, float sigmaR)
{
    const auto ds = denominator(sigmaS);
    const auto dr = denominator(sigmaR);
    if (ds == 0 || dr == 0)
        return 1;

    radius = std::min(radius, (w - 1) + (h - 1));
    const int pixels = w * h;
    Ring previous(w, h, radius), current(w, h, radius);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w;) {
            const int count = std::min(stripWidth, w - x);
            const int base = y * w + x;
            Sum totals[stripWidth];
            Sum sums[channels][stripWidth];
            for (int i = 0; i < count; ++i) {
                previous.at(0, 0).value[i] = 0;
                totals[i] = centerWeight;
                for (int c = 0; c < channels; ++c)
                    sums[c][i] = src[base + i + c * pixels];
            }

            // Clip once per step. Whenever the neighbor is in bounds, its
            // parent is too, since it lies between that neighbor and the center.
            const auto propagate = [&](int dx, int dy, int px, int py) -> bool {
                const int begin = dx < -x ? -dx - x : 0;
                const int end = dx > 0 ? std::min(count, w - x - dx) : count;
                if (begin >= end)
                    return true;

                const auto &parent = previous.at(px, py);
                auto &child = current.at(dx, dy);
                const int target = (y + dy) * w + (x + begin + dx);
                const int origin = (y + py) * w + (x + begin + px);
                for (int i = begin; i < end; ++i) {
                    const int offset = i - begin;
                    const Byte *neighbor = src + target + offset;
                    const Byte *from = src + origin + offset;
                    const Byte *center = src + base + i;
                    const auto path = -squaredDistance<channels>(from, neighbor, pixels) / ds;
                    const auto range = -squaredDistance<channels>(center, neighbor, pixels) / dr;
                    child.value[i] = parent.value[i] + path + range;
                    Sum weight;
                    if (!addWeight(child.value[i], weight, totals[i]))
                        return false;
                    for (int c = 0; c < channels; ++c)
                        sums[c][i] += weight * neighbor[c * pixels];
                }
                return true;
            };

            // Walk the same diamond for adjacent centers in lockstep. A step
            // reads only the previous ring, so only two rings are needed.
            const int maxX = std::max(x + count - 1, w - x - 1);
            const int maxY = std::max(y, h - y - 1);
            for (int d = 1; d <= std::min(radius, maxX + maxY); ++d) {
                for (int ay = std::max(0, d - maxX); ay <= std::min(d, maxY); ++ay) {
                    const int ax = d - ay;
                    for (int sy : {-1, 1}) {
                        const int dy = sy * ay;
                        if ((ay == 0 && sy > 0) || dy < -y || dy >= h - y)
                            continue;
                        for (int sx : {-1, 1}) {
                            if (ax == 0 && sx > 0)
                                continue;
                            const int dx = sx * ax;
                            // Shorten the nonzero axis. Otherwise shorten y
                            // on even rings and x on odd rings.
                            const bool vertical = ax == 0 || (ay != 0 && d % 2 == 0);
                            const int px = vertical ? dx : dx - sx;
                            const int py = vertical ? dy - sy : dy;
                            if (!propagate(dx, dy, px, py))
                                return 1;
                        }
                    }
                }
                previous.paths.swap(current.paths);
            }
            for (int i = 0; i < count; ++i) {
                if (!std::isfinite(totals[i]))
                    return 1;
                for (int c = 0; c < channels; ++c) {
                    if (!std::isfinite(sums[c][i]))
                        return 1;
                    dst[(base + i) * channels + c] = normalize(sums[c][i], totals[i]);
                }
            }
            x += count;
        }
    }
    return 0;
}

} // namespace

int PropagatedFilter(unsigned char *src, unsigned char *guidance, unsigned char *dst,
                     int w, int h, int c, int r, float sigma_s, float sigma_r)
{
    if (!src || !dst || (c == 1 && !guidance) || (c != 1 && c != 3) ||
        w <= 0 || h <= 0 || w > std::numeric_limits<int>::max() / h / c ||
        r < 0 || !std::isfinite(sigma_s) || !std::isfinite(sigma_r) ||
        sigma_s <= 0 || sigma_r <= 0)
        return 1;
#if !use_fixed_type
    if (r == 0) {
        std::memmove(dst, src, w * h * c);
        return 0;
    }
#endif
    try {
        std::vector<Byte> copy;
        if (c == 3) {
            // Separate channels once so all inner-loop loads are contiguous.
            const int pixels = w * h;
            copy.resize(3 * pixels);
            for (int i = 0; i < pixels; ++i)
                for (int component = 0; component < 3; ++component)
                    copy[component * pixels + i] = src[3 * i + component];
            src = copy.data();
        } else if (src == dst) {
            copy.assign(src, src + w * h * c);
            src = copy.data();
        }
        return c == 1 ? filter<1>(src, dst, w, h, r, sigma_s, sigma_r)
                      : filter<3>(src, dst, w, h, r, sigma_s, sigma_r);
    } catch (const std::bad_alloc &) {
        return 1;
    } catch (const std::length_error &) {
        return 1;
    }
}
