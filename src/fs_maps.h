#pragma once
// fs_maps.h — whole areas of the game's stages, drawn from the player's own USA
// cartridge dump for the launcher's background (docs/DESIGN.md section 12).
// Nothing of the game is in the program or in a package: only the addresses of
// the cartridge's own tables, which are followed as the game follows them (a
// load list per world and per map, its compressed pieces, the palettes).

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace fsr::maps {

// Where the USA cartridge keeps them, as the console sees the addresses. Found
// 14 Dec 2026 (docs/DESIGN.md section 12).
inline constexpr std::uint32_t kWorldLists = 0x08146078;   // tiles, blocks, palette
inline constexpr std::uint32_t kMapLists = 0x08146090;     // the two layers of blocks
inline constexpr std::uint32_t kData = 0x0854F7E8;         // what the lists count from
inline constexpr std::uint32_t kPaletteGroups = 0x08429750;
inline constexpr std::uint32_t kPalettes = 0x0844DD74;

inline constexpr int kBlocks = 63;                    // blocks of 16x16 along a side
inline constexpr int kSide = kBlocks * 16;            // pixels along a side

struct Stage {
    int map, world;
};

// Areas that fill the screen well, no two of one world in a row.
inline constexpr Stage kStages[] = {{66, 2}, {35, 1}, {78, 3}, {28, 0}, {67, 2},
                                    {40, 1}, {85, 3}, {29, 0}, {2, 4}};
inline constexpr int kStageCount = static_cast<int>(sizeof kStages / sizeof kStages[0]);

// The area as a kSide x kSide image, each value R, G, B, A from the low byte,
// clear where the game shows nothing. Empty, with the reason in `why`, if the
// image does not hold what is expected; it is never read past.
std::vector<std::uint32_t> render(const std::uint8_t* rom, std::size_t size, Stage stage,
                                  std::string* why);

}  // namespace fsr::maps
