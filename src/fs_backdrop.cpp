// fs_backdrop.cpp — see fs_backdrop.h.

#include "fs_backdrop.h"

#include <cmath>

namespace fsr::backdrop {

std::vector<Shot> shots(std::uint64_t now_ms, int count) {
    std::vector<Shot> list;
    if (count <= 0) return list;
    const std::uint64_t slot = now_ms / kShow, into = now_ms % kShow;
    const auto stage = [count](std::uint64_t n) { return static_cast<int>(n % count); };
    const auto progress = [](std::uint64_t ms) {
        return static_cast<float>(ms) / static_cast<float>(kShow + kFade);
    };
    if (count == 1) return {{0, 1.0f, progress(into)}};
    const float in = into < kFade ? static_cast<float>(into) / kFade : 1.0f;
    if (in < 1.0f) {
        list.push_back({stage(slot + count - 1), 1.0f - in, progress(kShow + into)});
    }
    list.push_back({stage(slot), in, progress(into)});
    return list;
}

float pan(float excess, float progress, int stage) {
    return excess * (0.25f + 0.5f * (stage % 2 ? 1.0f - progress : progress));
}

std::vector<Tile> tiles(float width, float height, std::uint64_t now_ms) {
    // The lattice is endless and only its visible part is listed, so nothing
    // wraps: each figure keeps its colour as it drifts.
    const double drift = static_cast<double>(now_ms) * kDrift / 1000.0;
    std::vector<Tile> list;
    for (auto row = static_cast<long long>(std::floor((-kCellY - drift) / kCellY));; ++row) {
        const double y = row * static_cast<double>(kCellY) + drift;
        if (y > height + kCellY) break;
        const double x0 = (row & 1 ? kCellX * 0.5 : 0.0) + drift;
        for (auto column = static_cast<long long>(std::floor((-kCellX - x0) / kCellX));; ++column) {
            const double x = column * static_cast<double>(kCellX) + x0;
            if (x > width + kCellX) break;
            const int seat = static_cast<int>(((column + 2 * row) % 4 + 4) % 4);
            list.push_back({static_cast<float>(x), static_cast<float>(y), seat});
        }
    }
    return list;
}

}  // namespace fsr::backdrop
