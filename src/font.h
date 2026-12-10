// Reads a TrueType font file: character map, metrics, kerning and glyph outlines.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace folio {

// A glyph outline in font units, y pointing up. Every contour starts with a
// MoveTo and is closed implicitly back to that point.
struct PathCmd {
    enum Kind : uint8_t { MoveTo, LineTo, QuadTo };
    Kind kind;
    float cx, cy;  // control point, QuadTo only
    float x, y;    // end point
};
using Outline = std::vector<PathCmd>;

class Font {
public:
    // Returns false and fills `error` when the file is missing or is not a
    // usable TrueType font.
    bool load(const std::string& path, std::string& error);
    // The same for a file already in memory; `name` is used in the error text.
    bool loadBytes(std::vector<uint8_t> bytes, const std::string& name, std::string& error);

    int unitsPerEm() const { return unitsPerEm_; }
    int ascent() const { return ascent_; }    // above the baseline, positive
    int descent() const { return descent_; }  // below the baseline, positive
    int lineGap() const { return lineGap_; }
    int glyphCount() const { return numGlyphs_; }

    // Glyph 0 (the font's "missing" box) for characters the font lacks.
    uint16_t glyphFor(char32_t codepoint) const;
    int advance(uint16_t glyph) const;
    int kerning(uint16_t left, uint16_t right) const;

    // Appends the glyph's contours to `out`. Returns false when the glyph
    // data is damaged; blank glyphs such as the space succeed and add nothing.
    bool outline(uint16_t glyph, Outline& out) const;

private:
    struct Table {
        size_t offset = 0, length = 0;
        explicit operator bool() const { return length != 0; }
    };
    struct Transform {
        float a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
    };

    uint8_t u8(size_t at) const;
    uint16_t u16(size_t at) const;
    int16_t i16(size_t at) const;
    uint32_t u32(size_t at) const;
    Table table(const char* tag) const;
    bool findCharacterMap();
    void findKerning();
    void glyphRange(uint16_t glyph, size_t& begin, size_t& end) const;
    void appendGlyph(uint16_t glyph, const Transform& t, int depth, int& budget, Outline& out) const;
    void appendSimple(size_t at, size_t end, int contours, const Transform& t, Outline& out) const;
    void appendComposite(size_t at, const Transform& t, int depth, int& budget, Outline& out) const;

    std::vector<uint8_t> data_;
    Table glyf_, loca_, hmtx_;
    size_t cmap4_ = 0, cmap12_ = 0;  // subtable offsets, 0 when absent
    struct KernPairs {
        size_t offset;  // of the first pair
        int count;
    };
    std::vector<KernPairs> kern_;
    int unitsPerEm_ = 0, ascent_ = 0, descent_ = 0, lineGap_ = 0;
    int numGlyphs_ = 0, numHMetrics_ = 0;
    bool longLoca_ = false;
};

}  // namespace folio
