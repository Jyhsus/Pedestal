// fs_menu_test.cpp — what the main menu lists (src/fs_menu.h, docs/DESIGN.md
// section 12). No ROM, no SDL.
//
//   ctest --test-dir build -R fs_menu

#include <cstdio>
#include <vector>

#include "fs_menu.h"

namespace {

using fsr::menu::Entry;
using fsr::menu::Item;
using fsr::menu::Offer;

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (ok) return;
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
}
#define CHECK(x) check((x), #x, __LINE__)

bool same(const std::vector<Entry>& got, const std::vector<Entry>& want) {
    if (got.size() != want.size()) return false;
    for (std::size_t i = 0; i < got.size(); ++i) {
        if (got[i].item != want[i].item || got[i].enabled != want[i].enabled) return false;
    }
    return true;
}

}  // namespace

int main() {
    using fsr::menu::entries;
    CHECK(same(entries(Offer{}), {{Item::Play, true}, {Item::Online, false}, {Item::Settings, true},
                                  {Item::Controls, true}, {Item::Quit, true}}));
    CHECK(entries(Offer{false, true}).at(1).enabled);   // online offered
    CHECK(same(entries(Offer{true}), {{Item::Single, true}, {Item::Play, true}, {Item::Online, false},
                                      {Item::Settings, true}, {Item::Controls, true},
                                      {Item::Quit, true}}));
    // --slot: Play itself starts that file.
    CHECK(same(entries(Offer{true, false, false, true}), entries(Offer{})));
    CHECK(same(entries(Offer{false, false, true}),
               {{Item::Play, true}, {Item::Online, false}, {Item::Settings, true},
                {Item::Controls, true}, {Item::Mods, true}, {Item::Quit, true}}));
    // The focus starts, and comes back to by default, on an entry that is listed.
    using fsr::menu::play_entry;
    CHECK(play_entry(Offer{}) == Item::Play);
    CHECK(play_entry(Offer{true}) == Item::Single);
    CHECK(play_entry(Offer{true, false, false, true}) == Item::Play);   // --slot lists no Single
    if (failures) return 1;
    std::puts("fs_menu_test: ok");
    return 0;
}
