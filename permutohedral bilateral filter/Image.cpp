// Image.cpp | permutohedral bilateral filter/Image.cpp | rev 1.0.0
#include "Image.h"

#include <algorithm>
#include <climits>
#include <stdexcept>

namespace {
int clipped(long long value, int limit) {
    return static_cast<int>(std::max(0LL, std::min<long long>(value, limit)));
}

int product(int a, int b) {
    if (a < 0 || b < 0 || (b && a > INT_MAX / b))
        throw std::length_error("Invalid image size");
    return a * b;
}
}

PBFwindow::PBFwindow(PBFwindow image, int t, int x, int y, int nf, int w, int h)
    : PBFwindow(image) {
    const int left = clipped(x, width);
    const int top = clipped(y, height);
    const int first = clipped(t, frames);
    width = std::max(0, clipped(static_cast<long long>(x) + w, width) - left);
    height = std::max(0, clipped(static_cast<long long>(y) + h, height) - top);
    frames = std::max(0, clipped(static_cast<long long>(t) + nf, frames) - first);
    data = width && height && frames && image.data ? image(first, left, top) : nullptr;
}

PBFimage::PBFimage(int nf, int w, int h, int nc, const float *pixels) {
    frames = nf;
    width = w;
    height = h;
    channels = xstride = nc;
    ystride = product(width, channels);
    tstride = product(height, ystride);
    const int count = product(frames, tstride);
    if (!count) return;
    storage.reset(new float[count], std::default_delete<float[]>());
    data = storage.get();
    if (pixels) std::copy_n(pixels, count, data);
    else std::fill_n(data, count, 0.0f);
}

PBFimage::PBFimage(PBFwindow window)
    : PBFimage(window.frames, window.width, window.height, window.channels) {
    if (!data) return;
    if (!window.data) throw std::invalid_argument("Missing image data");
    for (int t = 0; t < frames; ++t)
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                std::copy_n(window(t, x, y), channels, (*this)(t, x, y));
}
