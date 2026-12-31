// permutohedral.h | permutohedral bilateral filter/permutohedral.h | rev 1.0.0
#ifndef IMAGE_FILTER_PERMUTOHEDRAL_H
#define IMAGE_FILTER_PERMUTOHEDRAL_H

#include "Image.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>

// Adams, Baek and Davis, Fast High-Dimensional Filtering Using the
// Permutohedral Lattice (2010). https://graphics.stanford.edu/papers/permutohedral/

namespace permutohedral_detail {
template<int D, int V> class Lattice;
}

// Open addressing with dense key/value arrays. Only the vertex index needs to
// live in each slot. Offsets held by the slicing table survive a resize.
class HashTablePermutohedral {
public:
    HashTablePermutohedral(int dimensions, int valuesPerVertex)
        : kd(dimensions), vd(valuesPerVertex) {
        if (kd <= 0 || vd <= 0) throw std::invalid_argument("Invalid lattice dimensions");
        grow();
    }

    int size() const { return filled; }
    short *getKeys() { return keys.data(); }
    float *getValues() { return values.data(); }

    std::size_t hash(const short *key) const { return hashKey(key, kd); }

    int lookupOffset(short *key, std::size_t h, bool create = true) {
        return locate(key, h, create, kd, vd);
    }

    float *lookup(short *key, bool create = true) {
        const int offset = lookupOffset(key, hash(key), create);
        return offset < 0 ? nullptr : values.data() + offset;
    }

private:
    template<int D, int V> friend class permutohedral_detail::Lattice;

    static std::size_t hashKey(const short *key, int d) {
        std::size_t h = 0;
        for (int i = 0; i < d; ++i)
            h = (h + static_cast<std::size_t>(key[i])) * 2531011u;
        return h ^ (h >> 16);
    }

    int locate(const short *key, std::size_t h, bool create, int d, int v) {
        const std::size_t mask = slots.size() - 1;
        h &= mask;
        while (slots[h] != -1) {
            const int i = slots[h];
            if (std::memcmp(keys.data() + std::size_t(i) * d, key, d * sizeof(short)) == 0)
                return i * v;
            h = (h + 1) & mask;
        }
        if (!create) return -1;
        if (filled >= INT_MAX / v) throw std::length_error("Too many lattice values");
        if (std::size_t(filled) == slots.size() / 2) {
            grow();
            h = hashKey(key, d) & (slots.size() - 1);
            while (slots[h] != -1) h = (h + 1) & (slots.size() - 1);
        }
        std::copy_n(key, d, keys.data() + std::size_t(filled) * d);
        slots[h] = filled;
        return filled++ * v;
    }

    void grow() {
        const std::size_t count = slots.empty() ? 1024 : slots.size();
        if (count > keys.max_size() / kd || count > values.max_size() / vd ||
            count > slots.max_size() / 2)
            throw std::length_error("Lattice capacity exceeded");
        keys.resize(count * kd);
        values.resize(count * vd);
        slots.assign(count * 2, -1);
        const std::size_t mask = slots.size() - 1;
        for (int i = 0; i < filled; ++i) {
            std::size_t h = hash(keys.data() + std::size_t(i) * kd) & mask;
            while (slots[h] != -1) h = (h + 1) & mask;
            slots[h] = i;
        }
    }

    int kd, vd, filled = 0;
    std::vector<int> slots;
    std::vector<short> keys;
    std::vector<float> values;
};

