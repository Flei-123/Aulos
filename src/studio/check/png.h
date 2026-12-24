// SPDX-License-Identifier: MPL-2.0
// Just enough PNG (8 bit RGB, stored deflate) for the sound picture.
#ifndef AUL_STUDIO_PNG_H
#define AUL_STUDIO_PNG_H

#include <cstdint>
#include <string>
#include <vector>

namespace aul::studio {

struct Image {
    int width, height;
    std::vector<uint8_t> rgb;
    Image(int w, int h) : width(w), height(h), rgb((size_t)w * h * 3, 0) {}
    void set(int x, int y, uint8_t r, uint8_t g, uint8_t b) {
        if (x < 0 || y < 0 || x >= width || y >= height) return;
        uint8_t *p = &rgb[((size_t)y * width + x) * 3];
        p[0] = r; p[1] = g; p[2] = b;
    }
};

bool writePng(const std::string &path, const Image &image);

} // namespace aul::studio

#endif
