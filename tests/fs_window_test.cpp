// fs_window_test.cpp — where the program's one window goes (src/fs_window.h).
// The arithmetic and what is set up around the window; no window is shown.
//
//   ctest --test-dir build -R fs_window

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <cstdio>
#include <cstring>
#include <vector>

#include "fs_window.h"

namespace {

using fsr::window::Rect;

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (ok) return;
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
}
#define CHECK(x) check((x), #x, __LINE__)

bool same(const Rect& a, const Rect& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }

}  // namespace

int main() {
    using fsr::window::fullscreen_rect;
    using fsr::window::restore_rect;
    const Rect main_display{0, 0, 1920, 1080};
    const Rect left{-1920, 0, 1920, 1080};
    const std::vector<Rect> one{main_display};
    const std::vector<Rect> two{main_display, left};

    // One pixel taller than the monitor it covers.
    CHECK(same(fullscreen_rect(main_display), {0, 0, 1920, 1081}));
    CHECK(same(fullscreen_rect({1920, 100, 1280, 1024}), {1920, 100, 1280, 1025}));

    // A kept place comes back as it was, also on a second monitor.
    CHECK(same(restore_rect({100, 50, 1000, 700}, one), {100, 50, 1000, 700}));
    CHECK(same(restore_rect({-1700, 40, 1600, 900}, two), {-1700, 40, 1600, 900}));
    // No place yet, or one on a monitor that is gone: centred on the first.
    CHECK(same(restore_rect({-1, -1, 1280, 720}, one), {320, 180, 1280, 720}));
    CHECK(same(restore_rect({-1700, 40, 1600, 900}, one), {160, 90, 1600, 900}));
    // Larger than the monitor: cut down to it, under its title bar.
    CHECK(same(restore_rect({-1, -1, 4000, 3000}, one), {0, 48, 1920, 1032}));
    // A small laptop screen: the title bar stays reachable.
    CHECK(same(restore_rect({-1, -1, 1280, 720}, {{0, 0, 1366, 728}}), {43, 48, 1280, 680}));
    // No monitor at all (nothing to ask): as kept.
    CHECK(same(restore_rect({100, 50, 1000, 700}, {}), {100, 50, 1000, 700}));

    // The menus' pace: a frame is due one period after the last one's, so what a
    // wait leaves over does not add up; a late one goes at once and starts again.
    CHECK(fsr::window::next_frame(1000, 1010, 100) == 1100);
    CHECK(fsr::window::next_frame(1100, 1099, 100) == 1200);
    CHECK(fsr::window::next_frame(1000, 1500, 100) == 1500);
    CHECK(fsr::window::next_frame(0, 5000, 100) == 5000);

    // The launcher's input choices do not reach the game: it starts them afresh,
    // as when SDL was shut down between the two.
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
    CHECK(SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0);
    CHECK(SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0);   // two users of it
    fsr::window::fresh_input();
    CHECK(SDL_WasInit(SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) == 0);
    CHECK(SDL_GetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS) == nullptr);

#ifdef _WIN32
    // The program scales for the monitor itself (not Windows, which blurs), and
    // says so before SDL's video starts. The dummy driver makes no window.
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    if (fsr::window::open("fs_window_test.ini")) fsr::window::close();
    const char* aware = SDL_GetHint("SDL_WINDOWS_DPI_AWARENESS");
    const char* scaling = SDL_GetHint("SDL_WINDOWS_DPI_SCALING");
    CHECK(aware && std::strcmp(aware, "permonitorv2") == 0);
    CHECK(scaling && std::strcmp(scaling, "0") == 0);
    std::remove("fs_window_test.ini");
#endif
    SDL_Quit();

    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("fs_window: ok\n");
    return 0;
}
