#include "fs_manage_page.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

#include "fs_crystal.h"
#include "fs_ui_prefs.h"

namespace fsr::manage {
namespace {

using ui::tr;

ImU32 u32(const LngColor& c) { return ImGui::GetColorU32(ImVec4(c.r, c.g, c.b, c.a)); }

// The panel is navy in either theme, so its words do not follow the theme.
const LngColor kWhite{1.0f, 1.0f, 1.0f, 1.0f}, kPale{0.74f, 0.82f, 1.0f, 1.0f};

float width_of(ImFont* font, const char* s) {
    return font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, s).x;
}

void write(ImDrawList* draw, ImFont* font, ImVec2 at, const LngColor& c, const char* s,
           float wrap = 0.0f) {
    draw->AddText(font, font->FontSize, at, u32(c), s, nullptr, wrap);
}

// One entry: lit is solid, as in the main menu. True when clicked.
bool entry(const View& view, int id, ImVec2 a, ImVec2 b, const char* label, bool lit) {
    const LauncherTheme& th = view.theme;
    ImGui::PushID(id);
    ImGui::SetCursorScreenPos(a);
    const bool clicked = ImGui::InvisibleButton("entry", ImVec2(b.x - a.x, b.y - a.y));
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    // The original's colours: navy, and the lit one an orange tab (fs_crystal.h).
    draw->AddRectFilled(a, b, lit ? IM_COL32(214, 88, 58, 255)
                                  : hovered ? IM_COL32(52, 80, 205, 255) : IM_COL32(36, 58, 175, 255),
                        th.radius_sm);
    draw->AddRect(a, b, lit ? IM_COL32(255, 220, 200, 255) : IM_COL32(120, 150, 255, 255), th.radius_sm,
                  0, 1.5f);
    ImFont* font = b.y - a.y < 26.0f ? view.small : view.strong;   // tight grid
    const ImVec2 at(a.x + std::max((b.x - a.x - width_of(font, label)) * 0.5f, 1.0f),
                    a.y + (b.y - a.y - font->FontSize) * 0.5f);
    draw->AddText(font, font->FontSize, at, IM_COL32(255, 255, 255, 255), label);
    return clicked;
}

const char* item_label(Item item) {
    switch (item) {
        case Item::New: return tr("New file", "Nueva partida");
        case Item::Rename: return tr("Rename", "Renombrar");
        case Item::Erase: return tr("Erase", "Borrar");
        case Item::Back: break;
    }
    return tr("Back", "Volver");
}

}  // namespace

