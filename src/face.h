// A font at one size: measures characters and draws them, keeping the glyph
// images it has already made.
#pragma once

#include <cstdint>
#include <unordered_map>

#include "canvas.h"
#include "font.h"
#include "raster.h"

namespace folio {

class Face {
public:
    // `font` must outlive the face.
    Face(const Font& font, float pixelsPerEm);

    // Whole pixels, so that every line sits on the pixel grid.
    int ascent() const { return ascent_; }
    int descent() const { return descent_; }
    int lineHeight() const { return lineHeight_; }

    // Widths stay fractional; rounding them would space letters unevenly.
    float advance(char32_t c);
    float kerning(char32_t left, char32_t right);

    // Draws `c` with its pen position at (x, baseline).
    void draw(Canvas& canvas, char32_t c, float x, int baseline, uint32_t color);

private:
    struct Glyph {
        uint16_t id = 0;
        float advance = 0;
    };
    const Glyph& glyph(char32_t c);

    const Font& font_;
    float scale_;
    int ascent_, descent_, lineHeight_;
    std::unordered_map<char32_t, Glyph> glyphs_;
    std::unordered_map<uint32_t, Bitmap> bitmaps_;  // by glyph id and sub-pixel step
};

}  // namespace folio
