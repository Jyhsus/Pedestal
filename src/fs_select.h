#pragma once
// fs_select.h — the rules of the character-select page: what each press does to
// a column, who holds which save file, and the countdown that starts the game
// (docs/DESIGN.md section 12). No SDL calls: tests/fs_select_test.cpp.

#include <array>
#include <cstdint>
#include <map>
#include <vector>

#include "fs_join.h"
#include "fs_local.h"

namespace fsr::select {

constexpr std::int64_t kCountdownMs = 3000;

// What a device holds, as bits.
constexpr unsigned kConfirm = 1, kCancel = 2, kUp = 4, kDown = 8, kManage = 16, kDrop = 32;
// For the file panel (fs_manage.h): kStart accepts a name, kLeave (Escape)
// leaves the screen at once.
// kErase (Backspace) deletes a typed letter.
constexpr unsigned kLeft = 64, kRight = 128, kStart = 256, kLeave = 512, kErase = 1024;

using Files = std::array<int, kPadPlayers>;          // LocalPlan::file
using Used = std::array<bool, save::kFileCount>;     // the files that have been created

struct State {
    std::array<bool, kPadPlayers> ready{};
    std::int64_t since = -1;   // when the countdown began, or -1
};

enum class Action { None, Join, Previous, Next, Confirm, Back, Manage, Drop };
enum class Outcome { None, ToMenu };

// The bits of `held` that `device` did not hold the last time. What it already
// holds the first time it is seen is not a press.
unsigned pressed(std::map<int, unsigned>& was, int device, unsigned held);

// What a press does, for a device that has a column or not. One press, one action.
Action action_for(unsigned pressed, bool joined);

// The file of the player who has just joined: the one that column had if it
// exists and is free, else the first free one, else Guest.
void settle(Files& file, const Board& board, const Used& used, int seat);

// Join and Drop are the caller's: they need the device and the controller list.
// `seat` is -1 for a device without a column.
Outcome apply(State& state, Board& board, Files& file, const Used& used, int seat, Action action);

// Takes out the players whose controller is not there. True if there was one.
bool drop_missing(State& state, Board& board, const std::vector<LocalPad>& pads);

// At least two players in places 1 to N, all there and all ready.
bool can_start(const State& state, const Board& board, const std::vector<LocalPad>& pads);

// -1 while not counting, the seconds left (3 to 1), 0 when it is time to start.
int countdown(State& state, bool can, std::int64_t now_ms);

}  // namespace fsr::select
