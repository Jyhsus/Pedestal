#pragma once
// fs_manage_page.h — the panel over the columns where one player creates,
// renames and erases save files (docs/DESIGN.md section 12). Drawing only: the
// rules are fs_manage.h.

#include <string>

#include "imgui.h"
#include "launcher_theme.h"

#include "fs_manage.h"

namespace fsr::manage {

struct View {
    const LauncherTheme& theme;
    ImFont* title;
    ImFont* strong;
    ImFont* small;
    LngColor colour;                 // of the player who has the panel
    const Flags& used;
    const Flags& writable;
    const std::string& error;        // of the last write, or ""
    bool keyboard = false;           // the panel is the keyboard player's
};

// Draws the panel in the box at `at` and returns the entry clicked, numbered as
// State::cursor, or -1.
int draw_panel(const View& view, const State& state, ImVec2 at, ImVec2 size);

}  // namespace fsr::manage
