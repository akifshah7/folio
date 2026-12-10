#include "face.h"

#include <algorithm>
#include <cmath>

namespace folio {

namespace {

// Glyph images are kept for this many horizontal positions within a pixel.
constexpr int kSubpixelSteps = 4;

}  // namespace

Face::Face(const Font& font, float pixelsPerEm)
    : font_(font), scale_(pixelsPerEm / static_cast<float>(font.unitsPerEm())) {
    ascent_ = static_cast<int>(std::lround(static_cast<float>(font.ascent()) * scale_));
    descent_ = static_cast<int>(std::lround(static_cast<float>(font.descent()) * scale_));
    const float full = static_cast<float>(font.ascent() + font.descent() + font.lineGap());
    lineHeight_ = std::max(ascent_ + descent_, static_cast<int>(std::lround(full * scale_)));
}

const Face::Glyph& Face::glyph(char32_t c) {
    auto it = glyphs_.find(c);
    if (it == glyphs_.end()) {
        Glyph g;
        g.id = font_.glyphFor(c);
        g.advance = static_cast<float>(font_.advance(g.id)) * scale_;
        it = glyphs_.emplace(c, g).first;
    }
    return it->second;
}

float Face::advance(char32_t c) { return glyph(c).advance; }

float Face::kerning(char32_t left, char32_t right) {
    return static_cast<float>(font_.kerning(glyph(left).id, glyph(right).id)) * scale_;
}

void Face::draw(Canvas& canvas, char32_t c, float x, int baseline, uint32_t color) {
    const int steps = static_cast<int>(std::floor(x * kSubpixelSteps + 0.5f));
    const int step = ((steps % kSubpixelSteps) + kSubpixelSteps) % kSubpixelSteps;
    const int penX = (steps - step) / kSubpixelSteps;

    const uint16_t id = glyph(c).id;
    const uint32_t key = static_cast<uint32_t>(id) * kSubpixelSteps + static_cast<uint32_t>(step);
    auto it = bitmaps_.find(key);
    if (it == bitmaps_.end()) {
        Outline outline;
        font_.outline(id, outline);
        const float shift = static_cast<float>(step) / kSubpixelSteps;
        it = bitmaps_.emplace(key, rasterize(outline, scale_, shift)).first;
    }
    canvas.drawBitmap(it->second, penX, baseline, color);
}

}  // namespace folio
