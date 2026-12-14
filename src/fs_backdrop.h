#pragma once
// fs_backdrop.h — the picture behind the launcher's pages (docs/DESIGN.md
// section 12): the game's stage areas one after another and, over them, a drifting
// pattern of the players' Links. Sizes are the launcher's logical pixels.

#include <array>
#include <cstdint>
#include <future>
#include <vector>

struct ImDrawList;
struct ImVec2;

namespace fsr {
class LinkSprites;
}

namespace fsr::backdrop {

inline constexpr float kCellX = 256.0f, kCellY = 208.0f;   // from one figure to the next
inline constexpr float kFigureW = 76.0f, kFigureH = 96.0f;   // the box a figure fits in
inline constexpr float kDrift = 18.0f;                       // pixels per second, right and down

// One figure of the pattern: its box's top-left corner and whose Link it is.
struct Tile {
    float x, y;
    int seat;
};

// Rows of figures, every other one set half a cell over, enough to cover the
// area at `now_ms`.
std::vector<Tile> tiles(float width, float height, std::uint64_t now_ms);

inline constexpr std::uint64_t kShow = 20000;   // from one stage area to the next
inline constexpr std::uint64_t kFade = 2000;    // of the crossfade between them

// One stage area on screen: which of `count`, how much of it, and how far into
// its time it is (0 as it starts to appear, 1 as it is gone).
struct Shot {
    int stage;
    float alpha, progress;
};

// The one area at `now_ms`, or the one leaving and then the one arriving. Their
// alphas add to 1.
std::vector<Shot> shots(std::uint64_t now_ms, int count);

// Where to look within `excess` pixels of picture beyond the screen: half of it
// is crossed during an area's time, every other one the other way.
float pan(float excess, float progress, int stage);

// Paints the background. Everything is drawn from textures, smoothed, so that
// slow movement is even between pixels.
class Painter {
public:
    // Over a plain `size` area: the stage areas faded to `area_alpha`, then the
    // pattern of the players' Links, standing, faded to `figure_alpha`. Without
    // the cartridge, nothing. With the launcher's GL context current.
    void draw(ImDrawList* list, const ImVec2& size, float area_alpha, float figure_alpha,
              const LinkSprites& sprites, std::uint64_t now_ms);
    // Frees the textures: when the cartridge changes and before the context goes.
    void release();

private:
    struct Area {
        int stage = -1;
        unsigned texture = 0;   // 0 where the stage could not be read
    };
    void draw_areas(ImDrawList* list, const ImVec2& size, float alpha, const LinkSprites& sprites,
                    std::uint64_t now_ms);
    void release_figures();

    std::array<Area, 2> areas_{};
    std::future<std::vector<std::uint32_t>> next_;   // the area being read ahead
    int next_stage_ = -1;
    int zoom_ = 0;                  // texture pixels an area's pixel takes
    std::array<unsigned, 4> textures_{};
    int side_ = 0;                  // screen pixels a sprite pixel takes; 0 = no textures
    int width_ = 0, height_ = 0;    // of a figure's texture
};

}  // namespace fsr::backdrop
