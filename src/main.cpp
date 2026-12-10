// The window: turns keyboard and mouse events into edits and shows the result.
#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "canvas.h"
#include "editor.h"
#include "face.h"
#include "font.h"

namespace {

using folio::Editor;

constexpr Uint32 kBlinkMs = 530;
constexpr int kWheelLines = 3;  // scrolled per notch of the mouse wheel
// Dragging past the top or bottom edge scrolls a line at a time: at the slow
// rate near the edge, at the fast one from kDragFastPx beyond it.
constexpr int kDragScrollMs = 60;
constexpr int kDragFastScrollMs = 20;
constexpr int kDragFastPx = 30;

const char kUsage[] =
    "usage: folio [--font FILE.ttf] [--size POINTS] [--script FILE]\n"
    "\n"
    "A script drives the window without a person, one command per line:\n"
    "  type TEXT       type the rest of the line\n"
    "  key NAME        press a key: Return, Backspace, Delete, Tab, Left, Right,\n"
    "                  Up, Down, Home, End, PageUp, PageDown; prefix with shift+\n"
    "                  or ctrl+ (or both) to hold those keys, as in shift+Left\n"
    "  click X Y       click the left mouse button at a window position\n"
    "  doubleclick X Y  click it there twice in quick succession\n"
    "  drag X1 Y1 X2 Y2  press the left button at the first position, move to\n"
    "                  the second and let go\n"
    "  resize W H      change the window size\n"
    "  wait MS         pause\n"
    "  shot FILE.bmp   save a picture of the window\n"
    "  dump [FILE]     write the text and the caret and selection positions to a\n"
    "                  file, or print them when no file is named\n"
    "  quit            close the window\n";

struct Options {
    std::string font;
    float points = 12;
    std::string script;
};

bool fileExists(const std::string& path) { return std::ifstream(path).good(); }

std::string defaultFont() {
    const char kName[] = "fonts/DejaVuSerif.ttf";
    std::vector<std::string> roots;
    if (char* base = SDL_GetBasePath()) {
        roots.push_back(base);                      // installed beside the program
        roots.push_back(std::string(base) + "../");  // run from build/
        SDL_free(base);
    }
    roots.push_back("");
    roots.push_back(FOLIO_SOURCE_DIR "/");
    for (const std::string& root : roots) {
        if (fileExists(root + kName)) return root + kName;
    }
    return kName;
}

class Window {
public:
    Window(SDL_Window* window, Editor& editor) : window_(window), editor_(editor) {}

    void handle(const SDL_Event& e) {
        switch (e.type) {
            case SDL_QUIT:
                running_ = false;
                break;
            case SDL_WINDOWEVENT:
                dirty_ = true;
                break;
            case SDL_TEXTINPUT:
                editor_.insertUtf8(e.text.text);
                touched();
                break;
            case SDL_KEYDOWN:
                key(e.key.keysym);
                break;
            case SDL_MOUSEBUTTONDOWN:
                if (e.button.button == SDL_BUTTON_LEFT) {
                    if (e.button.clicks >= 2) {
                        editor_.doubleClick(e.button.x, e.button.y);
                    } else {
                        editor_.click(e.button.x, e.button.y, SDL_GetModState() & KMOD_SHIFT);
                    }
                    dragging_ = true;
                    dragX_ = e.button.x;
                    dragY_ = e.button.y;
                    touched();
                }
                break;
            case SDL_MOUSEBUTTONUP:
                if (e.button.button == SDL_BUTTON_LEFT) dragging_ = false;
                break;
            case SDL_MOUSEMOTION:
                // The release can go missing, for instance to another window.
                if (!(e.motion.state & SDL_BUTTON_LMASK)) dragging_ = false;
                if (dragging_) {
                    dragX_ = e.motion.x;
                    dragY_ = e.motion.y;
                    // Past the edge the timer does the work, at a steady pace.
                    if (!draggingPastEdge()) {
                        editor_.dragTo(dragX_, dragY_);
                        touched();
                    }
                }
                break;
            case SDL_MOUSEWHEEL:
                editor_.scrollLines(-e.wheel.y * kWheelLines);
                dirty_ = true;
                break;
            default:
                break;
        }
    }

