#include "editor.h"

#include <algorithm>
#include <cmath>

namespace folio {

namespace {

constexpr int kPadding = 40;      // blank space around the text, in pixels
constexpr int kTopGap = 12;       // white kept above the top line once the view is scrolled
constexpr int kScrollMargin = 8;  // kept between the caret's line and the bottom edge
constexpr float kTabWidth = 48;   // half an inch at 96 pixels per inch
constexpr uint32_t kPaper = 0xFFFFFF;
constexpr uint32_t kInk = 0x000000;
constexpr uint32_t kSelection = 0xB3D7FF;  // behind selected text, which stays black

bool isSpace(char32_t c) { return c == U' ' || c == U'\t'; }

// What Ctrl+Left and Ctrl+Right tell apart. A run of letters and digits is a
// word, and so is a run of punctuation: the caret stops at the start of each.
enum class Kind { Space, LineBreak, Word, Punctuation };

bool isDigit(char32_t c) { return c >= U'0' && c <= U'9'; }

bool isWordChar(char32_t c) {
    if (c < 0x80) return isDigit(c) || (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_';
    // Latin-1 signs, apart from the few that are letters or digits.
    if (c <= 0xBF) return c == 0xAA || c == 0xB2 || c == 0xB3 || c == 0xB5 || c == 0xB9 || c == 0xBA ||
                          (c >= 0xBC && c <= 0xBE);
    if (c == 0xD7 || c == 0xF7) return false;       // multiplication and division signs
    if (c >= 0x2000 && c <= 0x2BFF) return false;   // dashes, quotes, currency, arrows, maths, shapes
    if (c >= 0x3000 && c <= 0x303F) return false;   // CJK punctuation
    if (c == 0xFFFC || c == 0xFFFD) return false;
    return true;  // accented and non-Latin letters
}

bool isWordSpace(char32_t c) {
    return c == U' ' || c == U'\t' || c == 0xA0 || (c >= 0x2000 && c <= 0x200B) || c == 0x202F || c == 0x3000;
}

Kind kindAt(const std::u32string& text, size_t i) {
    const char32_t c = text[i];
    if (c == U'\n') return Kind::LineBreak;
    if (isWordSpace(c)) return Kind::Space;
    if (isWordChar(c)) return Kind::Word;
    if (i > 0 && i + 1 < text.size()) {
        const char32_t before = text[i - 1], after = text[i + 1];
        // An apostrophe inside a word ("don't") and a point or comma inside a
        // number ("1,250.50") do not split it.
        if ((c == U'\'' || c == 0x2019) && isWordChar(before) && isWordChar(after)) return Kind::Word;
        if ((c == U'.' || c == U',') && isDigit(before) && isDigit(after)) return Kind::Word;
    }
    return Kind::Punctuation;
}

}  // namespace

std::u32string decodeUtf8(std::string_view bytes) {
    std::u32string out;
    out.reserve(bytes.size());
    size_t i = 0;
    while (i < bytes.size()) {
        const unsigned char lead = static_cast<unsigned char>(bytes[i]);
        char32_t c, smallest;
        int more;
        if (lead < 0x80) {
            out.push_back(lead);
            ++i;
            continue;
        } else if ((lead & 0xE0) == 0xC0) {
            c = lead & 0x1F, more = 1, smallest = 0x80;
        } else if ((lead & 0xF0) == 0xE0) {
            c = lead & 0x0F, more = 2, smallest = 0x800;
        } else if ((lead & 0xF8) == 0xF0) {
            c = lead & 0x07, more = 3, smallest = 0x10000;
        } else {
            out.push_back(0xFFFD);
            ++i;
            continue;
        }
        size_t j = i + 1;
        int got = 0;
        while (got < more && j < bytes.size() && (static_cast<unsigned char>(bytes[j]) & 0xC0) == 0x80) {
            c = c << 6 | (static_cast<unsigned char>(bytes[j]) & 0x3F);
            ++j;
            ++got;
        }
        // Also refuses the long spellings of small values and the surrogate range.
        if (got < more || c < smallest || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) c = 0xFFFD;
        out.push_back(c);
        i = j;
    }
    return out;
}

std::string encodeUtf8(std::u32string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char32_t c : text) {
        if (c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) c = 0xFFFD;
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
        } else if (c < 0x800) {
            out.push_back(static_cast<char>(0xC0 | c >> 6));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else if (c < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | c >> 12));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | c >> 18));
            out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        }
    }
    return out;
}

