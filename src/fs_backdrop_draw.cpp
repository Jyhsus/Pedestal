// fs_backdrop_draw.cpp — paints what fs_backdrop.h places.

#include "fs_backdrop.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include <SDL_opengl.h>

#include "imgui.h"

#include "fs_link_portraits.h"
#include "fs_link_sprites.h"
#include "fs_maps.h"

namespace fsr::backdrop {

namespace {

// The area with each of its pixels `zoom` by `zoom`; empty if it cannot be read.
std::vector<std::uint32_t> read_area(std::shared_ptr<const std::vector<std::uint8_t>> rom,
                                     maps::Stage stage, int zoom) {
    std::string why;
    const std::vector<std::uint32_t> area = maps::render(rom->data(), rom->size(), stage, &why);
    if (area.empty()) {
        std::fprintf(stderr, "[fsr] stage area %d not read: %s\n", stage.map, why.c_str());
        return area;
    }
    const std::size_t side = static_cast<std::size_t>(maps::kSide) * zoom;
    std::vector<std::uint32_t> large(side * side);
    for (std::size_t y = 0; y < side; ++y) {
        const std::uint32_t* from = &area[y / zoom * maps::kSide];
        std::uint32_t* to = &large[y * side];
        for (std::size_t x = 0; x < side; ++x) to[x] = from[x / zoom];
    }
    return large;
}

unsigned upload(int width, int height, const std::vector<std::uint32_t>& image) {
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    unsigned texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 image.data());
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(bound));
    return texture;
}

ImTextureID id(unsigned texture) { return (ImTextureID)(intptr_t)texture; }

}  // namespace

void Painter::release() {
    if (next_.valid()) next_.get();
    next_stage_ = -1;
    for (Area& a : areas_) {
        if (a.texture) glDeleteTextures(1, &a.texture);
        a = {};
    }
    zoom_ = 0;
    release_figures();
}

void Painter::draw_areas(ImDrawList* list, const ImVec2& size, float alpha,
                         const LinkSprites& sprites, std::uint64_t now_ms) {
    const auto& rom = sprites.image();
    if (!rom) return;
    const float screen = std::max(ImGui::GetIO().DisplayFramebufferScale.y, 0.01f);
    // Wider than the screen, so there is somewhere to move to.
    const float longest = std::max(size.x, size.y) * 1.05f;
    const int zoom =
        std::clamp(static_cast<int>(std::ceil(longest * screen / maps::kSide)), 1, 3);
    if (zoom != zoom_) {
        if (next_.valid()) next_.get();
        next_stage_ = -1;
        for (Area& a : areas_) {
            if (a.texture) glDeleteTextures(1, &a.texture);
            a = {};
        }
        zoom_ = zoom;
    }
    const float shown = std::max(maps::kSide * zoom / screen, longest);
    const std::vector<Shot> now = shots(now_ms, maps::kStageCount);
    const auto find = [this](int stage) -> Area* {
        for (Area& a : areas_) {
            if (a.stage == stage) return &a;
        }
        return nullptr;
    };
    const auto wanted = [&now](int stage) {
        for (const Shot& s : now) {
            if (s.stage == stage) return true;
        }
        return false;
    };
    for (const Shot& s : now) {
        Area* area = find(s.stage);
        if (!area) {
            // Normally read ahead; on the first frame, or after a long pause, now.
            std::vector<std::uint32_t> image;
            if (next_.valid()) {
                image = next_.get();
                if (next_stage_ != s.stage) image.clear();
                next_stage_ = next_stage_ != s.stage ? -1 : next_stage_;
            }
            if (next_stage_ != s.stage) image = read_area(rom, maps::kStages[s.stage], zoom);
            next_stage_ = -1;
            area = wanted(areas_[0].stage) ? &areas_[1] : &areas_[0];
            if (area->texture) glDeleteTextures(1, &area->texture);
            *area = {s.stage, image.empty() ? 0u
                                            : upload(maps::kSide * zoom, maps::kSide * zoom, image)};
        }
        if (!area->texture) continue;
        const ImVec2 a(-pan(shown - size.x, s.progress, s.stage),
                       -pan(shown - size.y, s.progress, s.stage));
        list->AddImage(id(area->texture), a, ImVec2(a.x + shown, a.y + shown), ImVec2(0.0f, 0.0f),
                       ImVec2(1.0f, 1.0f),
                       ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, alpha * s.alpha)));
    }
    // Once one area is alone, read the next, away from the frames.
    if (now.size() == 1) {
        const int after = (now[0].stage + 1) % maps::kStageCount;
        if (!find(after) && !next_.valid()) {
            next_stage_ = after;
            next_ = std::async(std::launch::async, read_area, rom, maps::kStages[after], zoom);
        }
    }
}

void Painter::release_figures() {
    if (side_) glDeleteTextures(4, textures_.data());
    textures_ = {};
    side_ = 0;
}

void Painter::draw(ImDrawList* list, const ImVec2& size, float area_alpha, float figure_alpha,
                   const LinkSprites& sprites, std::uint64_t now_ms) {
    draw_areas(list, size, area_alpha, sprites, now_ms);
    const portraits::Walk* walk = sprites.walk();
    if (!walk) return;
    // A texel for a screen pixel: the sprite's pixels stay sharp, and only
    // their edges are blended as the figure crosses from one to the next.
    const float screen = std::max(ImGui::GetIO().DisplayFramebufferScale.y, 0.01f);
    const int side = std::max(
        1, static_cast<int>(std::floor(std::min(kFigureW * screen / walk->width,
                                                kFigureH * screen / walk->height) +
                                       0.001f)));
    if (side != side_) {
        release_figures();
        for (int seat = 0; seat < 4; ++seat) {
            const std::vector<std::uint32_t> image =
                portraits::picture(*walk, seat, side, width_, height_);
            textures_[static_cast<std::size_t>(seat)] = upload(width_, height_, image);
        }
        side_ = side;
    }
    const float w = width_ / screen, h = height_ / screen;
    const ImU32 tint = ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, figure_alpha));
    for (const Tile& t : tiles(size.x, size.y, now_ms)) {
        const ImVec2 a(t.x + (kFigureW - w) * 0.5f, t.y + kFigureH - h);
        list->AddImage(id(textures_[static_cast<std::size_t>(t.seat)]), a,
                       ImVec2(a.x + w, a.y + h), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), tint);
    }
}

}  // namespace fsr::backdrop