    // Redraws if anything changed, including the caret's blink.
    void refresh(bool blink) {
        const bool caretOn = !blink || ((SDL_GetTicks() - blinkStart_) / kBlinkMs) % 2 == 0;
        if (!dirty_ && caretOn == caretShown_) return;
        render(caretOn);
        if (SDL_Surface* target = SDL_GetWindowSurface(window_)) {
            SDL_Surface* source = SDL_CreateRGBSurfaceWithFormatFrom(
                canvas_.pixels(), canvas_.width(), canvas_.height(), 32, canvas_.width() * 4,
                SDL_PIXELFORMAT_RGB888);
            if (source) {
                SDL_BlitSurface(source, nullptr, target, nullptr);
                SDL_FreeSurface(source);
            }
            SDL_UpdateWindowSurface(window_);
        }
        dirty_ = false;
    }

    std::string dump() const { return editor_.dump(); }

    bool saveShot(const std::string& path) {
        render(true);
        dirty_ = true;
        return canvas_.saveBmp(path);
    }

    // How long the event loop may sleep before the caret has to change.
    int msUntilBlink() const {
        return static_cast<int>(kBlinkMs - (SDL_GetTicks() - blinkStart_) % kBlinkMs);
    }

    // True while the button is held with the pointer above or below the
    // window. The mouse need not move for the selection to keep growing then,
    // so the event loop calls dragStep() on a timer.
    bool draggingPastEdge() const {
        return dragging_ && (dragY_ < 0 || dragY_ >= canvas_.height());
    }

    void dragStep() {
        if (!draggingPastEdge() || !SDL_TICKS_PASSED(SDL_GetTicks(), nextDragStep_)) return;
        nextDragStep_ = SDL_GetTicks() + static_cast<Uint32>(dragStepMs());
        const size_t caret = editor_.caret();
        const size_t top = editor_.topLine();
        // Aiming just outside the view reaches the next line that is out of
        // sight, however far away the pointer really is.
        editor_.dragTo(dragX_, std::clamp(dragY_, -1, canvas_.height()));
        if (editor_.caret() != caret || editor_.topLine() != top) touched();
    }

    int dragStepMs() const {
        const int past = dragY_ < 0 ? -dragY_ : dragY_ - canvas_.height();
        return past >= kDragFastPx ? kDragFastScrollMs : kDragScrollMs;
    }

    bool running() const { return running_; }
    void stop() { running_ = false; }

private:
    void key(const SDL_Keysym& k) {
        const bool ctrl = k.mod & KMOD_CTRL;
        const bool shift = k.mod & KMOD_SHIFT;  // extends the selection
        switch (k.sym) {
            case SDLK_RETURN:
            case SDLK_KP_ENTER: editor_.insert(U"\n"); break;
            case SDLK_TAB: editor_.insert(U"\t"); break;
            case SDLK_BACKSPACE: editor_.backspace(); break;
            case SDLK_DELETE: editor_.deleteForward(); break;
            case SDLK_LEFT:
                editor_.move(ctrl ? Editor::Move::WordLeft : Editor::Move::Left, shift);
                break;
            case SDLK_RIGHT:
                editor_.move(ctrl ? Editor::Move::WordRight : Editor::Move::Right, shift);
                break;
            case SDLK_UP: editor_.move(Editor::Move::Up, shift); break;
            case SDLK_DOWN: editor_.move(Editor::Move::Down, shift); break;
            case SDLK_PAGEUP: editor_.move(Editor::Move::PageUp, shift); break;
            case SDLK_PAGEDOWN: editor_.move(Editor::Move::PageDown, shift); break;
            case SDLK_HOME:
                editor_.move(ctrl ? Editor::Move::TextStart : Editor::Move::LineStart, shift);
                break;
            case SDLK_END:
                editor_.move(ctrl ? Editor::Move::TextEnd : Editor::Move::LineEnd, shift);
                break;
            default: return;
        }
        touched();
    }

    // Typing or moving makes the caret solid again straight away.
    void touched() {
        dirty_ = true;
        blinkStart_ = SDL_GetTicks();
    }

