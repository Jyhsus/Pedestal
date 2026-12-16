// fs_fairy_test.cpp — the fairy read from the cartridge (src/fs_fairy.h), on an
// invented image: every pixel and colour here is made up.
//
//   ctest --test-dir build -R fs_fairy

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "fs_fairy.h"
#include "fs_link_portraits.h"

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (ok || failures > 20) return;
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
}
#define CHECK(x) check((x), #x, __LINE__)

using namespace fsr;

}  // namespace

int main() {
    std::vector<std::uint8_t> rom(8u << 20, 0);
    const auto put = [&](std::uint32_t address, unsigned v) { rom.at(address - 0x08000000u) = static_cast<std::uint8_t>(v); };
    CHECK(!fairy::decode(rom.data(), rom.size()));              // nothing there
    CHECK(!fairy::decode(rom.data(), 0x1000));                  // too short
    put(fairy::kWingsUp, 0x21);              // colours 1 and 2 at the top left
    put(fairy::kWingsUp + 32, 0x03);         // second tile: colour 3 at row 8
    put(fairy::kWingsMid, 0x04);             // colour 4 at its top left
    put(fairy::kWingsLow, 0x05);             // colour 5 at its top left
    for (int seat = 0; seat < fairy::kSeats; ++seat) {      // colour 1 of each player
        put(portraits::kGraphics + seat * 32 + 2, seat == 0 ? 0x1F : 0x00);
        put(portraits::kGraphics + seat * 32 + 3, seat == 0 ? 0x00 : 0x7C);
    }
    const auto sprite = fairy::decode(rom.data(), rom.size());
    CHECK(sprite.has_value());
    if (sprite) {
        const auto at = [&](int f, int x, int y) { return sprite->frames[f][y * fairy::kSide + x]; };
        CHECK(at(0, 0, 0) == 1 && at(0, 1, 0) == 2 && at(0, 0, 8) == 3);
        CHECK(at(0, 15, 0) == 1 && at(0, 14, 0) == 2 && at(0, 15, 8) == 3);   // mirrored
        CHECK(at(1, 0, fairy::kLowRow) == 4 && at(1, 15, fairy::kLowRow) == 4 && at(1, 0, 0) == 0);
        CHECK(at(2, 0, fairy::kLowRow) == 5 && at(2, 15, fairy::kLowRow) == 5);
        CHECK(sprite->palettes[0][1] == 0xFF0000u && sprite->palettes[1][1] == 0x0000FFu);
    }

    // Never over the card, never far from it, and on the move.
    constexpr float kW = 380.0f, kH = 150.0f, kScale = 3.0f;
    for (int i = 0; i < fairy::kCount; ++i) {
        bool moved = false, flapped = false;
        const fairy::Place start = fairy::hover(i, 0.0, kW, kH, kScale);
        for (int step = 0; step < 400; ++step) {
            const fairy::Place at = fairy::hover(i, step * 0.05, kW, kH, kScale);
            const float right = at.x + fairy::kSide * kScale, bottom = at.y + fairy::kSide * kScale;
            const bool over = at.x < kW && right > 0.0f && at.y < kH && bottom > 0.0f;
            CHECK(!over);
            CHECK(at.x > -90.0f && right < kW + 90.0f && at.y > -90.0f && bottom < kH + 90.0f);
            if (at.x != start.x || at.y != start.y) moved = true;
            if (at.frame != start.frame) flapped = true;
            CHECK(at.frame >= 0 && at.frame < fairy::kFrames);
        }
        CHECK(moved && flapped);
    }

    if (!failures) std::puts("fs_fairy: all checks passed");
    return failures ? 1 : 0;
}
