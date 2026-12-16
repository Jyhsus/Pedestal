// fs_maps_test.cpp — reading a stage's area (src/fs_maps.h) from an invented
// cartridge image. No ROM, no SDL.
//
//   ctest --test-dir build -R fs_maps

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "fs_maps.h"

namespace {

namespace maps = fsr::maps;

int failures = 0;
#define CHECK(condition)                                                    \
    do {                                                                    \
        if (!(condition)) {                                                 \
            std::printf("line %d: %s\n", __LINE__, #condition);             \
            ++failures;                                                     \
        }                                                                   \
    } while (0)

struct Image {
    std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(8u << 20, 0);
    void u8(std::uint32_t address, unsigned v) {
        bytes.at(address - 0x08000000u) = static_cast<std::uint8_t>(v);
    }
    void u16(std::uint32_t a, unsigned v) {
        u8(a, v);
        u8(a + 1, v >> 8);
    }
    void u32(std::uint32_t a, std::uint32_t v) {
        u16(a, v);
        u16(a + 2, v >> 16);
    }
    // A load-list entry; `packed` as the console's LZ77, all literals.
    std::uint32_t list, data = 0x100;
    void entry(std::uint32_t destination, const std::vector<std::uint8_t>& plain, bool packed,
               bool more) {
        std::vector<std::uint8_t> out;
        if (packed) {
            out = {0x10, std::uint8_t(plain.size()), std::uint8_t(plain.size() >> 8),
                   std::uint8_t(plain.size() >> 16)};
            for (std::size_t i = 0; i < plain.size(); ++i) {
                if (i % 8 == 0) out.push_back(0);
                out.push_back(plain[i]);
            }
        } else {
            out = plain;
        }
        for (std::size_t i = 0; i < out.size(); ++i) u8(maps::kData + data + i, out[i]);
        u32(list, data | (more ? 0x80000000u : 0));
        u32(list + 4, destination);
        u32(list + 8, std::uint32_t(out.size()) | (packed ? 0x80000000u : 0));
        data += std::uint32_t(out.size() + 3) & ~3u;
        list += 12;
    }
};

constexpr std::uint32_t kWorld = 0x08143000, kMap = 0x08144000, kGroup = 0x08430000;

std::vector<std::uint8_t> halves(const std::vector<unsigned>& values) {
    std::vector<std::uint8_t> out;
    for (unsigned v : values) {
        out.push_back(std::uint8_t(v));
        out.push_back(std::uint8_t(v >> 8));
    }
    return out;
}

Image invented() {
    Image image;
    image.u32(maps::kWorldLists, kWorld);
    image.u32(maps::kMapLists, kMap);
    // Lower tiles: tile 1 is colour 1 on its left half. Upper tiles: tile 1 is
    // colour 2 on its top row.
    std::vector<std::uint8_t> lower(64, 0), upper(64, 0);
    for (int y = 0; y < 8; ++y) lower[32 + y * 4] = lower[32 + y * 4 + 1] = 0x11;
    for (int x = 0; x < 4; ++x) upper[32 + x] = 0x22;
    image.list = kWorld;
    image.entry(0x06000000, lower, true, true);
    image.entry(0x06004000, upper, false, true);
    // Block 1 of the lower layer: tile 1, then tile 1 mirrored, then nothing.
    image.entry(0x02026024, halves({0, 0, 0, 0, 1, 1 | 0x400, 0, 0}), true, true);
    image.entry(0x02012324, halves({0, 0, 0, 0, 1, 0, 0, 0}), true, true);
    image.u32(image.list, 7);   // palette group 7, the last entry
    image.u32(image.list + 4, 0);
    image.u32(image.list + 8, 0);
    image.u32(maps::kPaletteGroups + 7 * 4, kGroup);
    image.u32(kGroup, 0x0040 | (0u << 16) | (1u << 24));   // offset 0x40, bank 0, one row
    image.u16(maps::kPalettes + 0x40 + 2, 0x001F);         // colour 1 red
    image.u16(maps::kPalettes + 0x40 + 4, 0x03E0);         // colour 2 green
    std::vector<unsigned> blocks(63 * 63, 0);
    blocks[0] = 1;
    blocks[63 + 2] = 1;   // column 2, row 1
    image.list = kMap;
    image.entry(0x02038000, halves(blocks), true, true);
    blocks[63 + 2] = 0;
    image.entry(0x0203a000, halves(blocks), true, false);
    return image;
}

}  // namespace

int main() {
    const Image image = invented();
    std::string why;
    const auto area = maps::render(image.bytes.data(), image.bytes.size(), {0, 0}, &why);
    CHECK(area.size() == std::size_t(maps::kSide) * maps::kSide);
    if (area.size() != std::size_t(maps::kSide) * maps::kSide) {
        std::printf("%s\n", why.c_str());
        return 1;
    }
    const auto at = [&](int x, int y) { return area[std::size_t(y) * maps::kSide + x]; };
    const std::uint32_t red = 0xFF0000FFu, green = 0xFF00FF00u;
    // Block 0,0: the upper layer's top row over the lower layer.
    CHECK(at(0, 0) == green && at(7, 0) == green);
    CHECK(at(0, 1) == red && at(3, 7) == red);
    CHECK(at(4, 1) == 0);                        // colour 0 is clear
    CHECK(at(12, 1) == red && at(8, 1) == 0);    // the mirrored tile
    CHECK(at(0, 8) == 0);
    // Column 2, row 1 is the lower layer alone.
    CHECK(at(32, 16) == red && at(36, 16) == 0);
    CHECK(at(500, 500) == 0);

    // What does not look as expected is refused, never read past the image.
    const auto refused = [](const Image& bad, maps::Stage stage) {
        std::string reason;
        return maps::render(bad.bytes.data(), bad.bytes.size(), stage, &reason).empty() &&
               !reason.empty();
    };
    CHECK(!maps::render(nullptr, 0, {0, 0}, nullptr).size());
    CHECK(refused(Image{}, {0, 0}));
    CHECK(refused(image, {-1, 0}));
    CHECK(refused(image, {0, 99}));
    {
        Image cut = image;
        cut.bytes.resize(maps::kData - 0x08000000u + 0x120);
        CHECK(refused(cut, {0, 0}));
    }
    {
        Image bad = image;
        bad.u8(maps::kData + 0x100 + 4, 0x80);   // a copy before anything was written
        CHECK(refused(bad, {0, 0}));
    }
    {
        Image bad = image;
        bad.u32(kWorld + 4, 0x0600FFF0);   // past the end of the tile memory
        CHECK(refused(bad, {0, 0}));
    }
    if (failures) return 1;
    std::puts("fs_maps_test: ok");
    return 0;
}