    void render(bool caretOn) {
        int w = 0, h = 0;
        SDL_GetWindowSize(window_, &w, &h);
        if (w != canvas_.width() || h != canvas_.height()) canvas_.resize(w, h);
        editor_.setViewSize(w, h);
        editor_.draw(canvas_, caretOn);
        caretShown_ = caretOn;
    }

    SDL_Window* window_;
    Editor& editor_;
    folio::Canvas canvas_;
    bool running_ = true;
    bool dirty_ = true;
    bool caretShown_ = false;
    Uint32 blinkStart_ = 0;
    bool dragging_ = false;  // left button held since a press in the window
    int dragX_ = 0, dragY_ = 0;
    Uint32 nextDragStep_ = 0;
};

// Feeds a script's commands to the window as if a person were at it.
class Script {
public:
    bool load(const std::string& path) {
        std::ifstream in(path);
        if (!in) return false;
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty() && line[0] != '#') lines_.push_back(line);
        }
        return true;
    }

    bool finished() const { return next_ >= lines_.size(); }

    // Runs the next command once any pause has passed. Typing, keys and
    // clicks go through the event queue, the same way real input arrives.
    // Returns false on a command it cannot carry out.
    bool step(SDL_Window* sdlWindow, Window& window) {
        if (finished() || !SDL_TICKS_PASSED(SDL_GetTicks(), waitUntil_)) return true;
        const std::string& line = lines_[next_++];
        const size_t space = line.find(' ');
        const std::string name = line.substr(0, space);
        const std::string rest = space == std::string::npos ? "" : line.substr(space + 1);
        std::istringstream args(rest);

        if (name == "type") {
            // A text event holds a few bytes, so long text goes in pieces that
            // never split a character.
            const size_t room = sizeof(SDL_TextInputEvent::text) - 1;
            for (size_t at = 0; at < rest.size();) {
                size_t len = std::min(room, rest.size() - at);
                while (len > 1 && at + len < rest.size() &&
                       (static_cast<unsigned char>(rest[at + len]) & 0xC0) == 0x80) {
                    --len;
                }
                SDL_Event e{};
                e.type = SDL_TEXTINPUT;
                std::memcpy(e.text.text, rest.data() + at, len);
                SDL_PushEvent(&e);
                at += len;
            }
        } else if (name == "key") {
            std::string keyName = rest;
            SDL_Event e{};
            e.type = SDL_KEYDOWN;
            e.key.state = SDL_PRESSED;
            for (bool held = true; held;) {
                held = false;
                if (keyName.rfind("ctrl+", 0) == 0) {
                    e.key.keysym.mod |= KMOD_LCTRL;
                    keyName.erase(0, 5);
                    held = true;
                } else if (keyName.rfind("shift+", 0) == 0) {
                    e.key.keysym.mod |= KMOD_LSHIFT;
                    keyName.erase(0, 6);
                    held = true;
                }
            }
            e.key.keysym.sym = SDL_GetKeyFromName(keyName.c_str());
            if (e.key.keysym.sym == SDLK_UNKNOWN) return fail(line);
            SDL_PushEvent(&e);
        } else if (name == "click" || name == "doubleclick") {
            SDL_Event e{};
            e.button.button = SDL_BUTTON_LEFT;
            if (!(args >> e.button.x >> e.button.y)) return fail(line);
            for (int click = 1; click <= (name == "click" ? 1 : 2); ++click) {
                e.type = SDL_MOUSEBUTTONDOWN;
                e.button.state = SDL_PRESSED;
                e.button.clicks = static_cast<Uint8>(click);
                SDL_PushEvent(&e);
                e.type = SDL_MOUSEBUTTONUP;
                e.button.state = SDL_RELEASED;
                SDL_PushEvent(&e);
            }
        } else if (name == "drag") {
            int x1, y1, x2, y2;
            if (!(args >> x1 >> y1 >> x2 >> y2)) return fail(line);
            SDL_Event e{};
            e.type = SDL_MOUSEBUTTONDOWN;
            e.button.button = SDL_BUTTON_LEFT;
            e.button.state = SDL_PRESSED;
            e.button.x = x1;
            e.button.y = y1;
            SDL_PushEvent(&e);
            const int steps = 8;
            for (int i = 1; i <= steps; ++i) {
                SDL_Event move{};
                move.type = SDL_MOUSEMOTION;
                move.motion.state = SDL_BUTTON_LMASK;
                move.motion.x = x1 + (x2 - x1) * i / steps;
                move.motion.y = y1 + (y2 - y1) * i / steps;
                SDL_PushEvent(&move);
            }
            e.type = SDL_MOUSEBUTTONUP;
            e.button.state = SDL_RELEASED;
            e.button.x = x2;
            e.button.y = y2;
            SDL_PushEvent(&e);
        } else if (name == "resize") {
            int w = 0, h = 0;
            if (!(args >> w >> h) || w < 1 || h < 1) return fail(line);
            SDL_SetWindowSize(sdlWindow, w, h);
        } else if (name == "wait") {
            int ms = 0;
            if (!(args >> ms) || ms < 0) return fail(line);
            waitUntil_ = SDL_GetTicks() + static_cast<Uint32>(ms);
        } else if (name == "shot") {
            if (rest.empty() || !window.saveShot(rest)) return fail(line);
        } else if (name == "dump") {
            const std::string report = window.dump();
            if (rest.empty()) {
                std::fwrite(report.data(), 1, report.size(), stdout);
                std::fflush(stdout);
            } else {
                std::ofstream out(rest, std::ios::binary);
                out.write(report.data(), static_cast<std::streamsize>(report.size()));
                out.close();
                if (out.fail()) return fail(line);
            }
        } else if (name == "quit") {
            window.stop();
        } else {
            return fail(line);
        }
        return true;
    }

