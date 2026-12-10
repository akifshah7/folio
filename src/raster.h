// Turns a glyph outline into a small greyscale image with smooth edges.
#pragma once

#include <cstdint>
#include <vector>

#include "font.h"

namespace folio {

// Coverage per pixel, 0 (outside the shape) to 255 (fully inside).
struct Bitmap {
    int width = 0, height = 0;
    // Where the image's top-left pixel sits relative to the pen position on
    // the baseline, in pixels with y pointing down.
    int left = 0, top = 0;
    std::vector<uint8_t> coverage;
};

// `scale` is pixels per font unit. `shiftX` moves the outline right by a
// fraction of a pixel, so text can be placed more finely than whole pixels.
Bitmap rasterize(const Outline& outline, float scale, float shiftX = 0.0f);

}  // namespace folio
