// fast_guided_filter.h | fast guided filter/fast_guided_filter.h | rev 1.0.0
#ifndef IMAGE_FILTER_FAST_GUIDED_FILTER_H
#define IMAGE_FILTER_FAST_GUIDED_FILTER_H

// Packed grayscale buffers. rp is epsilon normalized by 255^2, sr the sampling
// divisor. Both must be positive. The rounded working radius must be >= 1
// and its full window must fit the sampled image. Returns 0 on success.
int fast_guided_filter(unsigned char *src, unsigned char *guidance, unsigned char *dst,
                       int w, int h, int c, int r, float rp, float sr);

#endif
