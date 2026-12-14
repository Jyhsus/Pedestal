// fs_select_test.cpp — the rules of the character-select page (src/fs_select.h).
// Invented controller lists: no SDL, no hardware.
//
//   ctest --test-dir build -R fs_select

#include <cstdio>
#include <map>
#include <vector>

#include "fs_select.h"

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (ok) return;
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
}
#define CHECK(x) check((x), #x, __LINE__)

using namespace fsr;
using select::Action;
using select::Outcome;

LocalPad pad(const char* path, int light) {
    LocalPad p;
    p.path = path;
    p.guid = "xbox";
    p.light = light;
    return p;
}

}  // namespace

int main() {
    const std::vector<LocalPad> two{pad("a", 0), pad("b", 1)};
    const std::vector<LocalPad> only_a{two[0]};
    const select::Used used{true, true, false, false};

    // What is held when a device is first seen is not a press.
    {
        std::map<int, unsigned> was;
        CHECK(select::pressed(was, 1, select::kConfirm) == 0);
        CHECK(select::pressed(was, 1, select::kConfirm) == 0);
        CHECK(select::pressed(was, 1, 0) == 0);
        CHECK(select::pressed(was, 1, select::kConfirm) == select::kConfirm);
    }
    // A stick or a D-pad held moves one step.
    {
        std::map<int, unsigned> was;
        select::pressed(was, 1, 0);
        CHECK(select::pressed(was, 1, select::kDown) == select::kDown);
        CHECK(select::pressed(was, 1, select::kDown) == 0);
    }
    // One press, one action.
    {
        CHECK(select::action_for(select::kConfirm, false) == Action::Join);
        CHECK(select::action_for(select::kConfirm, true) == Action::Confirm);
        CHECK(select::action_for(select::kCancel, true) == Action::Back);
        CHECK(select::action_for(select::kCancel, false) == Action::Back);
        CHECK(select::action_for(select::kUp, true) == Action::Previous);
        CHECK(select::action_for(select::kDown, true) == Action::Next);
        CHECK(select::action_for(select::kDown, false) == Action::None);
        CHECK(select::action_for(select::kManage, false) == Action::Manage);
        CHECK(select::action_for(select::kDrop, true) == Action::Drop);
        CHECK(select::action_for(0, true) == Action::None);
    }
    // Two columns never end with one file.
    {
        Board board{};
        select::State state;
        select::Files file{kGuestFile, kGuestFile, kGuestFile, kGuestFile};
        join_pad(board, two, 0);
        select::settle(file, board, used, 0);
        join_pad(board, two, 1);
        select::settle(file, board, used, 1);
        CHECK(file[0] == 0 && file[1] == 1);
        // File 0 is P1's: from file 1, the next one for P2 is Guest, then file 1.
        select::apply(state, board, file, used, 1, Action::Next);
        CHECK(file[1] == kGuestFile);
        select::apply(state, board, file, used, 1, Action::Next);
        CHECK(file[1] == 1);
        select::apply(state, board, file, used, 1, Action::Previous);
        CHECK(file[1] == kGuestFile);
        select::apply(state, board, file, used, 0, Action::Back);   // P1 leaves
        select::apply(state, board, file, used, 1, Action::Next);
        CHECK(file[1] == 0);
        join_pad(board, two, 0);
        select::settle(file, board, used, 0);
        CHECK(file[0] == 1);   // not the 0 it had
    }
    // With no file created there is only Guest.
    {
        Board board{};
        select::State state;
        select::Files file{0, 1, kGuestFile, kGuestFile};
        const select::Used none{};
        join_pad(board, two, 0);
        select::settle(file, board, none, 0);
        CHECK(file[0] == kGuestFile);
        select::apply(state, board, file, none, 0, Action::Next);
        CHECK(file[0] == kGuestFile);
    }
    // Back steps out: ready, choosing, out, menu.
    {
        Board board{};
        select::State state;
        select::Files file{kGuestFile, kGuestFile, kGuestFile, kGuestFile};
        join_pad(board, two, 0);
        join_pad(board, two, 1);
        select::apply(state, board, file, used, 0, Action::Confirm);
        CHECK(state.ready[0]);
        select::apply(state, board, file, used, 0, Action::Next);   // ready: the file stays
        CHECK(file[0] == kGuestFile);
        CHECK(select::apply(state, board, file, used, -1, Action::Back) == Outcome::None);
        select::apply(state, board, file, used, 0, Action::Back);
        CHECK(!state.ready[0] && board[0].device == Device::Pad);
        select::apply(state, board, file, used, 0, Action::Back);
        CHECK(board[0].device == Device::None);
        select::apply(state, board, file, used, 1, Action::Back);
        CHECK(select::apply(state, board, file, used, -1, Action::Back) == Outcome::ToMenu);
        CHECK(select::apply(state, board, file, used, -1, Action::Manage) == Outcome::ToFiles);
    }
    // B or Esc from a device without a column stops the count.
    {
        Board board{};
        select::State state;
        select::Files file{kGuestFile, kGuestFile, kGuestFile, kGuestFile};
        join_pad(board, two, 0);
        join_pad(board, two, 1);
        state.ready = {true, true, false, false};
        CHECK(select::countdown(state, select::can_start(state, board, two), 1000) == 3);
        CHECK(select::apply(state, board, file, used, -1, Action::Back) == Outcome::None);
        CHECK(!select::can_start(state, board, two));
        CHECK(board[0].device == Device::Pad && board[1].device == Device::Pad);
    }
    // Only the players whose controller is gone are taken out.
    {
        Board board{};
        select::State state;
        join_pad(board, two, 0);
        join_pad(board, two, 1);
        state.ready = {true, true, false, false};
        CHECK(select::drop_missing(state, board, only_a));
        CHECK(board[0].device == Device::Pad && board[1].device == Device::None);
        CHECK(state.ready[0] && !state.ready[1]);
        CHECK(!select::drop_missing(state, board, only_a));
    }
    // The start needs everybody.
    {
        Board board{};
        select::State state;
        join_pad(board, two, 0);
        state.ready[0] = true;
        CHECK(!select::can_start(state, board, two));   // alone
        join_pad(board, two, 1);
        CHECK(!select::can_start(state, board, two));   // P2 choosing
        state.ready[1] = true;
        CHECK(select::can_start(state, board, two));
        CHECK(!select::can_start(state, board, only_a));   // P2's controller is gone
        join_keyboard(board);
        CHECK(!select::can_start(state, board, two));   // P3 choosing
        state.ready[2] = true;
        CHECK(select::can_start(state, board, two));
        leave(board, 0);
        CHECK(!select::can_start(state, board, two));   // P1 free
    }
    // The countdown runs for three seconds and starts over after a cancel.
    {
        select::State state;
        CHECK(select::countdown(state, false, 500) == -1);
        CHECK(select::countdown(state, true, 1000) == 3);
        CHECK(select::countdown(state, true, 2000) == 2);
        CHECK(select::countdown(state, true, 3999) == 1);
        CHECK(select::countdown(state, true, 4000) == 0);
        CHECK(select::countdown(state, false, 4100) == -1);
        CHECK(select::countdown(state, true, 5000) == 3);
    }

    if (!failures) std::puts("fs_select: all checks passed");
    return failures ? 1 : 0;
}
