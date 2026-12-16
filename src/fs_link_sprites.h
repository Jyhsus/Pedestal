#pragma once
// fs_link_sprites.h — the picture of each seat on the Local play page
// (docs/DESIGN.md section 12): that player's Link, standing or walking on the
// spot, read from the cartridge dump the player chose (fs_link_portraits.h),
// and where that cannot be done the label P1 to P4 in the seat's colour.
// Nothing is written to disk.

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "imgui.h"

#include "fs_link_portraits.h"

namespace fsr {

class LinkSprites {
public:
    // Reads the pictures from `rom` if the file's SHA-1 is `sha1` (lower-case hex).
    // Otherwise, or if it cannot be read, there is none; the reason goes to
    // stderr.
    void load(const std::filesystem::path& rom, std::string_view sha1);
    bool ready() const { return walk_.has_value(); }
    // The cartridge image they were read from, or null without it.
    const std::shared_ptr<const std::vector<std::uint8_t>>& image() const { return image_; }
    // The pictures themselves, or nullptr without them.
    const portraits::Walk* walk() const { return walk_ ? &*walk_ : nullptr; }

    // The seat's picture in the box at `at`, feet at the bottom, as large as
    // fits with each of its pixels a whole number of screen pixels, none of them
    // smoothed: walking, the step of the time `now` (milliseconds), the same for
    // every seat; else standing, at the same size and in the same place. Without
    // pictures, the seat's label in `colour`.
    void draw(ImDrawList* draw, int seat, ImVec2 at, ImVec2 box, ImU32 colour,
              bool walking, std::uint64_t now) const;
    // The seat's Link running to the right, its feet on `ground` and its left
    // edge at `x`, each of its pixels `dot` wide. The game keeps the side walk
    // facing left and mirrors it for the other way. Nothing without pictures.
    void draw_runner(ImDrawList* draw, int seat, float x, float ground, float dot,
                     std::uint64_t now) const;
    // Where that runner's own position is, for the pictures below to stand on it.
    ImVec2 runner_origin(float x, float ground, float dot) const;
    // The end of the preparation, `seconds` after the four stop: each turns on
    // the spot and raises a sword, standing at `origin`.
    void draw_hero(ImDrawList* draw, int seat, ImVec2 origin, float dot, double seconds) const;
    bool can_celebrate() const { return run_ && poses_; }
    // How wide that picture is; 0 without it.
    float runner_width(float dot) const { return run_ ? run_->width * dot : 0.0f; }
    // Milliseconds until the walk's picture changes; 0 without pictures.
    std::uint64_t until_change(std::uint64_t now) const;

private:
    std::optional<portraits::Walk> walk_;
    std::optional<portraits::Walk> run_;
    std::optional<portraits::Walk> poses_;
    std::shared_ptr<const std::vector<std::uint8_t>> image_;
};

}  // namespace fsr
