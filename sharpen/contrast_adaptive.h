// contrast_adaptive.h | sharpen/contrast_adaptive.h | rev 1.0.0
#ifndef IMAGE_FILTER_CONTRAST_ADAPTIVE_H
#define IMAGE_FILTER_CONTRAST_ADAPTIVE_H

// Sharpen packed 8-bit gray or three-channel pixels independently, without
// resizing or color conversion. Reflect at the borders, excluding the edge.
// Sharpness is in [0, 1]. Zero is mild sharpening, 0.5 is the usual setting.
// Exact in-place use is supported. Returns 0 on success, 1 on error.
int ContrastAdaptiveSharpen(unsigned char *src, unsigned char *dst, int w, int h,
                            int c, float sharpness);

#endif
