#include "fs_controls.h"

#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "fs_pad_art.h"
#include "fs_pad_bind.h"
#include "fs_ui_prefs.h"

namespace fsr::controls {
namespace {

using ui::tr;

ImU32 u32(const LngColor& c, float alpha = 1.0f) {
    return ImGui::GetColorU32(ImVec4(c.r, c.g, c.b, c.a * alpha));
}

enum class Arrow { Up, Down, Left, Right };

void triangle(ImDrawList* d, ImVec2 c, float r, Arrow way, ImU32 colour) {
    const float s = r * 0.85f;
    switch (way) {
        case Arrow::Up:
            d->AddTriangleFilled({c.x, c.y - r}, {c.x + s, c.y + s * 0.7f},
                                 {c.x - s, c.y + s * 0.7f}, colour);
            break;
        case Arrow::Down:
            d->AddTriangleFilled({c.x, c.y + r}, {c.x - s, c.y - s * 0.7f},
                                 {c.x + s, c.y - s * 0.7f}, colour);
            break;
        case Arrow::Left:
            d->AddTriangleFilled({c.x - r, c.y}, {c.x + s * 0.7f, c.y - s},
                                 {c.x + s * 0.7f, c.y + s}, colour);
            break;
        case Arrow::Right:
            d->AddTriangleFilled({c.x + r, c.y}, {c.x - s * 0.7f, c.y + s},
                                 {c.x - s * 0.7f, c.y - s}, colour);
            break;
    }
}

float width_of(ImFont* font, const char* s) {
    return font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, s).x;
}

void text_at(ImDrawList* d, ImFont* font, ImVec2 at, ImU32 colour, const char* s) {
    d->AddText(font, font->FontSize, at, colour, s);
}

void centred(ImDrawList* d, ImFont* font, ImVec2 c, ImU32 colour, const char* s) {
    const ImVec2 e = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, s);
    text_at(d, font, {c.x - e.x * 0.5f, c.y - e.y * 0.5f}, colour, s);
}

// The four symbols of a PlayStation pad's face buttons.
enum class Symbol { Cross, Circle, Square, Triangle };

void symbol(ImDrawList* d, ImVec2 c, float r, Symbol which, ImU32 colour) {
    constexpr float kLine = 1.8f;
    switch (which) {
        case Symbol::Cross:
            d->AddLine({c.x - r, c.y - r}, {c.x + r, c.y + r}, colour, kLine);
            d->AddLine({c.x - r, c.y + r}, {c.x + r, c.y - r}, colour, kLine);
            break;
        case Symbol::Circle: d->AddCircle(c, r * 1.15f, colour, 0, kLine); break;
        case Symbol::Square:
            d->AddRect({c.x - r, c.y - r}, {c.x + r, c.y + r}, colour, 0.0f, 0, kLine);
            break;
        case Symbol::Triangle:
            d->AddTriangle({c.x, c.y - r * 1.2f}, {c.x + r * 1.15f, c.y + r * 0.85f},
                           {c.x - r * 1.15f, c.y + r * 0.85f}, colour, kLine);
            break;
    }
}

// SDL's controller buttons or stick past this much count as navigating.
constexpr int kAxisPushed = 16000;

}  // namespace

Device family_of(int type) {
    switch (type) {
        case SDL_CONTROLLER_TYPE_PS3:
        case SDL_CONTROLLER_TYPE_PS4:
        case SDL_CONTROLLER_TYPE_PS5: return Device::PlayStation;
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO:
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return Device::Switch;
        default: return Device::Xbox;
    }
}

Device navigating(Device current) {
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        SDL_GameController* pad =
            SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (!pad) continue;   // not one the launcher opened
        bool used = false;
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX && !used; ++b) {
            used = SDL_GameControllerGetButton(pad, static_cast<SDL_GameControllerButton>(b)) != 0;
        }
        for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX && !used; ++a) {
            const int v = SDL_GameControllerGetAxis(pad, static_cast<SDL_GameControllerAxis>(a));
            used = v > kAxisPushed || v < -kAxisPushed;
        }
        if (used) return family_of(SDL_GameControllerGetType(pad));
    }
    const ImGuiIO& io = ImGui::GetIO();
    for (int b = 0; b < 3; ++b) {
        if (io.MouseClicked[b]) return Device::Keyboard;
    }
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) {
        const ImGuiKey key = static_cast<ImGuiKey>(k);
        const bool pad_or_mouse = (k >= ImGuiKey_GamepadStart && k <= ImGuiKey_GamepadRStickDown) ||
                                  (k >= ImGuiKey_MouseLeft && k <= ImGuiKey_MouseWheelY);
        if (!pad_or_mouse && ImGui::IsKeyPressed(key, false)) return Device::Keyboard;
    }
    return current;
}

