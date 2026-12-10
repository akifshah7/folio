# Design

## Which file does what

| File | What it does |
| --- | --- |
| `src/font.*` | Reads a TrueType file: which glyph belongs to a character, how wide it is, kerning between pairs, and the glyph's outline as lines and curves. |
| `src/raster.*` | Turns one outline into a small greyscale image, each pixel holding how much of it the shape covers. That is where the smooth edges come from. |
| `src/face.*` | A font at one size. Measures characters for layout, and draws them, keeping every glyph image it has made. |
| `src/canvas.*` | The window's pixels as a plain block of memory: fill a rectangle, paint a glyph image in a colour, save as BMP. |
| `src/editor.*` | The document and everything done to it: the text, caret and selection, editing, caret movement, wrapping into lines, scrolling, drawing, and the `dump` report. |
| `src/main.cpp` | The SDL window: the event loop, turning keys and mouse events into editor calls, copying the canvas to the screen, and script mode. |
| `tests/tests.cpp` | Checks for everything above except `main.cpp`. |

Only `main.cpp` knows about SDL. The rest is built as a library, `folio_core`, which
the tests link without a window.

## From a keypress to letters on the screen

Typing the letter "a":

1. **The loop wakes.** `main()` sleeps in `SDL_WaitEventTimeout` until something
   happens or the caret is due to blink. SDL reports typed characters as a text event
   (UTF-8, already through the keyboard layout) and keys such as Enter or the arrows
   as key events. Both go to `Window::handle`.
2. **The text changes.** `Window::handle` calls `Editor::insertUtf8`, which decodes
   the bytes and calls `Editor::insert`. That removes the selection if there is one,
   puts the character into `text_` (the whole document is one string for now) at the
   caret, and moves the caret past it.
3. **The lines are worked out again.** `Editor::edited` calls `Editor::layout`, which
   walks the whole text and asks the `Face` for each character's width and the
   kerning with its neighbour. `Face` gets those from `Font` (character to glyph,
   glyph to width) and remembers the widths. `layout` starts a new line at the last space
   that fits, and records the x position of every character on every line. Then
   `keepCaretVisible` scrolls if the caret has left the view.
4. **The picture is redrawn.** The window is marked as changed, so `Window::refresh`
   calls `Editor::draw`. It clears the canvas to white, fills the selection's
   rectangles, then calls `Face::draw` for each character on each visible line, at
   the position `layout` recorded.
5. **A letter becomes pixels.** `Face::draw` rounds the x position to a quarter of a
   pixel and looks for a glyph image made earlier for that glyph at that quarter. If
   there is none, `Font::outline` decodes the glyph's contours from the file and
   `rasterize` scales them and works out the exact covered area of every pixel.
   `Canvas::drawBitmap` then mixes black into the canvas by that coverage, which
   leaves grey along the edges.
6. **The canvas reaches the screen.** `Editor::draw` adds the caret as a one-pixel
   bar when its blink is on, and `Window::refresh` copies the canvas to the window with
   `SDL_BlitSurface` and `SDL_UpdateWindowSurface`.

Other keys also arrive in `Window::handle`. Backspace, Delete and Enter change the
text and carry on from step 3. An arrow key calls `Editor::move`, which changes only
the caret and selection, and carries on from step 4. Script mode's `type`, `key`,
`click` and `drag` push the same SDL events a keyboard and mouse would, so a scripted
run follows this same path.