namespace permutohedral_detail {
// Fixed loop bounds for grayscale (3,2) and RGB (5,4). The generic public
// lattice keeps runtime dimensions for callers supplying other feature vectors.
template<int D, int V>
class Lattice {
public:
    static PBFimage filter(PBFimage im, PBFimage ref) {
        if (!im.data || !ref.data || im.width != ref.width || im.height != ref.height ||
            im.frames != ref.frames || im.channels <= 0 || im.channels == INT_MAX)
            throw std::invalid_argument("Invalid lattice images");

        const int count = im.width * im.height * im.frames;
        Lattice lattice(ref.channels, im.channels + 1, count);
        std::vector<float> pixel(im.channels + 1, 1.0f);
        for (int i = 0; i < count; ++i) {
            std::copy_n(im.data + i * im.channels, im.channels, pixel.data());
            lattice.splat(ref.data + i * ref.channels, pixel.data());
        }
        lattice.blur();
        lattice.beginSlice();
        PBFimage out(im.frames, im.width, im.height, im.channels);
        for (int i = 0; i < count; ++i) {
            lattice.slice(pixel.data());
            // At high feature counts a valid weight can be subnormal, so
            // forming its reciprocal in float would overflow.
            const float weight = pixel[im.channels];
            if (!(weight > 0)) throw std::range_error("Invalid lattice weight");
            const bool tiny = weight < std::numeric_limits<float>::min();
            const float scale = tiny ? 0.0f : 1.0f / weight;
            for (int c = 0; c < im.channels; ++c)
                out.data[i * im.channels + c] = tiny ? pixel[c] / weight : pixel[c] * scale;
        }
        return out;
    }

    Lattice(int dimensions, int values, int samples)
        : hashTable(checkedDimensions(dimensions), values), d(dimensions), vd(values),
          scaleFactor(d) {
        if ((D && d != D) || (V && vd != V))
            throw std::invalid_argument("Lattice dimension mismatch");
        if (samples <= 0 || std::size_t(samples) > std::numeric_limits<std::size_t>::max() / (d + 1))
            throw std::length_error("Invalid lattice sample count");
        capacity = std::size_t(samples) * (d + 1);
        replay.reset(new ReplayEntry[capacity]);

        // Rescale the rotation to include the variance of splat, blur and slice.
        for (int i = 0; i < d; ++i) {
            scaleFactor[i] = 1.0f / std::sqrt(float(i + 1) * (i + 2));
            scaleFactor[i] *= (d + 1) * std::sqrt(2.0f / 3.0f);
        }
    }

    HashTablePermutohedral hashTable;

private:
    // Rank in the original lattice is a signed byte.
    static constexpr int maxDimensions = 127;
    static constexpr int Limit = D ? D : maxDimensions;
    static int checkedDimensions(int dimensions) {
        if (dimensions < 1 || dimensions > maxDimensions)
            throw std::invalid_argument("Unsupported lattice dimension");
        return dimensions;
    }

public:
    void splat(float *position, float *value) {
        if (written == capacity) throw std::out_of_range("Too many lattice samples");
        const int dim = D ? D : d;
        const int v = V ? V : vd;
        const int n = dim + 1;
        std::array<float, Limit + 1> elevated;
        elevated[dim] = -dim * position[dim - 1] * scaleFactor[dim - 1];
        for (int i = dim - 1; i > 0; --i)
            elevated[i] = elevated[i + 1] - i * position[i - 1] * scaleFactor[i - 1]
                          + (i + 2) * position[i] * scaleFactor[i];
        elevated[0] = elevated[1] + 2 * position[0] * scaleFactor[0];

        // Find the nearest multiple of n (ties go down). Reserve room in the
        // short key for projecting to the hyperplane, the simplex and a neighbor.
        const float scale = 1.0f / n;
        std::array<int, Limit + 1> greedy;
        std::array<float, Limit + 1> delta;
        int sum = 0;
        for (int i = 0; i < n; ++i) {
            if (!(std::abs(elevated[i]) <= SHRT_MAX - 4 * n))
                throw std::out_of_range("Lattice coordinate outside key range");
            const int base = static_cast<int>(elevated[i] * scale) * n;
            const float remainder = elevated[i] - base;
            greedy[i] = base + n * ((remainder > 0.5f * n) - (remainder <= -0.5f * n));
            sum += greedy[i];
            delta[i] = elevated[i] - greedy[i];
        }
        sum /= n;
        if (sum < -dim || sum > dim)
            throw std::range_error("Invalid lattice projection");

        // Rank deviations, then adjust the nearest point to have zero sum.
        std::array<int, Limit + 1> rank = {};
        for (int i = 0; i < dim; ++i)
            for (int j = i + 1; j < n; ++j) {
                const bool less = delta[i] < delta[j];
                rank[i] += less;
                rank[j] += !less;
            }
        std::array<float, Limit + 2> barycentric = {};
        for (int i = 0; i < n; ++i) {
            rank[i] += sum;
            if (rank[i] < 0) {
                rank[i] += n;
                greedy[i] += n;
            } else if (rank[i] >= n) {
                rank[i] -= n;
                greedy[i] -= n;
            }
            const float weight = (elevated[i] - greedy[i]) * scale;
            barycentric[dim - rank[i]] += weight;
            barycentric[n - rank[i]] -= weight;
        }
        barycentric[0] += 1.0f + barycentric[n];

        // The final coordinate is redundant. The canonical simplex contributes
        // either r or r - n at each of the remaining dimensions.
        std::array<short, Limit> key;
        for (int r = 0; r < n; ++r) {
            for (int i = 0; i < dim; ++i)
                key[i] = static_cast<short>(greedy[i] + r - n * (rank[i] > dim - r));
            const auto hash = hashTable.hashKey(key.data(), dim);
            const int offset = hashTable.locate(key.data(), hash, true, dim, v);
            float *vertex = hashTable.getValues() + offset;
            for (int k = 0; k < v; ++k)
                vertex[k] += barycentric[r] * value[k];
            replay[written + r] = {offset, barycentric[r]};
        }
        written += n;
    }

