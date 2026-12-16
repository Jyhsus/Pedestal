#pragma once
// fs_join.h — who plays with what, as each person joins by pressing a button
// (docs/DESIGN.md section 10). A place keeps the identity of its controller,
// not its position in local_pads(), which changes between runs and when
// controllers come and go. No SDL calls: tests/fs_join_test.cpp.

#include <array>
#include <string>
#include <vector>

#include "fs_pads.h"

namespace fsr {

// What tells one controller from another. `path` names the device itself; the
// model and the player light are what is left when it does not.
struct PadId {
    std::string path, guid;
    int light = -1;
};

enum class Device { None, Pad, Keyboard };

struct Joined {
    Device device = Device::None;
    PadId pad;   // of a Pad
};

using Board = std::array<Joined, kPadPlayers>;

PadId pad_id(const LocalPad& pad);

// The position in `pads` of each place's controller, by path and else by model
// and light; never one controller twice. A place whose controller is not there
// gets pads.size() + place, which connects to nothing and keeps it waiting.
// kNoPad for a place without a controller.
std::array<int, kPadPlayers> resolve(const Board& board, const std::vector<LocalPad>& pads);

// The first free place, now holding that device; -1 if it already has one or
// there is none free.
int join_pad(Board& board, const std::vector<LocalPad>& pads, int index);
int join_keyboard(Board& board);
void leave(Board& board, int seat);

// The first place whose controller is not in `pads`, or -1.
int missing_seat(const Board& board, const std::vector<LocalPad>& pads);

int seat_of(const Board& board, const std::vector<LocalPad>& pads, int index);   // or -1
int keyboard_seat(const Board& board);                                           // or -1

// N when places 1..N are taken, none after them, and N is at least 2; else 0.
int ready_players(const Board& board);

}  // namespace fsr
