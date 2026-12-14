#include "fs_join.h"

namespace fsr {

PadId pad_id(const LocalPad& pad) { return {pad.path, pad.guid, pad.light}; }

std::array<int, kPadPlayers> resolve(const Board& board, const std::vector<LocalPad>& pads) {
    std::array<int, kPadPlayers> at;
    at.fill(kNoPad);
    std::vector<bool> taken(pads.size(), false);
    const auto claim = [&](auto&& same) {
        for (int seat = 0; seat < kPadPlayers; ++seat) {
            if (board[seat].device != Device::Pad || at[seat] != kNoPad) continue;
            for (std::size_t i = 0; i < pads.size(); ++i) {
                if (taken[i] || !same(board[seat].pad, pads[i])) continue;
                taken[i] = true;
                at[seat] = static_cast<int>(i);
                break;
            }
        }
    };
    // Every place's own device first, so that a fallback never takes another's.
    // The model is compared too: with XInput the path is only a slot number.
    claim([](const PadId& id, const LocalPad& pad) {
        return !id.path.empty() && id.path == pad.path && id.guid == pad.guid;
    });
    // Without a light nothing tells two of a model apart: wait for the path.
    claim([](const PadId& id, const LocalPad& pad) {
        return id.light >= 0 && id.guid == pad.guid && id.light == pad.light;
    });
    for (int seat = 0; seat < kPadPlayers; ++seat) {
        if (board[seat].device == Device::Pad && at[seat] == kNoPad) {
            at[seat] = static_cast<int>(pads.size()) + seat;
        }
    }
    return at;
}

namespace {

int free_seat(const Board& board) {
    for (int seat = 0; seat < kPadPlayers; ++seat) {
        if (board[seat].device == Device::None) return seat;
    }
    return -1;
}

}  // namespace

int join_pad(Board& board, const std::vector<LocalPad>& pads, int index) {
    if (index < 0 || index >= static_cast<int>(pads.size()) || seat_of(board, pads, index) >= 0) return -1;
    const int seat = free_seat(board);
    if (seat >= 0) board[seat] = {Device::Pad, pad_id(pads[index])};
    return seat;
}

int join_keyboard(Board& board) {
    if (keyboard_seat(board) >= 0) return -1;
    const int seat = free_seat(board);
    if (seat >= 0) board[seat] = {Device::Keyboard, {}};
    return seat;
}

void leave(Board& board, int seat) {
    if (seat >= 0 && seat < kPadPlayers) board[seat] = {};
}

int missing_seat(const Board& board, const std::vector<LocalPad>& pads) {
    const auto at = resolve(board, pads);
    for (int seat = 0; seat < kPadPlayers; ++seat) {
        if (board[seat].device == Device::Pad && at[seat] >= static_cast<int>(pads.size())) return seat;
    }
    return -1;
}

int seat_of(const Board& board, const std::vector<LocalPad>& pads, int index) {
    const auto at = resolve(board, pads);
    for (int seat = 0; seat < kPadPlayers; ++seat) {
        if (at[seat] == index && index >= 0 && index < static_cast<int>(pads.size())) return seat;
    }
    return -1;
}

int keyboard_seat(const Board& board) {
    for (int seat = 0; seat < kPadPlayers; ++seat) {
        if (board[seat].device == Device::Keyboard) return seat;
    }
    return -1;
}

int ready_players(const Board& board) {
    int count = 0;
    while (count < kPadPlayers && board[count].device != Device::None) ++count;
    for (int seat = count; seat < kPadPlayers; ++seat) {
        if (board[seat].device != Device::None) return 0;
    }
    return count >= 2 ? count : 0;
}

}  // namespace fsr