const char* identify_button(int type) {
    switch (type) {
        case SDL_CONTROLLER_TYPE_XBOXONE: return tr("View", "Vista");
        case SDL_CONTROLLER_TYPE_PS3: return "Select";
        case SDL_CONTROLLER_TYPE_PS4: return "SHARE";
        case SDL_CONTROLLER_TYPE_PS5: return tr("Create", "Crear");
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO:
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return "\xE2\x80\x93";
        default: return "Back";
    }
}

const char* control_name(int input) {
    switch (input) {
        case 0: return tr("D-pad up", "Cruceta arriba");
        case 1: return tr("D-pad down", "Cruceta abajo");
        case 2: return tr("D-pad left", "Cruceta izquierda");
        case 3: return tr("D-pad right", "Cruceta derecha");
        case 4: return tr("A Button", "Bot\xC3\xB3n A");
        case 5: return tr("B Button", "Bot\xC3\xB3n B");
        case 6: return tr("L Button", "Bot\xC3\xB3n L");
        case 7: return tr("R Button", "Bot\xC3\xB3n R");
        case 8: return "Start";
        case 9: return "Select";
        default: return "";
    }
}

namespace {

// What is printed on the key at `code`.
std::string keycap(SDL_Scancode code) {
    switch (code) {
        case SDL_SCANCODE_RETURN: return tr("Enter", "Intro");
        case SDL_SCANCODE_ESCAPE: return "Esc";
        case SDL_SCANCODE_BACKSPACE: return tr("Backspace", "Retroceso");
        case SDL_SCANCODE_TAB: return "Tab";
        case SDL_SCANCODE_SPACE: return tr("Space", "Espacio");
        case SDL_SCANCODE_CAPSLOCK: return tr("Caps", "Bloq");
        case SDL_SCANCODE_LSHIFT:
        case SDL_SCANCODE_RSHIFT: return tr("Shift", "May\xC3\xBAs");
        case SDL_SCANCODE_LCTRL:
        case SDL_SCANCODE_RCTRL: return "Ctrl";
        case SDL_SCANCODE_LALT: return "Alt";
        case SDL_SCANCODE_RALT: return "Alt Gr";
        case SDL_SCANCODE_LGUI:
        case SDL_SCANCODE_RGUI: return "Win";
        case SDL_SCANCODE_APPLICATION: return tr("Menu", "Men\xC3\xBA");
        default: break;
    }
    const char* name = SDL_GetKeyName(SDL_GetKeyFromScancode(code));
    if (!name || !*name) name = SDL_GetScancodeName(code);
    return name;
}

}  // namespace

const char* key_text(const char* binding, char* buffer, int size) {
    const SDL_Scancode code =
        binding && *binding ? SDL_GetScancodeFromName(binding) : SDL_SCANCODE_UNKNOWN;
    std::string out;
    switch (code) {
        case SDL_SCANCODE_UNKNOWN: out = tr("(no key)", "(sin tecla)"); break;
        case SDL_SCANCODE_UP: out = tr("Up arrow", "Flecha arriba"); break;
        case SDL_SCANCODE_DOWN: out = tr("Down arrow", "Flecha abajo"); break;
        case SDL_SCANCODE_LEFT: out = tr("Left arrow", "Flecha izquierda"); break;
        case SDL_SCANCODE_RIGHT: out = tr("Right arrow", "Flecha derecha"); break;
        case SDL_SCANCODE_LSHIFT: out = tr("Left Shift", "May\xC3\xBAs izquierda"); break;
        case SDL_SCANCODE_RSHIFT: out = tr("Right Shift", "May\xC3\xBAs derecha"); break;
        case SDL_SCANCODE_LCTRL: out = tr("Left Ctrl", "Ctrl izquierdo"); break;
        case SDL_SCANCODE_RCTRL: out = tr("Right Ctrl", "Ctrl derecho"); break;
        default: out = keycap(code); break;
    }
    std::snprintf(buffer, static_cast<size_t>(size), "%s", out.c_str());
    return buffer;
}

