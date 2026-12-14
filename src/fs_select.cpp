#include "fs_select.h"

namespace fsr::select {

namespace {

bool held_by_another(const Files& file, const Board& board, int seat, int which) {
    for (int other = 0; other < kPadPlayers; ++other) {
        if (other != seat && board[other].device != Device::None && file[other] == which) return true;
    }
    return false;
}

bool free_file(const Files& file, const Board& board, const Used& used, int seat, int which) {
    return which >= 0 && which < save::kFileCount && used[which] &&
           !held_by_another(file, board, seat, which);
}

// The next choice after the column's one in `step`'s direction: Guest, then the
// free files, round.
void turn(Files& file, const Board& board, const Used& used, int seat, int step) {
    constexpr int kChoices = save::kFileCount + 1;   // Guest first
    int at = file[seat] - kGuestFile;
    for (int i = 0; i < kChoices; ++i) {
        at = (at + step + kChoices) % kChoices;
        const int which = at + kGuestFile;
        if (which == kGuestFile || free_file(file, board, used, seat, which)) {
            file[seat] = which;
            return;
        }
    }
}

}  // namespace

unsigned pressed(std::map<int, unsigned>& was, int device, unsigned held) {
    const auto last = was.find(device);
    const unsigned fresh = last == was.end() ? 0u : held & ~last->second;
    was[device] = held;
    return fresh;
}

Action action_for(unsigned pressed, bool joined) {
    if (pressed & kCancel) return Action::Back;
    if (pressed & kDrop) return Action::Drop;
    if (pressed & kManage) return Action::Manage;
    if (pressed & kConfirm) return joined ? Action::Confirm : Action::Join;
    if (joined && (pressed & kUp)) return Action::Previous;
    if (joined && (pressed & kDown)) return Action::Next;
    return Action::None;
}

void settle(Files& file, const Board& board, const Used& used, int seat) {
    if (free_file(file, board, used, seat, file[seat])) return;
    for (int which = 0; which < save::kFileCount; ++which) {
        if (free_file(file, board, used, seat, which)) {
            file[seat] = which;
            return;
        }
    }
    file[seat] = kGuestFile;
}

Outcome apply(State& state, Board& board, Files& file, const Used& used, int seat, Action action) {
    if (action == Action::Manage) return Outcome::ToFiles;
    const bool joined = seat >= 0 && seat < kPadPlayers && board[seat].device != Device::None;
    if (action == Action::Back) {
        if (!joined) {
            // It has no column to step back from, but it stops a running count.
            if (state.since >= 0) {
                state = {};
                return Outcome::None;
            }
            for (const Joined& other : board) {
                if (other.device != Device::None) return Outcome::None;
            }
            return Outcome::ToMenu;
        }
        if (state.ready[seat]) state.ready[seat] = false;
        else leave(board, seat);
        return Outcome::None;
    }
    if (!joined) return Outcome::None;
    if (action == Action::Confirm) state.ready[seat] = true;
    else if (action == Action::Previous && !state.ready[seat]) turn(file, board, used, seat, -1);
    else if (action == Action::Next && !state.ready[seat]) turn(file, board, used, seat, 1);
    return Outcome::None;
}

bool drop_missing(State& state, Board& board, const std::vector<LocalPad>& pads) {
    bool any = false;
    for (int seat = missing_seat(board, pads); seat >= 0; seat = missing_seat(board, pads)) {
        leave(board, seat);
        state.ready[seat] = false;
        any = true;
    }
    return any;
}

bool can_start(const State& state, const Board& board, const std::vector<LocalPad>& pads) {
    const int players = ready_players(board);
    if (players == 0 || missing_seat(board, pads) >= 0) return false;
    for (int seat = 0; seat < players; ++seat) {
        if (!state.ready[seat]) return false;
    }
    return true;
}

int countdown(State& state, bool can, std::int64_t now_ms) {
    if (!can) {
        state.since = -1;
        return -1;
    }
    if (state.since < 0) state.since = now_ms;
    const std::int64_t left = kCountdownMs - (now_ms - state.since);
    return left <= 0 ? 0 : static_cast<int>((left + 999) / 1000);
}

}  // namespace fsr::select
