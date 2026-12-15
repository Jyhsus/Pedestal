#include "fs_fairy.h"

#include <cmath>

#include "fs_link_portraits.h"

namespace fsr::fairy {

std::optional<Sprite> decode(const std::uint8_t* rom, std::size_t size, std::string* why) {
    const auto fail = [&](const char* text) -> std::optional<Sprite> {
        if (why) *why = text;
        return std::nullopt;
    };
    const auto block = [&](std::uint32_t address, std::size_t length) -> const std::uint8_t* {
        const std::size_t at = address - 0x08000000u;
        return at <= size && size - at >= length ? rom + at : nullptr;
    };
    Sprite sprite;
    // Half a picture from `tiles` tiles, placed from row `top`, and its mirror.
    const auto paint = [&](int frame, std::uint32_t address, int tiles, int top) {
        const std::uint8_t* bytes = block(address, tiles * 32u);
        if (!bytes) return false;
        bool any = false;
        for (int y = 0; y < tiles * 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const std::uint8_t pair = bytes[y * 4 + x / 2];
                const std::uint8_t colour = (x & 1) ? pair >> 4 : pair & 15;
                if (!colour) continue;
                any = true;
                sprite.frames[frame][(top + y) * kSide + x] = colour;
                sprite.frames[frame][(top + y) * kSide + kSide - 1 - x] = colour;
            }
        }
        return any;
    };
    if (!paint(0, kWingsUp, 2, 0) || !paint(1, kWingsMid, 1, kLowRow) ||
        !paint(2, kWingsLow, 1, kLowRow)) {
        return fail("the fairy is not where expected");
    }
    for (int seat = 0; seat < kSeats; ++seat) {
        const std::uint8_t* bytes = block(portraits::kGraphics + seat * 32u, 32);
        if (!bytes) return fail("colours outside the image");
        for (int i = 0; i < 16; ++i) {
            const unsigned c = bytes[i * 2] | (bytes[i * 2 + 1] << 8);
            const auto wide = [](unsigned v) { return (v << 3) | (v >> 2); };
            sprite.palettes[seat][i] =
                (wide(c & 31u) << 16) | (wide((c >> 5) & 31u) << 8) | wide((c >> 10) & 31u);
        }
    }
    return sprite;
}

Place hover(int i, double seconds, float width, float height, float scale) {
    const float wide = kSide * scale, high = kSide * scale;
    constexpr float kClear = 4.0f, kSway = 14.0f, kBob = 9.0f;
    // Two above the card, two below, each near one end.
    const bool right = i == 1 || i == 3, below = i >= 2;
    const float x = right ? width - wide - 18.0f : 18.0f;
    const float y = below ? height + kClear + kBob : -high - kClear - kBob;
    const double phase = i * 1.7;
    // The game's beat: up, halfway, low, eight of its frames each.
    return {x + kSway * static_cast<float>(std::sin(seconds * 1.1 + phase)),
            y + kBob * static_cast<float>(std::sin(seconds * 2.3 + phase)),
            static_cast<int>(seconds * 7.5 + i) % kFrames};
}

}  // namespace fsr::fairy
