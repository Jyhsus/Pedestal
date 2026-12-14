#pragma once
// fs_manage.h — creating, renaming and erasing a save file from the
// character-select page (docs/DESIGN.md section 12): which choices there are,
// the name grid and what each press does. It asks for the write; the caller
// makes it (fs_save.h, through SlotPanel). No SDL calls:
// tests/fs_manage_test.cpp.

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "fs_select.h"

namespace fsr::manage {

enum class Screen { Closed, Menu, Name, Erase };
enum class Item { New, Rename, Erase, Back };

using Flags = std::array<bool, save::kFileCount>;   // used, or writable

constexpr int kColumns = 16;   // of the name grid
// The buttons under the characters, numbered after them.
enum Button { kSpace, kDelete, kOk, kCancel, kButtons };
// The two choices of the erase question.
constexpr int kEraseYes = 0, kEraseNo = 1;

struct State {
    Screen screen = Screen::Closed;
    int seat = -1;              // whose column opened it
    int column = -1;            // the file that column had: a file or kGuestFile
    std::string column_name;    // and its name
    int file = -1;              // the file a request acts on
    int cursor = 0;
    bool creating = false;
    bool typed = false;         // the last input was typing, so Enter accepts
    std::string name;
};

struct Request {
    enum class Kind { None, Create, Rename, Erase } kind = Kind::None;
    int file = -1;
    std::string name;
};

// The grid's characters, in order, without the space.
const std::vector<std::string>& cells();
// New with an empty file to make; Rename and Erase for the column's own file.
std::vector<Item> items(int column, const Flags& used, const Flags& writable);

void open(State& state, int seat, int file, std::string_view name);
// `pressed` is bits of fs_select.h.
Request press(State& state, unsigned pressed, const Flags& used, const Flags& writable);
// The same as confirming entry `index` of the screen (the mouse).
Request click(State& state, int index, const Flags& used, const Flags& writable);
// Characters typed on a keyboard: those on the grid are added to the name.
void type(State& state, std::string_view utf8);
// The write was made: closes. If it failed, stays so that the error is read.
void done(State& state, bool ok);

}  // namespace fsr::manage
