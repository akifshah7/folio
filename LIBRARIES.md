# What is on this machine

Nothing can be downloaded, so this is the full list. These are options, not decisions.

- g++ 13 (C++17 and C++20), CMake 3.28, Ninja, Make, pkg-config, gdb
- SDL2 2.30 (the C library, `pkg-config sdl2`): windows, mouse and keyboard events, the clipboard, putting pixels on screen
- Xlib headers, if SDL2 is not wanted
- zlib is installed (`-lz`), but any compression this project needs is written by hand
- Fonts: the six TrueType files in `fonts/` (DejaVu Sans, Serif and Sans Mono, each regular and bold; licence beside them). There is no italic file. No other font may be read.
- No test library, no image library, no font or text layout library (no FreeType, HarfBuzz, Pango, Qt or GTK)
- No WordPad, LibreOffice, AbiWord or other word processor to compare against, and no document files

For trying the program without a real screen: `xvfb-run`, `xdotool` (mouse and keys), `xwd` and ImageMagick `convert` (screenshots).

The font reading, the drawing of letters, the line breaking and page layout, the document model, the file formats and everything else that is the point of the program is written by hand; test documents are written by the project's own tools.
