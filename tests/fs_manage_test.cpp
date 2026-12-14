// fs_manage_test.cpp — managing save files from the character-select page
// (src/fs_manage.h). Invented files: nothing is read or written.
//
//   ctest --test-dir build -R fs_manage

#include <cstdio>
#include <string>
#include <vector>

#include "fs_manage.h"

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (ok) return;
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
}
#define CHECK(x) check((x), #x, __LINE__)

using namespace fsr;
using manage::Item;
using manage::Screen;
using Kind = manage::Request::Kind;

const manage::Flags kAll{true, true, true, true};

}  // namespace

int main() {
    const manage::Flags used{true, false, false, true};
    const int n = static_cast<int>(manage::cells().size());

    // What can be done depends on the column's file.
    {
        CHECK((manage::items(kGuestFile, used, kAll) == std::vector<Item>{Item::New, Item::Back}));
        CHECK((manage::items(0, used, kAll) ==
               std::vector<Item>{Item::New, Item::Rename, Item::Erase, Item::Back}));
        CHECK((manage::items(0, kAll, kAll) ==
               std::vector<Item>{Item::Rename, Item::Erase, Item::Back}));
        CHECK((manage::items(0, used, manage::Flags{}) == std::vector<Item>{Item::Back}));
    }
    // The grid has no space of its own: there is a button for it.
    {
        CHECK(n > 60);
        for (const std::string& c : manage::cells()) CHECK(c != " ");
    }
    // Erasing starts on Cancel.
    {
        manage::State state;
        manage::open(state, 1, 0, "Uno");
        CHECK(state.screen == Screen::Menu && state.seat == 1);
        manage::press(state, select::kDown, used, kAll);
        manage::press(state, select::kDown, used, kAll);   // New, Rename, Erase
        CHECK(manage::press(state, select::kConfirm, used, kAll).kind == Kind::None);
        CHECK(state.screen == Screen::Erase && state.cursor == manage::kEraseNo);
        CHECK(manage::press(state, select::kConfirm, used, kAll).kind == Kind::None);
        CHECK(state.screen == Screen::Menu);
        manage::press(state, select::kDown, used, kAll);
        manage::press(state, select::kDown, used, kAll);
        manage::press(state, select::kConfirm, used, kAll);
        manage::press(state, select::kLeft, used, kAll);
        const manage::Request asked = manage::press(state, select::kConfirm, used, kAll);
        CHECK(asked.kind == Kind::Erase && asked.file == 0);
        manage::done(state, false);
        CHECK(state.screen == Screen::Erase);
        manage::done(state, true);
        CHECK(state.screen == Screen::Closed);
    }
    // A new file goes in the first empty one; names have 1 to 6 characters.
    {
        manage::State state;
        manage::open(state, 0, kGuestFile, "");
        manage::press(state, select::kConfirm, used, kAll);   // New
        CHECK(state.screen == Screen::Name && state.creating && state.file == 1);
        CHECK(manage::press(state, select::kConfirm | select::kStart, used, kAll).kind == Kind::None);
        CHECK(state.name.empty());   // Start accepts, and nothing is not a name
        for (int i = 0; i < 7; ++i) manage::press(state, select::kConfirm, used, kAll);
        CHECK(state.name == "AAAAAA");
        const manage::Request asked = manage::press(state, select::kStart, used, kAll);
        CHECK(asked.kind == Kind::Create && asked.file == 1 && asked.name == "AAAAAA");
    }
    {
        manage::State state;
        manage::open(state, 0, kGuestFile, "");
        manage::press(state, select::kConfirm, used, kAll);
        manage::type(state, "   ");
        CHECK(manage::press(state, select::kStart, used, kAll).kind == Kind::None);
    }
    // B deletes, and with nothing left goes back; Escape goes back at once.
    {
        manage::State state;
        manage::open(state, 0, 3, "Dos");
        manage::press(state, select::kDown, used, kAll);
        manage::press(state, select::kConfirm, used, kAll);   // Rename
        CHECK(state.screen == Screen::Name && !state.creating && state.name == "Dos");
        manage::press(state, select::kCancel, used, kAll);
        CHECK(state.name == "Do");
        manage::press(state, select::kCancel, used, kAll);
        manage::press(state, select::kCancel, used, kAll);
        CHECK(state.screen == Screen::Name && state.name.empty());
        manage::press(state, select::kCancel, used, kAll);
        CHECK(state.screen == Screen::Menu);
        manage::press(state, select::kDown, used, kAll);
        manage::press(state, select::kConfirm, used, kAll);
        manage::press(state, select::kLeave, used, kAll);
        CHECK(state.screen == Screen::Menu);
        manage::press(state, select::kLeave, used, kAll);
        CHECK(state.screen == Screen::Closed);
    }
    // Typing keeps only what the game can write, and Enter then accepts.
    {
        manage::State state;
        manage::open(state, 0, kGuestFile, "");
        manage::press(state, select::kConfirm, used, kAll);
        manage::type(state, "Li@nk_");
        CHECK(state.name == "Link");
        const manage::Request asked = manage::press(state, select::kConfirm, used, kAll);
        CHECK(asked.kind == Kind::Create && asked.name == "Link");
    }
    // Backspace corrects what was typed, and Enter still accepts.
    {
        manage::State state;
        manage::open(state, 0, kGuestFile, "");
        manage::press(state, select::kConfirm, used, kAll);
        manage::type(state, "Linkk");
        manage::press(state, select::kErase, used, kAll);
        const manage::Request asked = manage::press(state, select::kConfirm, used, kAll);
        CHECK(asked.kind == Kind::Create && asked.name == "Link");
    }
    // Moving on the grid: round, and down to the buttons.
    {
        manage::State state;
        manage::open(state, 0, kGuestFile, "");
        manage::press(state, select::kConfirm, used, kAll);
        manage::press(state, select::kLeft, used, kAll);
        CHECK(state.cursor == manage::kColumns - 1);
        manage::press(state, select::kRight, used, kAll);
        CHECK(state.cursor == 0);
        manage::press(state, select::kUp, used, kAll);
        CHECK(state.cursor == n + manage::kSpace);
        manage::press(state, select::kDown, used, kAll);
        CHECK(state.cursor == 0);
        manage::press(state, select::kDown, used, kAll);
        CHECK(state.cursor == manage::kColumns);
        CHECK(manage::click(state, n + manage::kCancel, used, kAll).kind == Kind::None);
        CHECK(state.screen == Screen::Menu);
    }

    if (!failures) std::puts("fs_manage: all checks passed");
    return failures ? 1 : 0;
}
