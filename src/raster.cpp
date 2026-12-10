#include "raster.h"

#include <algorithm>
#include <cmath>

namespace folio {

namespace {

constexpr float kMaxSide = 2048.0f;  // largest glyph image, in pixels

struct Vec {
    float x, y;
};

// Exact-area coverage: each edge adds, to every pixel row it crosses, how much
// of each pixel lies to its right. A running sum along the row then gives the
// covered fraction of every pixel, with no supersampling.
class Accumulator {
public:
    Accumulator(int width, int height)
        : w_(width), h_(height), cells_(static_cast<size_t>(width) * height + 2, 0.0f) {}

    void line(Vec p0, Vec p1) {
        if (p0.y == p1.y) return;
        float dir = 1.0f;
        if (p0.y > p1.y) {
            dir = -1.0f;
            std::swap(p0, p1);
        }
        const float dxdy = (p1.x - p0.x) / (p1.y - p0.y);
        float x = p0.x;
        const int yStart = static_cast<int>(p0.y);
        const int yEnd = std::min(h_, static_cast<int>(std::ceil(p1.y)));
        for (int y = yStart; y < yEnd; ++y) {
            float* row = &cells_[static_cast<size_t>(y) * w_];
            const float dy = std::min(static_cast<float>(y + 1), p1.y) -
                             std::max(static_cast<float>(y), p0.y);
            const float xNext = x + dxdy * dy;
            const float d = dy * dir;
            const float x0 = std::min(x, xNext), x1 = std::max(x, xNext);
            const float x0Floor = std::floor(x0);
            const int x0i = static_cast<int>(x0Floor);
            const float x1Ceil = std::ceil(x1);
            const int x1i = static_cast<int>(x1Ceil);
            if (x1i <= x0i + 1) {
                // The edge stays inside one pixel column on this row.
                const float xMid = 0.5f * (x + xNext) - x0Floor;
                row[x0i] += d - d * xMid;
                row[x0i + 1] += d * xMid;
            } else {
                const float s = 1.0f / (x1 - x0);
                const float x0f = x0 - x0Floor;
                const float a0 = 0.5f * s * (1.0f - x0f) * (1.0f - x0f);
                const float x1f = x1 - x1Ceil + 1.0f;
                const float am = 0.5f * s * x1f * x1f;
                row[x0i] += d * a0;
                if (x1i == x0i + 2) {
                    row[x0i + 1] += d * (1.0f - a0 - am);
                } else {
                    const float a1 = s * (1.5f - x0f);
                    row[x0i + 1] += d * (a1 - a0);
                    for (int xi = x0i + 2; xi < x1i - 1; ++xi) row[xi] += d * s;
                    const float a2 = a1 + static_cast<float>(x1i - x0i - 3) * s;
                    row[x1i - 1] += d * (1.0f - a2 - am);
                }
                row[x1i] += d * am;
            }
            x = xNext;
        }
    }

    void quad(Vec p0, Vec p1, Vec p2) {
        const float devX = p0.x - 2.0f * p1.x + p2.x;
        const float devY = p0.y - 2.0f * p1.y + p2.y;
        const float devSq = devX * devX + devY * devY;
        if (devSq < 0.333f) {
            line(p0, p2);
            return;
        }
        // Enough straight pieces to stay within a small fraction of a pixel.
        const int n = 1 + static_cast<int>(std::sqrt(std::sqrt(3.0f * devSq)));
        Vec prev = p0;
        for (int i = 1; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            const float u = 1.0f - t;
            const Vec p{u * u * p0.x + 2.0f * u * t * p1.x + t * t * p2.x,
                        u * u * p0.y + 2.0f * u * t * p1.y + t * t * p2.y};
            line(prev, p);
            prev = p;
        }
        line(prev, p2);
    }

    void finish(std::vector<uint8_t>& out) const {
        out.resize(static_cast<size_t>(w_) * h_);
        for (int y = 0; y < h_; ++y) {
            const float* row = &cells_[static_cast<size_t>(y) * w_];
            float sum = 0.0f;
            for (int x = 0; x < w_; ++x) {
                sum += row[x];
                const float c = std::min(std::fabs(sum), 1.0f);
                out[static_cast<size_t>(y) * w_ + x] = static_cast<uint8_t>(c * 255.0f + 0.5f);
            }
        }
    }

private:
    int w_, h_;
    std::vector<float> cells_;
};

}  // namespace

Bitmap rasterize(const Outline& outline, float scale, float shiftX) {
    Bitmap bmp;
    if (outline.empty() || !(scale > 0.0f)) return bmp;

    // Control points bound their curves, so they bound the whole shape.
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
    auto include = [&](float fx, float fy) {
        const float x = fx * scale + shiftX, y = -fy * scale;
        minX = std::min(minX, x);
        maxX = std::max(maxX, x);
        minY = std::min(minY, y);
        maxY = std::max(maxY, y);
    };
    for (const PathCmd& cmd : outline) {
        include(cmd.x, cmd.y);
        if (cmd.kind == PathCmd::QuadTo) include(cmd.cx, cmd.cy);
    }
    // Also turns away outlines with wild coordinates from a damaged font.
    if (!(maxX - minX < kMaxSide) || !(maxY - minY < kMaxSide)) return bmp;
    if (!(std::fabs(minX) < 1e6f) || !(std::fabs(minY) < 1e6f)) return bmp;

    bmp.left = static_cast<int>(std::floor(minX));
    bmp.top = static_cast<int>(std::floor(minY));
    // An edge on the right-hand boundary still writes into the next column.
    bmp.width = static_cast<int>(std::ceil(maxX)) - bmp.left + 2;
    bmp.height = std::max(1, static_cast<int>(std::ceil(maxY)) - bmp.top);

    Accumulator acc(bmp.width, bmp.height);
    const float maxPx = static_cast<float>(bmp.width - 2);
    const float maxPy = static_cast<float>(bmp.height);
    auto place = [&](float fx, float fy) {
        return Vec{std::clamp(fx * scale + shiftX - static_cast<float>(bmp.left), 0.0f, maxPx),
                   std::clamp(-fy * scale - static_cast<float>(bmp.top), 0.0f, maxPy)};
    };
    Vec pen{0, 0};
    for (const PathCmd& cmd : outline) {
        const Vec to = place(cmd.x, cmd.y);
        if (cmd.kind == PathCmd::LineTo) acc.line(pen, to);
        else if (cmd.kind == PathCmd::QuadTo) acc.quad(pen, place(cmd.cx, cmd.cy), to);
        pen = to;
    }
    acc.finish(bmp.coverage);
    return bmp;
}

}  // namespace folio