    void blur() {
        const int dim = D ? D : d;
        const int v = V ? V : vd;
        const int count = hashTable.size();
        std::vector<float> scratch(std::size_t(count) * v);
        float *src = hashTable.getValues();
        float *dst = scratch.data();
        std::array<short, Limit> neighbor;
        for (int axis = 0; axis <= dim; ++axis) {
            if (axis) std::fill_n(dst, scratch.size(), 0.0f);
            for (int i = 0; i < count; ++i) {
                const short *key = hashTable.getKeys() + std::size_t(i) * dim;
                for (int j = 0; j < dim; ++j)
                    neighbor[j] = static_cast<short>(key[j] + (j == axis ? -dim : 1));

                // Visit each edge once. Scatter the reverse term to the other
                // endpoint and add it last here to retain the original FP order.
                const auto hash = hashTable.hashKey(neighbor.data(), dim);
                const int other = hashTable.locate(neighbor.data(), hash, false, dim, v);
                const int here = i * v;
                if (other >= 0) {
                    for (int k = 0; k < v; ++k) {
                        dst[here + k] += 0.25f * src[other + k] + 0.5f * src[here + k];
                        dst[other + k] += 0.25f * src[here + k];
                    }
                } else {
                    for (int k = 0; k < v; ++k)
                        dst[here + k] += 0.5f * src[here + k];
                }
            }
            std::swap(src, dst);
        }
        if (src != hashTable.getValues())
            std::copy_n(src, scratch.size(), hashTable.getValues());
    }

    void beginSlice() { cursor = 0; }

    void slice(float *pixel) {
        if (cursor >= written) throw std::out_of_range("No lattice sample to slice");
        const int dim = D ? D : d;
        const int v = V ? V : vd;
        std::fill_n(pixel, v, 0.0f);
        for (int i = 0; i <= dim; ++i) {
            const ReplayEntry entry = replay[cursor++];
            const float *vertex = hashTable.getValues() + entry.offset;
            for (int k = 0; k < v; ++k)
                pixel[k] += entry.weight * vertex[k];
        }
    }

private:
    struct ReplayEntry {
        int offset;
        float weight;
    };
    int d, vd;
    std::vector<float> scaleFactor;
    std::unique_ptr<ReplayEntry[]> replay;
    std::size_t capacity, written = 0, cursor = 0;
};
} // namespace permutohedral_detail

using PermutohedralLattice = permutohedral_detail::Lattice<0, 0>;

#endif
