#include "fs_crystal.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace fsr::crystal {

namespace {

ImU32 mix(int r, int g, int b, float dim, int a = 255) {
    const float k = 1.0f - 0.55f * dim;
    return IM_COL32(static_cast<int>(r * k), static_cast<int>(g * k), static_cast<int>(b * k), a);
}

// A repeatable scatter: the facets do not change from frame to frame.
std::uint32_t hash(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

float unit(std::uint32_t seed) { return (hash(seed) & 0xFFFF) / 65535.0f; }

}  // namespace

void backdrop(ImDrawList* draw, ImVec2 size, float dim, float alpha) {
    const int a_all = static_cast<int>(255.0f * std::clamp(alpha, 0.0f, 1.0f));
    draw->AddRectFilledMultiColor(ImVec2(0, 0), size, mix(70, 190, 245, dim, a_all), mix(70, 190, 245, dim, a_all),
                                  mix(20, 90, 205, dim, a_all), mix(20, 90, 205, dim, a_all));
    // Shards of ice: triangles, lighter or darker than the water behind them.
    const float cell = std::max(size.x, size.y) / 15.0f;
    const int columns = static_cast<int>(size.x / cell) + 2, rows = static_cast<int>(size.y / cell) + 2;
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < columns; ++x) {
            const std::uint32_t seed = static_cast<std::uint32_t>(y * 131 + x * 17 + 7);
            const float cx = (x + unit(seed)) * cell, cy = (y + unit(seed + 1)) * cell;
            const float a = unit(seed + 2) * 6.2832f;
            const float reach = cell * (0.55f + 0.5f * unit(seed + 3));
            ImVec2 p[3];
            for (int i = 0; i < 3; ++i) {
                const float turn = a + i * 2.1f + unit(seed + 4 + i) * 0.7f;
                const float r = reach * (0.6f + 0.6f * unit(seed + 8 + i));
                p[i] = ImVec2(cx + std::cos(turn) * r, cy + std::sin(turn) * r);
            }
            const bool light = unit(seed + 12) > 0.5f;
            const int shard = (8 + static_cast<int>(unit(seed + 13) * 18.0f)) * a_all / 255;
            draw->AddTriangleFilled(p[0], p[1], p[2],
                                    light ? IM_COL32(255, 255, 255, shard) : IM_COL32(0, 30, 110, shard));
        }
    }
}

ImVec2 ribbon_size(ImFont* font, const char* text) {
    const ImVec2 t = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, text);
    return ImVec2(t.x + 96.0f, t.y + 18.0f);
}

void ribbon(ImDrawList* draw, ImVec2 at, ImFont* font, const char* text) {
    const ImVec2 size = ribbon_size(font, text);
    const float slant = size.y * 0.35f;
    const ImVec2 a(at.x + slant, at.y), b(at.x + size.x, at.y), c(at.x + size.x - slant, at.y + size.y),
        d(at.x, at.y + size.y);
    // Shadow, body, a lighter upper half and the edge.
    draw->AddQuadFilled(ImVec2(a.x, a.y + 3), ImVec2(b.x, b.y + 3), ImVec2(c.x, c.y + 3),
                        ImVec2(d.x, d.y + 3), IM_COL32(10, 20, 90, 90));
    draw->AddQuadFilled(a, b, c, d, IM_COL32(88, 62, 205, 255));
    draw->AddQuadFilled(a, b, ImVec2(b.x - slant * 0.5f, at.y + size.y * 0.5f),
                        ImVec2(at.x + slant * 0.5f, at.y + size.y * 0.5f), IM_COL32(128, 100, 235, 255));
    draw->AddQuad(a, b, c, d, IM_COL32(205, 195, 255, 255), 2.0f);
    // The crystal at the left end.
    const ImVec2 g(at.x + slant + 22.0f, at.y + size.y * 0.5f);
    const float h = size.y * 0.32f;
    draw->AddQuadFilled(ImVec2(g.x, g.y - h), ImVec2(g.x + h * 0.7f, g.y), ImVec2(g.x, g.y + h),
                        ImVec2(g.x - h * 0.7f, g.y), IM_COL32(190, 240, 255, 255));
    draw->AddQuad(ImVec2(g.x, g.y - h), ImVec2(g.x + h * 0.7f, g.y), ImVec2(g.x, g.y + h),
                  ImVec2(g.x - h * 0.7f, g.y), IM_COL32(40, 70, 190, 255), 1.5f);
    const float x = at.x + slant + 44.0f;
    const float y = at.y + (size.y - font->FontSize) * 0.5f;
    draw->AddText(font, font->FontSize, ImVec2(x + 2, y + 2), IM_COL32(30, 20, 110, 255), text);
    draw->AddText(font, font->FontSize, ImVec2(x, y), IM_COL32(255, 255, 255, 255), text);
}

void file_bar(ImDrawList* draw, ImVec2 at, ImVec2 end, float rounding, bool used, float tab_w) {
    draw->AddRectFilled(ImVec2(at.x, at.y + 3), ImVec2(end.x, end.y + 3), IM_COL32(8, 20, 90, 90), rounding);
    draw->AddRectFilled(at, end, IM_COL32(24, 40, 150, 255), rounding);
    draw->AddRectFilled(ImVec2(at.x, at.y), ImVec2(end.x, at.y + (end.y - at.y) * 0.45f),
                        IM_COL32(255, 255, 255, 14), rounding, ImDrawFlags_RoundCornersTop);
    draw->AddRect(at, end, IM_COL32(130, 160, 255, 255), rounding, 0, 2.0f);
    if (used) {
        const float inset = 5.0f;
        const ImVec2 a(at.x + 34.0f, at.y + inset), b(at.x + 34.0f + tab_w, end.y - inset);
        draw->AddRectFilled(a, b, IM_COL32(214, 88, 58, 255), rounding);
        draw->AddRectFilled(a, ImVec2(b.x, a.y + (b.y - a.y) * 0.5f), IM_COL32(236, 128, 98, 255), rounding,
                            ImDrawFlags_RoundCornersTop);
        draw->AddRect(a, b, IM_COL32(255, 220, 200, 255), rounding, 0, 2.0f);
    }
}

void number_diamond(ImDrawList* draw, ImVec2 c, float half, int number, ImFont* font) {
    const ImVec2 t(c.x, c.y - half), r(c.x + half, c.y), bt(c.x, c.y + half), l(c.x - half, c.y);
    draw->AddQuadFilled(t, r, bt, l, IM_COL32(236, 246, 255, 255));
    draw->AddQuad(t, r, bt, l, IM_COL32(60, 90, 210, 255), 2.0f);
    char digit[8];
    std::snprintf(digit, sizeof(digit), "%d", number);
    const ImVec2 s = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, digit);
    draw->AddText(font, font->FontSize, ImVec2(c.x - s.x * 0.5f, c.y - s.y * 0.5f),
                  IM_COL32(30, 50, 170, 255), digit);
}

}  // namespace fsr::crystal
