#include "fs_manage.h"

#include <algorithm>

namespace fsr::manage {

namespace {

// Bytes of the character starting at utf8[at].
std::size_t length_at(std::string_view utf8, std::size_t at) {
    std::size_t end = at + 1;
    while (end < utf8.size() && (static_cast<unsigned char>(utf8[end]) & 0xC0) == 0x80) ++end;
    return end - at;
}

std::size_t characters(std::string_view utf8) {
    std::size_t count = 0;
    for (std::size_t at = 0; at < utf8.size(); at += length_at(utf8, at)) ++count;
    return count;
}

void append(std::string& name, std::string_view one) {
    if (characters(name) < save::kNameMax) name += one;
}

void pop(std::string& name) {
    while (!name.empty()) {
        const unsigned char last = static_cast<unsigned char>(name.back());
        name.pop_back();
        if ((last & 0xC0) != 0x80) return;
    }
}

int first_empty(const Flags& used, const Flags& writable) {
    for (int file = 0; file < save::kFileCount; ++file) {
        if (!used[file] && writable[file]) return file;
    }
    return -1;
}

// The cursor after the directions in `pressed`: rows of kColumns characters and
// one of buttons under them, each row and column going round.
int move(int cursor, unsigned pressed) {
    const int n = static_cast<int>(cells().size());
    const int char_rows = (n + kColumns - 1) / kColumns;
    const bool on_buttons = cursor >= n;
    int row = on_buttons ? char_rows : cursor / kColumns;
    int column = on_buttons ? cursor - n : cursor % kColumns;
    const auto length = [&](int r) {
        return r == char_rows ? static_cast<int>(kButtons) : std::min(kColumns, n - r * kColumns);
    };
    if (pressed & (select::kLeft | select::kRight)) {
        const int step = pressed & select::kLeft ? -1 : 1;
        column = (column + step + length(row)) % length(row);
    } else {
        const int rows = char_rows + 1;
        const int next = (row + (pressed & select::kUp ? -1 : 1) + rows) % rows;
        if (next == char_rows && row != char_rows) column = column * kButtons / kColumns;
        if (next != char_rows && row == char_rows) column *= kColumns / kButtons;
        row = next;
        column = std::min(column, length(row) - 1);
    }
    return row == char_rows ? n + column : row * kColumns + column;
}

Request accept(const State& state) {
    if (!save::valid_name(state.name) || state.name.find_first_not_of(' ') == std::string::npos) return {};
    return {state.creating ? Request::Kind::Create : Request::Kind::Rename, state.file, state.name};
}

void to_menu(State& state) {
    state.screen = Screen::Menu;
    state.cursor = 0;
    state.typed = false;
}

}  // namespace

const std::vector<std::string>& cells() {
    static const std::vector<std::string> all = [] {
        std::vector<std::string> out;
        for (const std::string& c : save::name_characters()) {
            if (c != " ") out.push_back(c);
        }
        return out;
    }();
    return all;
}

std::vector<Item> items(int column, const Flags& used, const Flags& writable) {
    std::vector<Item> out;
    if (first_empty(used, writable) >= 0) out.push_back(Item::New);
    if (column >= 0 && column < save::kFileCount && used[column] && writable[column]) {
        out.push_back(Item::Rename);
        out.push_back(Item::Erase);
    }
    out.push_back(Item::Back);
    return out;
}

void open(State& state, int seat, int file, std::string_view name) {
    state = {};
    state.screen = Screen::Menu;
    state.seat = seat;
    state.column = file;
    state.column_name = name;
}

Request press(State& state, unsigned pressed, const Flags& used, const Flags& writable) {
    const bool cancel = pressed & (select::kCancel | select::kLeave);
    const unsigned directions = pressed & (select::kUp | select::kDown | select::kLeft | select::kRight);
    const bool confirm = pressed & select::kConfirm;
    switch (state.screen) {
        case Screen::Closed:
            break;
        case Screen::Menu: {
            const std::vector<Item> list = items(state.column, used, writable);
            const int count = static_cast<int>(list.size());
            state.cursor = std::min(state.cursor, count - 1);
            if (cancel) {
                state = {};
            } else if (pressed & (select::kUp | select::kDown)) {
                state.cursor = (state.cursor + (pressed & select::kUp ? -1 : 1) + count) % count;
            } else if (confirm) {
                switch (list[state.cursor]) {
                    case Item::New:
                        state.screen = Screen::Name;
                        state.creating = true;
                        state.file = first_empty(used, writable);
                        state.name.clear();
                        state.cursor = 0;
                        break;
                    case Item::Rename:
                        state.screen = Screen::Name;
                        state.creating = false;
                        state.file = state.column;
                        state.name = state.column_name;
                        state.cursor = 0;
                        break;
                    case Item::Erase:
                        state.screen = Screen::Erase;
                        state.file = state.column;
                        state.cursor = kEraseNo;   // confirming twice must not erase
                        break;
                    case Item::Back:
                        state = {};
                        break;
                }
            }
            break;
        }
        case Screen::Name: {
            const int n = static_cast<int>(cells().size());
            if (pressed & select::kLeave) {
                to_menu(state);
            } else if (pressed & select::kErase) {
                pop(state.name);
            } else if (pressed & select::kCancel) {
                if (state.name.empty()) to_menu(state);
                else pop(state.name);
                state.typed = false;
            } else if (pressed & select::kStart) {
                return accept(state);
            } else if (directions) {
                state.cursor = move(state.cursor, directions);
                state.typed = false;
            } else if (confirm) {
                if (state.typed) return accept(state);
                if (state.cursor < n) append(state.name, cells()[state.cursor]);
                else if (state.cursor == n + kSpace) append(state.name, " ");
                else if (state.cursor == n + kDelete) pop(state.name);
                else if (state.cursor == n + kOk) return accept(state);
                else to_menu(state);
            }
            break;
        }
        case Screen::Erase:
            if (cancel) {
                to_menu(state);
            } else if (directions) {
                state.cursor = state.cursor == kEraseYes ? kEraseNo : kEraseYes;
            } else if (confirm) {
                if (state.cursor == kEraseYes) return {Request::Kind::Erase, state.file, {}};
                to_menu(state);
            }
            break;
    }
    return {};
}

Request click(State& state, int index, const Flags& used, const Flags& writable) {
    state.cursor = index;
    state.typed = false;
    return press(state, select::kConfirm, used, writable);
}

void type(State& state, std::string_view utf8) {
    if (state.screen != Screen::Name) return;
    for (std::size_t at = 0; at < utf8.size(); at += length_at(utf8, at)) {
        const std::string one(utf8.substr(at, length_at(utf8, at)));
        if (one != " " && std::find(cells().begin(), cells().end(), one) == cells().end()) continue;
        append(state.name, one);
        state.typed = true;
    }
}

void done(State& state, bool ok) {
    if (ok) state = {};
}

}  // namespace fsr::manage
