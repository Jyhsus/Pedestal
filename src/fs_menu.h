#pragma once
// fs_menu.h — the entries of the launcher's main menu (docs/DESIGN.md section
// 12). What is offered comes from fs_modes.h and the command line.

#include <vector>

namespace fsr::menu {

enum class Item { Single, Play, Online, Settings, Controls, Mods, Quit };

struct Entry {
    Item item;
    bool enabled;
};

struct Offer {
    bool single = false;       // single player
    bool online = false;       // netplay; listed, but unusable, when false
    bool mods = false;
    bool fixed_slot = false;   // --slot: Play starts that file
};

// Top to bottom.
std::vector<Entry> entries(const Offer& offer);

// The one the menu opens on: the first that starts a game.
Item play_entry(const Offer& offer);

}  // namespace fsr::menu
