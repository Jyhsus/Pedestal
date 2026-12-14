#include "fs_select_page.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

#include "fs_ui_prefs.h"

namespace fsr::select {
namespace {

using ui::tr;

ImU32 u32(const LngColor& c) { return ImGui::GetColorU32(ImVec4(c.r, c.g, c.b, c.a)); }

LngColor faded(LngColor c, float alpha) {
    c.a *= alpha;
    return c;
}

float width_of(ImFont* font, const char* s) {
    return font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, s).x;
}

// Text centred in the box, cut at its sides.
void centred(ImDrawList* draw, ImFont* font, ImVec2 a, ImVec2 b, ImU32 ink, const char* s) {
    const float w = width_of(font, s);
    const ImVec2 at(a.x + std::max((b.x - a.x - w) * 0.5f, 2.0f),
                    a.y + (b.y - a.y - font->FontSize) * 0.5f);
    const ImVec4 clip(a.x, a.y, b.x, b.y);
    draw->AddText(font, font->FontSize, at, ink, s, nullptr, 0.0f, &clip);
}

// A button for the mouse: the page's devices do not move a focus.
bool button(const Look& look, const char* id, ImVec2 a, ImVec2 b, const char* label, bool strong) {
    ImGui::SetCursorScreenPos(a);
    const bool clicked = !look.still && ImGui::InvisibleButton(id, ImVec2(b.x - a.x, b.y - a.y));
    const LauncherTheme& th = look.theme;
    const bool hovered = !look.still && ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(a, b,
                        u32(strong ? th.accent : hovered ? th.control_hovered : th.control),
                        th.radius_sm);
    if (strong && hovered) draw->AddRect(a, b, u32(th.text), th.radius_sm, 0, 2.0f);
    if (label) centred(draw, look.small, a, b, u32(strong ? th.accent_text : th.text), label);
    return clicked;
}

// A small triangle pointing up or down.
void arrow(ImDrawList* draw, ImVec2 c, bool up, ImU32 ink) {
    const float w = 5.0f, h = up ? -3.0f : 3.0f;
    draw->AddTriangleFilled(ImVec2(c.x - w, c.y - h), ImVec2(c.x + w, c.y - h),
                            ImVec2(c.x, c.y + h), ink);
}

// The shadow under a figure: an ellipse in blocks.
void shadow(ImDrawList* draw, ImVec2 c, float rx, float ry, ImU32 ink) {
    const float block = std::max(std::floor(ry * 0.4f), 3.0f);
    for (float y = -ry; y < ry; y += block) {
        const float t = (y + block * 0.5f) / ry;
        const float half = std::floor(rx * std::sqrt(std::max(0.0f, 1.0f - t * t)) / block) * block;
        if (half > 0.0f) {
            draw->AddRectFilled(ImVec2(c.x - half, c.y + y),
                                ImVec2(c.x + half, std::min(c.y + y + block, c.y + ry)), ink);
        }
    }
}

// A device's drawing, quiet at rest and on a green badge while it sends input.
void device_icon(ImDrawList* draw, const LauncherTheme& th, ImVec2 at, ImVec2 size, bool keyboard,
                 bool lit) {
    if (lit) draw->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), u32(th.good), 6.0f);
    const ImU32 ink = u32(lit ? th.panel : th.text_muted);
    const ImU32 under = u32(lit ? th.good : th.panel);   // what shows through the drawing
    const ImVec2 c(at.x + size.x * 0.5f, at.y + size.y * 0.5f);
    const auto box = [&](float x, float y, float w, float h, ImU32 colour, float round = 0.0f) {
        draw->AddRectFilled(ImVec2(c.x + x, c.y + y), ImVec2(c.x + x + w, c.y + y + h), colour,
                            round);
    };
    if (keyboard) {
        box(-14.0f, -8.0f, 28.0f, 16.0f, ink, 3.0f);
        for (int i = 0; i < 6; ++i) box(-11.0f + i * 4.0f, -5.0f, 2.0f, 2.5f, under);
        for (int i = 0; i < 5; ++i) box(-9.0f + i * 4.0f, -1.0f, 2.0f, 2.5f, under);
        box(-8.0f, 3.5f, 16.0f, 2.0f, under);
        return;
    }
    box(-12.0f, -7.0f, 24.0f, 10.0f, ink, 5.0f);
    draw->AddCircleFilled(ImVec2(c.x - 8.5f, c.y + 2.5f), 5.5f, ink);
    draw->AddCircleFilled(ImVec2(c.x + 8.5f, c.y + 2.5f), 5.5f, ink);
    box(-9.0f, -3.0f, 8.0f, 2.5f, under);       // the d-pad
    box(-6.25f, -5.75f, 2.5f, 8.0f, under);
    draw->AddCircleFilled(ImVec2(c.x + 4.5f, c.y - 0.5f), 1.7f, under);
    draw->AddCircleFilled(ImVec2(c.x + 8.0f, c.y - 3.5f), 1.7f, under);
}