Editor::Editor(Face& face) : face_(face) { layout(); }

std::string Editor::dump() const {
    std::string out = "caret " + std::to_string(caret_) + "\n";
    if (hasSelection()) {
        const size_t start = selectionStart(), end = selectionEnd();
        out += "selection " + std::to_string(start) + " " + std::to_string(end) + "\n";
        // Kept on one line: line breaks, tabs, quotes and backslashes are escaped.
        out += "selected \"";
        for (char32_t c : std::u32string_view(text_).substr(start, end - start)) {
            if (c == U'\n') out += "\\n";
            else if (c == U'\t') out += "\\t";
            else if (c == U'"') out += "\\\"";
            else if (c == U'\\') out += "\\\\";
            else out += encodeUtf8(std::u32string_view(&c, 1));
        }
        out += "\"\n";
    } else {
        out += "selection none\n";
    }
    const size_t lines = 1 + static_cast<size_t>(std::count(text_.begin(), text_.end(), U'\n'));
    out += "lines " + std::to_string(lines) + "\n";
    out += encodeUtf8(text_);
    out += '\n';
    return out;
}

void Editor::setViewSize(int width, int height) {
    if (width == viewW_ && height == viewH_) return;
    const bool rewrap = width != viewW_;
    viewW_ = width;
    viewH_ = height;
    if (rewrap) layout();
    topLine_ = std::min(topLine_, maxTopLine());
}

void Editor::insert(std::u32string_view text) {
    std::u32string clean;
    clean.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        char32_t c = text[i];
        if (c == U'\r') {
            if (i + 1 < text.size() && text[i + 1] == U'\n') continue;  // CR LF counts once
            c = U'\n';
        }
        if ((c < 0x20 && c != U'\n' && c != U'\t') || c == 0x7F) continue;
        clean.push_back(c);
    }
    if (clean.empty()) return;
    eraseSelection();
    text_.insert(caret_, clean);
    caret_ += clean.size();
    edited();
}

void Editor::backspace() {
    if (!eraseSelection()) {
        if (caret_ == 0) return;
        text_.erase(--caret_, 1);
    }
    edited();
}

void Editor::deleteForward() {
    if (!eraseSelection()) {
        if (caret_ >= text_.size()) return;
        text_.erase(caret_, 1);
    }
    edited();
}

// Leaves the caret where the selection was. The caller still has to call edited().
bool Editor::eraseSelection() {
    if (!hasSelection()) return false;
    const size_t start = selectionStart();
    text_.erase(start, selectionEnd() - start);
    caret_ = anchor_ = start;
    return true;
}

void Editor::edited() {
    anchor_ = caret_;
    wordDrag_ = false;
    caretAtLineEnd_ = false;
    wantedX_ = -1;
    layout();
    keepCaretVisible();
}

size_t Editor::caretLine() const {
    size_t lo = 0, hi = lines_.size() - 1;  // first line that ends at or after the caret
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if (lines_[mid].end < caret_) lo = mid + 1;
        else hi = mid;
    }
    const Line& line = lines_[lo];
    if (caret_ == line.end && line.wrapped && !caretAtLineEnd_ && lo + 1 < lines_.size()) ++lo;
    return lo;
}

size_t Editor::nearestColumn(const Line& line, float x) const {
    const size_t n = line.end - line.start;
    for (size_t k = 0; k < n; ++k) {
        if (x < (line.x[k] + line.x[k + 1]) / 2) return k;
    }
    return n;
}

