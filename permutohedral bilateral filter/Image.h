// Image.h | permutohedral bilateral filter/Image.h | rev 1.0.0
#ifndef IMAGE_FILTER_PBF_IMAGE_H
#define IMAGE_FILTER_PBF_IMAGE_H

#include <memory>

// A non-owning view. Keep the backing image alive for the lifetime of the view.
class PBFwindow {
public:
    PBFwindow() = default;
    PBFwindow(PBFwindow image, int t, int x, int y, int frames, int width, int height);

    float *operator()(int t, int x, int y) const {
        return data + t * tstride + x * xstride + y * ystride;
    }
    float *operator()(int x, int y) const { return (*this)(0, x, y); }
    float *operator()(int x) const { return (*this)(0, x, 0); }

    int width = 0, height = 0, frames = 0, channels = 0;
    int xstride = 0, ystride = 0, tstride = 0;
    float *data = nullptr;
};

// Copying an image shares storage. Constructing from a window or calling copy()
// creates an independent packed image.
class PBFimage : public PBFwindow {
public:
    PBFimage() = default;
    PBFimage(int frames, int width, int height, int channels, const float *pixels = nullptr);
    PBFimage(PBFwindow window);
    PBFimage(const PBFimage &) = default;
    PBFimage &operator=(const PBFimage &) = default;
    PBFimage copy() const { return PBFimage(static_cast<const PBFwindow &>(*this)); }

private:
    std::shared_ptr<float> storage;
};

#endif
