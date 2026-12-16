#include "fs_link_sprites.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <vector>

#include "sha1.h"

namespace fsr {
namespace {

constexpr double kFramesPerSecond = 59.7275;   // the console's
constexpr std::size_t kLargestImage = 32u << 20;

// Where the cartridge's pictures cannot be read: the seat's label, P1 to P4, in
// its colour.
void draw_label(ImDrawList* draw, int seat, ImVec2 at, ImVec2 box, ImU32 colour) {
    const char text[3] = {'P', static_cast<char>('1' + seat), 0};
    ImFont* font = ImGui::GetFont();
    const float size = std::max(8.0f, std::min(box.x, box.y) * 0.5f);
    const ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
    draw->AddText(font, size,
                  ImVec2(at.x + (box.x - extent.x) * 0.5f, at.y + (box.y - extent.y) * 0.5f),
                  colour, text);
}

}  // namespace

void LinkSprites::load(const std::filesystem::path& rom, std::string_view sha1) {
    walk_.reset();
    run_.reset();
    poses_.reset();
    image_.reset();
    std::ifstream file(rom, std::ios::binary | std::ios::ate);
    if (!file) return;
    const std::streamoff size = file.tellg();
    if (size <= 0 || static_cast<std::size_t>(size) > kLargestImage) return;
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) return;
    // The addresses are this cartridge's alone.
    if (gba::sha1(bytes.data(), bytes.size()).hex() != sha1) return;
    std::string why;
    walk_ = portraits::decode(bytes.data(), bytes.size(), &why);
    if (!walk_) std::fprintf(stderr, "[fsr] player pictures not read: %s\n", why.c_str());
    run_ = portraits::decode(bytes.data(), bytes.size(), &why, portraits::kWalkSide);
    // Standing up, left and down; then, facing the player, the arm on its way up.
    poses_ = portraits::poses(bytes.data(), bytes.size(), {2, 1, 0, 254, 253, 252}, &why);
    image_ = std::make_shared<const std::vector<std::uint8_t>>(std::move(bytes));
}

void LinkSprites::draw(ImDrawList* draw, int seat, ImVec2 at, ImVec2 box, ImU32 colour,
                       bool walking, std::uint64_t now) const {
    if (seat < 0 || seat >= portraits::kSeats) return;
    if (!walk_) {
        draw_label(draw, seat, at, box, colour);
        return;
    }
    const portraits::Walk& walk = *walk_;
    const std::uint64_t frame = static_cast<std::uint64_t>(now * kFramesPerSecond / 1000.0);
    const std::vector<std::uint8_t>& pixels =
        walking ? walk.steps[walk.step_at(frame)].pixels : walk.standing;
    // The launcher lays out in logical units and the renderer scales them.
    const float screen = std::max(ImGui::GetIO().DisplayFramebufferScale.y, 0.01f);
    const int side = std::max(
        1, static_cast<int>(std::floor(std::min(box.x * screen / walk.width,
                                                box.y * screen / walk.height) +
                                       0.001f)));
    const float x0 = std::floor((at.x + box.x * 0.5f) * screen - side * walk.width * 0.5f + 0.5f);
    const float y0 = std::floor((at.y + box.y) * screen - side * walk.height + 0.5f);
    std::array<ImU32, 16> inks{};
    for (int i = 1; i < 16; ++i) {
        const std::uint32_t c = walk.palettes[seat][i];
        inks[i] = ImGui::GetColorU32(IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, 255));
    }
    for (int y = 0; y < walk.height; ++y) {
        for (int x = 0; x < walk.width;) {
            const std::uint8_t ink = pixels[static_cast<size_t>(y) * walk.width + x];
            // A run of one colour is one rectangle.
            int end = x + 1;
            while (end < walk.width &&
                   pixels[static_cast<size_t>(y) * walk.width + end] == ink) {
                ++end;
            }
            if (ink) {
                draw->AddRectFilled({(x0 + x * side) / screen, (y0 + y * side) / screen},
                                    {(x0 + end * side) / screen, (y0 + (y + 1) * side) / screen},
                                    inks[ink]);
            }
            x = end;
        }
    }
}

void LinkSprites::draw_runner(ImDrawList* draw, int seat, float x, float ground, float dot,
                              std::uint64_t now) const {
    if (!run_ || seat < 0 || seat >= portraits::kSeats) return;
    const portraits::Walk& walk = *run_;
    // Each a few steps apart, so that the four do not move as one.
    const std::uint64_t frame =
        static_cast<std::uint64_t>(now * kFramesPerSecond * 1.6 / 1000.0) + seat * 7u;
    const std::vector<std::uint8_t>& pixels = walk.steps[walk.step_at(frame)].pixels;
    std::array<ImU32, 16> inks{};
    for (int i = 1; i < 16; ++i) {
        const std::uint32_t c = walk.palettes[seat][i];
        inks[i] = ImGui::GetColorU32(IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, 255));
    }
    const float top = ground - walk.height * dot;
    for (int y = 0; y < walk.height; ++y) {
        for (int column = 0; column < walk.width; ++column) {
            const std::uint8_t ink =
                pixels[static_cast<size_t>(y) * walk.width + (walk.width - 1 - column)];
            if (!ink) continue;
            const ImVec2 a(x + column * dot, top + y * dot);
            draw->AddRectFilled(a, ImVec2(a.x + dot, a.y + dot), inks[ink]);
        }
    }
}

