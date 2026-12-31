// permutohedral_bilateral_filter.cpp | permutohedral bilateral filter/permutohedral_bilateral_filter.cpp | rev 1.0.0
#include "permutohedral_bilateral_filter.h"
#include "permutohedral.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <exception>

namespace {
template<int Channels>
void filter(const unsigned char *src, const unsigned char *guidance, unsigned char *dst,
            int width, int height, float spatial, float range) {
    permutohedral_detail::Lattice<Channels + 2, Channels + 1> lattice(
        Channels + 2, Channels + 1, width * height);

    // Compute positions while splatting. No frame-sized float images are needed.
    float position[Channels + 2];
    float pixel[Channels + 1];
    pixel[Channels] = 1.0f;
    for (int y = 0; y < height; ++y) {
        position[1] = spatial * y;
        for (int x = 0; x < width; ++x) {
            position[0] = spatial * x;
            for (int c = 0; c < Channels; ++c) {
                position[c + 2] = range * *guidance++;
                pixel[c] = *src++;
            }
            lattice.splat(position, pixel);
        }
    }

    lattice.blur();
    lattice.beginSlice();
    for (int i = 0; i < width * height; ++i) {
        lattice.slice(pixel);
        const float scale = 1.0f / pixel[Channels];
        for (int c = 0; c < Channels; ++c) {
            const float rounded = pixel[c] * scale + 0.5f;
            *dst++ = static_cast<unsigned char>(std::min(255.0f, std::max(0.0f, rounded)));
        }
    }
}
}

int permutohedral_bilateral_filter(unsigned char *src, unsigned char *guidance, unsigned char *dst,
                                  int w, int h, int c, float sigma_s, float sigma_r) {
    if (!src || !guidance || !dst || w < 1 || h < 1 || (c != 1 && c != 3) ||
        w > INT_MAX / h / c || !(sigma_s > 0) || !std::isfinite(sigma_s) ||
        !(sigma_r > 0) || !std::isfinite(sigma_r))
        return 1;

    const float spatial = 1.0f / sigma_s;
    const float range = 1.0f / (sigma_r * 65025.0f);
    // Reject impossible spatial extents before allocating the replay table.
    // The rotated coordinates are checked individually during splatting.
    if (!std::isfinite(spatial) || !std::isfinite(range) ||
        spatial * (std::max(w, h) - 1) > SHRT_MAX) return 1;

    try {
        if (c == 1) filter<1>(src, guidance, dst, w, h, spatial, range);
        else filter<3>(src, guidance, dst, w, h, spatial, range);
        return 0;
    } catch (const std::exception &) {
        return 1;
    }
}
