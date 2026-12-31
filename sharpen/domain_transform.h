// domain_transform.h | sharpen/domain_transform.h | rev 1.0.0
#ifndef IMAGE_FILTER_DOMAIN_TRANSFORM_H
#define IMAGE_FILTER_DOMAIN_TRANSFORM_H

// Edge-aware sharpening of packed 8-bit gray (c=1) or BGR (c=3) pixels.
// sigma_s > 0 is in pixels, sigma_r is in (0,1] of the luma range, and
// amount in [0,4] scales the detail added to the original (0 is identity).
// Exact in-place use is supported. Returns 0 on success, 1 on error.
int DomainTransformSharpen(unsigned char *src, unsigned char *dst, int w, int h,
                           int c, float sigma_s, float sigma_r, float amount);

#endif
