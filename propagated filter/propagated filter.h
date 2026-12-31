// propagated filter.h | propagated filter/propagated filter.h | rev 1.0.0
#ifndef IMAGE_FILTER_PROPAGATED_FILTER_H
#define IMAGE_FILTER_PROPAGATED_FILTER_H

// Set when compiling the implementation to select the legacy fixed-point kernel.
#ifndef use_fixed_type
#define use_fixed_type 0
#endif

// Self-guided propagation on packed 8-bit grayscale or three-channel data.
// For compatibility, guidance must be non-null for grayscale but its pixels
// are not read. Use src for guidance. An exact src == dst alias is supported.
// Supply a nonnegative Manhattan radius and finite positive sigma values.
// Returns 0 on success and 1 for invalid arguments or insufficient storage.
int PropagatedFilter(unsigned char *src, unsigned char *guidance, unsigned char *dst,
                     int w, int h, int c, int r, float sigma_s, float sigma_r);

#endif
