// Checks for everything that works without a window. Run by `ctest`, or
// directly as build/folio_tests; exits non-zero if any check fails.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "canvas.h"
#include "editor.h"
#include "face.h"
#include "font.h"
#include "raster.h"

using namespace folio;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(condition)                                                        \
    do {                                                                        \
        ++checks;                                                               \
        if (!(condition)) {                                                     \
            ++failures;                                                         \
            std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        }                                                                       \
    } while (0)

const char* const kFonts[] = {"DejaVuSans.ttf",      "DejaVuSans-Bold.ttf",  "DejaVuSerif.ttf",
                              "DejaVuSerif-Bold.ttf", "DejaVuSansMono.ttf",   "DejaVuSansMono-Bold.ttf"};

std::string fontPath(const std::string& name) { return std::string(FOLIO_SOURCE_DIR "/fonts/") + name; }

Font loadFont(const std::string& name) {
    Font font;
    std::string error;
    if (!font.load(fontPath(name), error)) {
        ++failures;
        std::printf("FAILED to load %s: %s\n", name.c_str(), error.c_str());
    }
    return font;
}

double area(const Bitmap& bmp) {
    double sum = 0;
    for (uint8_t c : bmp.coverage) sum += c;
    return sum / 255.0;
}

Outline rectangle(float x0, float y0, float x1, float y1) {
    return {{PathCmd::MoveTo, 0, 0, x0, y0},
            {PathCmd::LineTo, 0, 0, x1, y0},
            {PathCmd::LineTo, 0, 0, x1, y1},
            {PathCmd::LineTo, 0, 0, x0, y1},
            {PathCmd::LineTo, 0, 0, x0, y0}};
}

int contourCount(const Outline& outline) {
    int n = 0;
    for (const PathCmd& cmd : outline) n += cmd.kind == PathCmd::MoveTo;
    return n;
}

void testFontFiles() {
    for (const char* name : kFonts) {
        const Font font = loadFont(name);
        CHECK(font.unitsPerEm() == 2048);
        CHECK(font.ascent() > 0 && font.descent() > 0);
        CHECK(font.glyphCount() > 1000);
        // Every printable ASCII character has its own glyph and a width.
        std::vector<bool> used(static_cast<size_t>(font.glyphCount()));
        for (char32_t c = 0x20; c < 0x7F; ++c) {
            const uint16_t g = font.glyphFor(c);
            CHECK(g != 0 && !used[g]);
            used[g] = true;
            CHECK(font.advance(g) > 0);
        }
        CHECK(font.glyphFor(0x10FFFF) == 0);
        CHECK(font.glyphFor(0xE000) == 0);  // private use, not in these fonts

        // Every glyph in the file decodes and draws.
        int broken = 0;
        for (int g = 0; g < font.glyphCount(); ++g) {
            Outline outline;
            if (!font.outline(static_cast<uint16_t>(g), outline)) ++broken;
            const Bitmap bmp = rasterize(outline, 16.0f / 2048.0f, 0.25f);
            if (bmp.coverage.size() != static_cast<size_t>(bmp.width) * bmp.height) ++broken;
        }
        CHECK(broken == 0);
    }

    Font missing;
    std::string error;
    CHECK(!missing.load(fontPath("NoSuchFont.ttf"), error));
    CHECK(!error.empty());
    CHECK(!missing.load(fontPath("LICENSE.txt"), error));
}

void testMetricsAndKerning() {
    const Font serif = loadFont("DejaVuSerif.ttf");
    const Font mono = loadFont("DejaVuSansMono.ttf");
    CHECK(serif.advance(serif.glyphFor(U'i')) < serif.advance(serif.glyphFor(U'W')));
    CHECK(mono.advance(mono.glyphFor(U'i')) == mono.advance(mono.glyphFor(U'W')));
    // "AV" is the classic pair that is pulled together.
    CHECK(serif.kerning(serif.glyphFor(U'A'), serif.glyphFor(U'V')) < 0);
    CHECK(serif.kerning(serif.glyphFor(U'n'), serif.glyphFor(U'n')) == 0);
    CHECK(mono.kerning(mono.glyphFor(U'A'), mono.glyphFor(U'V')) == 0);
}

void testOutlines() {
    const Font serif = loadFont("DejaVuSerif.ttf");
    Outline space, o, e, eAcute;
    CHECK(serif.outline(serif.glyphFor(U' '), space) && space.empty());
    CHECK(serif.outline(serif.glyphFor(U'o'), o));
    CHECK(contourCount(o) == 2);  // outer edge and the hole
    CHECK(serif.outline(serif.glyphFor(U'e'), e));
    // The accented letter is assembled from the letter and the accent.
    CHECK(serif.outline(serif.glyphFor(U'\u00E9'), eAcute));
    CHECK(contourCount(eAcute) == contourCount(e) + 1);

    // A capital I is about as tall as the cap height and sits on the baseline.
    Outline capI;
    CHECK(serif.outline(serif.glyphFor(U'I'), capI));
    const Bitmap bmp = rasterize(capI, 100.0f / 2048.0f);
    CHECK(bmp.height >= 70 && bmp.height <= 76);
    CHECK(bmp.top + bmp.height == 0);
}