private:
    static bool fail(const std::string& line) {
        std::fprintf(stderr, "folio: script line failed: %s\n", line.c_str());
        return false;
    }

    std::vector<std::string> lines_;
    size_t next_ = 0;
    Uint32 waitUntil_ = 0;
};

bool parseOptions(int argc, char** argv, Options& options) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const char* value = i + 1 < argc ? argv[i + 1] : nullptr;
        if (arg == "--font" && value) {
            options.font = value;
        } else if (arg == "--size" && value) {
            options.points = std::strtof(value, nullptr);
            if (!(options.points >= 4 && options.points <= 200)) return false;
        } else if (arg == "--script" && value) {
            options.script = value;
        } else {
            return false;
        }
        ++i;
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    if (argc == 2 && std::strcmp(argv[1], "--help") == 0) {
        std::fputs(kUsage, stdout);
        return 0;
    }
    if (!parseOptions(argc, argv, options)) {
        std::fputs(kUsage, stderr);
        return 2;
    }

    Script script;
    if (!options.script.empty() && !script.load(options.script)) {
        std::fprintf(stderr, "folio: cannot read script %s\n", options.script.c_str());
        return 2;
    }

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "folio: cannot start the display: %s\n", SDL_GetError());
        return 1;
    }

    folio::Font font;
    std::string error;
    if (!font.load(options.font.empty() ? defaultFont() : options.font, error)) {
        std::fprintf(stderr, "folio: %s\n", error.c_str());
        SDL_Quit();
        return 1;
    }
    // Point sizes assume the usual 96 pixels per inch.
    folio::Face face(font, options.points * 96.0f / 72.0f);
    Editor editor(face);

    SDL_Window* sdlWindow = SDL_CreateWindow("Folio", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                             900, 640, SDL_WINDOW_RESIZABLE);
    if (!sdlWindow) {
        std::fprintf(stderr, "folio: cannot open a window: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_StartTextInput();

    Window window(sdlWindow, editor);
    const bool scripted = !options.script.empty();
    int status = 0;
    while (window.running()) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) window.handle(e);
        if (!script.finished()) {
            if (!script.step(sdlWindow, window)) {
                status = 1;
                break;
            }
            window.refresh(false);
            SDL_Delay(1);
            continue;
        }
        // The caret holds still in a scripted run so pictures come out the same.
        window.dragStep();
        window.refresh(!scripted);
        if (!window.running()) break;
        int sleepMs = scripted ? 100 : window.msUntilBlink();
        if (window.draggingPastEdge()) sleepMs = std::min(sleepMs, window.dragStepMs());
        SDL_WaitEventTimeout(nullptr, sleepMs);
    }

    SDL_DestroyWindow(sdlWindow);
    SDL_Quit();
    return status;
}
