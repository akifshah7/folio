#include "font.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace folio {

namespace {

// Limits on glyphs built from other glyphs, so a damaged font cannot recurse
// or multiply without end.
constexpr int kMaxCompositeDepth = 8;
constexpr int kMaxComponents = 256;

float f2dot14(int16_t v) { return static_cast<float>(v) / 16384.0f; }

}  // namespace

// Every read is range-checked, so a damaged file ends in an exception that
// the public functions turn into a failure instead of reading stray memory.
uint8_t Font::u8(size_t at) const {
    if (at >= data_.size()) throw std::out_of_range("font data");
    return data_[at];
}

uint16_t Font::u16(size_t at) const {
    if (at + 2 > data_.size() || at + 2 < at) throw std::out_of_range("font data");
    return static_cast<uint16_t>(data_[at] << 8 | data_[at + 1]);
}

int16_t Font::i16(size_t at) const { return static_cast<int16_t>(u16(at)); }

uint32_t Font::u32(size_t at) const {
    return static_cast<uint32_t>(u16(at)) << 16 | u16(at + 2);
}

Font::Table Font::table(const char* tag) const {
    const int count = u16(4);
    for (int i = 0; i < count; ++i) {
        const size_t rec = 12 + 16 * static_cast<size_t>(i);
        if (rec + 16 > data_.size()) break;
        if (std::memcmp(&data_[rec], tag, 4) != 0) continue;
        Table t;
        t.offset = u32(rec + 8);
        t.length = u32(rec + 12);
        if (t.offset > data_.size() || t.length > data_.size() - t.offset) return {};
        return t;
    }
    return {};
}

bool Font::load(const std::string& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot open " + path;
        return false;
    }
    std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return loadBytes(std::move(bytes), path, error);
}

bool Font::loadBytes(std::vector<uint8_t> bytes, const std::string& path, std::string& error) {
    *this = Font();
    data_ = std::move(bytes);
    try {
        const uint32_t version = u32(0);
        if (version != 0x00010000 && version != 0x74727565 /* 'true' */) {
            error = path + " is not a TrueType font with glyf outlines";
            return false;
        }
        const Table head = table("head"), hhea = table("hhea"), maxp = table("maxp");
        hmtx_ = table("hmtx");
        loca_ = table("loca");
        glyf_ = table("glyf");
        if (!head || !hhea || !maxp || !hmtx_ || !loca_ || !glyf_) {
            error = path + " lacks a required TrueType table";
            return false;
        }

        unitsPerEm_ = u16(head.offset + 18);
        longLoca_ = i16(head.offset + 50) != 0;
        ascent_ = i16(hhea.offset + 4);
        descent_ = -i16(hhea.offset + 6);
        lineGap_ = i16(hhea.offset + 8);
        numHMetrics_ = u16(hhea.offset + 34);
        numGlyphs_ = u16(maxp.offset + 4);

        const size_t locaEntry = longLoca_ ? 4 : 2;
        if (unitsPerEm_ < 16 || unitsPerEm_ > 16384 || numGlyphs_ < 1 || numHMetrics_ < 1 ||
            numHMetrics_ > numGlyphs_ ||
            hmtx_.length < 4 * static_cast<size_t>(numHMetrics_) ||
            loca_.length < locaEntry * (static_cast<size_t>(numGlyphs_) + 1)) {
            error = path + " has inconsistent tables";
            return false;
        }
        if (!findCharacterMap()) {
            error = path + " has no Unicode character map";
            return false;
        }
        findKerning();
    } catch (const std::out_of_range&) {
        error = path + " is cut short or damaged";
        return false;
    }
    return true;
}

bool Font::findCharacterMap() {
    const Table cmap = table("cmap");
    if (!cmap) return false;
    const int count = u16(cmap.offset + 2);
    for (int i = 0; i < count; ++i) {
        const size_t rec = cmap.offset + 4 + 8 * static_cast<size_t>(i);
        const int platform = u16(rec), encoding = u16(rec + 2);
        const bool unicode = platform == 0 || (platform == 3 && (encoding == 1 || encoding == 10));
        if (!unicode) continue;
        const size_t sub = cmap.offset + u32(rec + 4);
        const int format = u16(sub);
        if (format == 4 && !cmap4_) cmap4_ = sub;
        if (format == 12 && !cmap12_) cmap12_ = sub;
    }
    return cmap4_ || cmap12_;
}

void Font::findKerning() {
    const Table kern = table("kern");
    if (!kern || u16(kern.offset) != 0) return;  // only the common version 0 layout
    const int count = u16(kern.offset + 2);
    size_t at = kern.offset + 4;
    for (int i = 0; i < count; ++i) {
        const size_t length = u16(at + 2);
        const int coverage = u16(at + 4);
        // Format 0, horizontal, plain kerning values (not minimums or cross-stream).
        if ((coverage >> 8) == 0 && (coverage & 0x7) == 0x1) {
            const int pairs = u16(at + 6);
            const size_t first = at + 14;
            if (first + 6 * static_cast<size_t>(pairs) > kern.offset + kern.length) break;
            if (pairs > 0) kern_.push_back({first, pairs});
        }
        if (length < 6) break;
        at += length;
    }
}