void testRasterizer() {
    // A 10 by 10 square covers 100 pixels wherever it is placed.
    const Outline square = rectangle(0, 0, 10, 10);
    const Bitmap whole = rasterize(square, 1.0f);
    CHECK(std::fabs(area(whole) - 100.0) < 0.01);
    CHECK(whole.left == 0 && whole.top == -10 && whole.height == 10);
    CHECK(whole.coverage[0] == 255);

    const Bitmap shifted = rasterize(square, 1.0f, 0.5f);
    CHECK(std::fabs(area(shifted) - 100.0) < 0.5);
    // Half a pixel over: the first and last columns are half covered.
    CHECK(shifted.coverage[0] >= 127 && shifted.coverage[0] <= 128);
    CHECK(shifted.coverage[5] == 255);
    CHECK(shifted.coverage[10] >= 127 && shifted.coverage[10] <= 128);

    // Scaled, and drawn in the other direction.
    const Outline reversed = {{PathCmd::MoveTo, 0, 0, 0, 0},
                              {PathCmd::LineTo, 0, 0, 0, 10},
                              {PathCmd::LineTo, 0, 0, 10, 10},
                              {PathCmd::LineTo, 0, 0, 10, 0},
                              {PathCmd::LineTo, 0, 0, 0, 0}};
    CHECK(std::fabs(area(rasterize(reversed, 2.5f)) - 625.0) < 0.01);

    // A right triangle with slanted edge: half the square.
    const Outline triangle = {{PathCmd::MoveTo, 0, 0, 0, 0},
                              {PathCmd::LineTo, 0, 0, 20, 0},
                              {PathCmd::LineTo, 0, 0, 0, 20},
                              {PathCmd::LineTo, 0, 0, 0, 0}};
    CHECK(std::fabs(area(rasterize(triangle, 1.0f, 0.25f)) - 200.0) < 0.5);

    // A circle made of four curves, radius 50: area close to pi r squared.
    const float r = 50, k = r * 0.41421356f;  // tan(22.5 degrees)
    const float m = r * 0.70710678f;
    const Outline circle = {{PathCmd::MoveTo, 0, 0, r, 0},  {PathCmd::QuadTo, r, k, m, m},
                            {PathCmd::QuadTo, k, r, 0, r},  {PathCmd::QuadTo, -k, r, -m, m},
                            {PathCmd::QuadTo, -r, k, -r, 0}, {PathCmd::QuadTo, -r, -k, -m, -m},
                            {PathCmd::QuadTo, -k, -r, 0, -r}, {PathCmd::QuadTo, k, -r, m, -m},
                            {PathCmd::QuadTo, r, -k, r, 0}};
    const double circleArea = area(rasterize(circle, 1.0f));
    CHECK(std::fabs(circleArea - 3.14159265 * r * r) < 0.01 * 3.14159265 * r * r);

    // A letter keeps its weight when moved by part of a pixel.
    const Font serif = loadFont("DejaVuSerif.ttf");
    Outline g;
    serif.outline(serif.glyphFor(U'g'), g);
    const double base = area(rasterize(g, 16.0f / 2048.0f));
    CHECK(base > 20);
    for (float shift : {0.25f, 0.5f, 0.75f}) {
        CHECK(std::fabs(area(rasterize(g, 16.0f / 2048.0f, shift)) - base) < 0.02 * base);
    }

    CHECK(rasterize({}, 1.0f).coverage.empty());
    CHECK(rasterize(rectangle(0, 0, 1e7f, 1e7f), 1.0f).coverage.empty());
}

