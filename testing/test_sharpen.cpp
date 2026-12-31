// test_sharpen.cpp | testing/test_sharpen.cpp | rev 1.0.0
#include "../sharpen/contrast_adaptive.h"
#include "../sharpen/domain_transform.h"
#include "sharpen_reference.h"

#include <climits>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <vector>

namespace {
using Byte = unsigned char;
using Image = std::vector<Byte>;

#define CHECK(expr) do { if (!(expr)) { \
    std::cerr << "FAIL at " << __FILE__ << ':' << __LINE__ << "  " #expr "\n"; \
    std::exit(EXIT_FAILURE); \
} } while (false)

template<class Filter, class... Params>
Image compare(Filter run, Filter reference, const Image &src, int w, int h, int c, Params... args) {
    Image input = src, actual(src.size(), 42), expected(src.size(), 99);
    CHECK(reference(input.data(), expected.data(), w, h, c, args...) == 0);
    CHECK(run(input.data(), actual.data(), w, h, c, args...) == 0);
    CHECK(input == src);
    CHECK(actual == expected);
    CHECK(run(input.data(), input.data(), w, h, c, args...) == 0);
    CHECK(input == expected);
    return actual;
}

template<class Filter, class... Params>
void rejectInvalid(Filter run, Params... args) {
    Byte p[3] = {};
    CHECK(run(nullptr, p, 1, 1, 1, args...) == 1);
    CHECK(run(p, nullptr, 1, 1, 1, args...) == 1);
    CHECK(run(p, p, 0, 1, 1, args...) == 1);
    CHECK(run(p, p, 1, -1, 1, args...) == 1);
    CHECK(run(p, p, INT_MAX, 2, 3, args...) == 1);
    CHECK(run(p, p, 1, 1, 2, args...) == 1);
}
} // namespace

void testSharpen() {
    std::cout << "Checking contrast-adaptive and domain-transform sharpening\n";
    rejectInvalid(ContrastAdaptiveSharpen, .5f);
    rejectInvalid(DomainTransformSharpen, 4.f, .2f, 1.f);
    Byte p = 0;
    for (float bad : {-1.f, 5.f, std::numeric_limits<float>::infinity(),
                      std::numeric_limits<float>::quiet_NaN()}) {
        CHECK(ContrastAdaptiveSharpen(&p, &p, 1, 1, 1, bad) == 1);
        CHECK(DomainTransformSharpen(&p, &p, 1, 1, 1, 4.f, bad, 1.f) == 1);
        CHECK(DomainTransformSharpen(&p, &p, 1, 1, 1, 4.f, .2f, bad) == 1);
    }
    for (float bad : {0.f, -1.f, std::numeric_limits<float>::infinity(),
                      std::numeric_limits<float>::quiet_NaN()})
        CHECK(DomainTransformSharpen(&p, &p, 1, 1, 1, bad, .2f, 1.f) == 1);
    CHECK(DomainTransformSharpen(&p, &p, 1, 1, 1, 4.f, 0.f, 1.f) == 1);

    std::mt19937 random(101);
    for (int c : {1, 3}) {
        for (int level : {0, 127, 255}) {
            const Image flat(19 * 5 * c, static_cast<Byte>(level));
            CHECK(compare(ContrastAdaptiveSharpen, ReferenceCAS, flat, 19, 5, c, 1.f) == flat);
            CHECK(compare(DomainTransformSharpen, ReferenceDomain, flat, 19, 5, c,
                          4.f, .2f, 4.f) == flat);
        }
        // Singleton axes, short rows, full vector groups and scalar tails.
        for (int w : {1, 2, 7, 17, 18, 33, 65})
            for (int h : {1, 2, 3, 11}) {
                Image src(w * h * c);
                for (Byte &v : src) v = static_cast<Byte>(random());
                for (float strength : {0.f, .5f, 1.f})
                    compare(ContrastAdaptiveSharpen, ReferenceCAS, src, w, h, c, strength);
                compare(DomainTransformSharpen, ReferenceDomain, src, w, h, c, 5.f, .13f, 1.5f);
                compare(DomainTransformSharpen, ReferenceDomain, src, w, h, c, 2.f, 1.f, 4.f);
                CHECK(compare(DomainTransformSharpen, ReferenceDomain, src, w, h, c,
                              3.f, .3f, 0.f) == src);
            }
    }

    // A small midtone impulse sharpens without clipping any BGR channel.
    Image src(27);
    for (int i = 0; i < 27; ++i)
        src[i] = static_cast<Byte>(64 + 32 * (i % 3) + (i / 3 == 4 ? 20 : 0));
    const Image mild = compare(ContrastAdaptiveSharpen, ReferenceCAS, src, 3, 3, 3, 0.f);
    const Image detail = compare(DomainTransformSharpen, ReferenceDomain, src, 3, 3, 3,
                                 3.f, .25f, 1.f);
    CHECK(mild[12] > src[12] && detail[12] > src[12]);
    for (int i = 0; i < 27; i += 3) {
        const int delta = detail[i] - src[i];
        CHECK(detail[i + 1] - src[i + 1] == delta);
        CHECK(detail[i + 2] - src[i + 2] == delta);
    }
}
