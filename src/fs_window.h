#pragma once
// fs_window.h — the program's one window, "Pedestal". The program creates it and
// lends it to the launcher and to the game (docs/DESIGN.md section 12), so that
// going from one to the other shows no second window.
//
// Fullscreen is a borderless window one pixel taller than its monitor: Windows
// keeps composing it, so what OpenGL draws after a hand-over is still shown.

#include <cstdint>
#include <filesystem>
#include <vector>

struct SDL_Window;

namespace fsr::window {

constexpr const char* kTitle = "Pedestal";
// The fade between the menus and the game, each way.
constexpr double kFadeSeconds = 0.25;

struct Rect {
    int x, y, w, h;
};

// The window's rectangle to cover `display`.
Rect fullscreen_rect(const Rect& display);
// The windowed rectangle to use for the kept one (-1,-1: none yet): as it was
// when its top edge's
// middle is on a monitor, else centred on the first; never larger than it.
Rect restore_rect(const Rect& saved, const std::vector<Rect>& displays);

// When the menus' next frame is due, in counter ticks: one `period` after the
// last one's `due`, or `now` when that has passed.
std::uint64_t next_frame(std::uint64_t due, std::uint64_t now, std::uint64_t period);
// Called once a frame by the menus' loops: waits so that they draw no faster
// than the display of `window` refreshes. The wait for the display is not
// enough: a driver with vertical sync forced off takes the request and ignores it.
void pace_frame(SDL_Window* window);

// Creates the window in the mode kept in `ui_file` (fs_ui_prefs.h). False, with
// nothing created, when SDL cannot.
bool open(const std::filesystem::path& ui_file);
// Keeps the windowed place now, for a window that another program will open.
void remember();
void close();   // keeps the windowed place; does nothing without a window

SDL_Window* handle();   // nullptr without a window
bool fullscreen();
void set_fullscreen(bool on);   // at once, and kept

// Opens the window and lends it to the launcher and to the game
// (fs_window_lend.cpp). False when there is none: each then makes its own.
bool lend(const std::filesystem::path& ui_file);
void finish();        // takes it back, closes it and SDL
void flush_input();   // drops the presses made before a hand-over
// Shuts SDL's controllers down and forgets the hints, so that the next one to
// draw chooses its own (the launcher reads face buttons by position).
void fresh_input();

}  // namespace fsr::window