ImVec2 LinkSprites::runner_origin(float x, float ground, float dot) const {
    if (!run_) return ImVec2(x, ground);
    return ImVec2(x + (run_->width - 1 - run_->origin_x) * dot,
                  ground - (run_->height - run_->origin_y) * dot);
}

void LinkSprites::draw_hero(ImDrawList* draw, int seat, ImVec2 origin, float dot,
                            double seconds) const {
    if (!poses_ || seat < 0 || seat >= portraits::kSeats) return;
    const portraits::Walk& walk = *poses_;
    constexpr double kTurn = 0.14, kSpin = kTurn * 8, kLift = 0.09;
    std::size_t picture = 2;   // facing the player
    bool mirror = false;
    if (seconds < kSpin) {
        const int face = static_cast<int>(seconds / kTurn) % 4;   // down, right, up, left
        picture = face == 0 ? 2 : face == 2 ? 0 : 1;
        mirror = face == 1;
    } else {
        const int lifted = static_cast<int>((seconds - kSpin) / kLift);
        picture = 3 + static_cast<std::size_t>(std::min(lifted, 2));
    }
    const std::vector<std::uint8_t>& pixels = walk.steps[picture].pixels;
    std::array<ImU32, 16> inks{};
    for (int i = 1; i < 16; ++i) {
        const std::uint32_t c = walk.palettes[seat][i];
        inks[i] = ImGui::GetColorU32(IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, 255));
    }
    const float left = origin.x - (mirror ? walk.width - 1 - walk.origin_x : walk.origin_x) * dot;
    const float top = origin.y - walk.origin_y * dot;
    for (int y = 0; y < walk.height; ++y) {
        for (int column = 0; column < walk.width; ++column) {
            const int from = mirror ? walk.width - 1 - column : column;
            const std::uint8_t ink = pixels[static_cast<size_t>(y) * walk.width + from];
            if (!ink) continue;
            const ImVec2 a(left + column * dot, top + y * dot);
            draw->AddRectFilled(a, ImVec2(a.x + dot, a.y + dot), inks[ink]);
        }
    }
    if (picture != 5) return;
    // A sword of this program's own, in the hand, and a glint that runs along it.
    // The raised hand of that pose, from the character's own position.
    const float x = origin.x + 7.0f * dot, y = origin.y - 8.0f * dot;
    const auto block = [&](float dx, float dy, float w, float h, ImU32 c) {
        draw->AddRectFilled(ImVec2(x + dx * dot, y + dy * dot),
                            ImVec2(x + (dx + w) * dot, y + (dy + h) * dot), c);
    };
    const ImU32 edge = IM_COL32(20, 24, 60, 255), steel = IM_COL32(226, 238, 255, 255);
    block(-1.0f, -13.0f, 3.0f, 13.0f, edge);
    block(0.0f, -14.0f, 1.0f, 1.0f, edge);
    block(0.0f, -13.0f, 1.0f, 12.0f, steel);
    block(-3.0f, -2.0f, 7.0f, 2.0f, edge);
    block(-2.0f, -1.5f, 5.0f, 1.0f, IM_COL32(248, 200, 72, 255));
    block(0.0f, 0.0f, 1.0f, 2.0f, IM_COL32(150, 92, 40, 255));
    const double glint = std::fmod(seconds - kSpin, 0.7) / 0.35;
    if (glint < 1.0) {
        const float at = -2.0f - static_cast<float>(glint) * 11.0f;
        block(-1.0f, at, 3.0f, 1.0f, IM_COL32(255, 255, 255, 255));
        block(0.0f, at - 1.0f, 1.0f, 3.0f, IM_COL32(255, 255, 255, 255));
    }
}

std::uint64_t LinkSprites::until_change(std::uint64_t now) const {
    if (!walk_) return 0;
    const double frames = now * kFramesPerSecond / 1000.0;
    const std::uint64_t frame = static_cast<std::uint64_t>(frames);
    unsigned left = 0;
    walk_->step_at(frame, &left);
    const double ahead = (static_cast<double>(frame + left) - frames) * 1000.0 / kFramesPerSecond;
    return std::max<std::uint64_t>(1, static_cast<std::uint64_t>(std::ceil(ahead)));
}

}  // namespace fsr
