// benchmark.cpp | testing/benchmark.cpp | rev 1.0.0
#include "../boxfilter/boxfilter.h"
#include "../fast guided filter/fast_guided_filter.h"
#include "../fast bilateral filter/fast_bilateral_filter.h"
#include "../permutohedral bilateral filter/permutohedral_bilateral_filter.h"
#include "../propagated filter/propagated filter.h"

#ifdef IMAGE_FILTER_REFERENCE
#include "sharpen_reference.h"
#else
#include "../sharpen/contrast_adaptive.h"
#include "../sharpen/domain_transform.h"
#endif

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <limits>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Byte = unsigned char;
using Clock = std::chrono::steady_clock;

#ifdef IMAGE_FILTER_REFERENCE
constexpr auto cas = ReferenceCAS;
constexpr auto domain = ReferenceDomain;
#else
constexpr auto cas = ContrastAdaptiveSharpen;
constexpr auto domain = DomainTransformSharpen;
#endif

// Measure recovery after one known blur, independently of timing. This
// controlled comparison is not a general perceptual image-quality score.
void quality(const Byte *original, int w, int h, int c) {
    const int bytes = w * h * c;
    std::vector<Byte> soft(bytes), output(bytes);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int k = 0; k < c; ++k) {
                int sum = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int row = std::max(0, std::min(h - 1, y + dy));
                        const int col = std::max(0, std::min(w - 1, x + dx));
                        sum += original[(row * w + col) * c + k] * (dx ? 1 : 2) * (dy ? 1 : 2);
                    }
                soft[(y * w + x) * c + k] = static_cast<Byte>((sum + 8) / 16);
            }

    const auto psnr = [&](const std::vector<Byte> &pixels) {
        double error = 0;
        for (int i = 0; i < bytes; ++i) {
            const int d = original[i] - pixels[i];
            error += d * d;
        }
        return error > 0 ? 10 * std::log10(65025.0 * bytes / error)
                         : std::numeric_limits<double>::infinity();
    };
    std::cout << std::fixed << std::setprecision(3) << c << ',' << psnr(soft);
    for (float sharpness : {.5f, 1.f}) {
        if (cas(soft.data(), output.data(), w, h, c, sharpness))
            throw std::runtime_error("CAS quality test failed");
        std::cout << ',' << psnr(output);
    }
    for (float spatial : {2.f, 5.f}) {
        if (domain(soft.data(), output.data(), w, h, c, spatial, .12f, 1.f))
            throw std::runtime_error("Domain transform quality test failed");
        std::cout << ',' << psnr(output);
    }
    std::cout << '\n';
}

void run(const char *path, std::ofstream *dump, bool checkQuality = false) {
    // Simple P6 input produced by images.sh. Keep decoding and packing untimed.
    std::ifstream in(path, std::ios::binary);
    std::string magic;
    int w, h, maxValue;
    if (!(in >> magic >> w >> h >> maxValue) || magic != "P6" || maxValue != 255 ||
        w < 32 || h < 32 || w > INT_MAX / h / 3 || in.get() != '\n')
        throw std::runtime_error(std::string("Expected an 8-bit P6 image >= 32x32: ") + path);
    const int n = w * h;
    std::vector<Byte> color(3 * n), gray(n);
    if (!in.read(reinterpret_cast<char *>(color.data()), color.size()))
        throw std::runtime_error("Truncated PPM");
    for (int i = 0; i < n; ++i) {
        Byte *p = &color[3 * i];
        gray[i] = static_cast<Byte>((77 * p[0] + 150 * p[1] + 29 * p[2] + 128) >> 8);
        std::swap(p[0], p[2]); // packed BGR
    }

    for (int c : {1, 3}) {
        Byte *p = c == 1 ? gray.data() : color.data();
        if (checkQuality) {
            quality(p, w, h, c);
            continue;
        }
        std::vector<Byte> result(c * n);
        Byte *q = result.data();
        const auto measure = [&](const char *name, int calls, const std::function<int()> &filter) {
            if (filter()) throw std::runtime_error(std::string(name) + " warm-up failed");
            std::vector<double> times;
            for (int i = 0; i < (dump ? 1 : 9); ++i) {
                // Batch short calls equally in both executables to reduce clock noise.
                int status = 0;
                const auto start = Clock::now();
                for (int j = 0; j < calls; ++j) status |= filter();
                const auto end = Clock::now();
                if (status) throw std::runtime_error(std::string(name) + " failed");
                times.push_back(std::chrono::duration<double, std::milli>(end - start).count() / calls);
            }
            std::sort(times.begin(), times.end());
            std::cout << name << ',' << c << ',' << result.size() << ','
                      << std::fixed << std::setprecision(6) << times[times.size() / 2] << '\n';
            if (dump) dump->write(reinterpret_cast<const char *>(q), result.size());
        };
        measure("box", 32, [&] { return BoxfilterFilter(p, q, w, h, c, 8); });
        if (c == 1)
            measure("guided", 16, [&] { return fast_guided_filter(p, p, q, w, h, c, 8, .01f, 4.f); });
        measure("grid", c == 1 ? 4 : 1, [&] { return FastBilateralFilter(p, p, q, w, h, c, 12.f, 64.f / 65025); });
        measure("lattice", 1, [&] {
            return permutohedral_bilateral_filter(p, p, q, w, h, c, 8.f, 48.f / 65025);
        });
        measure("propagated", 1, [&] { return PropagatedFilter(p, p, q, w, h, c, 4, .01f, .005f); });
        measure("cas", 8, [&] { return cas(p, q, w, h, c, .5f); });
        measure("domain", 1, [&] { return domain(p, q, w, h, c, 2.f, .12f, 1.f); });
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc == 4 && std::string(argv[1]) == "--dump") {
        std::ofstream out;
        out.exceptions(std::ios::failbit | std::ios::badbit);
        out.open(argv[2], std::ios::binary);
        run(argv[3], &out);
        out.close();
    } else {
        const bool check = argc > 1 && std::string(argv[1]) == "--quality";
        const int first = check ? 2 : 1;
        if (argc <= first) throw std::runtime_error("Usage: benchmark [--quality] input.ppm [...]");
        for (int i = first; i < argc; ++i) {
            std::cout << argv[i] << (check ? "\nchannels,blur_dB,cas_0.5_dB,cas_1_dB,domain_2_dB,domain_5_dB\n"
                                           : "\nfilter,channels,bytes,median_ms\n");
            run(argv[i], nullptr, check);
        }
    }
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
