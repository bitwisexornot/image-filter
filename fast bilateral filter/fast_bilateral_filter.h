// fast_bilateral_filter.h | fast bilateral filter/fast_bilateral_filter.h | rev 1.0.0
#ifndef IMAGE_FILTER_FAST_BILATERAL_FILTER_H
#define IMAGE_FILTER_FAST_BILATERAL_FILTER_H

// Filter packed 8-bit images. Grayscale (c = 1) requires a single-channel
// guide. BGR (c = 3) uses src as its guide and ignores guidance. dst may
// equal src or the grayscale guide. Both sigmas must be positive and finite.
// sigma_s is in pixels. The grid range step in byte values is 65025 * sigma_r.
// Returns 0 on success, 1 for invalid input or unsupported allocation size.
int FastBilateralFilter(unsigned char* src, unsigned char* guidance, unsigned char* dst,
                        int w, int h, int c, float sigma_s, float sigma_r);

#endif