void draw_hints(const LauncherTheme& th, ImFont* small, Device device, ImVec2 right_middle,
                const char* back_word, bool with_tabs, const char* tabs_word, bool backing) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    // A hint is one or two button chips and a word.
    enum class Chip { Text, Round, Dpad, Arrows, Cross, Circle };
    struct Button {
        Chip chip;
        const char* label;
    };
    struct Hint {
        std::vector<Button> buttons;
        const char* word;
    };
    std::vector<Hint> hints;
    const char* move = tr("Move", "Mover");
    const char* confirm = tr("Confirm", "Confirmar");
    const char* back = back_word ? back_word : tr("Back", "Volver");
    const char* tabs = tabs_word ? tabs_word : tr("Tabs", "Pesta\xC3\xB1" "as");
    switch (device) {
        case Device::Keyboard:
            hints = {{{{Chip::Arrows, ""}}, move},
                     {{{Chip::Text, tr("Enter", "Intro")}}, confirm},
                     {{{Chip::Text, "Esc"}}, back},
                     {{{Chip::Text, "Q"}, {Chip::Text, "E"}}, tabs}};
            break;
        case Device::Xbox:
            hints = {{{{Chip::Dpad, ""}}, move},
                     {{{Chip::Round, "A"}}, confirm},
                     {{{Chip::Round, "B"}}, back},
                     {{{Chip::Text, "LB"}, {Chip::Text, "RB"}}, tabs}};
            break;
        case Device::Switch:
            // The launcher reads buttons by position: confirm is the bottom one.
            hints = {{{{Chip::Dpad, ""}}, move},
                     {{{Chip::Round, "B"}}, confirm},
                     {{{Chip::Round, "A"}}, back},
                     {{{Chip::Text, "L"}, {Chip::Text, "R"}}, tabs}};
            break;
        case Device::PlayStation:
            hints = {{{{Chip::Dpad, ""}}, move},
                     {{{Chip::Cross, ""}}, confirm},
                     {{{Chip::Circle, ""}}, back},
                     {{{Chip::Text, "L1"}, {Chip::Text, "R1"}}, tabs}};
            break;
    }
    if (!with_tabs) hints.pop_back();   // the last one on every device
    constexpr float kHeight = 24.0f, kChipGap = 4.0f, kWordGap = 7.0f, kHintGap = 18.0f;
    const auto chip_width = [&](const Button& b) {
        return b.chip == Chip::Text ? std::max(width_of(small, b.label) + 14.0f, kHeight)
                                    : kHeight;
    };
    float total = -kHintGap;
    for (const Hint& h : hints) {
        for (const Button& b : h.buttons) total += chip_width(b) + kChipGap;
        total += kWordGap - kChipGap + width_of(small, h.word) + kHintGap;
    }
    float x = right_middle.x - total;
    const float y = right_middle.y - kHeight * 0.5f;
    const ImU32 fill = u32(th.control), ink = u32(th.text);
    // The hints sit over the picture behind the page: a backing keeps them readable.
    if (backing) {
        d->AddRectFilled({x - 12.0f, y - 6.0f}, {right_middle.x + 12.0f, y + kHeight + 6.0f},
                         u32(th.background, 0.9f), 12.0f);
    }
    for (const Hint& h : hints) {
        for (const Button& b : h.buttons) {
            const float w = chip_width(b);
            const ImVec2 c(x + w * 0.5f, right_middle.y);
            if (b.chip == Chip::Text || b.chip == Chip::Arrows) {
                d->AddRectFilled({x, y}, {x + w, y + kHeight}, fill, 6.0f);
            } else if (b.chip != Chip::Dpad) {
                d->AddCircleFilled(c, kHeight * 0.5f, fill);
            }
            switch (b.chip) {
                case Chip::Text:
                case Chip::Round: centred(d, small, c, ink, b.label); break;
                case Chip::Dpad:
                    d->AddRectFilled({c.x - 4.0f, c.y - 11.0f}, {c.x + 4.0f, c.y + 11.0f}, ink, 2.0f);
                    d->AddRectFilled({c.x - 11.0f, c.y - 4.0f}, {c.x + 11.0f, c.y + 4.0f}, ink, 2.0f);
                    break;
                case Chip::Arrows:
                    triangle(d, {c.x, c.y - 7.0f}, 4.0f, Arrow::Up, ink);
                    triangle(d, {c.x, c.y + 7.0f}, 4.0f, Arrow::Down, ink);
                    triangle(d, {c.x - 7.0f, c.y}, 4.0f, Arrow::Left, ink);
                    triangle(d, {c.x + 7.0f, c.y}, 4.0f, Arrow::Right, ink);
                    break;
                case Chip::Cross: symbol(d, c, 4.5f, Symbol::Cross, ink); break;
                case Chip::Circle: symbol(d, c, 4.5f, Symbol::Circle, ink); break;
            }
            x += w + kChipGap;
        }
        x += kWordGap - kChipGap;
        text_at(d, small, {x, right_middle.y - small->FontSize * 0.5f}, u32(th.text_muted), h.word);
        x += width_of(small, h.word) + kHintGap;
    }
}

// ---- keyboard -------------------------------------------------------------------

