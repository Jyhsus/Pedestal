#pragma once
// fs_crystal.h — the look of the original game's file and player screens, drawn
// with Dear ImGui and nothing taken from the cartridge (docs/DESIGN.md
// section 12): an ice-blue background of crystal facets, a purple ribbon for
// the title and the file bars, navy for the empty ones and orange for the name
// of the one with a game in it.

#include "imgui.h"

namespace fsr::crystal {

// The whole window's background. `dim` (0 = bright, 1 = dark) follows the theme.
void backdrop(ImDrawList* draw, ImVec2 size, float dim, float alpha = 1.0f);

// The title: a purple ribbon with slanted ends and a small crystal at its left.
// Returns the ribbon's size so that the page can place what follows.
ImVec2 ribbon_size(ImFont* font, const char* text);
void ribbon(ImDrawList* draw, ImVec2 at, ImFont* font, const char* text);

// One file's bar: navy, the number in a diamond at the left, and, when it holds
// a game, the name on an orange tab. `tab_w` is the tab's width.
void file_bar(ImDrawList* draw, ImVec2 at, ImVec2 end, float rounding, bool used, float tab_w);
// The diamond with the file's number at `centre`.
void number_diamond(ImDrawList* draw, ImVec2 centre, float half, int number, ImFont* font);

}  // namespace fsr::crystal
