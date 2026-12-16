#pragma once
// fs_fairy.h — the game's small fairy, for the four that hover round the
// new-version card (docs/DESIGN.md section 12). Read from the player's own USA
// cartridge dump, like the Links: nothing of the game is in the program or in a
// package, only where the cartridge keeps it.
// No Dear ImGui here: tests/fs_fairy_test.cpp.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace fsr::fairy {

// Where the USA cartridge keeps them, as the console sees the addresses. Found
// 14 Dec 2026 (docs/DESIGN.md section 12). Each is the left half of the fairy,
// which the game mirrors for the right one.
inline constexpr std::uint32_t kWingsUp = 0x0849B2E8;    // two tiles, 8x16
inline constexpr std::uint32_t kWingsLow = 0x0849B328;   // one tile, 8x8
inline constexpr std::uint32_t kWingsMid = 0x0849B368;   // one tile, 8x8
inline constexpr int kLowRow = 4;                        // where the 8x8 ones go

constexpr int kSide = 16, kFrames = 3, kSeats = 4, kCount = 4;

struct Sprite {
    // In the order of the wing beat: up, halfway, low. A colour number per
    // pixel, 0 transparent.
    std::array<std::array<std::uint8_t, kSide * kSide>, kFrames> frames{};
    std::array<std::array<std::uint32_t, 16>, kSeats> palettes{};   // 0xRRGGBB, the players'
};

// The fairy in a cartridge image. Empty, with the reason in `why`, when the
// image does not hold it; nothing past `size` is read.
std::optional<Sprite> decode(const std::uint8_t* rom, std::size_t size, std::string* why = nullptr);

struct Place {
    float x, y;   // top left of the sprite, from the card's top left
    int frame;
};

// Where fairy `i` is at `seconds`, round a card of that size, its pixels `scale`
// screen pixels each. It never comes over the card.
Place hover(int i, double seconds, float width, float height, float scale);

}  // namespace fsr::fairy
