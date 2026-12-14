#pragma once
// fs_select_page.h — the four columns of the character-select page and the
// countdown over them (docs/DESIGN.md section 12). Drawing only: the rules are
// fs_select.h, and the clicks go back to the caller.

#include <array>
#include <cstdint>
#include <string>

#include "imgui.h"
#include "launcher_theme.h"

#include "fs_link_sprites.h"
#include "fs_select.h"

namespace fsr::select {

struct Column {
    bool joined = false, keyboard = false, connected = false, ready = false;
    bool identifying = false;   // the pad's identify button is held
    bool lit = false;           // the device is sending the game's input
    LngColor colour{};
    std::string file, device;          // what the column says it plays
    const char* identify = nullptr;    // the name of the pad's identify button
};

struct Look {
    const LauncherTheme& theme;
    ImFont* big;
    ImFont* strong;
    ImFont* small;
    bool keyboard_free;   // the keyboard has no column yet
    bool still = false;   // under the file panel: no buttons to take its clicks
};

struct Click {
    int seat = -1;
    Action action = Action::None;
};

// Draws the columns in the box at `at`; `left` is what countdown() said.
Click draw_columns(const Look& look, const std::array<Column, kPadPlayers>& columns,
                   const LinkSprites& sprites, ImVec2 at, ImVec2 size, std::uint64_t now,
                   int left);

}  // namespace fsr::select