int draw_panel(const View& view, const State& state, ImVec2 at, ImVec2 size) {
    const LauncherTheme& th = view.theme;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    int clicked = -1;

    const std::vector<std::string>& chars = cells();
    const int n = static_cast<int>(chars.size());
    const int char_rows = (n + kColumns - 1) / kColumns;
    constexpr float kPad = 20.0f, kGap = 6.0f, kRow = 36.0f;

    const float box_w = std::min(size.x - 16.0f, state.screen == Screen::Name ? 620.0f : 420.0f);
    const float inner = box_w - kPad * 2.0f;
    // The grid's squares fit both the width and what the height leaves.
    const float head = view.title->FontSize + 26.0f;
    const float name_h = view.title->FontSize + 16.0f;
    const float foot = view.small->FontSize * 2.0f + 12.0f;
    const float cell = std::floor(std::clamp(
        std::min(inner / kColumns,
                 (size.y - kPad * 2.0f - head - name_h - kRow - foot - kGap * 3.0f) / char_rows),
        14.0f, 34.0f));

    const std::vector<Item> list =
        state.screen == Screen::Menu ? items(state.column, view.used, view.writable)
                                     : std::vector<Item>{};
    float body = 0.0f;
    if (state.screen == Screen::Menu) body = list.size() * (kRow + kGap);
    if (state.screen == Screen::Name) body = name_h + cell * char_rows + kGap + kRow;
    if (state.screen == Screen::Erase) body = view.small->FontSize * 4.0f + kRow + kGap;
    const float box_h = kPad * 2.0f + head + body + foot;

    const ImVec2 a(std::floor(at.x + (size.x - box_w) * 0.5f),
                   std::floor(at.y + std::max((size.y - box_h) * 0.5f, 0.0f)));
    const ImVec2 b(a.x + box_w, a.y + box_h);
    draw->AddRectFilled(a, b, IM_COL32(20, 36, 135, 255), th.radius_lg);
    draw->AddRect(a, b, u32(view.colour), th.radius_lg, 0, 3.0f);
    const float x = a.x + kPad;
    float y = a.y + kPad;

    char title[96];
    if (state.screen == Screen::Menu) {
        std::snprintf(title, sizeof(title), tr("P%d: save files", "P%d: partidas"), state.seat + 1);
    } else if (state.screen == Screen::Name) {
        std::snprintf(title, sizeof(title),
                      state.creating ? tr("P%d: name for file %d", "P%d: nombre de la partida %d")
                                     : tr("P%d: new name, file %d", "P%d: nuevo nombre, partida %d"),
                      state.seat + 1, state.file + 1);
    } else {
        std::snprintf(title, sizeof(title), tr("Erase file %d, %s?", "¿Borrar la partida %d, %s?"),
                      state.file + 1, state.column_name.c_str());
    }
    // The ribbon in the title's size, else in the smaller one, else plain on one line.
    ImFont* ribbon_font = crystal::ribbon_size(view.title, title).x <= inner ? view.title
                          : crystal::ribbon_size(view.strong, title).x <= inner ? view.strong
                                                                                : nullptr;
    if (ribbon_font) {
        const float lift = (view.title->FontSize - ribbon_font->FontSize) * 0.5f;
        crystal::ribbon(draw, ImVec2(x - 8.0f, y + lift), ribbon_font, title);
    } else {
        draw->PushClipRect(ImVec2(x, y), ImVec2(x + inner, y + head), true);
        draw->AddText(view.strong, view.strong->FontSize, ImVec2(x, y + 6.0f),
                      IM_COL32(255, 255, 255, 255), title);
        draw->PopClipRect();
    }
    y += head;

    if (state.screen == Screen::Menu) {
        for (int i = 0; i < static_cast<int>(list.size()); ++i) {
            if (entry(view, i, ImVec2(x, y), ImVec2(x + inner, y + kRow), item_label(list[i]),
                      i == state.cursor)) {
                clicked = i;
            }
            y += kRow + kGap;
        }
    } else if (state.screen == Screen::Name) {
        // The name, with a mark for each place left.
        std::string shown = state.name;
        std::size_t count = 0;
        for (const char c : state.name) count += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
        for (; count < save::kNameMax; ++count) shown += '_';
        const ImVec2 field_a(x, y), field_b(x + inner, y + name_h - kGap);
        draw->AddRectFilled(field_a, field_b, IM_COL32(8, 20, 90, 255), th.radius_sm);
        write(draw, view.title,
              ImVec2(x + (inner - width_of(view.title, shown.c_str())) * 0.5f,
                     y + (name_h - kGap - view.title->FontSize) * 0.5f),
              kWhite, shown.c_str());
        y += name_h;
        const float left = x + std::floor((inner - cell * kColumns) * 0.5f);
        for (int i = 0; i < n; ++i) {
            const ImVec2 c0(left + (i % kColumns) * cell, y + (i / kColumns) * cell);
            if (entry(view, i, ImVec2(c0.x + 1.0f, c0.y + 1.0f),
                      ImVec2(c0.x + cell - 1.0f, c0.y + cell - 1.0f), chars[i].c_str(),
                      i == state.cursor)) {
                clicked = i;
            }
        }
        y += cell * char_rows + kGap;
        const char* const buttons[kButtons] = {tr("Space", "Espacio"), tr("Delete", "Borrar"),
                                               tr("OK", "Aceptar"), tr("Cancel", "Cancelar")};
        const float each = std::floor((inner - kGap * (kButtons - 1)) / kButtons);
        for (int i = 0; i < kButtons; ++i) {
            const float left_edge = x + i * (each + kGap);
            if (entry(view, n + i, ImVec2(left_edge, y), ImVec2(left_edge + each, y + kRow),
                      buttons[i], state.cursor == n + i)) {
                clicked = n + i;
            }
        }
        y += kRow;
    } else {
        write(draw, view.small, ImVec2(x, y), kPale,
              state.file < save::kSlotCount
                  ? tr("The cartridge shares its files with A Link to the Past: that game's "
                       "progress in this file is erased too.",
                       "El cartucho comparte sus archivos con A Link to the Past: el progreso de "
                       "ese juego en este archivo también se borra.")
                  : tr("This file is kept apart from the cartridge's save: files 1-3 are not "
                       "touched.",
                       "Este archivo se guarda aparte del guardado del cartucho: los archivos 1-3 "
                       "no se tocan."),
              inner);
        y += view.small->FontSize * 4.0f;
        const float half = std::floor((inner - kGap) * 0.5f);
        if (entry(view, kEraseYes, ImVec2(x, y), ImVec2(x + half, y + kRow), tr("Erase", "Borrar"),
                  state.cursor == kEraseYes)) {
            clicked = kEraseYes;
        }
        if (entry(view, kEraseNo, ImVec2(x + half + kGap, y), ImVec2(x + inner, y + kRow),
                  tr("Cancel", "Cancelar"), state.cursor == kEraseNo)) {
            clicked = kEraseNo;
        }
        y += kRow + kGap;
    }

    // What went wrong, else how to use the panel.
    y += 8.0f;
    const char* hint = state.screen == Screen::Name
                           ? (view.keyboard
                                  ? tr("Type it, or use the arrows and Enter. Esc: back.",
                                       "Escríbelo, o usa las flechas e Intro. Esc: volver.")
                                  : tr("A: letter. B: delete or back. Start: accept.",
                                       "A: letra. B: borrar o volver. Start: aceptar."))
                           : (view.keyboard ? tr("Enter: choose. Esc: back.", "Intro: elegir. Esc: volver.")
                                            : tr("A: choose. B: back.", "A: elegir. B: volver."));
    write(draw, view.small, ImVec2(x, y), view.error.empty() ? kPale : th.warn,
          view.error.empty() ? hint : view.error.c_str(), inner);
    return clicked;
}

}  // namespace fsr::manage
