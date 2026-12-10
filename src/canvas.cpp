#include "canvas.h"

#include <algorithm>
#include <fstream>

namespace folio {

void Canvas::resize(int width, int height) {
    w_ = std::max(0, width);
    h_ = std::max(0, height);
    px_.assign(static_cast<size_t>(w_) * h_, 0xFFFFFFFFu);
}

void Canvas::clear(uint32_t color) { std::fill(px_.begin(), px_.end(), 0xFF000000u | color); }

void Canvas::fillRect(int x, int y, int w, int h, uint32_t color) {
    const int x0 = std::max(x, 0), y0 = std::max(y, 0);
    const int x1 = std::min(x + w, w_), y1 = std::min(y + h, h_);
    if (x1 <= x0) return;
    for (int row = y0; row < y1; ++row) {
        uint32_t* p = &px_[static_cast<size_t>(row) * w_];
        std::fill(p + x0, p + x1, 0xFF000000u | color);
    }
}

void Canvas::drawBitmap(const Bitmap& bmp, int penX, int baselineY, uint32_t color) {
    const int dstX = penX + bmp.left, dstY = baselineY + bmp.top;
    const int x0 = std::max(0, -dstX), y0 = std::max(0, -dstY);
    const int x1 = std::min(bmp.width, w_ - dstX), y1 = std::min(bmp.height, h_ - dstY);
    if (x1 <= x0) return;
    const uint32_t r = (color >> 16) & 0xFF, g = (color >> 8) & 0xFF, b = color & 0xFF;
    for (int y = y0; y < y1; ++y) {
        const uint8_t* src = &bmp.coverage[static_cast<size_t>(y) * bmp.width];
        uint32_t* dstRow = &px_[static_cast<size_t>(dstY + y) * w_];
        for (int x = x0; x < x1; ++x) {
            const uint32_t a = src[x];
            if (a == 0) continue;
            uint32_t& out = dstRow[dstX + x];
            const uint32_t d = out;
            const uint32_t dr = (d >> 16) & 0xFF, dg = (d >> 8) & 0xFF, db = d & 0xFF;
            // (c * a + d * (255 - a)) / 255, rounded.
            auto mix = [a](uint32_t c, uint32_t under) {
                const uint32_t v = c * a + under * (255 - a) + 127;
                return (v + (v >> 8)) >> 8;
            };
            out = 0xFF000000u | mix(r, dr) << 16 | mix(g, dg) << 8 | mix(b, db);
        }
    }
}

std::vector<uint8_t> Canvas::encodeBmp() const {
    const uint32_t rowBytes = (static_cast<uint32_t>(w_) * 3 + 3) & ~3u;
    const uint32_t imageBytes = rowBytes * static_cast<uint32_t>(h_);
    std::vector<uint8_t> out(54 + imageBytes, 0);
    auto put16 = [&](size_t at, uint32_t v) {
        out[at] = v & 0xFF;
        out[at + 1] = (v >> 8) & 0xFF;
    };
    auto put32 = [&](size_t at, uint32_t v) {
        put16(at, v & 0xFFFF);
        put16(at + 2, v >> 16);
    };
    out[0] = 'B';
    out[1] = 'M';
    put32(2, 54 + imageBytes);
    put32(10, 54);  // where the pixels start
    put32(14, 40);  // size of the info header
    put32(18, static_cast<uint32_t>(w_));
    put32(22, static_cast<uint32_t>(h_));
    put16(26, 1);
    put16(28, 24);
    put32(34, imageBytes);
    put32(38, 3780);  // 96 dots per inch, in dots per metre
    put32(42, 3780);
    // BMP rows run bottom to top, each pixel as blue, green, red.
    for (int y = 0; y < h_; ++y) {
        const uint32_t* src = &px_[static_cast<size_t>(h_ - 1 - y) * w_];
        uint8_t* dst = &out[54 + static_cast<size_t>(y) * rowBytes];
        for (int x = 0; x < w_; ++x) {
            *dst++ = src[x] & 0xFF;
            *dst++ = (src[x] >> 8) & 0xFF;
            *dst++ = (src[x] >> 16) & 0xFF;
        }
    }
    return out;
}

bool Canvas::saveBmp(const std::string& path) const {
    const std::vector<uint8_t> out = encodeBmp();
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
    file.close();
    return !file.fail();
}

}  // namespace folio