namespace {

struct Key {
    SDL_Scancode code;
    float x, y, w;   // in key units
};

constexpr float kBoardWide = 18.35f, kBoardTall = 6.2f, kBoardPad = 12.0f, kBiggestKey = 28.0f;

const std::vector<Key>& board() {
    static const std::vector<Key> keys = [] {
        std::vector<Key> out;
        float x = 0.0f, y = 0.0f;
        const auto add = [&](SDL_Scancode code, float w) {
            out.push_back({code, x, y, w});
            x += w;
        };
        const auto row = [&](float at) { x = 0.0f; y = at; };
        add(SDL_SCANCODE_ESCAPE, 1.0f);
        x += 0.5f;
        for (int i = 0; i < 12; ++i) {
            add(static_cast<SDL_Scancode>(SDL_SCANCODE_F1 + i), 1.0f);
            if (i == 3 || i == 7) x += 0.25f;
        }
        row(1.2f);
        add(SDL_SCANCODE_GRAVE, 1.0f);
        for (int i = 0; i < 9; ++i) add(static_cast<SDL_Scancode>(SDL_SCANCODE_1 + i), 1.0f);
        add(SDL_SCANCODE_0, 1.0f);
        add(SDL_SCANCODE_MINUS, 1.0f);
        add(SDL_SCANCODE_EQUALS, 1.0f);
        add(SDL_SCANCODE_BACKSPACE, 2.0f);
        row(2.2f);
        add(SDL_SCANCODE_TAB, 1.5f);
        for (SDL_Scancode c : {SDL_SCANCODE_Q, SDL_SCANCODE_W, SDL_SCANCODE_E, SDL_SCANCODE_R,
                               SDL_SCANCODE_T, SDL_SCANCODE_Y, SDL_SCANCODE_U, SDL_SCANCODE_I,
                               SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_LEFTBRACKET,
                               SDL_SCANCODE_RIGHTBRACKET}) {
            add(c, 1.0f);
        }
        add(SDL_SCANCODE_BACKSLASH, 1.5f);
        row(3.2f);
        add(SDL_SCANCODE_CAPSLOCK, 1.75f);
        for (SDL_Scancode c : {SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_F,
                               SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_J, SDL_SCANCODE_K,
                               SDL_SCANCODE_L, SDL_SCANCODE_SEMICOLON, SDL_SCANCODE_APOSTROPHE}) {
            add(c, 1.0f);
        }
        add(SDL_SCANCODE_RETURN, 2.25f);
        row(4.2f);
        add(SDL_SCANCODE_LSHIFT, 1.25f);
        add(SDL_SCANCODE_NONUSBACKSLASH, 1.0f);
        for (SDL_Scancode c : {SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_V,
                               SDL_SCANCODE_B, SDL_SCANCODE_N, SDL_SCANCODE_M, SDL_SCANCODE_COMMA,
                               SDL_SCANCODE_PERIOD, SDL_SCANCODE_SLASH}) {
            add(c, 1.0f);
        }
        add(SDL_SCANCODE_RSHIFT, 2.75f);
        out.push_back({SDL_SCANCODE_UP, 16.35f, y, 1.0f});   // over the Down key
        row(5.2f);
        for (SDL_Scancode c : {SDL_SCANCODE_LCTRL, SDL_SCANCODE_LGUI, SDL_SCANCODE_LALT}) {
            add(c, 1.25f);
        }
        add(SDL_SCANCODE_SPACE, 6.25f);
        for (SDL_Scancode c : {SDL_SCANCODE_RALT, SDL_SCANCODE_RGUI, SDL_SCANCODE_APPLICATION,
                               SDL_SCANCODE_RCTRL}) {
            add(c, 1.25f);
        }
        x = 15.35f;
        add(SDL_SCANCODE_LEFT, 1.0f);
        add(SDL_SCANCODE_DOWN, 1.0f);
        add(SDL_SCANCODE_RIGHT, 1.0f);
        return out;
    }();
    return keys;
}

float key_unit(float width, float max_height) {
    return std::min({(width - kBoardPad * 2.0f) / kBoardWide,
                     (max_height - kBoardPad * 2.0f) / kBoardTall, kBiggestKey});
}

}  // namespace

float keyboard_height(float width, float max_height) {
    return key_unit(width, max_height) * kBoardTall + kBoardPad * 2.0f;
}

