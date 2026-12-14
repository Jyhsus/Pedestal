// fs_menu.cpp — see fs_menu.h.

#include "fs_menu.h"

namespace fsr::menu {

std::vector<Entry> entries(const Offer& offer) {
    std::vector<Entry> list;
    if (offer.single && !offer.fixed_slot) list.push_back({Item::Single, true});
    list.push_back({Item::Play, true});
    list.push_back({Item::Online, offer.online});
    list.push_back({Item::Settings, true});
    list.push_back({Item::Controls, true});
    if (offer.mods) list.push_back({Item::Mods, true});
    list.push_back({Item::Quit, true});
    return list;
}

Item play_entry(const Offer& offer) { return entries(offer).front().item; }

}  // namespace fsr::menu
