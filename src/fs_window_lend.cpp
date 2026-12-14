// The program's window (fs_window.h) lent to the two that draw on it. Apart
// from fs_window.cpp so that its test needs neither the launcher nor the engine.

#include "fs_window.h"

#include <SDL.h>

#include "host_window.h"
#include "launcher_platform.h"

namespace fsr::window {

bool lend(const std::filesystem::path& ui_file) {
    if (!open(ui_file)) return false;
    launcher_platform_set_external_window(handle());
    gbarecomp::HostWindow::set_external_window({handle(), &set_fullscreen, &fullscreen, kTitle});
    return true;
}

void finish() {
    if (!handle()) return;
    launcher_platform_set_external_window(nullptr);
    gbarecomp::HostWindow::set_external_window({});
    close();
    SDL_Quit();   // nobody else does while the window is lent
}

void flush_input() {
    if (!handle()) return;
    fresh_input();
    SDL_PumpEvents();
    SDL_FlushEvents(SDL_KEYDOWN, SDL_MOUSEWHEEL);
    SDL_FlushEvents(SDL_CONTROLLERBUTTONDOWN, SDL_CONTROLLERBUTTONUP);
}

}  // namespace fsr::window