// The start of the next word or punctuation run, past any spaces after the
// current one. A line break is a stop of its own: first the end of the line,
// then the start of the next.
size_t Editor::wordRight(size_t from) const {
    const size_t n = text_.size();
    size_t i = from;
    if (i >= n) return n;
    const Kind kind = kindAt(text_, i);
    if (kind == Kind::LineBreak) return i + 1;
    if (kind != Kind::Space) {
        while (i < n && kindAt(text_, i) == kind) ++i;
    }
    while (i < n && kindAt(text_, i) == Kind::Space) ++i;
    return i;
}

// The mirror image: the start of the word or punctuation run before `from`.
size_t Editor::wordLeft(size_t from) const {
    size_t i = from;
    if (i == 0) return 0;
    if (kindAt(text_, i - 1) == Kind::LineBreak) return i - 1;
    while (i > 0 && kindAt(text_, i - 1) == Kind::Space) --i;
    if (i == 0) return 0;
    const Kind kind = kindAt(text_, i - 1);
    if (kind != Kind::LineBreak) {
        while (i > 0 && kindAt(text_, i - 1) == kind) --i;
    }
    return i;
}

void Editor::move(Move where, bool extend) {
    wordDrag_ = false;
    if (!extend && hasSelection()) {
        // Dropping a selection: Left and Right go to its two ends and stop
        // there; Up, Down and the page keys set off from them.
        const bool back = where == Move::Left || where == Move::Up || where == Move::PageUp;
        const bool forward = where == Move::Right || where == Move::Down || where == Move::PageDown;
        const size_t to = back ? selectionStart() : forward ? selectionEnd() : caret_;
        if (to != caret_) {
            caret_ = to;
            caretAtLineEnd_ = false;
            wantedX_ = -1;
        }
        anchor_ = caret_;
        if (where == Move::Left || where == Move::Right) {
            wantedX_ = -1;
            keepCaretVisible();
            return;
        }
    }
    const size_t at = caretLine();
    const float keepX = wantedX_ >= 0 ? wantedX_ : caretX(lines_[at]);
    wantedX_ = -1;
    bool atLineEnd = false;
    switch (where) {
        case Move::Left:
            if (caret_ > 0) --caret_;
            break;
        case Move::Right:
            if (caret_ < text_.size()) ++caret_;
            break;
        case Move::WordLeft:
            caret_ = wordLeft(caret_);
            break;
        case Move::WordRight:
            caret_ = wordRight(caret_);
            break;
        case Move::Up:
        case Move::Down:
        case Move::PageUp:
        case Move::PageDown: {
            const bool up = where == Move::Up || where == Move::PageUp;
            const bool page = where == Move::PageUp || where == Move::PageDown;
            const size_t last = lines_.size() - 1;
            if (up ? at == 0 : at == last) {
                // No line to go to: a page key finishes the job, Up and Down stay put.
                if (page) {
                    caret_ = up ? 0 : text_.size();
                } else {
                    wantedX_ = keepX;
                    atLineEnd = caretAtLineEnd_;
                }
                break;
            }
            wantedX_ = keepX;
            const size_t rows = page ? pageRows() : 1;
            const Line& line = lines_[up ? at - std::min(at, rows) : std::min(last, at + rows)];
            const size_t column = nearestColumn(line, keepX);
            caret_ = line.start + column;
            atLineEnd = line.wrapped && caret_ == line.end;
            if (page) scrollLines((up ? -1 : 1) * static_cast<int>(rows));
            break;
        }
        case Move::LineStart:
            caret_ = lines_[at].start;
            break;
        case Move::LineEnd:
            caret_ = lines_[at].end;
            atLineEnd = lines_[at].wrapped;
            break;
        case Move::TextStart:
            caret_ = 0;
            break;
        case Move::TextEnd:
            caret_ = text_.size();
            break;
    }
    caretAtLineEnd_ = atLineEnd;
    if (!extend) anchor_ = caret_;
    keepCaretVisible();
}

