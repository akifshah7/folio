# Features

What a WordPad-type editor needs, and how far Folio has got. A ticked box means it has
been seen working in the running program, not just written. Notes in brackets say where
a ticked item is still limited.

## Drawing text

- [x] Read the TrueType files in `fonts/` (outlines, character map, widths)
- [x] Smooth-edged letters, placed to a quarter of a pixel
- [x] Kerning (pairs such as "AV" and "To" pulled together)
- [x] Accented letters built from parts (é, ï, ç)
- [x] Refuse damaged font files instead of crashing
- [ ] Sharper small text (fitting stems to the pixel grid)
- [ ] Sharp text on high-resolution screens
- [ ] A stand-in from another font when the current one lacks a character

## Typing and editing

- [x] Type, Enter for a new line, Backspace, Delete
- [x] Tab (fixed stops every half inch)
- [x] Typing replaces the selection; Backspace and Delete remove it
- [ ] Undo and redo
- [ ] Cut, copy and paste
- [ ] Delete a word at a time (Ctrl+Backspace, Ctrl+Delete)
- [ ] Find and replace
- [ ] Insert the date and time

## Moving the caret

- [x] Blinking caret
- [x] Arrow keys; Up and Down keep their column
- [x] Home and End; Ctrl+Home and Ctrl+End for the start and end of the text
- [x] Ctrl+Left and Ctrl+Right a word at a time, stopping at punctuation
- [x] Click to place the caret
- [x] Page Up and Page Down, a windowful less one line

## Selecting

- [x] Shift with any of the movement keys
- [x] Shift+click
- [x] Drag with the mouse, scrolling when dragged past the top or bottom edge
- [x] Highlight behind the selected text, caret still shown
- [x] Double-click to select a word, without the space or punctuation after it, then
      drag to select by whole words
- [ ] Select all (Ctrl+A)
- [ ] Triple-click to select a paragraph [today it leaves the word selected]
- [ ] Drag selected text to move it

## The view

- [x] Lines wrap at spaces, and re-wrap when the window is resized
- [x] Over-long words split to fit
- [x] Scroll with the mouse wheel; the view follows the caret
- [x] Scrolling goes by whole lines, with a strip of white kept above the top line
- [x] Close the window with its close button [closes at once; nothing to save yet]
- [ ] Keep the caret in view when spaces run past the right margin [after a long run
      of spaces at the end of a wrapped line it is off the right edge and cannot be seen]
- [ ] Keep the bottom line whole too [a line can still be cut by the bottom edge]
- [ ] Stay quick in very long documents [every line is wrapped again on each keystroke:
      about 2 ms at 10 pages, 9 ms at 50, 35 ms at 200]
- [ ] Scroll bar
- [ ] Zoom
- [ ] The page shown as a sheet of paper with its margins

## Character formatting

- [ ] Bold
- [ ] Italic (there is no italic font file, so the letters have to be slanted)
- [ ] Underline and strikethrough
- [ ] Choice of font: serif, sans and monospaced [only for the whole text, with `--font`]
- [ ] Font size [only for the whole text, with `--size`]
- [ ] Text colour and highlight colour
- [ ] Superscript and subscript

## Paragraph formatting

- [ ] Align left, centre, right, and justified
- [ ] Indents: left, right, first line
- [ ] Line spacing and space between paragraphs
- [ ] Bulleted and numbered lists
- [ ] Tab stops you can set

## Pages

- [ ] Paper size and margins
- [ ] Text flowing from page to page
- [ ] Page breaks
- [ ] Print, or save as PDF

## Files

- [ ] New, open, save, save as
- [ ] Folio's own file format, the main one: what Save writes, keeping everything in
      the document
- [ ] Open and save RTF, so other programs can read Folio's documents and Folio theirs
- [ ] Open and save plain text
- [ ] Ask before closing with unsaved changes
- [ ] File name in the window title

## Pictures

- [ ] Insert a picture
- [ ] Resize a picture

## The window

- [ ] Menus
- [ ] Toolbar and formatting bar
- [ ] Ruler
- [ ] Status bar
- [ ] Keyboard shortcuts for commands (Ctrl+B, Ctrl+S and the rest)
- [ ] Right-click menu

## For checking the program

- [x] Script mode: type, press keys, click, double-click, drag, resize, save a picture,
      dump the text with the caret and selection
- [x] Checks that run without a window (`ctest --test-dir build`)
- [ ] Checks of the window itself run by `ctest` [today they are scripts run by hand
      under `xvfb-run`]
- [ ] Tried on a real screen with a window manager [so far only under `xvfb-run`]
