// fs_maps.cpp — see fs_maps.h.

#include "fs_maps.h"

#include <algorithm>
#include <array>

namespace fsr::maps {
namespace {

constexpr std::uint32_t kRomBase = 0x08000000u;
constexpr std::size_t kTileMemory = 0x10000;   // the console's, for backgrounds
constexpr std::size_t kLargestPiece = 0x10000;
constexpr int kLongestList = 32;

// Where the game puts each piece of a load list.
constexpr std::uint32_t kVram = 0x06000000u;
constexpr std::uint32_t kLowerBlocks = 0x02026024u, kUpperBlocks = 0x02012324u;
constexpr std::uint32_t kLowerMap = 0x02038000u, kUpperMap = 0x0203A000u;
constexpr std::uint32_t kUpperTiles = 0x4000;   // the upper layer's tiles in VRAM

struct Failure {
    const char* why = nullptr;
};

struct Rom {
    const std::uint8_t* bytes;
    std::size_t size;
    Failure* failure;

    const std::uint8_t* at(std::uint32_t address, std::size_t length) const {
        const std::size_t offset = address - kRomBase;
        if (address < kRomBase || offset > size || size - offset < length) {
            if (!failure->why) failure->why = "an address is outside the image";
            return nullptr;
        }
        return bytes + offset;
    }
    unsigned u8(std::uint32_t a) const {
        const std::uint8_t* p = at(a, 1);
        return p ? p[0] : 0;
    }
    unsigned u16(std::uint32_t a) const {
        const std::uint8_t* p = at(a, 2);
        return p ? p[0] | p[1] << 8 : 0;
    }
    std::uint32_t u32(std::uint32_t a) const {
        const std::uint8_t* p = at(a, 4);
        return p ? p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24 : 0;
    }
};

struct Area {
    std::vector<std::uint8_t> tiles = std::vector<std::uint8_t>(kTileMemory, 0);
    std::vector<std::uint8_t> lower_blocks, upper_blocks, lower_map, upper_map;
    std::array<std::uint32_t, 256> colours{};
};

// The console's LZ77, as the BIOS reads it.
bool unpack(const Rom& rom, std::uint32_t address, std::vector<std::uint8_t>& out) {
    const std::uint32_t header = rom.u32(address);
    const std::size_t length = header >> 8;
    if ((header & 0xFF) != 0x10 || !length || length > kLargestPiece) return false;
    out.clear();
    out.reserve(length);
    std::uint32_t at = address + 4;
    while (out.size() < length && !rom.failure->why) {
        const unsigned flags = rom.u8(at++);
        for (int bit = 0x80; bit && out.size() < length; bit >>= 1) {
            if (!(flags & bit)) {
                out.push_back(static_cast<std::uint8_t>(rom.u8(at++)));
                continue;
            }
            const unsigned pair = rom.u8(at) << 8 | rom.u8(at + 1);
            at += 2;
            const std::size_t back = (pair & 0xFFF) + 1;
            if (back > out.size()) return false;
            for (unsigned n = (pair >> 12) + 3; n && out.size() < length; --n) {
                out.push_back(out[out.size() - back]);
            }
        }
    }
    return !rom.failure->why;
}

void read_palettes(const Rom& rom, std::uint32_t group, Area& area) {
    if (group > 0xFF) {
        if (!rom.failure->why) rom.failure->why = "unexpected palette group";
        return;
    }
    std::uint32_t entry = rom.u32(kPaletteGroups + group * 4);
    for (int n = 0; n < 16 && !rom.failure->why; ++n, entry += 4) {
        const std::uint32_t offset = rom.u16(entry);
        const unsigned bank = rom.u8(entry + 2), flags = rom.u8(entry + 3);
        const unsigned count = (flags & 15 ? flags & 15 : 16) * 16;
        for (unsigned i = 0; i < count && bank * 16 + i < area.colours.size(); ++i) {
            const unsigned c = rom.u16(kPalettes + offset + i * 2);
            const auto wide = [c](int shift) { return ((c >> shift) & 31u) * 255u / 31u; };
            area.colours[bank * 16 + i] =
                0xFF000000u | wide(10) << 16 | wide(5) << 8 | wide(0);
        }
        if (!(flags & 0x80)) break;
    }
}

bool read_list(const Rom& rom, std::uint32_t address, Area& area) {
    std::vector<std::uint8_t> piece;
    for (int n = 0; n < kLongestList; ++n, address += 12) {
        const std::uint32_t source = rom.u32(address), destination = rom.u32(address + 4),
                            length = rom.u32(address + 8);
        if (rom.failure->why) return false;
        const std::uint32_t from = source & 0x7FFFFFFFu, plain = length & 0x7FFFFFFFu;
        if (!destination) {
            read_palettes(rom, from, area);
        } else {
            std::vector<std::uint8_t>* into =
                destination == kLowerBlocks   ? &area.lower_blocks
                : destination == kUpperBlocks ? &area.upper_blocks
                : destination == kLowerMap    ? &area.lower_map
                : destination == kUpperMap    ? &area.upper_map
                                              : nullptr;
            const bool tiles = destination >= kVram && destination < kVram + kTileMemory;
            if (into || tiles) {
                if (from >= 0x01000000u || plain > kLargestPiece) return false;
                if (length & 0x80000000u) {
                    if (!unpack(rom, kData + from, piece)) return false;
                } else {
                    const std::uint8_t* p = rom.at(kData + from, plain);
                    if (!p) return false;
                    piece.assign(p, p + plain);
                }
                if (into) {
                    *into = piece;
                } else {
                    const std::size_t start = destination - kVram;
                    if (piece.size() > kTileMemory - start) return false;
                    std::copy(piece.begin(), piece.end(), area.tiles.begin() + start);
                }
            }
        }
        if (!(source & 0x80000000u)) return !rom.failure->why;
    }
    return false;
}

// Each block is four tiles: top left, top right, bottom left, bottom right.
void paint(const Area& area, const std::vector<std::uint8_t>& map,
           const std::vector<std::uint8_t>& blocks, std::uint32_t tiles,
           std::vector<std::uint32_t>& image) {
    for (std::size_t cell = 0; cell < std::size_t(kBlocks) * kBlocks; ++cell) {
        const std::size_t block = map[cell * 2] | map[cell * 2 + 1] << 8;
        if (block * 8 + 8 > blocks.size()) continue;
        const int left = static_cast<int>(cell % kBlocks) * 16;
        const int top = static_cast<int>(cell / kBlocks) * 16;
        for (int q = 0; q < 4; ++q) {
            const unsigned entry = blocks[block * 8 + q * 2] | blocks[block * 8 + q * 2 + 1] << 8;
            const std::size_t tile = tiles + (entry & 1023u) * 32;
            if (tile + 32 > area.tiles.size()) continue;
            for (int y = 0; y < 8; ++y) {
                const int ty = entry & 0x800 ? 7 - y : y;
                std::uint32_t* row =
                    &image[std::size_t(top + (q >> 1) * 8 + y) * kSide + left + (q & 1) * 8];
                for (int x = 0; x < 8; ++x) {
                    const int tx = entry & 0x400 ? 7 - x : x;
                    const unsigned ink = (area.tiles[tile + ty * 4 + tx / 2] >> (4 * (tx & 1))) & 15;
                    if (ink) row[x] = area.colours[(entry >> 12) * 16 + ink];
                }
            }
        }
    }
}

}  // namespace

std::vector<std::uint32_t> render(const std::uint8_t* bytes, std::size_t size, Stage stage,
                                  std::string* why) {
    Failure failure;
    const Rom rom{bytes, size, &failure};
    const auto fail = [&](const char* reason) {
        if (why) *why = failure.why ? failure.why : reason;
        return std::vector<std::uint32_t>{};
    };
    if (!bytes) return fail("no image");
    if (stage.map < 0 || stage.map > 255 || stage.world < 0 || stage.world > 15) {
        return fail("no such stage");
    }
    Area area;
    const std::uint32_t world = rom.u32(kWorldLists + stage.world * 4);
    const std::uint32_t map = rom.u32(kMapLists + stage.map * 4);
    if (!read_list(rom, world, area) || !read_list(rom, map, area)) {
        return fail("a load list is not as expected");
    }
    const std::size_t layer = std::size_t(kBlocks) * kBlocks * 2;
    if (area.lower_map.size() != layer || area.upper_map.size() != layer) {
        return fail("the map is not as expected");
    }
    std::vector<std::uint32_t> image(std::size_t(kSide) * kSide, 0);
    paint(area, area.lower_map, area.lower_blocks, 0, image);
    paint(area, area.upper_map, area.upper_blocks, kUpperTiles, image);
    return image;
}

}  // namespace fsr::maps