// Where a line's top edge is in the window. Unscrolled, the text starts a
// full margin down; scrolled, the top line sits just under a narrow strip of
// white, so it is never cut off by the window's edge.
int Editor::lineTop(size_t line) const {
    const int lineHeight = face_.lineHeight();
    if (topLine_ == 0) return kPadding + static_cast<int>(line) * lineHeight;
    return kTopGap + (static_cast<int>(line) - static_cast<int>(topLine_)) * lineHeight;
}

// The wrapped line at a height in the window; the first or last line for
// positions above or below the text. The white above the top line belongs to
// that line, and only a position above the window reaches the line before.
const Editor::Line& Editor::lineAt(int y) const {
    const int first = static_cast<int>(topLine_);
    const int textTop = lineTop(topLine_);
    int row = first;
    if (y < 0) row = first - 1;
    else if (y >= textTop) row = first + (y - textTop) / face_.lineHeight();
    return lines_[static_cast<size_t>(std::clamp(row, 0, static_cast<int>(lines_.size()) - 1))];
}

void Editor::click(int x, int y, bool extend) {
    wordDrag_ = false;
    pointTo(x, y, extend);
}

void Editor::pointTo(int x, int y, bool extend) {
    const Line& line = lineAt(y);
    caret_ = line.start + nearestColumn(line, static_cast<float>(x - kPadding));
    caretAtLineEnd_ = line.wrapped && caret_ == line.end;
    if (!extend) anchor_ = caret_;
    wantedX_ = -1;
    keepCaretVisible();
}

// The run of one kind (word, punctuation or spaces) that the character at x
// belongs to. Left of the line that is its first character, right of it the
// last; an empty line gives an empty range.
void Editor::wordUnder(const Line& line, int x, size_t& start, size_t& end) const {
    start = end = line.start;
    const size_t n = line.end - line.start;
    if (n == 0) return;
    const float at = static_cast<float>(x - kPadding);
    size_t k = 0;
    while (k + 1 < n && line.x[k + 1] <= at) ++k;
    start = line.start + k;
    end = start + 1;
    const Kind kind = kindAt(text_, start);
    while (start > 0 && kindAt(text_, start - 1) == kind) --start;
    while (end < text_.size() && kindAt(text_, end) == kind) ++end;
}

void Editor::doubleClick(int x, int y) {
    const Line& line = lineAt(y);
    wordUnder(line, x, dragWordStart_, dragWordEnd_);
    wordDrag_ = true;
    anchor_ = dragWordStart_;
    caret_ = dragWordEnd_;
    caretAtLineEnd_ = line.wrapped && caret_ == line.end;
    wantedX_ = -1;
    keepCaretVisible();
}

void Editor::dragTo(int x, int y) {
    if (!wordDrag_) {
        pointTo(x, y, true);
        return;
    }
    // The double-clicked word stays selected whichever way the drag goes.
    const Line& line = lineAt(y);
    size_t start, end;
    wordUnder(line, x, start, end);
    if (start >= dragWordStart_) {
        anchor_ = dragWordStart_;
        caret_ = std::max(end, dragWordEnd_);
    } else {
        anchor_ = dragWordEnd_;
        caret_ = start;
    }
    caretAtLineEnd_ = line.wrapped && caret_ == line.end;
    wantedX_ = -1;
    keepCaretVisible();
}

// The furthest the view scrolls: far enough to show the last line with a
// margin under it, and no further.
size_t Editor::maxTopLine() const {
    const int lineHeight = face_.lineHeight();
    const int count = static_cast<int>(lines_.size());
    if (2 * kPadding + count * lineHeight <= viewH_) return 0;
    const int fit = std::max(0, viewH_ - kTopGap - kPadding) / lineHeight;
    return static_cast<size_t>(std::clamp(count - fit, 1, std::max(1, count - 1)));
}

// How many lines a page key moves: what fits in the window, less one line
// that stays in view to read on from.
size_t Editor::pageRows() const {
    return static_cast<size_t>(std::max(1, (viewH_ - kTopGap) / face_.lineHeight() - 1));
}

void Editor::scrollLines(int lines) {
    const int most = static_cast<int>(maxTopLine());
    topLine_ = static_cast<size_t>(std::clamp(static_cast<int>(topLine_) + lines, 0, most));
}