bool keyboard_map(const LauncherTheme& th, ImFont* small, const char* const (&bindings)[kInputs],
                  int focused, int capturing, ImVec2 at, float width, float height) {
    SDL_Scancode bound[kInputs];
    for (int i = 0; i < kInputs; ++i) {
        bound[i] = bindings[i] ? SDL_GetScancodeFromName(bindings[i]) : SDL_SCANCODE_UNKNOWN;
    }
    const float unit = key_unit(width, height);
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, {at.x + width, at.y + height}, u32(th.panel), th.radius_lg);
    d->AddRect(at, {at.x + width, at.y + height}, u32(th.border), th.radius_lg);
    const ImVec2 origin(at.x + (width - unit * kBoardWide) * 0.5f, at.y + kBoardPad);

    bool shown = false;
    for (const Key& key : board()) {
        const ImVec2 a(origin.x + key.x * unit + 1.5f, origin.y + key.y * unit + 1.5f);
        const ImVec2 b(a.x + key.w * unit - 3.0f, a.y + unit - 3.0f);
        bool used = false;
        for (int i = 0; i < kInputs; ++i) used |= bound[i] == key.code;
        const bool lit = focused >= 0 && bound[focused] == key.code;
        const bool listening = capturing >= 0 && bound[capturing] == key.code;
        // A key in use is tinted; the one of the assignment in focus is filled.
        d->AddRectFilled(a, b, u32(th.control), 5.0f);
        if (lit && !listening) {
            shown = true;
            d->AddRectFilled(a, b, u32(th.accent), 5.0f);
            d->AddRect({a.x - 2.5f, a.y - 2.5f}, {b.x + 2.5f, b.y + 2.5f}, u32(th.focus_ring), 7.0f,
                       0, 2.5f);
        } else if (used) {
            d->AddRectFilled(a, b, u32(th.accent, 0.38f), 5.0f);
            d->AddRect(a, b, u32(th.accent), 5.0f, 0, 1.5f);
        }
        if (listening) {
            shown = true;
            d->AddRect({a.x - 2.5f, a.y - 2.5f}, {b.x + 2.5f, b.y + 2.5f}, u32(th.warn), 7.0f, 0,
                       3.0f);
        }
        // Only what is printed on the key.
        const ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
        const ImU32 ink = u32(lit && !listening ? th.accent_text : used ? th.text : th.text_muted);
        if (key.code == SDL_SCANCODE_UP || key.code == SDL_SCANCODE_DOWN ||
            key.code == SDL_SCANCODE_LEFT || key.code == SDL_SCANCODE_RIGHT) {
            const Arrow way = key.code == SDL_SCANCODE_UP     ? Arrow::Up
                              : key.code == SDL_SCANCODE_DOWN ? Arrow::Down
                              : key.code == SDL_SCANCODE_LEFT ? Arrow::Left
                                                              : Arrow::Right;
            triangle(d, c, unit * 0.2f, way, ink);
            continue;
        }
        const std::string label = keycap(key.code);
        float size = std::min(small->FontSize, unit * 0.44f);
        ImVec2 e = small->CalcTextSizeA(size, FLT_MAX, 0.0f, label.c_str());
        const float room = b.x - a.x - 3.0f;
        if (e.x > room && e.x > 0.0f) {   // a long word on a narrow key
            size *= room / e.x;
            e = small->CalcTextSizeA(size, FLT_MAX, 0.0f, label.c_str());
        }
        d->AddText(small, size, {c.x - e.x * 0.5f, c.y - e.y * 0.5f}, ink, label.c_str());
    }
    return shown;
}

// ---- controllers ----------------------------------------------------------------

namespace {

using padbind::Part;

// A rectangle of an icon's units: what is shown of it.
struct View {
    float x, y, w, h;
};

struct Canvas {
    ImDrawList* d;
    ImVec2 origin;
    float s;   // pixels per unit
    View view;
    ImVec2 at(float x, float y) const {
        return {origin.x + (x - view.x) * s, origin.y + (y - view.y) * s};
    }
};

// What a face, shoulder or system button is drawn with.
struct Ink {
    ImU32 line, card, lit_fill, lit_edge;
    float weight;
};

void shapes(const Canvas& c, const art::Shape* list, int count, const Ink& ink, bool left_lit,
            bool right_lit) {
    for (int i = 0; i < count; ++i) {
        const art::Shape& shape = list[i];
        const auto path = [&] {
            for (int k = 0; k < shape.count; ++k) {
                c.d->PathLineTo(c.at(shape.xy[2 * k], shape.xy[2 * k + 1]));
            }
        };
        const bool on = (shape.role == art::Role::BumperLeft && left_lit) ||
                        (shape.role == art::Role::BumperRight && right_lit);
        path();
        switch (shape.role) {
            case art::Role::Ink: c.d->PathFillConcave(ink.line); break;
            case art::Role::Hole: c.d->PathFillConcave(ink.card); break;
            case art::Role::Line: c.d->PathStroke(ink.line, ImDrawFlags_Closed, ink.weight); break;
            default:
                if (on) {
                    c.d->PathFillConcave(ink.lit_fill);
                    path();
                }
                c.d->PathStroke(on ? ink.lit_edge : ink.line, ImDrawFlags_Closed,
                                on ? ink.weight + 0.6f : ink.weight);
                break;
        }
    }
}

// One row beside the picture: an action of the game and the controls that do it.
struct Row {
    int input;   // the padbind input it rebinds, or -1
    const char* action;
    std::vector<std::string> chips;
};

}  // namespace

