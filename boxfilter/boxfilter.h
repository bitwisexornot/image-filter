// boxfilter.h | boxfilter/boxfilter.h | rev 1.0.0
#ifndef IMAGE_FILTER_BOXFILTER_H
#define IMAGE_FILTER_BOXFILTER_H

// Packed 8-bit gray or three-channel input. Replicate edges and round to nearest.
// Radius must be positive. Exact in-place use is supported. Returns 0 on success.
int BoxfilterFilter(unsigned char *src, unsigned char *dst, int w, int h, int c, int r);

#endif
