// macros.h | permutohedral bilateral filter/macros.h | rev 1.0.0
#ifndef IMAGE_FILTER_PBF_MACROS_H
#define IMAGE_FILTER_PBF_MACROS_H

// Compatibility helpers for the float image API. Use the standard C++11 math
// and assertion headers for classification, extrema and assertions.
inline unsigned char HDRtoLDR(float x) {
    if (!(x > 0)) return 0;
    if (x >= 1) return 255;
    return static_cast<unsigned char>(x * 255.0f + 0.49999f);
}

inline float LDRtoHDR(unsigned char x) { return x * (1.0f / 255); }
inline float LDR16toHDR(unsigned short x) { return x * (1.0f / 65535); }

#endif
