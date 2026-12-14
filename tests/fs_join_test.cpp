// fs_join_test.cpp — joining a local game by pressing a button (src/fs_join.h).
// Invented controller lists: no SDL, no hardware.
//
//   ctest --test-dir build -R fs_join

#include <cstdio>
#include <string>
#include <vector>

#include "fs_join.h"

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (ok) return;
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
}
#define CHECK(x) check((x), #x, __LINE__)

using namespace fsr;

LocalPad pad(const char* path, const char* guid, int light) {
    LocalPad p;
    p.path = path;
    p.guid = guid;
    p.light = light;
    return p;
}

}  // namespace

int main() {
    const LocalPad a = pad("path-a", "xbox", 0), b = pad("path-b", "xbox", 1),
                   c = pad("path-c", "xbox", 2);
    const std::vector<LocalPad> pads{a, b, c};

    // Places go in the order people press, whatever the list says.
    {
        Board board{};
        CHECK(join_pad(board, pads, 2) == 0);
        CHECK(join_pad(board, pads, 0) == 1);
        CHECK(join_pad(board, pads, 2) == -1);   // twice
        CHECK(join_pad(board, pads, 7) == -1);   // nothing there
        CHECK(seat_of(board, pads, 2) == 0);
        CHECK(seat_of(board, pads, 1) == -1);
        const auto at = resolve(board, pads);
        CHECK(at[0] == 2 && at[1] == 0 && at[2] == kNoPad && at[3] == kNoPad);

        // The list comes back in another order: each keeps their own.
        const std::vector<LocalPad> turned{c, b, a};
        const auto again = resolve(board, turned);
        CHECK(again[0] == 0 && again[1] == 2);
    }
    // Leaving frees the lowest place for the next one.
    {
        Board board{};
        join_pad(board, pads, 0);
        join_pad(board, pads, 1);
        join_pad(board, pads, 2);
        leave(board, 1);
        CHECK(ready_players(board) == 0);        // a gap at P2
        CHECK(join_pad(board, pads, 1) == 1);
        CHECK(ready_players(board) == 3);
        leave(board, 2);
        CHECK(ready_players(board) == 2);
        leave(board, 1);
        CHECK(ready_players(board) == 0);        // one alone
    }
    // The keyboard takes a place of its own, once.
    {
        Board board{};
        CHECK(keyboard_seat(board) == -1);
        join_pad(board, pads, 0);
        CHECK(join_keyboard(board) == 1);
        CHECK(join_keyboard(board) == -1);
        CHECK(keyboard_seat(board) == 1);
        CHECK(resolve(board, pads)[1] == kNoPad);
        CHECK(ready_players(board) == 2);
    }
    // A controller that is gone leaves its place waiting.
    {
        Board board{};
        join_pad(board, pads, 0);
        join_pad(board, pads, 1);
        const std::vector<LocalPad> only{pad("path-a", "xbox", 0)};
        const auto at = resolve(board, only);
        CHECK(at[0] == 0 && at[1] == 1 + 1);     // pads.size() + place
    }
    // Plugged elsewhere its path changes: model and light find it, and a place
    // that falls back never takes another's own device.
    {
        Board board{};
        join_pad(board, pads, 0);                // P1: a
        join_pad(board, pads, 1);                // P2: b
        const std::vector<LocalPad> moved{pad("path-b", "xbox", 0), pad("path-new", "xbox", 1)};
        const auto at = resolve(board, moved);
        CHECK(at[1] == 0);                       // b by its path
        CHECK(at[0] == 2 + 0);                   // a: no light 0 left, waits
    }
    // Without paths (old SDL) model and light are used.
    {
        Board board{};
        const std::vector<LocalPad> bare{pad("", "xbox", 0), pad("", "xbox", 1)};
        join_pad(board, bare, 1);
        CHECK(resolve(board, bare)[0] == 1);
    }
    // A path can be a slot number (XInput): another model there is not the same
    // controller.
    {
        Board board{};
        join_pad(board, pads, 0);                // path-a, xbox
        const std::vector<LocalPad> other{pad("path-a", "switch", 3)};
        CHECK(resolve(board, other)[0] == 1);    // waits
    }
    // Without a light, a second pad of the same model is not taken for the one
    // that went away.
    {
        Board board{};
        const std::vector<LocalPad> dark{pad("path-a", "xbox", -1), pad("path-b", "xbox", -1)};
        join_pad(board, dark, 0);
        const std::vector<LocalPad> left{pad("path-b", "xbox", -1)};
        CHECK(resolve(board, left)[0] == 1);
        CHECK(seat_of(board, left, 0) == -1);
        CHECK(join_pad(board, left, 0) == 1);
    }
    // A joined controller that is gone is named, so that the game does not start.
    {
        Board board{};
        join_keyboard(board);
        join_pad(board, pads, 1);
        CHECK(missing_seat(board, pads) == -1);
        CHECK(missing_seat(board, {a}) == 1);
    }
    if (failures) return 1;
    std::puts("fs_join: ok");
    return 0;
}
