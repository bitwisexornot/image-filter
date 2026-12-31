// permutohedral_bilateral_filter.h | permutohedral bilateral filter/permutohedral_bilateral_filter.h | rev 1.0.0
#ifndef IMAGE_FILTER_PERMUTOHEDRAL_BILATERAL_FILTER_H
#define IMAGE_FILTER_PERMUTOHEDRAL_BILATERAL_FILTER_H

// Source, guidance and destination each contain w*h*c packed bytes (c = 1 or 3).
// In-place filtering is supported. Both sigmas must be finite and positive.
// Spatial deviation is in pixels. Range deviation in byte units is sigma_r * 255^2.
// Returns 0 on success, 1 on invalid input, lattice overflow or allocation failure.
int permutohedral_bilateral_filter(unsigned char *src, unsigned char *guidance, unsigned char *dst,
                                  int w, int h, int c, float sigma_s, float sigma_r);

#endif
