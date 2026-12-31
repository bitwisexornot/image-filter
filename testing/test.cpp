// test.cpp | testing/test.cpp | rev 1.0.0
#include "../boxfilter/boxfilter.h"
#include "../fast bilateral filter/fast_bilateral_filter.h"
#include "../fast guided filter/fast_guided_filter.h"
#include "../permutohedral bilateral filter/permutohedral_bilateral_filter.h"
#include "../propagated filter/propagated filter.h"

#include "../fast bilateral filter/fast_color_bf.h"
#include "../fast bilateral filter/fast_lbf.h"
#include "../permutohedral bilateral filter/permutohedral.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>

namespace {
using Byte = unsigned char;
using Image = std::vector<Byte>;

// Keep checks active in optimized builds, including -DNDEBUG.
#define CHECK(expr) do { if (!(expr)) { \
    std::cerr << "FAIL at " << __FILE__ << ':' << __LINE__ << "  " #expr "\n"; \
    std::exit(EXIT_FAILURE); \
} } while (false)

Image pattern(int w, int h, int c) {
    Image src(w * h * c);
    for (int i = 0; i < w * h * c; ++i)
        src[i] = static_cast<Byte>((i * 47 + i / 5 * 23 + i * i) % 256);
    return src;
}

// Independent two-dimensional reference with explicit border replication.
void checkBox(int w, int h, int c, int r) {
    Image src = pattern(w, h, c), out(src.size());
    CHECK(BoxfilterFilter(src.data(), out.data(), w, h, c, r) == 0);
    const int area = (2 * r + 1) * (2 * r + 1);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int k = 0; k < c; ++k) {
                int sum = 0;
                for (int j = y - r; j <= y + r; ++j)
                    for (int i = x - r; i <= x + r; ++i) {
                        const int row = std::max(0, std::min(h - 1, j));
                        const int col = std::max(0, std::min(w - 1, i));
                        sum += src[(row * w + col) * c + k];
                    }
                CHECK(out[(y * w + x) * c + k] == (sum + area / 2) / area);
            }
    CHECK(BoxfilterFilter(src.data(), src.data(), w, h, c, r) == 0);
    CHECK(src == out);
}

// Exercise either a separate guide or the documented self-guided behavior.
// The odd width crosses the propagation strip boundary and leaves a short tail.
template<class Filter, class... Params>
void checkFilter(const char *name, Filter run, int c, bool usesGuide, Params... args) {
    const int w = 35, h = 15;
    std::cout << "Checking " << name << " (" << c << " channel)\n";
    Image src = pattern(w, h, c), guide(src.size(), 42), out(src.size()), self(src.size());
    CHECK(run(nullptr, guide.data(), out.data(), w, h, c, args...) == 1);
    CHECK(run(src.data(), guide.data(), nullptr, w, h, c, args...) == 1);
    CHECK(run(src.data(), guide.data(), out.data(), w, h, 2, args...) == 1);
    CHECK(run(src.data(), guide.data(), out.data(), 0, h, c, args...) == 1);
    CHECK(run(src.data(), guide.data(), out.data(), INT_MAX, h, c, args...) == 1);
    const bool requiresGuide = usesGuide || c == 1;
    CHECK(run(src.data(), nullptr, out.data(), w, h, c, args...) == (requiresGuide ? 1 : 0));
    CHECK(run(src.data(), guide.data(), out.data(), w, h, c, args...) == 0);
    CHECK(run(src.data(), src.data(), self.data(), w, h, c, args...) == 0);
    CHECK((self != out) == usesGuide);
    Image copy = src;
    CHECK(run(copy.data(), guide.data(), copy.data(), w, h, c, args...) == 0);
    CHECK(copy == out);
    copy = guide;
    CHECK(run(src.data(), copy.data(), copy.data(), w, h, c, args...) == 0);
    CHECK(copy == out);

    Image flat(src.size(), 97);
    if (c == 3)
        for (int i = 0; i < w * h; ++i) {
            flat[i * 3] = 0;
            flat[i * 3 + 2] = 255;
        }
    CHECK(run(flat.data(), src.data(), out.data(), w, h, c, args...) == 0);
    CHECK(out == flat);
}

// Helper headers are usable independently of the five byte-buffer APIs.
void checkHelpers() {
    Array_2D<double> gray(4, 3, 12.0), filtered;
    Image_filter::fast_LBF(gray, 2.0, 16.0, &filtered);
    CHECK(filtered(0, 0) == 12.0 && filtered(3, 2) == 12.0);
    Array_2D<Geometry::Vec3d> color(4, 3, Geometry::Vec3d(12., 20., 77.)), result;
    Image_filter::fast_color_BF(color, 2.0, 16.0, &result);
    CHECK(result(1, 2)[2] == 77.0);
    bool threw = false;
    try { gray.resize(std::size_t(-1), 2); }
    catch (const std::length_error &) { threw = true; }
    CHECK(threw && gray.x_size() == 4);

    PBFimage image(1, 4, 3, 1);
    image(1, 2)[0] = 42;
    PBFimage shared = image;
    CHECK(shared.data == image.data);
    PBFimage crop(PBFwindow(image, 0, 1, 1, 1, 2, 2));
    CHECK(crop(0, 1)[0] == 42 && crop.data != image.data);
    const auto smoothed = PermutohedralLattice::filter(image, image);
    CHECK(smoothed.width == 4 && smoothed.height == 3);
}