const char* part_name(Part part, Device device) {
    const bool sony = device == Device::PlayStation, nintendo = device == Device::Switch;
    switch (part) {
        case Part::South: return sony ? tr("Cross", "Cruz") : nintendo ? "B" : "A";
        case Part::East: return sony ? tr("Circle", "C\xC3\xADrculo") : nintendo ? "A" : "B";
        case Part::West: return sony ? tr("Square", "Cuadrado") : nintendo ? "Y" : "X";
        case Part::North: return sony ? tr("Triangle", "Tri\xC3\xA1ngulo") : nintendo ? "X" : "Y";
        case Part::Back: return sony ? "SHARE" : nintendo ? "\xE2\x80\x93" : tr("View", "Vista");
        case Part::Start: return sony ? "OPTIONS" : nintendo ? "+" : tr("Menu", "Men\xC3\xBA");
        case Part::Guide: return sony ? "PS" : nintendo ? "Home" : "Guide";
        case Part::LeftShoulder: return sony ? "L1" : nintendo ? "L" : "LB";
        case Part::RightShoulder: return sony ? "R1" : nintendo ? "R" : "RB";
        case Part::LeftTrigger: return sony ? "L2" : nintendo ? "ZL" : "LT";
        case Part::RightTrigger: return sony ? "R2" : nintendo ? "ZR" : "RT";
        case Part::LeftStick: return tr("Left stick click", "Clic del stick izq.");
        case Part::RightStick: return tr("Right stick click", "Clic del stick der.");
        default: return "";
    }
}

std::string binding_text(const padbind::Binding& binding, Device device) {
    std::string out;
    for (const Part part : binding.part) {
        if (part == Part::None) continue;
        if (!out.empty()) out += " / ";
        out += part_name(part, device);
    }
    return out.empty() ? tr("None", "Ninguno") : out;
}

