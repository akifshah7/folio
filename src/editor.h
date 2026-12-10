// The text being edited: its characters, the caret, how the text wraps into
// lines for the current window width, and drawing it.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "canvas.h"
#include "face.h"

namespace folio {

// Invalid bytes become U+FFFD, the replacement character.
std::u32string decodeUtf8(std::string_view bytes);
std::string encodeUtf8(std::u32string_view text);

class Editor {
public:
    enum class Move {
        Left, Right, Up, Down,
        WordLeft, WordRight,  // to the start of the previous or next word or punctuation run
        // A windowful of lines less one, keeping the column like Up and Down.
        // The view scrolls by as much, so the caret stays where it was in the
        // window. From the first or last line they go to the very start or end.
        PageUp, PageDown,
        LineStart, LineEnd, TextStart, TextEnd
    };

    // `face` must outlive the editor.
    explicit Editor(Face& face);

    void setViewSize(int width, int height);

    // Typing: replaces the selection, or goes in at the caret, which ends up
    // after it.
    void insert(std::u32string_view text);
    void insertUtf8(std::string_view bytes) { insert(decodeUtf8(bytes)); }
    // Both remove the selection when there is one, otherwise one character.
    void backspace();
    void deleteForward();

    // With `extend` (Shift held) the selection's other end stays where it is
    // and the caret end moves; without, any selection is dropped.
    void move(Move where, bool extend = false);
    void click(int x, int y, bool extend = false);
    // Selects what is under the position: a whole word, a run of punctuation
    // or a run of spaces, split the same way as for Ctrl+Left and Ctrl+Right.
    // Past the end of a line it takes the line's last word.
    void doubleClick(int x, int y);
    // The mouse moved with its button held: the selection now reaches from
    // where it was pressed to here, in whole words after a double-click.
    // Positions outside the view are fine and scroll towards them.
    void dragTo(int x, int y);
    // Scrolls by whole lines, down for positive numbers.
    void scrollLines(int lines);

    void draw(Canvas& canvas, bool showCaret);

    const std::u32string& text() const { return text_; }
    size_t caret() const { return caret_; }
    // The selected characters are [selectionStart, selectionEnd); the caret is
    // at whichever end was moved last.
    bool hasSelection() const { return anchor_ != caret_; }
    size_t selectionStart() const { return anchor_ < caret_ ? anchor_ : caret_; }
    size_t selectionEnd() const { return anchor_ < caret_ ? caret_ : anchor_; }
    size_t lineCount() const { return lines_.size(); }
    // The text and where the caret and selection are, as UTF-8 text for
    // scripts and tests to read:
    //
    //     caret 14
    //     selection 9 14
    //     selected "Avery"
    //     lines 2
    //     Dear Ms. Avery, thank you.
    //     Regards, Mae
    //
    // Positions count characters from the start of the text: 0 is before the
    // first one, and a line break counts as one. The selection runs from its
    // first number up to, not including, its second, and the caret is at one
    // of the two. With nothing selected the second line is "selection none"
    // and there is no "selected" line. "lines" says how many lines of text
    // follow, split at line breaks only, not where the window wraps them; a
    // text that ends with a line break has an empty last line.
    std::string dump() const;

    // Index into the wrapped lines of the line the caret is shown on.
    size_t caretLine() const;
    // How far down the view has scrolled: the wrapped line shown first.
    size_t topLine() const { return topLine_; }

private:
    struct Line {
        size_t start = 0, end = 0;  // characters [start, end); a line break is not included
        bool wrapped = false;       // ended because the text ran out of room, not at a line break
        // Left edge of each character from the left margin, plus one last
        // entry for the right edge of the line.
        std::vector<float> x;
    };

    void layout();
    void edited();
    const Line& lineAt(int y) const;
    void pointTo(int x, int y, bool extend);
    void wordUnder(const Line& line, int x, size_t& start, size_t& end) const;
    size_t wordLeft(size_t from) const;
    size_t wordRight(size_t from) const;
    bool eraseSelection();
    void drawSelection(Canvas& canvas) const;
    void keepCaretVisible();
    float caretX(const Line& line) const { return line.x[caret_ - line.start]; }
    size_t nearestColumn(const Line& line, float x) const;
    size_t maxTopLine() const;
    int lineTop(size_t line) const;
    size_t pageRows() const;

    Face& face_;
    std::u32string text_;
    size_t caret_ = 0;
    size_t anchor_ = 0;  // the selection's fixed end; equals caret_ when nothing is selected
    // When the caret sits where a wrapped line ends and the next begins, this
    // says to show it at the end of the upper line.
    bool caretAtLineEnd_ = false;
    // Set by a double-click, with the word it selected, until the next click,
    // key or edit: a drag in between selects whole words around that one.
    bool wordDrag_ = false;
    size_t dragWordStart_ = 0, dragWordEnd_ = 0;
    float wantedX_ = -1;  // column that Up and Down try to keep; -1 when unset
    std::vector<Line> lines_;
    int viewW_ = 0, viewH_ = 0;
    // The view scrolls by whole lines: this wrapped line is the first one
    // shown. 0 is the unscrolled view, with the full margin above the text.
    size_t topLine_ = 0;
};

}  // namespace folio
