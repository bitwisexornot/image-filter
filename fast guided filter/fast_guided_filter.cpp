// fast_guided_filter.cpp | fast guided filter/fast_guided_filter.cpp | rev 1.0.0
#include "fast_guided_filter.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <new>
#include <stdexcept>
#include <vector>

namespace {
using Byte = unsigned char;
using Model = std::array<float, 2>;   // slope and intercept
using Moments = std::array<float, 4>; // I, p, I*p and I*I

// Keep the original vertical-then-horizontal prefix order. Each clipped box
// needs only two vertical prefixes and a single row of horizontal prefixes.
// Produce all statistics together, including the clipped area analytically.
template<int N, class Sample, class Save>
void means(int w, int h, int r, Sample sample, Save save) {
    using Pixel = std::array<float, N>;
    const int rows = 2 * r + 2;
    std::vector<Pixel> ring(std::size_t(rows) * w);
    std::vector<Pixel> line(w + 1);
    int filled = 0;
    for (int y = 0; y < h; ++y) {
        const int top = std::max(0, y - r);
        const int bottom = std::min(h, y + r + 1);
        while (filled < bottom) {
            const Pixel *prev = ring.data() + std::size_t(filled % rows) * w;
            Pixel *next = ring.data() + std::size_t((filled + 1) % rows) * w;
            for (int x = 0; x < w; ++x) {
                const Pixel p = sample(x, filled);
                for (int k = 0; k < N; ++k)
                    next[x][k] = prev[x][k] + p[k];
            }
            ++filled;
        }
        const Pixel *a = ring.data() + std::size_t(top % rows) * w;
        const Pixel *b = ring.data() + std::size_t(bottom % rows) * w;
        for (int x = 0; x < w; ++x)
            for (int k = 0; k < N; ++k)
                line[x + 1][k] = line[x][k] + (b[x][k] - a[x][k]);

        for (int x = 0; x < w; ++x) {
            const int left = std::max(0, x - r);
            const int right = std::min(w, x + r + 1);
            const float inv = 1.f / ((right - left) * (bottom - top));
            Pixel p;
            for (int k = 0; k < N; ++k)
                p[k] = (line[right][k] - line[left][k]) * inv;
            save(x, y, p);
        }
    }
}

int nearest(int i, int input, int output) {
    return std::min(input - 1, int(float(i) * (input - 1) / (output - 1) + .5f));
}

Byte predict(const Model &m, Byte guide) {
    const float v = m[0] * guide + m[1] + .5f;
    return static_cast<Byte>(std::max(0.f, std::min(v, 255.f)));
}

// Match the half-pixel centers and normalization of the original SSE resampler.
constexpr float scale = 1.f / (1.f + 1.e-6f);
struct Tap { int first, second; float a, b; };

Tap tap(int i, int input, int output, float gain) {
    const float p = (i + .5f) * (1.f / (float(output) / input)) - .5f;
    if (p < 0) return {0, 0, gain, 0};
    if (p >= input - 1) return {input - 1, input - 1, gain, 0};
    const int j = int(p);
    const float a = (1.f - (p - j)) * gain;
    return {j, j + 1, a, gain - a};
}

// With an even integral enlargement, adjacent coefficient pairs always use
// the same interpolation weights. Process a group at a time so the compiler
// can vectorize the pairwise interpolation without indirect column lookups.
template<int Factor>
void expandLine(const Model *line, int width, const Byte *guide, Byte *dst) {
    const int edge = Factor / 2;
    for (int i = 0; i < edge; ++i) {
        const int last = width * Factor - 1 - i;
        dst[i] = predict({{line[0][0] * scale, line[0][1] * scale}}, guide[i]);
        dst[last] = predict({{line[width - 1][0] * scale, line[width - 1][1] * scale}}, guide[last]);
    }
    for (int x = 0; x < width - 1; ++x) {
        for (int i = 0; i < Factor; ++i) {
            const float a = (1.f - (i + .5f) / Factor) * scale;
            const float b = scale - a;
            Model m;
            for (int k = 0; k < 2; ++k)
                m[k] = line[x][k] * a + line[x + 1][k] * b;
            const int j = edge + x * Factor + i;
            dst[j] = predict(m, guide[j]);
        }
    }
}

void render(const Model *model, int sw, int sh, const Byte *guide, Byte *dst, int w, int h) {
    if (sw == w && sh == h) {
        for (int i = 0; i < w * h; ++i)
            dst[i] = predict({{model[i][0] * scale, model[i][1] * scale}}, guide[i]);
        return;
    }
    const int factor = w % sw == 0 ? w / sw : 0;
    std::vector<Tap> columns;
    if (factor != 2 && factor != 4) {
        columns.resize(w);
        for (int x = 0; x < w; ++x) columns[x] = tap(x, sw, w, scale);
    }
    std::vector<Model> line(sw);
    for (int y = 0; y < h; ++y) {
        const Tap t = tap(y, sh, h, 1.f);
        const Model *a = model + t.first * sw;
        const Model *b = model + t.second * sw;
        for (int x = 0; x < sw; ++x)
            for (int k = 0; k < 2; ++k)
                line[x][k] = a[x][k] * t.a + b[x][k] * t.b;

        // Interpolate both coefficients and evaluate at full resolution in
        // the same loop, without allocating two full-size float images.
        if (factor == 2) expandLine<2>(line.data(), sw, guide, dst);
        else if (factor == 4) expandLine<4>(line.data(), sw, guide, dst);
        else {
            for (int x = 0; x < w; ++x) {
                const Tap u = columns[x];
                Model m;
                for (int k = 0; k < 2; ++k)
                    m[k] = line[u.first][k] * u.a + line[u.second][k] * u.b;
                dst[x] = predict(m, guide[x]);
            }
        }
        dst += w;
        guide += w;
    }
}

// The sr < 1 mode enlarges the working image, then averages overlapping
// samples. Keep the original cutoff, accumulation order and 2/3/4-pixel
// group normalization. Store explicit indices so partial footprints and
// footprints wider than four samples never read past a row.
struct Coverage {
    struct Sample { int index; float weight; };
    std::vector<Sample> taps;
    std::vector<std::size_t> offsets{0};
    int group = 1;