uint16_t Font::glyphFor(char32_t codepoint) const {
    try {
        uint32_t glyph = 0;
        if (cmap12_) {
            size_t lo = 0, hi = u32(cmap12_ + 12);
            while (lo < hi) {
                const size_t mid = (lo + hi) / 2;
                const size_t group = cmap12_ + 16 + 12 * mid;
                if (codepoint > u32(group + 4)) {
                    lo = mid + 1;
                } else if (codepoint < u32(group)) {
                    hi = mid;
                } else {
                    glyph = u32(group + 8) + (codepoint - u32(group));
                    break;
                }
            }
        }
        if (!glyph && cmap4_ && codepoint <= 0xFFFF) {
            const size_t segX2 = u16(cmap4_ + 6);
            const size_t ends = cmap4_ + 14;
            const size_t starts = ends + segX2 + 2;
            const size_t deltas = starts + segX2;
            const size_t rangeOffsets = deltas + segX2;
            size_t lo = 0, hi = segX2 / 2;  // first segment whose end >= codepoint
            while (lo < hi) {
                const size_t mid = (lo + hi) / 2;
                if (u16(ends + 2 * mid) < codepoint) lo = mid + 1;
                else hi = mid;
            }
            if (lo < segX2 / 2) {
                const uint32_t start = u16(starts + 2 * lo);
                if (start <= codepoint) {
                    const uint32_t delta = u16(deltas + 2 * lo);
                    const size_t rangeAt = rangeOffsets + 2 * lo;
                    const uint32_t range = u16(rangeAt);
                    if (range == 0) {
                        glyph = (codepoint + delta) & 0xFFFF;
                    } else {
                        const uint32_t raw = u16(rangeAt + range + 2 * (codepoint - start));
                        glyph = raw ? (raw + delta) & 0xFFFF : 0;
                    }
                }
            }
        }
        return glyph < static_cast<uint32_t>(numGlyphs_) ? static_cast<uint16_t>(glyph) : 0;
    } catch (const std::out_of_range&) {
        return 0;
    }
}

int Font::advance(uint16_t glyph) const {
    if (numHMetrics_ < 1) return 0;
    // Glyphs past the end of the table share the last advance.
    const size_t index = glyph < numHMetrics_ ? glyph : numHMetrics_ - 1;
    return u16(hmtx_.offset + 4 * index);
}

int Font::kerning(uint16_t left, uint16_t right) const {
    const uint32_t key = static_cast<uint32_t>(left) << 16 | right;
    int total = 0;
    for (const KernPairs& sub : kern_) {
        size_t lo = 0, hi = static_cast<size_t>(sub.count);
        while (lo < hi) {
            const size_t mid = (lo + hi) / 2;
            const size_t pair = sub.offset + 6 * mid;
            const uint32_t have = u32(pair);
            if (have < key) {
                lo = mid + 1;
            } else if (have > key) {
                hi = mid;
            } else {
                total += i16(pair + 4);
                break;
            }
        }
    }
    return total;
}

void Font::glyphRange(uint16_t glyph, size_t& begin, size_t& end) const {
    if (glyph >= numGlyphs_) throw std::out_of_range("glyph index");
    if (longLoca_) {
        begin = u32(loca_.offset + 4 * static_cast<size_t>(glyph));
        end = u32(loca_.offset + 4 * static_cast<size_t>(glyph) + 4);
    } else {
        begin = 2 * static_cast<size_t>(u16(loca_.offset + 2 * static_cast<size_t>(glyph)));
        end = 2 * static_cast<size_t>(u16(loca_.offset + 2 * static_cast<size_t>(glyph) + 2));
    }
    if (begin > end || end > glyf_.length) throw std::out_of_range("glyph data");
    begin += glyf_.offset;
    end += glyf_.offset;
}

bool Font::outline(uint16_t glyph, Outline& out) const {
    const size_t before = out.size();
    try {
        int budget = kMaxComponents;
        appendGlyph(glyph, Transform(), 0, budget, out);
        return true;
    } catch (const std::out_of_range&) {
        out.resize(before);
        return false;
    }
}

void Font::appendGlyph(uint16_t glyph, const Transform& t, int depth, int& budget,
                       Outline& out) const {
    if (depth > kMaxCompositeDepth || --budget < 0) throw std::out_of_range("composite glyph");
    size_t begin, end;
    glyphRange(glyph, begin, end);
    if (begin == end) return;  // blank glyph
    const int contours = i16(begin);
    if (contours >= 0) appendSimple(begin + 10, end, contours, t, out);
    else appendComposite(begin + 10, t, depth, budget, out);
}