void Editor::keepCaretVisible() {
    const int lineHeight = face_.lineHeight();
    const size_t line = caretLine();
    topLine_ = std::min(topLine_, maxTopLine());
    if (line < topLine_) topLine_ = line;
    // The last line brings the blank space under the text with it.
    const int below = line + 1 == lines_.size() ? kPadding : kScrollMargin;
    while (topLine_ < line && lineTop(line) + lineHeight + below > viewH_) ++topLine_;
}

// Breaks the text into lines that fit the window, at spaces where it can.
void Editor::layout() {
    lines_.clear();
    const float room = static_cast<float>(std::max(viewW_ - 2 * kPadding, 1));
    const size_t n = text_.size();
    size_t i = 0;
    for (;;) {
        Line line;
        line.start = i;
        float pen = 0;
        size_t breakAt = 0;  // just after the last space on this line; 0 when there is none
        char32_t prev = 0;
        while (i < n && text_[i] != U'\n') {
            const char32_t c = text_[i];
            float at = pen, width;
            if (c == U'\t') {
                width = (std::floor(at / kTabWidth) + 1) * kTabWidth - at;
            } else {
                if (prev && prev != U'\t') at += face_.kerning(prev, c);
                width = face_.advance(c);
            }
            // Spaces never start a new line; they hang past the right margin.
            if (!isSpace(c) && at + width > room && i > line.start) {
                const size_t cut = breakAt ? breakAt : i;
                if (cut == i) line.x.push_back(pen);
                else line.x.resize(cut - line.start + 1);
                line.end = i = cut;
                line.wrapped = true;
                break;
            }
            line.x.push_back(at);
            pen = at + width;
            if (isSpace(c)) breakAt = i + 1;
            prev = c;
            ++i;
        }
        if (!line.wrapped) {
            line.x.push_back(pen);
            line.end = i;
        }
        const bool wrapped = line.wrapped;
        lines_.push_back(std::move(line));
        if (wrapped) continue;
        if (i >= n) break;
        ++i;  // the line break itself; an empty last line follows a final one
    }
}

void Editor::drawSelection(Canvas& canvas) const {
    const size_t from = selectionStart(), to = selectionEnd();
    const int lineHeight = face_.lineHeight();
    for (size_t li = topLine_; li < lines_.size(); ++li) {
        const int top = lineTop(li);
        const Line& line = lines_[li];
        if (top >= canvas.height() || line.start >= to) break;
        if (line.end < from) continue;
        const int left = static_cast<int>(std::lround(line.x[std::max(from, line.start) - line.start]));
        int right = static_cast<int>(std::lround(line.x[std::min(to, line.end) - line.start]));
        // A selected line break shows as a sliver past the end of its line,
        // so that selected empty lines are visible too.
        if (!line.wrapped && line.end < to) right += static_cast<int>(std::lround(face_.advance(U' ')));
        canvas.fillRect(kPadding + left, top, right - left, lineHeight, kSelection);
    }
}

void Editor::draw(Canvas& canvas, bool showCaret) {
    canvas.clear(kPaper);
    if (hasSelection()) drawSelection(canvas);
    // Lines above the top line are not drawn at all, which keeps the strip
    // of white above it clear.
    for (size_t li = topLine_; li < lines_.size(); ++li) {
        const int top = lineTop(li);
        if (top >= canvas.height()) break;
        const Line& line = lines_[li];
        for (size_t k = 0; k + line.start < line.end; ++k) {
            const char32_t c = text_[line.start + k];
            if (isSpace(c)) continue;
            face_.draw(canvas, c, static_cast<float>(kPadding) + line.x[k], top + face_.ascent(), kInk);
        }
    }
    const size_t li = caretLine();
    if (showCaret && li >= topLine_) {
        const int x = kPadding + static_cast<int>(std::lround(caretX(lines_[li])));
        canvas.fillRect(x, lineTop(li), 1, face_.ascent() + face_.descent(), kInk);
    }
}

}  // namespace folio