void checkEdges() {
    Byte src[] = {0, 90, 180, 255}, out[4] = {};
    CHECK(BoxfilterFilter(nullptr, out, 2, 2, 1, 1) == 1);
    CHECK(BoxfilterFilter(src, out, 2, 2, 1, 0) == 1);
    CHECK(BoxfilterFilter(src, out, 2, 2, 1, INT_MAX) == 1);

    // A two-pixel step straddles the rounding boundary for either accumulator.
    Byte step[] = {0, 255};
    for (int r : {2047, 2048, 1000000}) {
        CHECK(BoxfilterFilter(step, out, 2, 1, 1, r) == 0);
        CHECK(out[0] == 127 && out[1] == 128);
    }

    // Unit weights at these sigmas. Only the two axial neighbors contribute.
    CHECK(PropagatedFilter(src, src, out, 2, 2, 1, 1, 10.f, 10.f) == 0);
    CHECK(out[0] == 90 && out[1] == 115 && out[2] == 145 && out[3] == 175);
    CHECK(PropagatedFilter(src, src, out, 2, 2, 1, -1, 1.f, 1.f) == 1);
    CHECK(fast_guided_filter(src, src, out, 2, 2, 1, 1, .01f, 1.f) == 1);

    // With a zero guide and sr = 1 the guided filter is two clipped means.
    // A corner impulse exercises different sample counts at edges and center.
    Byte impulse[9] = {144}, guide[9] = {};
    Image result(9);
    const Image expected{25, 17, 10, 17, 11, 7, 10, 7, 4};
    CHECK(fast_guided_filter(impulse, guide, result.data(), 3, 3, 1, 1, .01f, 1.f) == 0);
    CHECK(result == expected);

    // Exact 2x and 4x interpolation must cover the first and last groups,
    // even when the guide aliases the destination.
    for (float divisor : {2.f, 4.f}) {
        Image input = pattern(64, 32, 1), alias = input, reference(input.size());
        CHECK(fast_guided_filter(input.data(), input.data(), reference.data(),
                                 64, 32, 1, 8, .01f, divisor) == 0);
        CHECK(fast_guided_filter(input.data(), alias.data(), alias.data(),
                                 64, 32, 1, 8, .01f, divisor) == 0);
        CHECK(alias == reference && reference != input);
    }

    // Every color component must influence the five-coordinate lattice.
    Byte colors[6] = {0, 0, 0, 255, 255, 255}, g[6] = {}, filtered[6] = {};
    for (int k = 0; k < 3; ++k) {
        g[3 + k] = 255;
        CHECK(permutohedral_bilateral_filter(colors, g, filtered, 2, 1, 3,
                                             8.f, 16.f / 65025) == 0);
        CHECK(filtered[0] == 0 && filtered[3] == 255);
        g[3 + k] = 0;
    }

    // Reject nonfinite or nonpositive scale parameters.
    Byte image[25] = {};
    for (float bad : {0.f, -1.f, std::numeric_limits<float>::infinity(),
                      std::numeric_limits<float>::quiet_NaN()}) {
        for (auto filter : {FastBilateralFilter, permutohedral_bilateral_filter}) {
            CHECK(filter(image, image, image, 5, 5, 1, bad, 1.f) == 1);
            CHECK(filter(image, image, image, 5, 5, 1, 1.f, bad) == 1);
        }
        for (auto filter : {fast_guided_filter, PropagatedFilter}) {
            CHECK(filter(image, image, image, 5, 5, 1, 1, bad, 1.f) == 1);
            CHECK(filter(image, image, image, 5, 5, 1, 1, 1.f, bad) == 1);
        }
    }
}
} // namespace

void testSharpen();

int main() {
    testSharpen();
    checkEdges();
    checkHelpers();
    for (int c : {1, 3}) {
        for (int w : {1, 13})
            for (int h : {1, 9})
                for (int r : {1, 2, 7, 16})
                    checkBox(w, h, c, r);
        checkFilter("bilateral grid", FastBilateralFilter, c, c == 1, 5.f, .001f);
        checkFilter("permutohedral", permutohedral_bilateral_filter, c, true, 5.f, .001f);
        checkFilter("propagated", PropagatedFilter, c, false, 4, .01f, .005f);
    }
    for (float sr : {.2f, .5f, .7f, 1.f, 1.5f, 2.f}) {
        std::cout << "Sampling divisor " << sr << '\n';
        checkFilter("guided", fast_guided_filter, 1, true, 3, .01f, sr);
    }
    std::cout << "All filter checks passed.\n";
}
