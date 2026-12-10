# folio

A rich text editor with its own text layout, built from scratch.

    cmake -S . -B build -G Ninja && cmake --build build
    ./build/folio

So far: a window you can type in. The letters are read from the TrueType files in
`fonts/` and drawn with smooth edges by the program itself; text wraps at the window
width and scrolls to follow the caret.

Keys: typing, Enter, Tab, Backspace, Delete, the arrow keys, Home and End (with Ctrl:
start and end of the text). Ctrl+Left and Ctrl+Right jump to the start of the previous
or next word; a run of punctuation counts as a word, and so does the end of a line.
Page Up and Page Down move by a windowful less one line.
The mouse places the caret and the wheel scrolls.

Holding Shift with any of the movement keys, or with a click, selects text, and so
does dragging with the left mouse button held; dragging past the top or bottom edge
scrolls. A double-click selects the word under the mouse, without the punctuation or
space after it, and dragging on from there selects whole words. Typing replaces the
selection, and Backspace or Delete removes it.

    ./build/folio --font fonts/DejaVuSans.ttf --size 14

The default is DejaVu Serif at 12 point.

[FEATURES.md](FEATURES.md) lists what works and what is still to come, and
[CHANGELOG.md](CHANGELOG.md) what changed and when.

## Checking it

    ctest --test-dir build --output-on-failure

runs the checks that need no window (font reading, glyph drawing, editing, wrapping).

The window can be driven without a person by a script, one command per line, for
example to take a picture of it on a machine with no screen:

    type Hello, Folio!
    key Return
    shot scratch/hello.bmp
    quit

    xvfb-run -a ./build/folio --script scratch/hello.script

`./build/folio --help` lists the script commands. Besides pictures, a script can
write out the text and where the caret and selection are with `dump FILE` (or just
`dump` to print them), which is easier to compare than a picture:

    caret 14
    selection 9 14
    selected "Avery"
    lines 2
    Dear Ms. Avery, thank you.
    Regards, Mae

Positions count characters from the start of the text, with a line break counting as
one. The selection runs from its first number up to, not including, its second, and
the caret is at one of the two. With nothing selected the second line reads
`selection none` and there is no `selected` line. `lines` counts lines split at line
breaks, not where the window wraps them.

## Source

[DESIGN.md](DESIGN.md) says which file does what and follows a keypress through to
the letters on the screen.
