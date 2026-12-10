// The picture of the window: a plain block of pixels the editor draws into.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "raster.h"

namespace folio {

// Colours are 0xRRGGBB.
class Canvas {
public:
    void resize(int width, int height);
    int width() const { return w_; }
    int height() const { return h_; }
    // Rows of 0xFFRRGGBB values, top row first.
    uint32_t* pixels() { return px_.data(); }
    const uint32_t* pixels() const { return px_.data(); }

    void clear(uint32_t color);
    void fillRect(int x, int y, int w, int h, uint32_t color);
    // Paints `color` through the bitmap's coverage, with the bitmap's own
    // offset applied to the pen position (penX, baselineY).
    void drawBitmap(const Bitmap& bmp, int penX, int baselineY, uint32_t color);

    // The picture as an uncompressed 24-bit BMP file.
    std::vector<uint8_t> encodeBmp() const;
    // Returns false if the file cannot be written.
    bool saveBmp(const std::string& path) const;

private:
    int w_ = 0, h_ = 0;
    std::vector<uint32_t> px_;
};

}  // namespace folio