// Damaged files must be refused or read safely, never crash.
void testDamagedFonts() {
    std::ifstream in(fontPath("DejaVuSans.ttf"), std::ios::binary);
    const std::vector<uint8_t> good{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    CHECK(good.size() > 100000);

    auto exercise = [](const std::vector<uint8_t>& bytes) {
        Font font;
        std::string error;
        if (!font.loadBytes(bytes, "damaged", error)) return false;
        for (char32_t c = 0x20; c < 0x250; ++c) {
            const uint16_t g = font.glyphFor(c);
            font.advance(g);
            font.kerning(g, font.glyphFor(U'A'));
            Outline outline;
            font.outline(g, outline);
            rasterize(outline, 16.0f / static_cast<float>(font.unitsPerEm()));
        }
        return true;
    };

    CHECK(exercise(good));
    for (size_t keep : {size_t{0}, size_t{3}, size_t{12}, size_t{200}, size_t{5000}, good.size() / 2,
                        good.size() - 1}) {
        exercise(std::vector<uint8_t>(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(keep)));
    }
    CHECK(!exercise({}));
    CHECK(!exercise(std::vector<uint8_t>(good.begin(), good.begin() + 200)));

    uint32_t seed = 12345;
    auto next = [&seed] {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8;
    };
    for (int round = 0; round < 300; ++round) {
        std::vector<uint8_t> bad = good;
        // Half the rounds aim at the table list at the front of the file.
        const size_t span = round % 2 ? bad.size() : 400;
        for (int i = 0; i < 1 + round % 40; ++i) bad[next() % span] = static_cast<uint8_t>(next());
        exercise(bad);
    }
}

void testCanvas() {
    Canvas canvas;
    canvas.resize(8, 6);
    canvas.clear(0xFFFFFF);
    CHECK(canvas.pixels()[0] == 0xFFFFFFFFu);

    Bitmap bmp;
    bmp.width = 2;
    bmp.height = 1;
    bmp.coverage = {255, 128};
    canvas.drawBitmap(bmp, 3, 2, 0x000000);
    CHECK(canvas.pixels()[2 * 8 + 3] == 0xFF000000u);
    CHECK(canvas.pixels()[2 * 8 + 4] == 0xFF7F7F7Fu);
    CHECK(canvas.pixels()[2 * 8 + 5] == 0xFFFFFFFFu);

    // Partly or wholly off every edge.
    Bitmap block;
    block.width = 4;
    block.height = 4;
    block.coverage.assign(16, 255);
    for (int x : {-10, -2, 6, 20}) {
        for (int y : {-10, -2, 4, 20}) canvas.drawBitmap(block, x, y, 0x336699);
    }
    CHECK(canvas.pixels()[0] == 0xFF336699u);
    CHECK(canvas.pixels()[5 * 8 + 7] == 0xFF336699u);
    canvas.fillRect(-5, -5, 100, 100, 0x102030);
    CHECK(canvas.pixels()[5 * 8 + 7] == 0xFF102030u);
    canvas.fillRect(50, 2, 5, 5, 0xFFFFFF);

    canvas.pixels()[0] = 0xFFAABBCCu;  // top-left
    const std::vector<uint8_t> file = canvas.encodeBmp();
    CHECK(file.size() == 54 + 6 * 24);
    CHECK(file[0] == 'B' && file[1] == 'M' && file[18] == 8 && file[22] == 6 && file[28] == 24);
    // Rows are stored bottom first, pixels as blue, green, red.
    const size_t topRow = 54 + 5 * 24;
    CHECK(file[topRow] == 0xCC && file[topRow + 1] == 0xBB && file[topRow + 2] == 0xAA);
}

void testUtf8() {
    CHECK(decodeUtf8("abc") == U"abc");
    CHECK(decodeUtf8("caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x99\x82") == U"caf\u00E9 \u20AC \U0001F642");
    CHECK(decodeUtf8("a\xFFz") == U"a\uFFFDz");
    CHECK(decodeUtf8("a\xC3") == U"a\uFFFD");          // cut off
    CHECK(decodeUtf8("\xC0\x80") == U"\uFFFD");         // long spelling of zero
    CHECK(decodeUtf8("\xED\xA0\x80") == U"\uFFFD");     // surrogate
    CHECK(decodeUtf8("\xE2\x82z") == U"\uFFFDz");
    CHECK(decodeUtf8("").empty());

    const std::string mixed = "caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x99\x82 z";
    CHECK(encodeUtf8(decodeUtf8(mixed)) == mixed);
    CHECK(encodeUtf8(U"\x7F\u0080\u07FF\u0800\uFFFF\U00010000\U0010FFFF") ==
          "\x7F\xC2\x80\xDF\xBF\xE0\xA0\x80\xEF\xBF\xBF\xF0\x90\x80\x80\xF4\x8F\xBF\xBF");
    const char32_t bad[] = {0xD800, 0x110000};
    CHECK(encodeUtf8(std::u32string_view(bad, 2)) == "\xEF\xBF\xBD\xEF\xBF\xBD");
    CHECK(encodeUtf8(U"").empty());
}

void testDump() {
    using Move = Editor::Move;
    const Font serif = loadFont("DejaVuSerif.ttf");
    Face face(serif, 16);
    Editor ed(face);
    ed.setViewSize(900, 640);
    CHECK(ed.dump() == "caret 0\nselection none\nlines 1\n\n");

    ed.insert(U"Dear Ms. Avery, thank you.\nRegards, Mae");
    CHECK(ed.dump() == "caret 39\nselection none\nlines 2\nDear Ms. Avery, thank you.\nRegards, Mae\n");

    // The word "Avery", selected forwards and then backwards.
    ed.move(Move::TextStart);
    for (int i = 0; i < 3; ++i) ed.move(Move::WordRight);
    ed.move(Move::WordRight, true);
    CHECK(ed.dump() == "caret 14\nselection 9 14\nselected \"Avery\"\nlines 2\n"
                       "Dear Ms. Avery, thank you.\nRegards, Mae\n");
    ed.move(Move::Right);
    ed.move(Move::WordLeft, true);
    CHECK(ed.dump() == "caret 9\nselection 9 14\nselected \"Avery\"\nlines 2\n"
                       "Dear Ms. Avery, thank you.\nRegards, Mae\n");

    // A selection across a line break stays on one line of the dump, and a
    // text ending in a line break has an empty last line.
    Editor odd(face);
    odd.setViewSize(900, 640);
    odd.insert(U"a\tb \"q\" c:\\d\ncaf\u00E9\n");
    odd.move(Move::TextStart, true);
    CHECK(odd.dump() == "caret 0\nselection 0 18\nselected \"a\\tb \\\"q\\\" c:\\\\d\\ncaf\xC3\xA9\\n\"\n"
                        "lines 3\na\tb \"q\" c:\\d\ncaf\xC3\xA9\n\n");
}

void testEditing() {
    const Font serif = loadFont("DejaVuSerif.ttf");
    Face face(serif, 16);
    CHECK(face.ascent() == 15 && face.descent() == 4 && face.lineHeight() == 19);

    Editor ed(face);
    ed.setViewSize(900, 640);
    CHECK(ed.lineCount() == 1 && ed.caret() == 0);
    ed.backspace();
    ed.deleteForward();
    ed.move(Editor::Move::Left);
    ed.move(Editor::Move::Up);
    CHECK(ed.text().empty() && ed.caret() == 0);

    ed.insertUtf8("Hello");
    ed.insertUtf8(" world");
    CHECK(ed.text() == U"Hello world" && ed.caret() == 11);
    ed.backspace();
    CHECK(ed.text() == U"Hello worl" && ed.caret() == 10);
    ed.move(Editor::Move::LineStart);
    CHECK(ed.caret() == 0);
    ed.deleteForward();
    ed.insert(U"J");
    CHECK(ed.text() == U"Jello worl" && ed.caret() == 1);
    ed.move(Editor::Move::Right);
    ed.move(Editor::Move::Right);
    ed.move(Editor::Move::Left);
    CHECK(ed.caret() == 2);
    ed.move(Editor::Move::LineEnd);
    CHECK(ed.caret() == 10);

    // Line breaks, and what gets filtered out of pasted-in text.
    ed.insert(U"\r\nsecond\rthird\x07\x7F\n");
    CHECK(ed.text() == U"Jello worl\nsecond\nthird\n");
    CHECK(ed.lineCount() == 4 && ed.caretLine() == 3);
    ed.move(Editor::Move::Up);
    CHECK(ed.caretLine() == 2 && ed.caret() == 18);
    ed.move(Editor::Move::LineEnd);
    ed.move(Editor::Move::Up);
    ed.move(Editor::Move::Up);
    CHECK(ed.caretLine() == 0);
    ed.move(Editor::Move::Down);
    ed.move(Editor::Move::Down);
    CHECK(ed.caret() == 23);  // back at the end of "third", the column it left from
    ed.move(Editor::Move::TextStart);
    CHECK(ed.caret() == 0);
    ed.move(Editor::Move::TextEnd);
    CHECK(ed.caret() == ed.text().size());

    // Clicking: left of the text, in the middle of a line, below everything.
    ed.click(0, 45);
    CHECK(ed.caret() == 0);
    ed.click(895, 40 + 19 + 5);
    CHECK(ed.caret() == 17);  // end of "second"
    ed.click(300, 600);
    CHECK(ed.caret() == ed.text().size());
    ed.click(40 + static_cast<int>(face.advance(U'J')) + 1, 30);
    CHECK(ed.caret() == 1);
}

void testSelection() {
    using Move = Editor::Move;
    const Font serif = loadFont("DejaVuSerif.ttf");
    Face face(serif, 16);
    Editor ed(face);
    ed.setViewSize(900, 640);
    ed.insert(U"one two three");
    CHECK(!ed.hasSelection());

    // Shift+Left selects backwards from the caret; Shift+Right gives it back.
    for (int i = 0; i < 5; ++i) ed.move(Move::Left, true);
    CHECK(ed.hasSelection() && ed.selectionStart() == 8 && ed.selectionEnd() == 13 && ed.caret() == 8);
    ed.move(Move::Right, true);
    CHECK(ed.selectionStart() == 9 && ed.selectionEnd() == 13);
    ed.move(Move::Left, true);

    // Typing replaces what is selected.
    ed.insert(U"3");
    CHECK(ed.text() == U"one two 3" && ed.caret() == 9 && !ed.hasSelection());

    // Without Shift, Left and Right drop the selection at its two ends.
    ed.move(Move::LineStart);
    for (int i = 0; i < 3; ++i) ed.move(Move::Right, true);
    CHECK(ed.selectionStart() == 0 && ed.selectionEnd() == 3 && ed.caret() == 3);
    ed.move(Move::Left);
    CHECK(ed.caret() == 0 && !ed.hasSelection());
    for (int i = 0; i < 3; ++i) ed.move(Move::Right, true);
    ed.move(Move::Right);
    CHECK(ed.caret() == 3 && !ed.hasSelection());

    // Backspace and Delete remove the selection and nothing more.
    ed.move(Move::LineStart, true);
    CHECK(ed.selectionStart() == 0 && ed.selectionEnd() == 3 && ed.caret() == 0);
    ed.backspace();
    CHECK(ed.text() == U" two 3" && ed.caret() == 0 && !ed.hasSelection());
    ed.move(Move::Right, true);
    ed.deleteForward();
    CHECK(ed.text() == U"two 3" && ed.caret() == 0 && !ed.hasSelection());
    ed.backspace();
    CHECK(ed.text() == U"two 3");

    // Characters that are filtered out do not eat the selection.
    ed.move(Move::LineEnd, true);
    CHECK(ed.selectionStart() == 0 && ed.selectionEnd() == 5);
    ed.insert(U"\x07");
    CHECK(ed.text() == U"two 3" && ed.hasSelection());

    // Across lines, keeping the column that Up and Down started from.
    ed.insert(U"a\nbb\nccc");
    CHECK(ed.text() == U"a\nbb\nccc" && ed.caret() == 8);
    ed.move(Move::Up, true);
    CHECK(ed.selectionStart() == 4 && ed.selectionEnd() == 8);
    ed.move(Move::Up, true);
    CHECK(ed.selectionStart() == 1 && ed.selectionEnd() == 8);
    ed.move(Move::Up, true);  // already on the first line
    CHECK(ed.selectionStart() == 1 && ed.selectionEnd() == 8);
    ed.move(Move::Down, true);
    ed.move(Move::Down, true);
    CHECK(ed.caret() == 8 && !ed.hasSelection());
    ed.move(Move::TextStart, true);
    CHECK(ed.selectionStart() == 0 && ed.selectionEnd() == 8 && ed.caret() == 0);

    // The highlight: behind the text, with a sliver for each selected line
    // break, and nothing after the last line.
    Canvas canvas;
    canvas.resize(900, 640);
    ed.draw(canvas, true);
    const uint32_t highlight = 0xFFB3D7FFu, paper = 0xFFFFFFFFu;
    auto pixel = [&canvas](float x, int y) { return canvas.pixels()[y * 900 + static_cast<int>(x)]; };
    const float a = face.advance(U'a'), c = face.advance(U'c');
    CHECK(pixel(40, 40) == 0xFF000000u);  // the caret, at the end that moved last
    CHECK(pixel(41, 40) == highlight);
    CHECK(pixel(40 + a + 2, 41) == highlight);       // the line break after "a"
    CHECK(pixel(40 + a + 12, 41) == paper);
    CHECK(pixel(40, 40 + 3 * 19 - 1) == highlight);  // bottom row of "ccc"
    CHECK(pixel(40, 40 + 3 * 19) == paper);
    CHECK(pixel(40 + 3 * c + 2, 40 + 2 * 19 + 1) == paper);
    CHECK(pixel(39, 50) == paper);

    // Down without Shift sets off from the end of the selection, Up from its start.
    ed.move(Move::Down);
    CHECK(ed.caret() == 8 && !ed.hasSelection());
    ed.move(Move::Up, true);
    CHECK(ed.selectionStart() == 4 && ed.selectionEnd() == 8);
    ed.move(Move::Up);
    CHECK(ed.caret() == 1 && !ed.hasSelection());
    ed.draw(canvas, false);
    CHECK(pixel(40, 40) == paper);

    // Shift+click selects from the caret to the click; a plain click drops it.
    ed.click(0, 45);
    ed.click(895, 40 + 2 * 19 + 5, true);
    CHECK(ed.selectionStart() == 0 && ed.selectionEnd() == 8 && ed.caret() == 8);
    ed.click(0, 45);
    CHECK(ed.caret() == 0 && !ed.hasSelection());

    // Dragging: press at one place, then the selection follows the pointer,
    // forwards or backwards, and past the ends of lines and of the text.
    const float cWidth = face.advance(U'c');
    ed.click(40 + static_cast<int>(a) + 1, 45);  // press after "a" on the first line
    CHECK(ed.caret() == 1 && !ed.hasSelection());
    ed.dragTo(40 + static_cast<int>(a) + 2, 46);  // a pixel of wobble selects nothing
    CHECK(!ed.hasSelection());
    ed.dragTo(40 + static_cast<int>(2 * cWidth) + 1, 40 + 2 * 19 + 5);
    CHECK(ed.selectionStart() == 1 && ed.selectionEnd() == 7 && ed.caret() == 7);
    ed.dragTo(5000, 5000);
    CHECK(ed.selectionStart() == 1 && ed.selectionEnd() == 8);
    ed.dragTo(-50, 45);
    CHECK(ed.selectionStart() == 0 && ed.selectionEnd() == 1 && ed.caret() == 0);
    ed.dragTo(40 + static_cast<int>(a) + 1, 45);  // back where it started
    CHECK(!ed.hasSelection());
    ed.dragTo(300, -500);
    CHECK(!ed.hasSelection() && ed.caret() == 1);  // above the text counts as the first line
    ed.dragTo(300, 40 + 19 + 5);
    CHECK(ed.selectionStart() == 1 && ed.selectionEnd() == 4);
    ed.click(0, 45);
    CHECK(!ed.hasSelection());

    // Holding the pointer below a short window scrolls a step at a time to
    // the end of the text, and above it scrolls back, selecting on the way.
    Editor tall(face);
    tall.setViewSize(300, 120);
    for (int i = 0; i < 30; ++i) tall.insert(U"line\n");
    tall.move(Move::TextStart);
    tall.click(40, 45);
    int steps = 0;
    size_t last = 1000;
    while (tall.topLine() != last && steps < 100) {
        last = tall.topLine();
        tall.dragTo(60, 130);
        ++steps;
    }
    CHECK(steps > 10 && steps < 100);
    CHECK(tall.caret() == tall.text().size() && tall.selectionStart() == 0);
    CHECK(tall.topLine() == 31 - 3);  // three lines fit above the bottom margin
    tall.dragTo(40, -10);
    CHECK(tall.topLine() == last - 1);
    for (int i = 0; i < 100; ++i) tall.dragTo(40, -10);
    CHECK(tall.topLine() == 0 && !tall.hasSelection());

    // Select everything and type over it.
    ed.move(Move::TextEnd, true);
    ed.insert(U"\n");
    CHECK(ed.text() == U"\n" && ed.caret() == 1 && ed.lineCount() == 2);
}

// The text with a bar at every place Ctrl+Right (or Ctrl+Left, from the end)
// stops on its way through it.
std::u32string wordStops(Face& face, const std::u32string& text, bool forward) {
    Editor ed(face);
    ed.setViewSize(900, 640);
    ed.insert(text);
    std::vector<size_t> stops;
    if (forward) ed.move(Editor::Move::TextStart);
    for (;;) {
        const size_t before = ed.caret();
        ed.move(forward ? Editor::Move::WordRight : Editor::Move::WordLeft);
        if (ed.caret() == before) break;
        stops.push_back(ed.caret());
    }
    std::u32string marked;
    for (size_t i = 0; i <= text.size(); ++i) {
        for (size_t stop : stops) {
            if (stop == i) marked += U'|';
        }
        if (i < text.size()) marked += text[i] == U'\n' ? U'/' : text[i];
    }
    return marked;
}

void testWordMoves() {
    using Move = Editor::Move;
    const Font serif = loadFont("DejaVuSerif.ttf");
    Face face(serif, 16);

    // Punctuation is a stop of its own, before it; the spaces after a word or
    // a punctuation mark are skipped.
    CHECK(wordStops(face, U"Dear Ms. Avery, thank you.", true) == U"Dear |Ms|. |Avery|, |thank |you|.|");
    CHECK(wordStops(face, U"Dear Ms. Avery, thank you.", false) == U"|Dear |Ms|. |Avery|, |thank |you|.");
    // Marks that sit together are one stop.
    CHECK(wordStops(face, U"\"Yes,\" she said... (really?)", true) ==
          U"\"|Yes|,\" |she |said|... |(|really|?)|");
    CHECK(wordStops(face, U"\"Yes,\" she said... (really?)", false) ==
          U"|\"|Yes|,\" |she |said|... |(|really|?)");
    // Numbers and words with an apostrophe stay whole.
    CHECK(wordStops(face, U"It isn't 1,250.50, it's 3.5.", true) == U"It |isn't |1,250.50|, |it's |3.5|.|");
    CHECK(wordStops(face, U"It isn\u2019t 1,250.50, it's 3.5.", false) ==
          U"|It |isn\u2019t |1,250.50|, |it's |3.5|.");
    CHECK(wordStops(face, U"'quoted' a,b 5, 6. x.y", true) == U"'|quoted|' |a|,|b |5|, |6|. |x|.|y|");
    // Accented letters are letters; dashes and currency signs are not.
    CHECK(wordStops(face, U"caf\u00E9 na\u00EFve \u2014 \u20AC5 co-op", true) ==
          U"caf\u00E9 |na\u00EFve |\u2014 |\u20AC|5 |co|-|op|");
    // Several spaces, tabs and non-breaking spaces count as one gap.
    CHECK(wordStops(face, U"a   b\t\tc\u00A0d  ", true) == U"a   |b\t\t|c\u00A0|d  |");
    CHECK(wordStops(face, U"  a   b  ", false) == U"|  |a   |b  ");
    // The end of a line is a stop, then the start of the next line.
    CHECK(wordStops(face, U"one two.\n\n  three\nfour", true) == U"one |two|.|/|/|  |three|/|four|");
    CHECK(wordStops(face, U"one two.\n\n  three\nfour", false) == U"|one |two|.|/|/|  |three|/|four");
    CHECK(wordStops(face, U"", true).empty());

    // From the middle of a word: to its end going right, its start going left.
    Editor ed(face);
    ed.setViewSize(900, 640);
    ed.insert(U"alpha, beta");
    ed.move(Move::TextStart);
    ed.move(Move::Right);
    ed.move(Move::Right);
    ed.move(Move::WordRight);
    CHECK(ed.caret() == 5);
    ed.move(Move::Left);
    ed.move(Move::WordLeft);
    CHECK(ed.caret() == 0);

    // With Shift the selection grows a word at a time; without, it is dropped
    // and the caret moves on from where it was.
    ed.move(Move::WordRight, true);
    ed.move(Move::WordRight, true);
    CHECK(ed.selectionStart() == 0 && ed.selectionEnd() == 7 && ed.caret() == 7);
    ed.move(Move::WordLeft, true);
    CHECK(ed.selectionStart() == 0 && ed.selectionEnd() == 5);
    ed.move(Move::WordRight);
    CHECK(ed.caret() == 7 && !ed.hasSelection());
    ed.move(Move::TextEnd);
    ed.move(Move::WordLeft, true);
    ed.insert(U"gamma");
    CHECK(ed.text() == U"alpha, gamma");

    // A word that starts a wrapped line: the caret shows on that line.
    Editor narrow(face);
    narrow.setViewSize(300, 400);
    std::u32string words;
    for (int i = 0; i < 12; ++i) words += U"word ";
    narrow.insert(words);
    narrow.move(Move::TextStart);
    size_t line = 0;
    for (int i = 0; i < 11; ++i) {
        narrow.move(Move::WordRight);
        const size_t stop = static_cast<size_t>(5 * (i + 1));
        CHECK(narrow.caret() == stop);
        if (narrow.caretLine() > line) {
            line = narrow.caretLine();
            narrow.move(Move::LineStart);  // already there
            CHECK(narrow.caret() == stop && narrow.caretLine() == line);
        }
    }
    CHECK(line == 2);
}

void testDoubleClick() {
    using Move = Editor::Move;
    // The fixed-width font puts character k at a known place.
    const Font mono = loadFont("DejaVuSansMono.ttf");
    Face face(mono, 16);
    const float w = face.advance(U'x');
    auto xOf = [w](float k) { return 40 + static_cast<int>(k * w); };
    const int y0 = 45, y1 = 45 + face.lineHeight(), y2 = y1 + face.lineHeight();

    Editor ed(face);
    ed.setViewSize(900, 640);
    //          0         1         2         3         4
    //          012345678901234567890123456789012345678901234567
    ed.insert(U"Dear Ms. Avery, thank you. It isn't 1,250.50 now\n\nlast line");
    auto selects = [&ed](size_t start, size_t end) {
        return ed.selectionStart() == start && ed.selectionEnd() == end && ed.caret() == end &&
               (start == end) == !ed.hasSelection();
    };

    // Anywhere on the word, edge to edge, and never the comma after it.
    ed.doubleClick(xOf(11.5f), y0);
    CHECK(selects(9, 14));
    ed.doubleClick(xOf(9.05f), y0);
    CHECK(selects(9, 14));
    ed.doubleClick(xOf(13.95f), y0);
    CHECK(selects(9, 14));
    CHECK(ed.dump() == "caret 14\nselection 9 14\nselected \"Avery\"\nlines 3\n"
                       "Dear Ms. Avery, thank you. It isn't 1,250.50 now\n\nlast line\n");
    // The comma, the full stop and the space are selected on their own.
    ed.doubleClick(xOf(14.5f), y0);
    CHECK(selects(14, 15));
    ed.doubleClick(xOf(15.5f), y0);
    CHECK(selects(15, 16));
    ed.doubleClick(xOf(7.5f), y0);
    CHECK(selects(7, 8));
    ed.doubleClick(xOf(5.5f), y0);
    CHECK(selects(5, 7));
    // Apostrophes and numbers hold together, as they do for Ctrl+Right.
    ed.doubleClick(xOf(33.5f), y0);
    CHECK(selects(30, 35));
    ed.doubleClick(xOf(37.5f), y0);
    CHECK(selects(36, 44));
    // Beside the line: its first or last word. Below the text: the last line.
    ed.doubleClick(5, y0);
    CHECK(selects(0, 4));
    ed.doubleClick(880, y0);
    CHECK(selects(45, 48));
    ed.doubleClick(xOf(6.5f), 600);
    CHECK(selects(55, 59));
    // An empty line has nothing to select.
    ed.doubleClick(xOf(3.5f), y1);
    CHECK(selects(49, 49));

    // Dragging after a double-click takes whole words, in either direction,
    // and keeps the word that was double-clicked.
    ed.doubleClick(xOf(17.5f), y0);
    CHECK(selects(16, 21));
    ed.dragTo(xOf(17.9f), y0 + 2);
    CHECK(selects(16, 21));
    ed.dragTo(xOf(23.5f), y0);
    CHECK(selects(16, 25));
    ed.dragTo(xOf(25.5f), y0);
    CHECK(selects(16, 26));
    ed.dragTo(xOf(21.5f), y0);
    CHECK(selects(16, 22));
    ed.dragTo(xOf(10.5f), y0);
    CHECK(ed.selectionStart() == 9 && ed.selectionEnd() == 21 && ed.caret() == 9);
    ed.dragTo(xOf(14.5f), y0);
    CHECK(ed.selectionStart() == 14 && ed.selectionEnd() == 21 && ed.caret() == 14);
    ed.dragTo(xOf(2.5f), y2);
    CHECK(selects(16, 54));
    ed.dragTo(xOf(2.5f), y1);
    CHECK(selects(16, 49));

    // A plain click or a key goes back to dragging by the character.
    ed.click(xOf(17), y0);
    ed.dragTo(xOf(23.4f), y0);
    CHECK(selects(17, 23));
    ed.doubleClick(xOf(17.5f), y0);
    ed.move(Move::Right);
    ed.dragTo(xOf(23.4f), y0);
    CHECK(selects(21, 23));

    // Typing replaces the double-clicked word and leaves the comma alone.
    ed.doubleClick(xOf(11.5f), y0);
    ed.insert(U"Brown");
    CHECK(ed.text().substr(0, 16) == U"Dear Ms. Brown, ");
    ed.dragTo(xOf(2.5f), y0);  // the button is still down: by the character again
    CHECK(ed.selectionStart() == 2 && ed.selectionEnd() == 14);

    // On wrapped lines: a word at the start of the second line, and the space
    // that hangs off the end of the first, with the caret staying on its line.
    Editor narrow(face);
    narrow.setViewSize(300, 400);
    std::u32string words;
    for (int i = 0; i < 12; ++i) words += U"word ";
    narrow.insert(words);
    narrow.move(Move::TextEnd);
    narrow.move(Move::TextStart);
    narrow.move(Move::Down);
    const size_t second = narrow.caret();  // start of the second line
    CHECK(second > 0 && second % 5 == 0);
    narrow.doubleClick(xOf(1.5f), y1);
    CHECK(narrow.selectionStart() == second && narrow.selectionEnd() == second + 4 && narrow.caretLine() == 1);
    narrow.doubleClick(295, y0);
    CHECK(narrow.selectionStart() == second - 1 && narrow.selectionEnd() == second && narrow.caretLine() == 0);
}

void testPageKeys() {
    using Move = Editor::Move;
    const Font mono = loadFont("DejaVuSansMono.ttf");
    Face face(mono, 16);
    const int lh = face.lineHeight();
    Editor ed(face);
    ed.setViewSize(900, 640);
    const int rows = 640 / lh - 1;  // a page: what fits, less one line
    CHECK(rows > 20);

    // 100 lines, "line 000" to "line 099", each 9 characters with its break.
    std::u32string text;
    for (int i = 0; i < 100; ++i) {
        text += U"line 0";
        text += static_cast<char32_t>(U'0' + i / 10);
        text += static_cast<char32_t>(U'0' + i % 10);
        if (i < 99) text += U'\n';
    }
    ed.insert(text);
    const size_t bottom = 100 - (640 - 12 - 40) / lh;  // top line when scrolled to the end
    auto lineOf = [&ed] { return static_cast<int>(ed.caret() / 9); };
    auto columnOf = [&ed] { return static_cast<int>(ed.caret() % 9); };
    // Which line of the window the caret is on, counting from the top one.
    auto row = [&] { return lineOf() - static_cast<int>(ed.topLine()); };
    const size_t page = static_cast<size_t>(rows);

    ed.move(Move::TextStart);
    for (int i = 0; i < 3; ++i) ed.move(Move::Right);
    CHECK(ed.topLine() == 0 && row() == 0);

    // Each press moves the caret a page of lines and the view with it, so
    // the caret stays on the same line of the window, in the same column.
    ed.move(Move::PageDown);
    CHECK(lineOf() == rows && columnOf() == 3 && ed.topLine() == page && row() == 0);
    ed.move(Move::PageDown);
    CHECK(lineOf() == 2 * rows && columnOf() == 3 && ed.topLine() == 2 * page && row() == 0);
    ed.move(Move::PageUp);
    CHECK(lineOf() == rows && columnOf() == 3 && ed.topLine() == page);
    ed.move(Move::PageDown);

    // Near the end the view stops at the bottom and the caret goes on: to
    // the last line, then to the end of the text.
    ed.move(Move::PageDown);
    CHECK(lineOf() == 3 * rows && ed.topLine() == bottom);
    ed.move(Move::PageDown);
    CHECK(lineOf() == 99 && columnOf() == 3 && ed.topLine() == bottom);
    ed.move(Move::PageDown);
    CHECK(ed.caret() == ed.text().size() && ed.topLine() == bottom);
    ed.move(Move::PageDown);
    CHECK(ed.caret() == ed.text().size());

    // And the same going back up.
    ed.move(Move::PageUp);
    CHECK(lineOf() == 99 - rows && columnOf() == 8 && ed.topLine() == bottom - page);
    for (int i = 0; i < 3; ++i) ed.move(Move::PageUp);
    CHECK(lineOf() == 0 && columnOf() == 8 && ed.topLine() == 0);
    ed.move(Move::PageUp);
    CHECK(ed.caret() == 0);
    ed.move(Move::PageUp);
    CHECK(ed.caret() == 0 && ed.topLine() == 0);

    // With Shift the selection grows by a page; without, it is dropped and
    // the page is counted from its far end.
    ed.move(Move::PageDown, true);
    CHECK(ed.selectionStart() == 0 && ed.selectionEnd() == static_cast<size_t>(9 * rows) && lineOf() == rows);
    ed.move(Move::PageDown, true);
    CHECK(ed.selectionStart() == 0 && ed.selectionEnd() == static_cast<size_t>(18 * rows));
    ed.move(Move::PageUp, true);
    CHECK(ed.selectionEnd() == static_cast<size_t>(9 * rows));
    ed.move(Move::PageDown);
    CHECK(!ed.hasSelection() && lineOf() == 2 * rows);
    ed.move(Move::PageUp, true);
    ed.move(Move::PageUp);
    CHECK(!ed.hasSelection() && lineOf() == 0);

    // The caret keeps its line of the window from the middle of it too.
    ed.move(Move::TextStart);
    for (int i = 0; i < 10; ++i) ed.move(Move::Down);
    CHECK(row() == 10);
    ed.move(Move::PageDown);
    CHECK(lineOf() == 10 + rows && row() == 10);

    // A window too short for two lines still moves a line at a time.
    ed.setViewSize(900, 30);
    ed.move(Move::TextStart);
    ed.move(Move::PageDown);
    CHECK(lineOf() == 1);
    ed.move(Move::PageUp);
    CHECK(lineOf() == 0);

    // Wrapped lines count as lines.
    Editor narrow(face);
    narrow.setViewSize(300, 12 + 4 * lh);  // room for four lines once scrolled
    std::u32string words;
    for (int i = 0; i < 60; ++i) words += U"word ";
    narrow.insert(words);
    CHECK(narrow.lineCount() > 10);
    narrow.move(Move::TextStart);
    narrow.move(Move::PageDown);
    CHECK(narrow.caretLine() == 3);
    narrow.move(Move::PageDown);
    CHECK(narrow.caretLine() == 6);

    // An empty text has nowhere to go.
    Editor empty(face);
    empty.setViewSize(900, 640);
    empty.move(Move::PageDown);
    empty.move(Move::PageUp, true);
    CHECK(empty.caret() == 0 && !empty.hasSelection());
}

void testWrapping() {
    const Font serif = loadFont("DejaVuSerif.ttf");
    Face face(serif, 16);
    Editor ed(face);
    ed.setViewSize(300, 400);  // 220 pixels of room for text

    std::u32string words;
    for (int i = 0; i < 40; ++i) words += U"word ";
    ed.insert(words);
    const size_t narrowLines = ed.lineCount();
    CHECK(narrowLines > 5);
    CHECK(ed.caretLine() == narrowLines - 1);

    // Lines break only after a space, so each one starts with "word".
    ed.move(Editor::Move::TextStart);
    for (size_t line = 0; line + 1 < narrowLines; ++line) {
        CHECK(ed.caretLine() == line);
        CHECK(ed.caret() % 5 == 0);
        const size_t start = ed.caret();
        ed.move(Editor::Move::LineEnd);
        CHECK(ed.caretLine() == line);  // End stays on the line it was pressed on
        CHECK(ed.caret() > start && ed.caret() % 5 == 0);
        ed.move(Editor::Move::LineStart);
        CHECK(ed.caret() == start);
        ed.move(Editor::Move::Down);
    }

    ed.setViewSize(600, 400);
    CHECK(ed.lineCount() < narrowLines && ed.lineCount() > 1);
    ed.setViewSize(4000, 400);
    CHECK(ed.lineCount() == 1);

    // A word too long for the line is split wherever it runs out of room.
    Editor longWord(face);
    longWord.setViewSize(300, 400);
    longWord.insert(std::u32string(100, U'm'));
    CHECK(longWord.lineCount() > 3);
    longWord.setViewSize(1, 400);  // absurdly narrow: one letter a line, no hang
    CHECK(longWord.lineCount() == 100);

    // The view follows the caret: to the very bottom, back to the very top,
    // and just far enough for lines in between.
    Canvas canvas;
    canvas.resize(300, 120);
    ed.setViewSize(300, 120);
    // The view scrolls by whole lines. Three lines fit above the bottom
    // margin of this window, five if only the caret's line has to show.
    const size_t bottom = ed.lineCount() - 3;
    ed.move(Editor::Move::TextEnd);
    CHECK(ed.topLine() == bottom);
    ed.draw(canvas, true);
    ed.move(Editor::Move::Up);
    CHECK(ed.topLine() == bottom);  // still in view, nothing moves
    ed.move(Editor::Move::TextStart);
    CHECK(ed.topLine() == 0);
    for (int i = 0; i < 6; ++i) ed.move(Editor::Move::Down);
    CHECK(ed.topLine() == 2);
    ed.scrollLines(100000);
    CHECK(ed.topLine() == bottom);
    ed.scrollLines(-100000);
    CHECK(ed.topLine() == 0);

    // What is at the top of the picture. `inkFrom` is the first row with any
    // black in it, `clear` whether rows [0, rows) are all white paper.
    auto firstInk = [&canvas] {
        for (int i = 0; i < 300 * 120; ++i) {
            if (canvas.pixels()[i] == 0xFF000000u) return i / 300;
        }
        return -1;
    };
    auto clear = [&canvas](int rows) {
        for (int i = 0; i < 300 * rows; ++i) {
            if (canvas.pixels()[i] != 0xFFFFFFFFu) return false;
        }
        return true;
    };
    // Unscrolled: the full margin above the first line.
    ed.draw(canvas, false);
    CHECK(clear(40) && firstInk() >= 40 && firstInk() < 40 + 19);
    // Scrolled, by any amount: a strip of white, then a whole line. Nothing
    // of the line above shows.
    for (int lines : {1, 1, 3, 100000}) {
        ed.scrollLines(lines);
        ed.draw(canvas, false);
        CHECK(clear(12) && firstInk() >= 12 && firstInk() < 12 + 19);
    }
    CHECK(ed.topLine() == bottom);
    ed.scrollLines(-1);
    ed.draw(canvas, true);  // the caret is on a line far above: not drawn
    CHECK(clear(12) && firstInk() >= 12);
    // Nor does a selection that starts above the view reach into the strip.
    ed.move(Editor::Move::TextStart);
    ed.move(Editor::Move::TextEnd, true);
    ed.scrollLines(-2);
    CHECK(ed.topLine() == bottom - 2);
    ed.draw(canvas, true);
    CHECK(clear(12) && canvas.pixels()[12 * 300 + 41] == 0xFFB3D7FFu);

    // A click in the strip lands on the top line and does not scroll; only a
    // drag above the window reaches the line before.
    const size_t top = ed.topLine();
    ed.click(45, 5);
    CHECK(ed.caretLine() == top && ed.topLine() == top);
    ed.click(45, 12 + 19 + 3);
    CHECK(ed.caretLine() == top + 1 && ed.topLine() == top);
    ed.dragTo(45, -1);
    CHECK(ed.caretLine() == top - 1 && ed.topLine() == top - 1);

    // Scrolled to the end, the last line is whole with the margin under it.
    ed.move(Editor::Move::TextEnd);
    ed.draw(canvas, false);
    int lastInk = -1;
    for (int i = 300 * 120 - 1; i >= 0 && lastInk < 0; --i) {
        if (canvas.pixels()[i] == 0xFF000000u) lastInk = i / 300;
    }
    CHECK(lastInk >= 12 + 2 * 19 && lastInk < 12 + 3 * 19 && lastInk < 120 - 40);
}

}  // namespace

int main() {
    testFontFiles();
    testMetricsAndKerning();
    testOutlines();
    testRasterizer();
    testDamagedFonts();
    testCanvas();
    testUtf8();
    testDump();
    testEditing();
    testSelection();
    testWordMoves();
    testDoubleClick();
    testPageKeys();
    testWrapping();
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
