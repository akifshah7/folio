# Changelog

What changed, newest day first. [FEATURES.md](FEATURES.md) has the full list of what
works and what is still to come.

## 2026-12-10

The first day: from an empty project to a window you can type, move and select in.

### Added

- **Text drawing, written by hand.** Reads the TrueType files in `fonts/` (character
  map, widths, kerning, outlines, accented letters built from parts) and draws
  smooth-edged letters placed to a quarter of a pixel. Damaged font files are refused
  rather than crashing.
- **A window to type in.** Typing, Enter, Tab, Backspace and Delete, with a blinking
  caret. Text wraps at spaces, re-wraps when the window is resized, and the view
  follows the caret. DejaVu Serif at 12 point by default; `--font` and `--size` choose
  another for the whole text.
- **Moving the caret.** Arrow keys, Home and End, Ctrl+Home and Ctrl+End, Page Up and
  Page Down, a click, and Ctrl+Left and Ctrl+Right a word at a time.
- **Selecting.** Shift with any movement key, Shift+click, dragging with the mouse
  (which scrolls when dragged past the top or bottom edge), and a double-click for a
  word, after which a drag selects whole words. Typing replaces the selection;
  Backspace and Delete remove it.
- **Scrolling** with the mouse wheel, by whole lines.
- **Script mode** (`--script FILE`) to drive the window without a person: `type`,
  `key`, `click`, `doubleclick`, `drag`, `resize`, `wait`, `shot` (a BMP picture),
  `dump` (the text with the caret and selection) and `quit`.
- **Checks.** `ctest --test-dir build` runs 1,467 checks of everything that needs no
  window.
- **Documents.** README.md, FEATURES.md (the checklist), DESIGN.md (which file does
  what, and how a keypress becomes letters on the screen) and this file.

### Decided along the way

- Text at 12 point is a little soft, because letters are not fitted to the pixel grid.
  Fine for now.
- The caret stays visible while text is selected.
- Ctrl+Left and Ctrl+Right stop before punctuation as well as at words. Numbers such
  as 1,250.50 and words such as "isn't" count as one word.
- A double-click selects the word only, not the space or punctuation after it.
- Once scrolled, the view keeps a strip of white above the top line, and that line is
  never cut off.
- Folio will have its own file format as the main one, with RTF and plain text
  alongside it. None of the three is started.

### Known problems

- After a long run of spaces at the end of a wrapped line the caret is off the right
  edge of the window and cannot be seen.
- A line can still be cut off by the bottom edge of the window.
- Each keystroke wraps the whole text again: about 9 ms at 50 pages and 35 ms at 200.
- The window has only been run under `xvfb-run`, never on a real screen or with a
  window manager.