void Font::appendSimple(size_t at, size_t end, int contours, const Transform& t,
                        Outline& out) const {
    if (contours == 0) return;
    const size_t endPoints = at;
    const size_t pointCount = static_cast<size_t>(u16(endPoints + 2 * (contours - 1))) + 1;
    size_t p = endPoints + 2 * static_cast<size_t>(contours);
    p += 2 + u16(p);  // skip the hinting instructions

    struct Pt {
        float x, y;
        bool on;
    };
    std::vector<uint8_t> flags(pointCount);
    for (size_t i = 0; i < pointCount;) {
        const uint8_t flag = u8(p++);
        flags[i++] = flag;
        if (flag & 0x08) {
            for (int repeat = u8(p++); repeat > 0 && i < pointCount; --repeat) flags[i++] = flag;
        }
    }

    // Coordinates are stored as deltas, all x first and then all y.
    std::vector<Pt> pts(pointCount);
    int value = 0;
    for (size_t i = 0; i < pointCount; ++i) {
        if (flags[i] & 0x02) {
            const int d = u8(p++);
            value += (flags[i] & 0x10) ? d : -d;
        } else if (!(flags[i] & 0x10)) {
            value += i16(p);
            p += 2;
        }
        pts[i].x = static_cast<float>(value);
        pts[i].on = flags[i] & 0x01;
    }
    value = 0;
    for (size_t i = 0; i < pointCount; ++i) {
        if (flags[i] & 0x04) {
            const int d = u8(p++);
            value += (flags[i] & 0x20) ? d : -d;
        } else if (!(flags[i] & 0x20)) {
            value += i16(p);
            p += 2;
        }
        pts[i].y = static_cast<float>(value);
    }
    if (p > end) throw std::out_of_range("glyph data");

    for (Pt& pt : pts) {
        const float x = pt.x, y = pt.y;
        pt.x = t.a * x + t.c * y + t.e;
        pt.y = t.b * x + t.d * y + t.f;
    }

    size_t first = 0;
    for (int c = 0; c < contours; ++c) {
        const size_t last = u16(endPoints + 2 * static_cast<size_t>(c));
        if (last >= pointCount || last + 1 < first) throw std::out_of_range("glyph contours");
        const size_t n = last + 1 - first;
        if (n >= 2) {
            // Curves are quadratic: an off-curve point is a control point, and
            // two in a row have an implied on-curve point halfway between.
            size_t from = first, to = last;  // points still to visit, inclusive
            Pt start;
            if (pts[first].on) {
                start = pts[first];
                from = first + 1;
            } else if (pts[last].on) {
                start = pts[last];
                to = last - 1;
            } else {
                start = {(pts[first].x + pts[last].x) / 2, (pts[first].y + pts[last].y) / 2, true};
            }
            out.push_back({PathCmd::MoveTo, 0, 0, start.x, start.y});
            bool haveControl = false;
            Pt control{};
            for (size_t i = from; i <= to; ++i) {
                const Pt& pt = pts[i];
                if (pt.on) {
                    if (haveControl) out.push_back({PathCmd::QuadTo, control.x, control.y, pt.x, pt.y});
                    else out.push_back({PathCmd::LineTo, 0, 0, pt.x, pt.y});
                    haveControl = false;
                } else {
                    if (haveControl) {
                        out.push_back({PathCmd::QuadTo, control.x, control.y,
                                       (control.x + pt.x) / 2, (control.y + pt.y) / 2});
                    }
                    control = pt;
                    haveControl = true;
                }
            }
            if (haveControl) out.push_back({PathCmd::QuadTo, control.x, control.y, start.x, start.y});
            else out.push_back({PathCmd::LineTo, 0, 0, start.x, start.y});
        }
        first = last + 1;
    }
}

void Font::appendComposite(size_t at, const Transform& t, int depth, int& budget,
                           Outline& out) const {
    for (;;) {
        const int flags = u16(at);
        const uint16_t component = u16(at + 2);
        at += 4;
        int arg1, arg2;
        if (flags & 0x0001) {
            arg1 = i16(at);
            arg2 = i16(at + 2);
            at += 4;
        } else {
            arg1 = static_cast<int8_t>(u8(at));
            arg2 = static_cast<int8_t>(u8(at + 1));
            at += 2;
        }
        Transform c;
        if (flags & 0x0008) {
            c.a = c.d = f2dot14(i16(at));
            at += 2;
        } else if (flags & 0x0040) {
            c.a = f2dot14(i16(at));
            c.d = f2dot14(i16(at + 2));
            at += 4;
        } else if (flags & 0x0080) {
            c.a = f2dot14(i16(at));
            c.b = f2dot14(i16(at + 2));
            c.c = f2dot14(i16(at + 4));
            c.d = f2dot14(i16(at + 6));
            at += 8;
        }
        // The arguments are an x/y offset in nearly every font. The other form
        // (line up two numbered points) is left at no offset.
        if (flags & 0x0002) {
            c.e = static_cast<float>(arg1);
            c.f = static_cast<float>(arg2);
        }
        Transform m;
        m.a = t.a * c.a + t.c * c.b;
        m.b = t.b * c.a + t.d * c.b;
        m.c = t.a * c.c + t.c * c.d;
        m.d = t.b * c.c + t.d * c.d;
        m.e = t.a * c.e + t.c * c.f + t.e;
        m.f = t.b * c.e + t.d * c.f + t.f;
        appendGlyph(component, m, depth + 1, budget, out);
        if (!(flags & 0x0020)) break;
    }
}

}  // namespace folio
