// sharpen_reference.h | testing/sharpen_reference.h | rev 1.0.0
#ifndef IMAGE_FILTER_SHARPEN_REFERENCE_H
#define IMAGE_FILTER_SHARPEN_REFERENCE_H

// Straightforward scalar oracles for the two filters absent from b22dfff.
// Only invoked with validated arguments and nonoverlapping buffers.
int ReferenceCAS(unsigned char *src, unsigned char *dst, int w, int h, int c,
                 float sharpness);
int ReferenceDomain(unsigned char *src, unsigned char *dst, int w, int h, int c,
                    float sigma_s, float sigma_r, float amount);
#endif