// 3, 2 and 1 in blocks, five wide and seven high.
void digit(ImDrawList* draw, int n, ImVec2 centre, float block, ImU32 ink) {
    static const char* const kRows[3][7] = {
        {"..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."},
        {".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"},
        {".###.", "#...#", "....#", "..##.", "....#", "#...#", ".###."}};
    if (n < 1 || n > 3) return;
    const ImVec2 at(centre.x - block * 2.5f, centre.y - block * 3.5f);
    for (int y = 0; y < 7; ++y) {
        for (int x = 0; x < 5; ++x) {
            if (kRows[n - 1][y][x] != '#') continue;
            const ImVec2 a(at.x + x * block, at.y + y * block);
            draw->AddRectFilled(a, ImVec2(a.x + block, a.y + block), ink);
        }
    }
}

Click column(const Look& look, const Column& c, const LinkSprites& sprites, int seat, ImVec2 at,
             ImVec2 size, std::uint64_t now) {
    const LauncherTheme& th = look.theme;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    Click click;
    const auto say = [&](Action action) { click = {seat, action}; };
    const ImVec2 end(at.x + size.x, at.y + size.y);

    ImGui::PushID(seat);
    draw->AddRectFilled(at, end, u32(th.panel), th.radius_lg);
    // The colour is the top of the column's own shape.
    // A free column is solid like the others, so that nothing shows through;
    // what is in it is faint.
    draw->PushClipRect(at, ImVec2(end.x, at.y + 6.0f), true);
    draw->AddRectFilled(at, end, u32(c.colour), th.radius_lg);
    draw->PopClipRect();
    if (c.ready || c.identifying) {
        draw->AddRect(ImVec2(at.x + 1.0f, at.y + 1.0f), ImVec2(end.x - 1.0f, end.y - 1.0f),
                      u32(c.colour), th.radius_lg - 1.0f, 0, 3.0f);
    } else {
        draw->AddRect(at, end, u32(th.border), th.radius_lg);
    }

    if (!c.joined) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.4f);
    const float pad = size.x > 220.0f ? 14.0f : 8.0f;
    const float x = at.x + pad, width = size.x - pad * 2.0f;
    // From the bottom: the buttons, the device and the file; the figure has the rest.
    constexpr float kButton = 32.0f, kDevice = 40.0f, kFile = 46.0f, kGap = 6.0f;
    const float buttons_y = end.y - kGap - kButton;
    const float device_y = buttons_y - kGap - kDevice;
    const float file_y = device_y - kGap - kFile;
    const float stage_y = at.y + 12.0f;
    const ImVec2 stage(x, stage_y), stage_end(x + width, file_y - kGap);
    draw->AddRectFilled(stage, stage_end, u32(faded(th.background, 0.55f)), th.radius_sm);

    const float stage_h = stage_end.y - stage.y;
    const float ry = std::clamp(std::floor(stage_h * 0.05f), 5.0f, 16.0f);
    const float floor_y = stage_end.y - std::max(stage_h * 0.06f, 6.0f) - ry;
    shadow(draw, ImVec2(x + width * 0.5f, floor_y),
           std::min(width * 0.36f, stage_h * 0.42f), ry, u32(faded(c.colour, 0.3f)));
    draw->PushClipRect(stage, stage_end, true);
    // The figure stands while its player chooses and walks once ready.
    sprites.draw(draw, seat, ImVec2(x, stage_y + 34.0f), ImVec2(width, floor_y - stage_y - 34.0f),
                 u32(c.colour), c.ready, now);
    draw->PopClipRect();
    char name[4];
    std::snprintf(name, sizeof(name), "P%d", seat + 1);
    draw->AddText(look.big, look.big->FontSize, ImVec2(x + 8.0f, stage_y + 4.0f), u32(c.colour),
                  name);
    if (c.ready) {
        const ImVec2 a(x + 44.0f, stage_y + 5.0f), b(x + width - 6.0f, stage_y + 31.0f);
        draw->AddRectFilled(a, b, u32(c.colour), th.radius_sm);
        centred(draw, look.strong, a, b, u32(th.panel), tr("Ready!", "\xC2\xA1Listo!"));
    }

    if (!c.joined) {
        ImGui::PopStyleVar();   // the words at full strength
        centred(draw, look.strong, ImVec2(x, file_y), ImVec2(x + width, file_y + 30.0f),
                u32(th.text), tr("Press A", "Pulsa A"));
        if (look.keyboard_free) {
            const char* also = tr("or Enter, or click", "o Intro, o haz clic");
            centred(draw, look.small, ImVec2(x, file_y + 30.0f), ImVec2(x + width, file_y + 54.0f),
                    u32(th.text_muted), also);
            ImGui::SetCursorScreenPos(at);
            if (!look.still && ImGui::InvisibleButton("join", size)) {
                say(Action::Join);
            }
        }
        ImGui::PopID();
        return click;
    }

    // The file, with its two arrows.
    {
        const ImVec2 a(x, file_y), b(x + width, file_y + kFile);
        draw->AddRectFilled(a, b, u32(th.control), th.radius_sm);
        constexpr float kArrows = 30.0f;
        centred(draw, look.strong, ImVec2(c.ready ? a.x : a.x + kArrows, a.y),
                ImVec2(c.ready ? b.x : b.x - kArrows, b.y), u32(th.text), c.file.c_str());
        if (!c.ready) {
            // Create, rename and erase.
            if (button(look, "manage", ImVec2(a.x + 2.0f, a.y + 2.0f),
                       ImVec2(a.x + kArrows, b.y - 2.0f), "X", false)) {
                say(Action::Manage);
            }
            const ImVec2 up(b.x - kArrows, a.y + 2.0f), mid(b.x - 2.0f, a.y + kFile * 0.5f);
            if (button(look, "up", up, ImVec2(mid.x, mid.y - 1.0f), nullptr, false)) {
                say(Action::Previous);
            }
            arrow(draw, ImVec2((up.x + mid.x) * 0.5f, (up.y + mid.y) * 0.5f), true, u32(th.text));
            const ImVec2 down(b.x - kArrows, a.y + kFile * 0.5f + 1.0f), far_end(b.x - 2.0f, b.y - 2.0f);
            if (button(look, "down", down, far_end, nullptr, false)) say(Action::Next);
            arrow(draw, ImVec2((down.x + far_end.x) * 0.5f, (down.y + far_end.y) * 0.5f), false,
                  u32(th.text));
        }
    }

    // What this player joined with, and the button that identifies a pad.
    {
        constexpr ImVec2 kIcon(34.0f, 23.0f);
        const ImVec2 spot(x, device_y + (kDevice - kIcon.y) * 0.5f);
        device_icon(draw, th, spot, kIcon, c.keyboard, c.lit);
        float right = x + width;
        if (c.identify) {
            const float chip = std::max(width_of(look.strong, c.identify) + 14.0f, 28.0f);
            const ImVec2 a(right - chip, device_y + (kDevice - 24.0f) * 0.5f), b(right, a.y + 24.0f);
            if (c.identifying) draw->AddRectFilled(a, b, u32(c.colour), 12.0f);
            else draw->AddRect(a, b, u32(th.text_muted), 12.0f, 0, 1.5f);
            centred(draw, look.strong, a, b, u32(c.identifying ? th.panel : th.text), c.identify);
            right = a.x - 4.0f;
        }
        const ImVec4 clip(x + kIcon.x + 6.0f, device_y, right, device_y + kDevice);
        const bool gone = !c.keyboard && !c.connected;
        const float top = device_y + (kDevice - look.small->FontSize) * 0.5f;
        draw->AddText(look.small, look.small->FontSize, ImVec2(clip.x, top),
                      u32(gone ? th.warn : th.text_muted), c.device.c_str(), nullptr, 0.0f, &clip);
    }

    const ImVec2 b0(x, buttons_y), b1(x + width, buttons_y + kButton);
    if (c.ready) {
        if (button(look, "unready", b0, b1, tr("Not ready", "No listo"), false)) say(Action::Back);
    } else {
        const float half = std::floor((width - kGap) * 0.5f);
        if (button(look, "ready", b0, ImVec2(x + half, b1.y), tr("Ready", "Listo"), true)) {
            say(Action::Confirm);
        }
        if (button(look, "leave", ImVec2(x + half + kGap, b0.y), b1, tr("Leave", "Salir"), false)) {
            say(Action::Back);
        }
    }
    ImGui::PopID();
    return click;
}

}  // namespace

