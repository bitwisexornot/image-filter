// boxfilter.cpp | boxfilter/boxfilter.cpp | rev 1.0.0
#include "boxfilter.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <limits>
#include <new>
#include <stdexcept>
#include <vector>

namespace {
using Byte = unsigned char;
using std::uint32_t;
using std::uint64_t;

// For area < 2^24, the biased numerator n is < 256*area. Rounding the
// reciprocal up adds less than n/2^56 < 1/area to the quotient, so truncation
// yields exactly n/area. The product is below 256*2^56, including that bias.
struct SmallWindow {
    using Sum = uint32_t;
    explicit SmallWindow(uint64_t area)
        : multiplier(((uint64_t(1) << 56) + area - 1) / area) {}
    Byte operator()(Sum n) const { return static_cast<Byte>((n * multiplier) >> 56); }
    uint64_t multiplier;
};

struct LargeWindow {
    using Sum = uint64_t;
    explicit LargeWindow(uint64_t area) : divisor(area) {}
    Byte operator()(Sum n) const { return static_cast<Byte>(n / divisor); }
    uint64_t divisor;
};

template<int C, class Window>
void blur(const Byte *src, Byte *dst, int w, int h, int r, uint64_t area) {
    using Sum = typename Window::Sum;
    const Window normalize(area);
    const int stride = w * C;
    std::vector<Sum> columns(stride);
    // One vertical running sum per sample. Fold repeated edge rows into
    // multipliers so even a radius larger than the image costs O(w*h).
    const int bottom = std::min(r, h - 1);
    for (int i = 0; i < stride; ++i)
        columns[i] = (Sum(r) + 1) * src[i] + Sum(r - bottom) * src[(h - 1) * stride + i];
    for (int y = 1; y <= bottom; ++y)
        for (int i = 0; i < stride; ++i)
            columns[i] += src[y * stride + i];

    const int right = std::min(r, w - 1);
    for (int y = 0; y < h; ++y) {
        if (y != 0) {
            const Byte *leave = src + std::max(0, y - r - 1) * stride;
            const Byte *enter = src + (y >= h - r ? h - 1 : y + r) * stride;
            for (int i = 0; i < stride; ++i)
                columns[i] = columns[i] - leave[i] + enter[i];
        }

        Sum sum[C];
        for (int k = 0; k < C; ++k)
            sum[k] = Sum(area / 2) + (Sum(r) + 1) * columns[k]
                   + Sum(r - right) * columns[stride - C + k];
        for (int i = C; i <= right * C; i += C)
            for (int k = 0; k < C; ++k)
                sum[k] += columns[i + k];
        for (int k = 0; k < C; ++k)
            dst[k] = normalize(sum[k]);

        // Keep border handling out of the interior loop.
        const auto slide = [&](int x, int left, int next) {
            for (int k = 0; k < C; ++k) {
                sum[k] = sum[k] - columns[left * C + k] + columns[next * C + k];
                dst[x * C + k] = normalize(sum[k]);
            }
        };
        int x = 1;
        for (; x <= right; ++x)
            slide(x, 0, x >= w - r ? w - 1 : x + r);
        for (; x < w - r; ++x)
            slide(x, x - r - 1, x + r);
        for (; x < w; ++x)
            slide(x, x - r - 1, w - 1);
        dst += stride;
    }
}
} // namespace

int BoxfilterFilter(Byte *src, Byte *dst, int w, int h, int c, int r) {
    if (!src || !dst || w <= 0 || h <= 0 || (c != 1 && c != 3) ||
        w > INT_MAX / h / c || r < 1)
        return 1;
    const uint64_t side = 2 * uint64_t(r) + 1;
    const uint64_t area = side * side;
    if (area > std::numeric_limits<uint64_t>::max() / 256)
        return 1;

    try {
        std::vector<Byte> copy;
        if (src == dst) {
            copy.assign(src, src + w * h * c);
            src = copy.data();
        }
        if (area < (uint64_t(1) << 24)) {
            if (c == 1) blur<1, SmallWindow>(src, dst, w, h, r, area);
            else blur<3, SmallWindow>(src, dst, w, h, r, area);
        } else {
            if (c == 1) blur<1, LargeWindow>(src, dst, w, h, r, area);
            else blur<3, LargeWindow>(src, dst, w, h, r, area);
        }
        return 0;
    } catch (const std::bad_alloc &) {
        return 1;
    } catch (const std::length_error &) {
        return 1;
    }
}
