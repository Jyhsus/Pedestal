// fs_backdrop_test.cpp — where the figures of the launcher's moving pattern
// go (src/fs_backdrop.h, docs/DESIGN.md section 12). No ROM, no SDL.
//
//   ctest --test-dir build -R fs_backdrop

#include <cmath>
#include <cstdint>
#include <cstdio>

#include "fs_backdrop.h"

namespace {

namespace backdrop = fsr::backdrop;

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (ok) return;
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
}
#define CHECK(x) check((x), #x, __LINE__)

bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

}  // namespace

int main() {
    // The pattern: rows of small figures over the whole area, drifting.
    const float sizes[][2] = {{800.0f, 600.0f}, {1920.0f, 1080.0f}, {3440.0f, 1440.0f}};
    for (const auto& size : sizes) {
        for (std::uint64_t ms : {0ull, 7'000ull, 36'000'000ull}) {
            const auto tiles = backdrop::tiles(size[0], size[1], ms);
            CHECK(!tiles.empty());
            bool seats[4] = {};
            // Nowhere in the area is farther than a cell from a figure.
            for (float x = 0.0f; x <= size[0]; x += 97.0f) {
                for (float y = 0.0f; y <= size[1]; y += 89.0f) {
                    bool close = false;
                    for (const auto& t : tiles) {
                        if (std::fabs(t.x - x) <= backdrop::kCellX &&
                            std::fabs(t.y - y) <= backdrop::kCellY) {
                            close = true;
                            break;
                        }
                    }
                    CHECK(close);
                }
            }
            for (const auto& t : tiles) {
                CHECK(t.seat >= 0 && t.seat < 4);
                if (t.seat >= 0 && t.seat < 4) seats[t.seat] = true;
            }
            CHECK(seats[0] && seats[1] && seats[2] && seats[3]);
        }
    }

    // A figure keeps its colour and moves evenly, also where the drift wraps.
    for (std::uint64_t ms = 0; ms < 200'000; ms += 500) {
        const auto before = backdrop::tiles(800.0f, 600.0f, ms);
        const auto after = backdrop::tiles(800.0f, 600.0f, ms + 500);
        const float step = backdrop::kDrift * 0.5f;
        for (const auto& t : before) {
            if (t.x < 0.0f || t.x > 800.0f || t.y < 0.0f || t.y > 600.0f) continue;
            bool found = false;
            for (const auto& u : after) {
                found = found || (near(u.x, t.x + step) && near(u.y, t.y + step) &&
                                  u.seat == t.seat);
            }
            CHECK(found);
            if (!found) return 1;
        }
    }
    // The stage areas behind: one at a time, each crossfading into the next.
    const std::uint64_t slot = backdrop::kShow, fade = backdrop::kFade;
    for (std::uint64_t ms : {std::uint64_t(0), fade / 2, fade, slot - 1, slot, slot + fade / 2,
                             slot * 9 + 5, std::uint64_t(36'000'000)}) {
        const auto shots = backdrop::shots(ms, 9);
        CHECK(shots.size() == 1 || shots.size() == 2);
        float sum = 0.0f;
        for (const auto& s : shots) {
            CHECK(s.stage >= 0 && s.stage < 9);
            CHECK(s.alpha >= 0.0f && s.alpha <= 1.0f);
            CHECK(s.progress >= 0.0f && s.progress <= 1.0f);
            sum += s.alpha;
        }
        CHECK(near(sum, 1.0f));
    }
    {
        const auto alone = backdrop::shots(slot + fade, 9);
        CHECK(alone.size() == 1 && alone[0].stage == 1 && near(alone[0].alpha, 1.0f));
        const auto half = backdrop::shots(slot * 2 + fade / 2, 9);
        CHECK(half.size() == 2 && half[0].stage == 1 && half[1].stage == 2);
        CHECK(half.size() == 2 && near(half[1].alpha, 0.5f));
        // An area keeps moving the same way from fading in to fading out.
        CHECK(half.size() == 2 && half[0].progress > alone[0].progress);
        // After the last comes the first again.
        const auto round = backdrop::shots(slot * 9 + fade, 9);
        CHECK(round.size() == 1 && round[0].stage == 0);
    }
    CHECK(backdrop::shots(5000, 0).empty());
    CHECK(backdrop::shots(5000, 1).size() == 1);
    for (int stage : {0, 1}) {
        for (float p : {0.0f, 0.5f, 1.0f}) {
            const float at = backdrop::pan(400.0f, p, stage);
            CHECK(at >= 0.0f && at <= 400.0f);
        }
        CHECK(near(std::fabs(backdrop::pan(400.0f, 1.0f, stage) -
                             backdrop::pan(400.0f, 0.0f, stage)), 200.0f));
    }
    if (failures) return 1;
    std::puts("fs_backdrop_test: ok");
    return 0;
}