Click draw_columns(const Look& look, const std::array<Column, kPadPlayers>& columns,
                   const LinkSprites& sprites, ImVec2 at, ImVec2 size, std::uint64_t now,
                   int left) {
    const float gap = size.x > 900.0f ? 16.0f : 8.0f;
    const float each = (size.x - gap * (kPadPlayers - 1)) / kPadPlayers;
    Click click;
    for (int seat = 0; seat < kPadPlayers; ++seat) {
        const Click one =
            column(look, columns[seat], sprites, seat,
                   ImVec2(std::floor(at.x + seat * (each + gap)), at.y),
                   ImVec2(std::floor(each), size.y), now);
        if (one.action != Action::None) click = one;
    }
    if (left > 0) {
        const LauncherTheme& th = look.theme;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 c(at.x + size.x * 0.5f, at.y + size.y * 0.4f);
        const ImVec2 a(c.x - 130.0f, c.y - 95.0f), b(c.x + 130.0f, c.y + 105.0f);
        draw->AddRectFilled(a, b, u32(faded(th.background, 0.94f)), th.radius_lg);
        draw->AddRect(a, b, u32(th.accent), th.radius_lg, 0, 2.0f);
        digit(draw, left, ImVec2(c.x, c.y - 15.0f), 16.0f, u32(th.text));
        centred(draw, look.small, ImVec2(a.x, b.y - 36.0f), ImVec2(b.x, b.y - 10.0f),
                u32(th.text_muted), tr("B or Esc to cancel", "B o Esc para cancelar"));
    }
    return click;
}

}  // namespace fsr::select