    Coverage(int input, int output) {
        const int ratio = input / output;
        if (input % output == 0 && ratio >= 2 && ratio <= 4)
            group = ratio;

        const float fraction = float(output) / input;
        const float step = 1.f / fraction;
        for (int i = 0; i < output; ++i) {
            const float lo = i * step, hi = lo + step;
            const int begin = int(lo);
            const int end = std::min(input, int(std::ceil(hi)));
            float sum = 0;
            for (int j = begin; j < end; ++j) {
                const float overlap = std::min(hi, float(j + 1)) - std::max(lo, float(j));
                const float weight = group > 1 ? 1.f : overlap * fraction;
                if (weight > .001f * fraction) {
                    taps.push_back({j, weight});
                    sum += weight;
                }
            }
            if (group == 1 && sum > 1.f)
                for (std::size_t j = offsets.back(); j < taps.size(); ++j)
                    taps[j].weight /= sum;
            offsets.push_back(taps.size());
        }
    }
};

void reduce(const Model *model, int sw, int sh, const Byte *guide, Byte *dst, int w, int h) {
    const Coverage rows(sh, h);
    Coverage cols(sw, w);
    const float gain = (1.f / rows.group) / (1.f + 1.e-6f);
    if (cols.group == 1)
        for (auto &tap : cols.taps) tap.weight *= gain;

    std::vector<Model> line(sw);
    for (int y = 0; y < h; ++y) {
        std::fill(line.begin(), line.end(), Model{});
        for (auto j = rows.offsets[y]; j < rows.offsets[y + 1]; ++j) {
            const auto &t = rows.taps[j];
            const Model *row = model + t.index * sw;
            for (int x = 0; x < sw; ++x)
                for (int k = 0; k < 2; ++k)
                    line[x][k] += row[x][k] * t.weight;
        }
        for (int x = 0; x < w; ++x) {
            Model m{};
            for (auto i = cols.offsets[x]; i < cols.offsets[x + 1]; ++i) {
                const auto &t = cols.taps[i];
                for (int k = 0; k < 2; ++k) m[k] += line[t.index][k] * t.weight;
            }
            if (cols.group > 1)
                for (auto &v : m) v *= gain / cols.group;
            dst[x] = predict(m, guide[x]);
        }
        dst += w;
        guide += w;
    }
}
} // namespace

int fast_guided_filter(Byte *src, Byte *guidance, Byte *dst,
                       int w, int h, int c, int r, float rp, float sr) {
    const float eps = 65025.f * rp;
    if (!src || !guidance || !dst || c != 1 || w < 2 || h < 2 || w > INT_MAX / h ||
        r < 1 || !(eps > 0) || !std::isfinite(eps) || !(sr > 0) || !std::isfinite(sr))
        return 1;
    const float inv = 1.f / sr;
    const auto rounded = [inv](int n) {
        const float f = n * inv + .5f;
        return f < float(INT_MAX) ? int(f) : 0;
    };
    const int sw = rounded(w), sh = rounded(h), radius = rounded(r);
    if (radius < 1 || radius > (std::min(sw, sh) - 1) / 2 ||
        sw > INT_MAX / sh / int(sizeof(Model)))
        return 1;
    try {
        std::vector<int> xs(sw), ys(sh);
        for (int x = 0; x < sw; ++x) xs[x] = nearest(x, w, sw);
        for (int y = 0; y < sh; ++y) ys[y] = nearest(y, h, sh) * w;

        std::vector<Model> model(sw * sh);
        means<4>(sw, sh, radius, [&](int x, int y) {
            const int i = ys[y] + xs[x];
            const float g = guidance[i], p = src[i];
            return Moments{{g, p, g * p, g * g}};
        }, [&](int x, int y, const Moments &m) {
            const float cov = m[2] - m[0] * m[1];
            const float variance = m[3] - m[0] * m[0];
            const float denominator = variance + eps;
            const float a = denominator > 0 ? cov * (1.f / denominator) : 0;
            model[y * sw + x] = {{a, m[1] - a * m[0]}};
        });
        // Each input row has already entered the prefix ring before its
        // mean is written, so the model buffer can be updated in place.
        means<2>(sw, sh, radius,
                 [&](int x, int y) { return model[y * sw + x]; },
                 [&](int x, int y, const Model &m) { model[y * sw + x] = m; });
        if (sw > w || sh > h)
            reduce(model.data(), sw, sh, guidance, dst, w, h);
        else
            render(model.data(), sw, sh, guidance, dst, w, h);
        return 0;
    } catch (const std::bad_alloc &) {
        return 1;
    } catch (const std::length_error &) {
        return 1;
    }
}
