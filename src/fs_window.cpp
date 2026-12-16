#include "fs_window.h"

#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "fs_ui_prefs.h"

namespace fsr::window {
namespace {

// Room kept above a centred window for its title bar, so that it can be dragged
// and closed on a small screen (150 % scaling is about this tall).
constexpr int kTitleBar = 48;

SDL_Window* g_window = nullptr;
bool g_fullscreen = false;
std::filesystem::path g_ui_file;

std::vector<Rect> displays() {
    std::vector<Rect> all;
    for (int i = 0; i < SDL_GetNumVideoDisplays(); ++i) {
        SDL_Rect r{};
        // The usable area, so that a window never starts under the taskbar.
        if (SDL_GetDisplayUsableBounds(i, &r) == 0) all.push_back({r.x, r.y, r.w, r.h});
    }
    return all;
}

// The windowed place, into `prefs`.
void read_place(ui::Prefs& prefs) {
    if (!g_window || g_fullscreen) return;
    if (SDL_GetWindowFlags(g_window) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)) return;
    SDL_GetWindowPosition(g_window, &prefs.window_x, &prefs.window_y);
    SDL_GetWindowSize(g_window, &prefs.window_w, &prefs.window_h);
}

// The file also holds the theme and the language: read, change, write.
void keep(const ui::Prefs& prefs) {
    std::string error;
    if (!ui::save(g_ui_file, prefs, &error)) {
        std::fprintf(stderr, "[fsr] window settings not saved: %s\n", error.c_str());
    }
}

void cover_display() {
    const int display = std::max(0, SDL_GetWindowDisplayIndex(g_window));
    SDL_Rect r{};
    if (SDL_GetDisplayBounds(display, &r) != 0) return;
    const Rect cover = fullscreen_rect({r.x, r.y, r.w, r.h});
    SDL_RestoreWindow(g_window);   // a maximized window does not move
    SDL_SetWindowBordered(g_window, SDL_FALSE);
    SDL_SetWindowPosition(g_window, cover.x, cover.y);
    SDL_SetWindowSize(g_window, cover.w, cover.h);
}

void place_windowed(const ui::Prefs& prefs) {
    const Rect r = restore_rect({prefs.window_x, prefs.window_y, prefs.window_w, prefs.window_h}, displays());
    SDL_SetWindowBordered(g_window, SDL_TRUE);
    SDL_SetWindowSize(g_window, r.w, r.h);
    SDL_SetWindowPosition(g_window, r.x, r.y);
}

}  // namespace

Rect fullscreen_rect(const Rect& display) { return {display.x, display.y, display.w, display.h + 1}; }

Rect restore_rect(const Rect& saved, const std::vector<Rect>& displays) {
    if (displays.empty()) return saved;
    const bool kept = saved.x != -1 || saved.y != -1;
    const int middle = saved.x + saved.w / 2;
    for (const Rect& d : displays) {
        if (kept && middle >= d.x && middle < d.x + d.w && saved.y >= d.y && saved.y < d.y + d.h) {
            return {saved.x, saved.y, std::min(saved.w, d.w), std::min(saved.h, d.h)};
        }
    }
    const Rect& first = displays.front();
    const int w = std::min(saved.w, first.w), h = std::min(saved.h, first.h - kTitleBar);
    return {first.x + (first.w - w) / 2, first.y + std::max((first.h - h) / 2, kTitleBar), w, h};
}

std::uint64_t next_frame(std::uint64_t due, std::uint64_t now, std::uint64_t period) {
    return std::max(due + period, now);
}

void pace_frame(SDL_Window* window) {
    static std::uint64_t due = 0;
    SDL_DisplayMode mode{};
    const bool known = window && SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(window), &mode) == 0 &&
                       mode.refresh_rate > 0;
    // One above: a 143.9 Hz display is reported as 143, and where vertical sync
    // works it is the one to set the pace.
    const std::uint64_t rate = known ? mode.refresh_rate + 1 : 60;
    const std::uint64_t second = SDL_GetPerformanceFrequency();
    const std::uint64_t now = SDL_GetPerformanceCounter();
    due = next_frame(due, now, second / rate);
    // Whole milliseconds only, no spinning: what is left over is made up by the
    // next frame, which counts from `due` and not from here.
    SDL_Delay(static_cast<Uint32>((due - now) * 1000 / second));
}

bool open(const std::filesystem::path& ui_file) {
    if (g_window) return true;
    // Read when the video starts: the program scales for the monitor itself,
    // instead of Windows stretching (and blurring) its picture.
    SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS", "permonitorv2");
    SDL_SetHint("SDL_WINDOWS_DPI_SCALING", "0");
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "[fsr] window: %s\n", SDL_GetError());
        return false;
    }
    g_ui_file = ui_file;
    ui::Prefs prefs;
    ui::load(g_ui_file, prefs);
    // Scripted launcher checks ask for no window on screen (docs/DESIGN.md).
    const char* hidden_env = std::getenv("LNG_TEST_HIDDEN");
    const bool hidden = hidden_env && *hidden_env && *hidden_env != '0';
    g_window = SDL_CreateWindow(kTitle, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, prefs.window_w,
                                prefs.window_h,
                                SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
                                    (hidden ? SDL_WINDOW_HIDDEN : 0));
    if (!g_window) {
        std::fprintf(stderr, "[fsr] window: %s\n", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return false;
    }
    place_windowed(prefs);
    g_fullscreen = prefs.fullscreen;
    if (g_fullscreen) cover_display();
    if (!hidden) SDL_RaiseWindow(g_window);
    return true;
}

void remember() {
    if (!g_window || g_fullscreen) return;
    ui::Prefs prefs;
    ui::load(g_ui_file, prefs);
    read_place(prefs);
    keep(prefs);
}

void close() {
    if (!g_window) return;
    ui::Prefs prefs;
    ui::load(g_ui_file, prefs);
    if (!g_fullscreen) {
        read_place(prefs);
        keep(prefs);
    }
    SDL_DestroyWindow(g_window);
    g_window = nullptr;
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

void fresh_input() {
    // Every user at once, as SDL_Quit did between the launcher and the game:
    // the controller names' table is read again, with the hints then in force.
    for (const Uint32 part : {SDL_INIT_GAMECONTROLLER, SDL_INIT_HAPTIC, SDL_INIT_JOYSTICK, SDL_INIT_SENSOR}) {
        while (SDL_WasInit(part)) SDL_QuitSubSystem(part);
    }
    SDL_ResetHints();
}

SDL_Window* handle() { return g_window; }

bool fullscreen() { return g_fullscreen; }

void set_fullscreen(bool on) {
    if (!g_window || on == g_fullscreen) return;
    ui::Prefs prefs;
    ui::load(g_ui_file, prefs);
    read_place(prefs);   // before leaving the window
    g_fullscreen = on;
    prefs.fullscreen = on;
    if (on) cover_display();
    else place_windowed(prefs);
    keep(prefs);
}

}  // namespace fsr::window
