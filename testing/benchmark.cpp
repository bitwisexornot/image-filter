// benchmark.cpp | testing/benchmark.cpp | rev 1.0.0
#include "../boxfilter/boxfilter.h"
#include "../fast guided filter/fast_guided_filter.h"
#include "../fast bilateral filter/fast_bilateral_filter.h"
#include "../permutohedral bilateral filter/permutohedral_bilateral_filter.h"
#include "../propagated filter/propagated filter.h"

#include <algorithm>
#include <chrono>
#include <climits>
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

void run(const char *path, std::ofstream *dump) {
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
        if (argc < 2) throw std::runtime_error("Usage: benchmark input.ppm [...]");
        for (int i = 1; i < argc; ++i) {
            std::cout << argv[i] << "\nfilter,channels,bytes,median_ms\n";
            run(argv[i], nullptr);
        }
    }
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