int pad_map(const LauncherTheme& th, ImFont* small, ImFont* strong, Device device,
            const padbind::Layout& layout, int capturing, bool clickable,
            const std::function<void()>& after_row) {
    const bool sony = device == Device::PlayStation;
    const bool nintendo = device == Device::Switch;
    const auto bound = [&](Part part) {
        for (const padbind::Binding& b : layout.input) {
            if (b.has(part)) return true;
        }
        return false;
    };

    // The rows: what moves and the left side's buttons on the left, the rest on the right.
    const auto row_of = [&](int input) {
        Row row{input, control_name(4 + input), {}};
        if (capturing == input) {
            row.chips.push_back(tr("press...", "pulsa..."));
            return row;
        }
        for (const Part part : layout.input[input].part) {
            if (part != Part::None) row.chips.push_back(part_name(part, device));
        }
        if (row.chips.empty()) row.chips.push_back(tr("None", "Ninguno"));
        return row;
    };
    const auto at_input = [](padbind::Input i) { return static_cast<int>(i); };
    const std::vector<Row> left = {
        row_of(at_input(padbind::Input::L)), row_of(at_input(padbind::Input::Select)),
        Row{-1, tr("Move", "Mover"), {tr("Left stick", "Stick izq."), tr("D-pad", "Cruceta")}}};
    const std::vector<Row> right = {
        row_of(at_input(padbind::Input::R)), row_of(at_input(padbind::Input::Start)),
        row_of(at_input(padbind::Input::A)), row_of(at_input(padbind::Input::B))};

    const float width = ImGui::GetContentRegionAvail().x;
    constexpr float kEdge = 14.0f, kChipPad = 7.0f, kChipGap = 5.0f, kInner = 10.0f, kRowGap = 8.0f;
    const float column = std::clamp(width * 0.27f, 150.0f, 270.0f);
    const float chip_h = small->FontSize + 5.0f;
    const auto chips_width = [&](const Row& row) {
        float w = 0.0f;
        for (const std::string& chip : row.chips) {
            w += width_of(small, chip.c_str()) + 2.0f * kChipPad + (w > 0.0f ? kChipGap : 0.0f);
        }
        return w;
    };
    // Names and controls side by side when every row fits, else one over the other.
    bool stacked = false;
    for (const std::vector<Row>* side : {&left, &right}) {
        for (const Row& row : *side) {
            stacked |= width_of(strong, row.action) + 12.0f + chips_width(row) > column - 2.0f * kInner;
        }
    }
    const float row_h = stacked ? strong->FontSize + chip_h + 14.0f : 40.0f;

    const View view = sony ? View{3.0f, 19.0f, 94.0f, 62.0f}
                      : nintendo ? View{-1.0f, 13.0f, 102.0f, 74.0f}
                                 : View{2.0f, 17.0f, 94.5f, 67.0f};
    const float room = std::max(width - 2.0f * column - 2.0f * kEdge, 160.0f);
    const float art_w = std::min(room, 500.0f);
    const float art_h = art_w * view.h / view.w;
    const float rows_h = right.size() * (row_h + kRowGap) - kRowGap;
    const float height = std::max(art_h, rows_h) + 2.0f * kEdge;

    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImU32 card = u32(LngColor{th.panel.r, th.panel.g, th.panel.b, 1.0f});
    d->AddRectFilled(at, {at.x + width, at.y + height}, card, th.radius_lg);
    d->AddRect(at, {at.x + width, at.y + height}, u32(th.border), th.radius_lg);

    const Canvas c{d, {at.x + (width - art_w) * 0.5f, at.y + (height - art_h) * 0.5f},
                   art_w / view.w, view};
    const auto mixed = [](const LngColor& a, const LngColor& b, float t) {
        return LngColor{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1.0f};
    };
    const Ink ink{u32(mixed(th.panel, th.text, 0.48f)), card, u32(th.accent, 0.3f), u32(th.accent),
                  1.7f};
    const ImU32 text = u32(th.text);

    // Circles and pills over the icon: lit ones are what the game reads.
    const auto round = [&](float x, float y, float r, bool on) {
        d->AddCircleFilled(c.at(x, y), r * c.s, on ? ink.lit_fill : card);
        d->AddCircle(c.at(x, y), r * c.s, on ? ink.lit_edge : ink.line, 0,
                     on ? ink.weight + 0.6f : ink.weight);
    };
    const auto glyph = [&](float x, float y, float units, const char* s, ImU32 colour) {
        const float size = std::max(units * c.s, 11.0f);
        const ImVec2 e = strong->CalcTextSizeA(size, FLT_MAX, 0.0f, s);
        const ImVec2 p = c.at(x, y);
        d->AddText(strong, size, {p.x - e.x * 0.5f, p.y - e.y * 0.5f}, colour, s);
    };
    const bool left_lit = bound(Part::LeftShoulder), right_lit = bound(Part::RightShoulder);
    // The face buttons' own colours, deeper on the light theme.
    const bool light = th.panel.r + th.panel.g + th.panel.b > 1.5f;
    const auto tint = [&](int r, int g, int b) {
        const float k = light ? 0.68f : 1.0f;
        return IM_COL32(static_cast<int>(r * k), static_cast<int>(g * k), static_cast<int>(b * k), 255);
    };

    if (sony) {
        shapes(c, art::kPsShapes, IM_ARRAYSIZE(art::kPsShapes), ink, left_lit, right_lit);
        for (const float x : {32.0f, 68.0f}) {   // Share and Options
            const bool on = bound(x < 50.0f ? Part::Back : Part::Start);
            const ImVec2 a = c.at(x - 1.73f, 26.56f), b = c.at(x + 1.73f, 32.16f);
            d->AddRectFilled(a, b, on ? ink.lit_fill : card, 1.73f * c.s);
            d->AddRect(a, b, on ? ink.lit_edge : ink.line, 1.73f * c.s, 0, ink.weight);
        }
        round(35.81f, 51.68f, 5.67f, bound(Part::LeftStick));
        round(64.19f, 51.68f, 5.67f, bound(Part::RightStick));
        round(50.0f, 52.68f, 2.85f, false);
        struct Face {
            float x, y;
            Part part;
            Symbol mark;
            ImU32 colour;
        };
        const Face faces[] = {
            {77.81f, 33.56f, Part::North, Symbol::Triangle, tint(79, 196, 160)},
            {83.11f, 38.87f, Part::East, Symbol::Circle, tint(240, 108, 108)},
            {77.81f, 44.17f, Part::South, Symbol::Cross, tint(111, 157, 240)},
            {72.51f, 38.87f, Part::West, Symbol::Square, tint(224, 140, 196)}};
        for (const Face& f : faces) {
            round(f.x, f.y, 2.5f, bound(f.part));
            symbol(d, c.at(f.x, f.y), 1.05f * c.s, f.mark, f.colour);
        }
    } else if (nintendo) {
        shapes(c, art::kSwitchShapes, IM_ARRAYSIZE(art::kSwitchShapes), ink, left_lit, right_lit);
        // Minus and plus stand over Capture and Home, nearer the middle than the icon
        // has them.
        for (const float x : {42.98f, 57.03f}) {
            const bool minus = x < 50.0f, on = bound(minus ? Part::Back : Part::Start);
            round(x, 28.65f, 2.4f, on);
            const ImVec2 p = c.at(x, 28.65f);
            const float arm = 1.3f * c.s, line = std::clamp(0.4f * c.s, 1.0f, 2.0f);
            d->AddLine({p.x - arm, p.y}, {p.x + arm, p.y}, text, line);
            if (!minus) d->AddLine({p.x, p.y - arm}, {p.x, p.y + arm}, text, line);
        }
        d->AddRect(c.at(40.97f, 34.15f), c.at(44.99f, 38.13f), ink.line, 0.78f * c.s, 0, ink.weight);
        round(57.03f, 36.13f, 2.23f, false);
        round(22.63f, 36.13f, 5.67f, bound(Part::LeftStick));
        round(63.05f, 49.77f, 5.67f, bound(Part::RightStick));
        const auto face = [&](float x, float y, Part part, const char* name) {
            round(x, y, 3.65f, bound(part));
            glyph(x, y, 4.4f, name, text);
        };
        face(76.16f, 29.38f, Part::North, "X");
        face(83.93f, 36.14f, Part::East, "A");
        face(76.18f, 42.93f, Part::South, "B");
        face(68.42f, 36.14f, Part::West, "Y");
    } else {
        shapes(c, art::kXboxShapes, IM_ARRAYSIZE(art::kXboxShapes), ink, left_lit, right_lit);
        round(49.18f, 27.59f, 4.06f, false);
        round(26.11f, 38.93f, 6.77f, bound(Part::LeftStick));
        round(26.11f, 38.93f, 4.78f, bound(Part::LeftStick));
        round(60.89f, 52.82f, 6.77f, bound(Part::RightStick));
        round(60.89f, 52.82f, 4.78f, bound(Part::RightStick));
        round(42.75f, 39.09f, 2.0f, bound(Part::Back));
        round(55.9f, 39.09f, 2.0f, bound(Part::Start));
        const auto face = [&](float x, float y, Part part, const char* name, ImU32 colour) {
            round(x, y, 3.08f, bound(part));
            glyph(x, y, 4.2f, name, colour);
        };
        face(72.48f, 33.09f, Part::North, "Y", tint(232, 181, 48));
        face(78.64f, 39.09f, Part::East, "B", tint(239, 106, 106));
        face(72.48f, 45.25f, Part::South, "A", tint(98, 200, 120));
        face(66.15f, 39.09f, Part::West, "X", tint(95, 156, 240));
    }

    // ---- the two columns ------------------------------------------------------------
    int clicked = -1;
    const auto draw_column = [&](const std::vector<Row>& rows, float x0, bool is_left) {
        const float h = rows.size() * (row_h + kRowGap) - kRowGap;
        float y = at.y + (height - h) * 0.5f;
        for (const Row& row : rows) {
            const ImVec2 a(x0, y), b(x0 + column, y + row_h);
            bool marked = capturing >= 0 && row.input == capturing;
            if (clickable && row.input >= 0) {
                char id[16];
                std::snprintf(id, sizeof(id), "ctl.pad%d", row.input);
                ImGui::SetCursorScreenPos(a);
                if (ImGui::InvisibleButton(id, {column, row_h}, ImGuiButtonFlags_EnableNav)) {
                    clicked = row.input;
                }
                marked |= ImGui::IsItemHovered() ||
                          (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
                if (after_row) after_row();
            }
            if (marked) {
                d->AddRectFilled(a, b, u32(th.accent, 0.16f), th.radius_sm);
                d->AddRect(a, b, u32(th.accent), th.radius_sm, 0, 1.5f);
            }
            const float aw = width_of(strong, row.action), cw = chips_width(row);
            float name_x, chips_x, name_y, chips_y;
            if (stacked) {
                name_x = is_left ? b.x - kInner - aw : a.x + kInner;
                chips_x = is_left ? b.x - kInner - cw : a.x + kInner;
                name_y = y + 5.0f;
                chips_y = name_y + strong->FontSize + 3.0f;
            } else {
                // The controls stand on the picture's side of the name.
                chips_x = is_left ? b.x - kInner - cw : a.x + kInner;
                name_x = is_left ? chips_x - 12.0f - aw : chips_x + cw + 12.0f;
                name_y = y + (row_h - strong->FontSize) * 0.5f;
                chips_y = y + (row_h - chip_h) * 0.5f;
            }
            text_at(d, strong, {name_x, name_y}, text, row.action);
            float cx = chips_x;
            for (const std::string& chip : row.chips) {
                const float w = width_of(small, chip.c_str()) + 2.0f * kChipPad;
                d->AddRectFilled({cx, chips_y}, {cx + w, chips_y + chip_h}, text, 5.0f);
                text_at(d, small, {cx + kChipPad, chips_y + (chip_h - small->FontSize) * 0.5f}, card,
                        chip.c_str());
                cx += w + kChipGap;
            }
            y += row_h + kRowGap;
        }
    };
    draw_column(left, at.x + kEdge, true);
    draw_column(right, at.x + width - kEdge - column, false);

    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy({width, height});
    return clicked;
}

}  // namespace fsr::controls
