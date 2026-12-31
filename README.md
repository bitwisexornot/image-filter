<!-- README.md | /README.md | rev 1.0.0 -->
# image-filter

Seven standalone C++11 filters for packed 8-bit images. Use the box filter for a uniform blur, the guided filter for grayscale smoothing with a reference image, or a bilateral filter to preserve edges in gray or color. The propagated filter follows paths between nearby pixels. Two [adaptive sharpeners](#choosing-a-sharpener) bring out local detail.

The library uses the C++ standard library. It requires no image codecs, OpenCV or OpenMP. SIMD acceleration is optional.

## Build and test

Run GNU Make from the repository root in a POSIX shell. The default compiler flags include `-O3 -std=c++11`.

```sh
make -j
make test
```

The static library is `build/libimagefilter.a`. Include the header for the filter you use and link the archive after your objects. For example, compile the following program as `example.cpp` at the repository root with `g++ -std=c++11 -O3 example.cpp build/libimagefilter.a -o example`.

```cpp
#include "boxfilter/boxfilter.h"

int main() {
    unsigned char src[3] = {0, 0, 255};
    unsigned char dst[3] = {};
    if (BoxfilterFilter(src, dst, 3, 1, 1, 1)) return 1;
    return dst[0] == 0 && dst[1] == 85 && dst[2] == 170 ? 0 : 1;
}
```

| Command | Purpose |
| --- | --- |
| `make test` | Run offline tests for borders, rounding, aliases, distinct guides, channel handling, invalid arguments and helper classes. |
| `make sanitize` | Rebuild the tests separately with address, undefined-behavior and float-to-integer conversion checks on a supported toolchain. |
| `make quality` | Measure how closely the sharpeners recover the originals after a controlled blur. |
| `make benchmark` | Time only the current library on two photographs. |
| `make compare` | Build the historical reference, compare every output byte and write paired timings to `build/measurements.csv`. |
| `make clean` | Remove build products and cached images. Use before changing the compiler or flags. |

## Choosing a sharpener

Two adaptive filters cover different needs. Both use the same packed buffers, channel count and status codes as the other filters. Neither resizes the image or needs a separate guide. The [third-party notices](THIRD_PARTY_NOTICES.md) include the MIT and BSD terms for their C++ sources.

| Use case | Function | Suggested starting point |
| --- | --- | --- |
| Fast recovery of fine, soft detail | [ContrastAdaptiveSharpen](sharpen/contrast_adaptive.h) | `ContrastAdaptiveSharpen(src, dst, w, h, c, 0.5f)` |
| Preserve color differences while controlling the size of detail | [DomainTransformSharpen](sharpen/domain_transform.h) | `DomainTransformSharpen(src, dst, w, h, c, 2.f, 0.12f, 1.f)` |

**Contrast Adaptive Sharpening (CAS)** uses the neighborhood's distance from black and white to adjust a five-sample sharpening kernel. This is the [Holy Wu CPU variant](https://github.com/HolyWu/VapourSynth-CAS/blob/130108b30dd7ae1dfeebe9bb49c4683c639ef91d/src/cas.cpp) of [FidelityFX CAS](https://gpuopen.com/fidelityfx-cas/). It processes the supplied channel values directly. The sharpness range is 0 to 1. Zero still applies mild sharpening. Raising it can accentuate noise or change color near saturated edges. An SSE2 path processes 16 packed bytes at a time on supported targets. Other targets and short tails use portable C++11. Use `make OUT=build/scalar CPPFLAGS=-DIMAGE_FILTER_DISABLE_SIMD test` to test that path.

**Domain Transform Sharpening** separates fine detail from an edge-aware base layer using three recursive passes in both directions along each axis. This adaptation of [OpenCV 3.4.20 detailEnhance](https://github.com/opencv/opencv/blob/1eb1d4c3708f2bd95562cedd58d28461505c2d37/modules/photo/src/npr.cpp) uses byte luma in place of the original Lab conversion. It precomputes 256 edge weights per iteration and scans vertical neighbors in row-major order. One bounded brightness correction per pixel preserves the differences between B, G and R. `sigma_s` sets the detail scale in pixels. Smaller `sigma_r` values reduce smoothing across edges. `amount` controls the added detail, with zero giving an exact copy.

### Detail recovery test

`make quality` applies a 3 × 3 binomial blur, then measures peak signal-to-noise ratio (PSNR) against the original bytes. The blur uses the outer product of [1, 2, 1] with itself, divided by 16 and rounded to the nearest byte with replicated borders. Higher dB means a closer match to the original in this experiment. Domain transform results use `sigma_r = 0.12` and `amount = 1`.

| Image | Input | Blurred | CAS 0.5 | CAS 1.0 | Domain 2 px | Domain 5 px |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Astronaut | Gray | 32.174 | 33.108 | 34.470 | 32.673 | 31.871 |
| Astronaut | BGR | 31.967 | 32.843 | 34.197 | 32.436 | 31.736 |
| Coffee | Gray | 30.777 | 31.769 | 33.455 | 31.857 | 31.371 |
| Coffee | BGR | 30.597 | 31.491 | 33.180 | 31.583 | 31.152 |

CAS at strength 1 recovered the most detail by this metric on both photographs. The 2-pixel domain transform improved all four blurred inputs. At 5 pixels it reduced PSNR on Astronaut, so start with the smaller scale for slight blur. These settings were evaluated on the same two photographs. They do not establish a universal optimum or predict subjective quality on noisy images.

## Benchmarks

All **26 cases matched their references byte for byte** in all nine rounds on Astronaut (512 × 512) and Coffee (600 × 400). The five existing filters ran **1.39× to 17.57× faster** on this host. The largest gain came from the color bilateral grid on Coffee, where the median fell from 728.268 ms to 41.457 ms. Compared with their scalar references, CAS ran 9.59× to 14.83× faster and the domain transform ran 2.54× to 2.93× faster.

Times are median milliseconds per complete filter call. Speedup is the reference median divided by the new median, computed before rounding. Each row compares the same algorithm and settings on the same image. The first five filters use the [repaired historical baseline](#what-the-reference-measures). The new sharpeners use [scalar CAS](testing/reference_cas.cpp) and [scalar domain transform](testing/reference_domain.cpp) references from this repository. The sharpening comparisons measure this project’s own implementations only.

| Filter | Input | Astronaut ref. (ms) | New (ms) | Speedup | Coffee ref. (ms) | New (ms) | Speedup |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Box | Gray | 1.068 | 0.375 | 2.85× | 1.052 | 0.393 | 2.68× |
| Box | BGR | 3.279 | 0.819 | 4.00× | 3.379 | 0.843 | 4.01× |
| Guided | Gray | 1.977 | 0.626 | 3.16× | 2.046 | 0.760 | 2.69× |
| Bilateral grid | Gray | 19.218 | 3.748 | 5.13× | 17.301 | 4.576 | 3.78× |
| Bilateral grid | BGR | 643.106 | 47.541 | 13.53× | 728.268 | 41.457 | 17.57× |
| Permutohedral | Gray | 79.408 | 57.108 | 1.39× | 79.048 | 54.248 | 1.46× |
| Permutohedral | BGR | 190.251 | 109.342 | 1.74× | 182.503 | 114.439 | 1.59× |
| Propagated | Gray | 145.124 | 25.341 | 5.73× | 98.602 | 23.927 | 4.12× |
| Propagated | BGR | 183.981 | 43.614 | 4.22× | 250.454 | 42.120 | 5.95× |
| CAS | Gray | 7.035 | 0.524 | 13.43× | 5.897 | 0.584 | 10.09× |
| CAS | BGR | 15.550 | 1.622 | 9.59× | 24.300 | 1.638 | 14.83× |
| Domain transform | Gray | 37.046 | 13.598 | 2.72× | 32.645 | 12.877 | 2.54× |
| Domain transform | BGR | 38.501 | 13.689 | 2.81× | 38.406 | 13.096 | 2.93× |

The color bilateral grid’s memory use and runtime depend heavily on the spatial and range steps. Smaller steps can produce much larger grids. Timings will vary with hardware, image content and settings.

### Measurement and reproduction

Both binaries used xPack GCC x86_64 15.2.0-1 on Debian 13, `-std=c++11 -O3`, one thread pinned to the same logical CPU on an Intel Xeon Platinum 8573C. The harness uses `std::chrono::steady_clock`. Each of nine rounds starts fresh processes in alternating order. Each process runs one untimed warm-up per case, then times a batch of 32 box calls, 16 guided calls, eight CAS calls, four grayscale grid calls or one call for each other case. Each batch time is divided by its call count. The timer includes internal allocation and cleanup. File I/O, decoding, grayscale conversion, BGR packing, output storage allocation and comparison happen outside the timer.

The [raw measurements](testing/measurements.csv) contain all nine samples per side. [The comparison script](testing/compare.py) checks the complete output of each timed batch against the first reference output and exits on a difference. [The C++ harness](testing/benchmark.cpp) uses the source as the guide where applicable and the following settings.

| Filter | Parameters passed to the API |
| --- | --- |
| Box | `r = 8` |
| Guided | `r = 8`, `rp = 0.01`, `sr = 4` |
| Bilateral grid | `sigma_s = 12`, `sigma_r = 64 / 65025.f` |
| Permutohedral | `sigma_s = 8`, `sigma_r = 48 / 65025.f` |
| Propagated | `r = 4`, `sigma_s = 0.01`, `sigma_r = 0.005`, default floating-point path |
| CAS | `sharpness = 0.5`, SSE2 enabled in the optimized build |
| Domain transform | `sigma_s = 2`, `sigma_r = 0.12`, `amount = 1` |

[The image preparation script](testing/images.sh) verifies the SHA-256 digests of both PNGs from scikit-image v0.24.0 and converts them to 8-bit P6 PPM without resizing. [Astronaut](https://github.com/scikit-image/scikit-image/blob/v0.24.0/skimage/data/astronaut.png) is NASA's public-domain portrait of Eileen Collins. [Coffee](https://github.com/scikit-image/scikit-image/blob/v0.24.0/skimage/data/coffee.png) is Rachel Michetti's CC0 photograph at Pikolo Espresso Bar. See the [dataset credits](https://scikit-image.org/docs/stable/api/skimage.data.html). Put the PNGs in `build/images/` to reuse them offline.

For a comparison, use a Git clone containing [b22dfff](https://github.com/bitwisexornot/image-filter/commit/b22dfffaaf8bf72a29c79a949379b4bf51d4080d), an x86-64 Linux compiler with SSE2 and the legacy OpenMP header, Bash, GNU sed, tar, curl, sha256sum, ImageMagick and Python 3. The current library and `make test` need only a C++11 compiler, an archiver and Make.

```sh
# With the xPack archive beside this checkout
tar -xzf ../xpack-gcc-15.2.0-1-linux-x64.tar.gz -C ..
toolchain=$(realpath ../xpack-gcc-15.2.0-1)
make clean
taskset -c 3 make CXX="$toolchain/bin/g++" AR="$toolchain/bin/ar" \
    LDFLAGS="-Wl,-rpath,$toolchain/lib64" compare
```

Choose an available CPU in place of 3 if necessary. To time another photograph, run `make build/benchmark` and run `./build/benchmark input.ppm`. The reader accepts an 8-bit binary P6 header without comments, a single LF after 255 and dimensions of at least 32 by 32.

### What the reference measures

[The setup script](testing/reference.sh) exports the pinned revision to `build/reference/`. It replaces Windows aligned allocation with its POSIX equivalent, removes the Windows calling convention and disables internal timing output. The original scalar box and SSE2 guided paths remain selected. The [lattice patch](testing/lattice.patch) removes conflicting math shims, fixes memory ownership, guards the redundant neighbor coordinate and recomputes the hash bucket after growth. The old color implementation wrote five coordinates into space for three. Its reference uses five to avoid memory corruption. The lattice figures therefore compare against a corrected implementation. The two libraries run in separate executables.

## API and compatibility

The five original functions keep their names and argument order. All seven functions return `int`. A return value of `0` indicates success. A value of `1` indicates invalid arguments, an unsupported size or a failed operation. Discard the output on failure. The headers linked below give the exact signatures.

Pass contiguous row-major buffers with `w * h * c` bytes, positive dimensions and no stride padding. The packed byte count must fit in `int`. Use one grayscale channel or three interleaved BGR channels as indicated. A guide has the same dimensions and channel count as the source. Exact in-place operation is supported. Avoid partially overlapping buffers.

| Function | Channels | Guidance and parameters |
| --- | --- | --- |
| [BoxfilterFilter](boxfilter/boxfilter.h) | 1, 3 | Positive radius. Replicates border pixels and rounds the mean to the nearest byte. |
| [fast_guided_filter](fast%20guided%20filter/fast_guided_filter.h) | 1 | Required guide. `rp` is normalized epsilon, scaled by 255². `sr` divides the working dimensions and radius. Values above 1 subsample and values below 1 enlarge. The rounded working radius must be at least 1 and its window must fit both working dimensions. |
| [FastBilateralFilter](fast%20bilateral%20filter/fast_bilateral_filter.h) | 1, 3 | Grayscale requires a guide. Color always uses the source and permits a null guide. Spatial step is in pixels. The range step is `65025 * sigma_r` in byte values. |
| [permutohedral_bilateral_filter](permutohedral%20bilateral%20filter/permutohedral_bilateral_filter.h) | 1, 3 | Requires a matching guide. Uses the same sigma units as the grid. Every color component contributes to the lattice position. |
| [PropagatedFilter](propagated%20filter/propagated%20filter.h) | 1, 3 | Pass the source as the guide. This implementation uses its own source values for both path and center differences. A grayscale guide pointer is required for compatibility. Both sigmas are scaled by 255². Radius is a nonnegative Manhattan distance. |
| [ContrastAdaptiveSharpen](sharpen/contrast_adaptive.h) | 1, 3 | Self-guided. Sharpness in [0, 1]. Reflects at image boundaries. |
| [DomainTransformSharpen](sharpen/domain_transform.h) | 1, 3 | Self-guided. Positive spatial sigma, normalized range sigma in (0, 1] and amount in [0, 4]. |

Use finite positive sigmas, `rp` and `sr`. The dense grid rejects storage over `INT_MAX` bytes. The lattice rejects coordinates outside its signed 16-bit key range. The guided filter rejects unsupported color calls that previously returned success without writing pixels. Its model buffer must fit in `INT_MAX` bytes. The box filter rejects windows whose biased sum would exceed 64 bits.

Recompile downstream objects using the helper headers. The image helper now uses shared ownership and no longer exposes a manual reference counter. Checked array accesses throw standard exceptions. The old box and guided SSE selection macros are retired. Propagation retains the optional `-Duse_fixed_type=1` kernel, including its historical asymmetric center weighting. The reported results use the default kernel.

## Implementation changes and related work

| Filter | Changes in this implementation | Algorithm and implementation references |
| --- | --- | --- |
| Box | Update a row of vertical sums and slide horizontally. Exact reciprocal multiplication replaces integer division for common radii. A wider fallback handles large radii. | [OpenCV row and column sums](https://github.com/opencv/opencv/blob/4.x/modules/imgproc/src/box_filter.simd.hpp) |
| Guided | Compute four local statistics together with a ring of prefix rows. Average both coefficients in place. Reuse weights across groups for exact 2× or 4× expansion, with a general path for other ratios. | [He and Sun](https://arxiv.org/abs/1505.00996), [OpenCV guided filter](https://github.com/opencv/opencv_contrib/blob/4.x/modules/ximgproc/src/guided_filter.cpp) |
| Bilateral grid | Accumulate packed samples directly, look up coordinates, combine two blur passes per axis in place and reuse spatial weights when interpolating. | [Paris and Durand](https://people.csail.mit.edu/sparis/bf/), [Halide grid](https://github.com/halide/Halide/blob/main/apps/bilateral_grid/bilateral_grid_generator.cpp) |
| Permutohedral | Compute positions while inserting samples, specialize the two common lattice dimensions, store compact vertex indices and visit each neighbor pair once per axis. | [Adams, Baek and Davis](https://graphics.stanford.edu/papers/permutohedral/), [DenseCRF lattice](https://github.com/lucasb-eyer/pydensecrf/blob/master/pydensecrf/densecrf/src/permutohedral.cpp) |
| Propagated | Process 32 adjacent centers together and retain two rings of path weights. Keep the original diamond traversal and quadratic exponential approximation. | [Chang and Wang](https://openaccess.thecvf.com/content_cvpr_2015/papers/Chang_Propagated_Image_Filtering_2015_CVPR_paper.pdf), [alternative traversal](https://github.com/surendra1233/Propagated-Image-Filtering/blob/master/src/propagation_filter_v1.6.ipynb) |
