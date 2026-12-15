#include "fs_pause.h"

#include <SDL.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"
#include "imgui_internal.h"

#include "fs_controls.h"
#include "fs_motion.h"
#include "fs_sala.h"
#include "fs_tween.h"
#include "fs_ui_prefs.h"

namespace fsr {
namespace {

using ui::tr;

// Layout units; the panel is drawn at `scale` of them.
constexpr float kPanelWidth = 780.0f, kPanelHeight = 540.0f, kPadding = 20.0f;
constexpr float kHeaderHeight = 56.0f, kSidebar = 170.0f, kColumnGap = 22.0f;
constexpr float kButton = 38.0f, kRow = 30.0f, kTab = 36.0f, kFooter = 30.0f, kGap = 4.0f;
// The help of the control in focus, above the hints.
constexpr float kHelp = 40.0f;
// A window smaller than the panel at this scale makes the content scroll.
constexpr float kSmallestScale = 0.75f, kBiggestScale = 1.75f;
// The panel comes in like a Sala dialog: it fades in and rises as it opens.
constexpr float kOpenSeconds = 0.17f, kOpenRise = 10.0f, kOpenFrom = 0.2f;
// The game stays visible around the panel, dimmed; under its text the panel is
// all but opaque.
constexpr float kDim = 0.40f, kPanelAlpha = 0.97f;

ImVec4 vec(const LngColor& c) { return ImVec4(c.r, c.g, c.b, c.a); }
ImU32 u32(const LngColor& c) { return ImGui::GetColorU32(vec(c)); }
LngColor blend(const LngColor& a, const LngColor& b, float t) {
    return LngColor{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
                    a.a + (b.a - a.a) * t};
}

enum class Category { Players, Controls, Image, Sound, Advanced };
constexpr int kCategoryCount = 5;
constexpr const char* kCategoryNames[kCategoryCount] = {
    "category.players", "category.controls", "category.image", "category.sound", "category.advanced"};
enum class Look { Plain, Accent, Warn };

// Dear ImGui keeps one current context for the whole program, and the window has
// its own: this one is current only while it is in use.
class Current {
public:
    explicit Current(ImGuiContext* context) : before_(ImGui::GetCurrentContext()) {
        ImGui::SetCurrentContext(context);
    }
    ~Current() { ImGui::SetCurrentContext(before_); }
    Current(const Current&) = delete;
    Current& operator=(const Current&) = delete;

private:
    ImGuiContext* before_;
};

// A test aid, not a feature: FSR_PAUSE_SCRIPT drives the menu inside a headless
// session (SDL_VIDEODRIVER=dummy), one command a step, ';' apart, where a step is
// one presented frame:
//   wait:N         do nothing for N frames
//   size:WxH       resize the window
//   open           open the menu
//   close          close it, as Resume does
//   escape         the Escape key
//   launcher:1|0   the labels of a session started from the launcher, or not
//   key:Name       press Down, Up, Left, Right, Return, Tab, Q or E
//   pad:Name       the same with a controller: Down, Up, Left, Right, A, B, L1, R1
//   device:Name    the hints of keyboard, xbox, switch or playstation
//   category:N     show category 0, 1 or 2, as a click would
//   click:X,Y      a mouse click
//   shot:PATH      save what the window shows as a BMP
// With no variable set nothing here runs.
struct Script {
    std::vector<std::string> commands;
    std::size_t next = 0;
    int wait = 0;
    std::vector<ImGuiKey> release;   // pressed last frame
    bool release_click = false;
    std::string shot;                // to take once this frame is drawn
    int device = -1;                 // forced hints, or -1
    bool pad = false;                // some command is a controller's

    Script() {
        const char* text = std::getenv("FSR_PAUSE_SCRIPT");
        if (!text || !*text) return;
        std::stringstream in(text);
        for (std::string item; std::getline(in, item, ';');) {
            if (item.empty()) continue;
            commands.push_back(item);
            pad = pad || item.rfind("pad:", 0) == 0;
        }
    }
    bool active() const { return next < commands.size() || !release.empty(); }
};

ImGuiKey key_named(const std::string& name) {
    if (name == "Down") return ImGuiKey_DownArrow;
    if (name == "Up") return ImGuiKey_UpArrow;
    if (name == "Left") return ImGuiKey_LeftArrow;
    if (name == "Right") return ImGuiKey_RightArrow;
    if (name == "Return") return ImGuiKey_Enter;
    if (name == "Tab") return ImGuiKey_Tab;
    if (name == "Q") return ImGuiKey_Q;
    if (name == "E") return ImGuiKey_E;
    return ImGuiKey_None;
}

ImGuiKey pad_named(const std::string& name) {
    if (name == "Down") return ImGuiKey_GamepadDpadDown;
    if (name == "Up") return ImGuiKey_GamepadDpadUp;
    if (name == "Left") return ImGuiKey_GamepadDpadLeft;
    if (name == "Right") return ImGuiKey_GamepadDpadRight;
    if (name == "A") return ImGuiKey_GamepadFaceDown;
    if (name == "B") return ImGuiKey_GamepadFaceRight;
    if (name == "L1") return ImGuiKey_GamepadL1;
    if (name == "R1") return ImGuiKey_GamepadR1;
    return ImGuiKey_None;
}

}  // namespace

struct PauseMenu::Impl {
    std::filesystem::path directory;
    bool to_launcher = true;
    Display display;
    ui::Prefs prefs;
    LauncherTheme th{};

    bool open = false;
    bool leave = false;
    bool quit = false;          // confirmed: close the program
    bool asking_quit = false;   // the confirmation is about closing the program
    bool escaped = false;   // Escape since the last frame

    bool broken = false;   // its drawing could not be set up: it stays closed
    int missing = -1;
    bool save_problem = false;   // progress that could not be written yet
    std::string save_detail;     // which file and why, for the dialog
    Category category = Category::Players;   // kept between openings in a session
    std::vector<PauseMenu::Player> players;
    bool muted = false;
    int shown_controls = -1;   // the device on Controls, or -1: the one in use
    // keybinds.ini's keys for Up, Down, Left, Right, A, B, L, R, Start, Select.
    std::string keys[controls::kInputs] = {"Up", "Down", "Left", "Right", "Z",
                                           "X",  "A",    "S",    "Return", "Backspace"};
    int frames = 0, rate = 0;   // the FPS counter
    std::chrono::steady_clock::time_point counted{};
    bool ask_leave = false;               // the confirmation is to open
    bool dialog_shown = false;            // a dialog was on screen last frame
    bool leave_shown = false;             // the confirmation to leave was
    bool close_dialog = false;            // Escape: close it
    bool ask_unsaved = false;             // the unsaved-progress dialog is to open
    bool unsaved_shown = false;           // it was on screen last frame
    int unsaved_answer = 0;               // 1 Retry, 2 Leave without saving
    bool opened_now = false;              // the first frame of an opening
    double opened_at = 0.0;
    const char* want_focus = nullptr;   // the control to focus, until it has it
    int want_age = 0;                   // frames it has been asked for
    controls::Device device = controls::Device::Keyboard;

    // The game volume slider. `volume_apply` and `volume_dirty` are what the runner
    // has not taken yet: the window's volume, and the file's.
    int volume = 50;
    bool volume_apply = false;
    bool volume_dirty = false;
    bool adjusting = false;   // Enter or A on the slider: left and right change it
    bool dragging = false;    // the mouse holds it
    std::string volume_problem;

    ImGuiContext* context = nullptr;
    float scale = 0.0f;   // of the fonts and style built last
    ImFont* title = nullptr;
    ImFont* strong = nullptr;
    ImFont* body = nullptr;
    ImFont* small = nullptr;
    motion::Motion moves{false};   // the focus ring and the page fade, as in the launcher
    Script script;
    std::string last_focus;   // for the test aid
    std::string focus_now, focus_prev;   // the control in focus this frame, and last

    void show() {
        if (broken) return;
        open = true;
        escaped = false;
        ask_leave = false;
        dialog_shown = false;
        close_dialog = false;
        ask_unsaved = false;
        unsaved_shown = false;
        leave_shown = false;
        adjusting = false;
        dragging = false;
        opened_now = true;
        frames = rate = 0;
        counted = {};
        ask("resume");
        device = controls::Device::Keyboard;
        if (context) {
            const Current use(context);
            // Releases seen while closed never reached it.
            ImGui::GetIO().ClearInputKeys();
        }
    }

    bool event(const SDL_Event& e) {
        const bool escape = (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) &&
                            e.key.keysym.scancode == SDL_SCANCODE_ESCAPE;
        // Escape is the menu's alone, both ways: the window would end the
        // session, and Dear ImGui hears only keys SDL reports for a window with
        // the keyboard focus.
        if (escape) {
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                if (open) escaped = true;
                else show();
            }
            return true;
        }
        if (!open) {
            if (context && (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_CONTROLLERDEVICEREMOVED)) {
                const Current use(context);
                ImGui_ImplSDL2_ProcessEvent(&e);
            }
            return false;
        }
        if (context) {
            const Current use(context);
            ImGui_ImplSDL2_ProcessEvent(&e);
        }
        switch (e.type) {
            case SDL_KEYDOWN:
            case SDL_KEYUP:
            case SDL_TEXTINPUT:
            case SDL_MOUSEMOTION:
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
            case SDL_MOUSEWHEEL:
            case SDL_CONTROLLERBUTTONDOWN:
            case SDL_CONTROLLERBUTTONUP:
            case SDL_CONTROLLERAXISMOTION:
            case SDL_FINGERDOWN:
            case SDL_FINGERMOTION:
            case SDL_FINGERUP:
                return true;
            default:   // the window closing, controllers coming and going
                return false;
        }
    }

    bool start(SDL_Window* window, SDL_Renderer* renderer) {
        if (context) return true;
        IMGUI_CHECKVERSION();
        ImGuiContext* made = ImGui::CreateContext();
        const Current use(made);
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
        io.ConfigNavCursorVisibleAlways = true;
        const bool platform = ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
        if (!platform || !ImGui_ImplSDLRenderer2_Init(renderer)) {
            std::fprintf(stderr, "[fsr] pause menu: cannot start its drawing\n");
            if (platform) ImGui_ImplSDL2_Shutdown();
            ImGui::DestroyContext(made);
            return false;
        }
        // Whoever is playing may answer: every controller moves the focus.
        ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_AutoAll);
        context = made;
        return true;
    }

    // Fonts and style at `to`, between two frames.
    void build(float to, float density) {
        scale = to;
        ImGuiIO& io = ImGui::GetIO();
        ImFontAtlas* atlas = io.Fonts;
        ImGui_ImplSDLRenderer2_DestroyFontsTexture();
        atlas->Clear();
        static const ImWchar kLatin[] = {0x0020, 0x00FF, 0x2010, 0x2027, 0x2039, 0x203A, 0};
        const auto add = [&](const char* file, float size) {
            const std::string path = (directory / "assets" / "fonts" / file).string();
            ImFontConfig config;
            config.OversampleH = 2;
            config.OversampleV = 2;
            config.RasterizerDensity = density;
            ImFont* font = std::ifstream(path).good()
                               ? atlas->AddFontFromFileTTF(path.c_str(), std::round(size * to),
                                                           &config, kLatin)
                               : nullptr;
            return font ? font : atlas->AddFontDefault();
        };
        body = add("LatoLatin-Regular.ttf", 17.0f);
        title = add("LatoLatin-Bold.ttf", 30.0f);
        strong = add("LatoLatin-Bold.ttf", 18.0f);
        small = add("LatoLatin-Regular.ttf", 14.0f);

        ImGuiStyle style;
        style.WindowPadding = ImVec2(kPadding, kPadding);
        style.WindowRounding = th.radius_lg;
        style.ChildRounding = th.radius_sm;
        style.PopupRounding = th.radius_lg;
        style.WindowBorderSize = 1.0f;
        style.PopupBorderSize = 1.0f;
        style.FrameRounding = th.radius_sm;
        style.ItemSpacing = ImVec2(10.0f, kGap);
        style.ScrollbarSize = 10.0f;
        style.ScaleAllSizes(to);
        ImVec4* c = style.Colors;
        ImVec4 background = vec(th.background);
        background.w = kPanelAlpha;
        c[ImGuiCol_WindowBg] = background;
        c[ImGuiCol_PopupBg] = vec(th.panel);
        c[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
        c[ImGuiCol_Border] = vec(th.border);
        c[ImGuiCol_Text] = vec(th.text);
        c[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
        c[ImGuiCol_ScrollbarGrab] = vec(th.control);
        c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.55f);
        // fs_motion draws the ring in this colour, as in the launcher.
        c[ImGuiCol_NavCursor] = vec(th.focus_ring);
        ImGui::GetStyle() = style;
    }

    // Once the item just drawn has the focus it was asked for.
    //
    // The control is given the focus right after it is drawn, with Dear ImGui's own
    // call for it. SetKeyboardFocusHere() did not take effect when it came in the
    // same frame as a left or right press that moved the focus.
    void focused(const char* name) {
        if (want_focus && std::string(want_focus) == name) {
            ImGui::SetFocusID(ImGui::GetItemID(), ImGui::GetCurrentWindow());
            ImGui::SetNavCursorVisible(true);
        }
        if (!ImGui::IsItemFocused()) return;
        focus_now = name;
        if (want_focus && std::string(want_focus) == name) want_focus = nullptr;
        if (!script.commands.empty() && last_focus != name) {   // the test aid names it
            last_focus = name;
            std::fprintf(stderr, "[fsr] pause menu: focus %s\n", name);
        }
    }

    // Player 1's keys, which are the ones the game reads. A missing file or line
    // leaves the default.
    void read_keys(const std::filesystem::path& file) {
        static constexpr const char* kNames[controls::kInputs] = {"up", "down", "left",  "right",  "a",
                                                                  "b",  "l",    "r",     "start",  "select"};
        const auto trimmed = [](const std::string& s) {
            const std::size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
            return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
        };
        const auto lower = [](std::string s) {
            for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        };
        // The short names the engine takes besides SDL's own.
        static constexpr const char* kAliases[][2] = {
            {"enter", "Return"},     {"lshift", "Left Shift"}, {"rshift", "Right Shift"},
            {"lctrl", "Left Ctrl"},  {"rctrl", "Right Ctrl"},  {"lalt", "Left Alt"},
            {"ralt", "Right Alt"},   {"esc", "Escape"}};
        std::ifstream in(file);
        std::string text;
        bool mine = false;
        while (std::getline(in, text)) {
            text = trimmed(text);
            if (!text.empty() && text[0] == '[') mine = lower(text.substr(0, text.find(']') + 1)) == "[player1]";
            const std::size_t eq = text.find('=');
            if (!mine || eq == std::string::npos) continue;
            const std::string name = lower(trimmed(text.substr(0, eq)));
            std::string value = text.substr(eq + 1);
            value = trimmed(value.substr(0, value.find('#')));
            for (const auto& alias : kAliases) {
                if (lower(value) == alias[0]) value = alias[1];
            }
            for (int i = 0; i < controls::kInputs; ++i) {
                if (name == kNames[i]) keys[i] = value;
            }
        }
    }

    // ---- moving the focus ---------------------------------------------------------
    //
    // Dear ImGui moves it by where things are on the screen, which depends on the
    // way there (a row beside a taller control may not be reached). Here every
    // press has one meaning: up and down walk the controls of a column in order,
    // right goes from a category into its options and left comes back.

    static bool dpad(ImGuiKey a, ImGuiKey b, ImGuiKey c) {
        return ImGui::IsKeyPressed(a) || ImGui::IsKeyPressed(b) || ImGui::IsKeyPressed(c);
    }

    const char* category_name(Category c) const {
        return kCategoryNames[static_cast<int>(c)];
    }

    // The controls of the page shown, in order. A row that is off takes no focus.
    std::vector<const char*> page_order() const {
        std::vector<const char*> order;
        switch (category) {
            case Category::Players: break;   // to look at
            case Category::Controls: order = {"controls_device"}; break;
            case Category::Image:
                order.push_back("fullscreen");
                if (!display.fullscreen) order.push_back("window");
                order.insert(order.end(), {"pixels", "image", "screen"});
                if (display.smooth_available) order.push_back("smooth");
                break;
            case Category::Sound: order = {"volume", "mute"}; break;
            case Category::Advanced:
                order.push_back("speed");
                if (display.smooth_available && display.smooth) order.push_back("smooth_hz");
                order.push_back("fps");
                break;
        }
        return order;
    }

    static bool steps_value(const std::string& name) {
        return name == "window" || name == "screen" || name == "smooth_hz" || name == "controls_device";
    }

    // The control a press goes to from `from`, or nullptr to leave the focus alone.
    const char* target(const std::string& from, bool up, bool down, bool left, bool right) const {
        const std::vector<const char*> page = page_order();
        // The left column, top to bottom.
        const std::vector<const char*> side = sidebar();
        const auto beside = std::find(side.begin(), side.end(), from);
        if (beside != side.end()) {
            if (up) return beside == side.begin() ? nullptr : *(beside - 1);
            if (down) return beside + 1 == side.end() ? nullptr : *(beside + 1);
            if (right && from.rfind("category.", 0) == 0 && !page.empty()) return page.front();
            return nullptr;
        }
        const auto at = std::find(page.begin(), page.end(), from);
        if (at == page.end()) return nullptr;
        if (up) return at == page.begin() ? nullptr : *(at - 1);
        if (down) return at + 1 == page.end() ? nullptr : *(at + 1);
        // A value that left and right step keeps them.
        if (left && !steps_value(from)) return category_name(category);
        return nullptr;
    }

    std::vector<const char*> sidebar() const {
        std::vector<const char*> side{"resume"};
        side.insert(side.end(), std::begin(kCategoryNames), std::end(kCategoryNames));
        side.push_back("leave");
        if (to_launcher) side.push_back("quit");
        return side;
    }

    // Before anything is drawn, so that the control asked for is drawn after it.
    void navigate() {
        const bool up = dpad(ImGuiKey_UpArrow, ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadLStickUp);
        const bool down =
            dpad(ImGuiKey_DownArrow, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadLStickDown);
        const bool left =
            dpad(ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft);
        const bool right =
            dpad(ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight);
        if (!(up || down || left || right) || dialog_shown || focus_prev.empty()) return;
        // Adjusting the slider: the arrows are its own and move no focus.
        if (adjusting && focus_prev == "volume") {
            ImGui::NavMoveRequestCancel();
            return;
        }
        if (const char* to = target(focus_prev, up, down, left, right)) {
            if (!script.commands.empty()) {
                std::fprintf(stderr, "[fsr] pause menu: %s -> %s\n", focus_prev.c_str(), to);
            }
            // The control is given the focus where it is drawn; the move Dear ImGui
            // makes of the same press, applied at the end of the frame, is dropped
            // so that it does not take the focus elsewhere.
            ask(to);
            ImGui::NavMoveRequestCancel();
        } else if (up || down || !steps_value(focus_prev)) {
            // Nowhere to go: stay, rather than let the screen's layout choose.
            ImGui::NavMoveRequestCancel();
        }
    }

    void ask(const char* name) {
        want_focus = name;
        want_age = 0;
    }

    bool button(const char* name, const char* label, Look look, float width) {
        const LngColor fill = look == Look::Accent ? th.accent
                              : look == Look::Warn ? th.warn
                                                   : th.control;
        const LngColor over = look == Look::Plain ? th.control_hovered : fill;
        // On the light theme the warning colour is dark, and on the dark one light.
        const LngColor ink = look == Look::Accent ? th.accent_text
                             : look == Look::Warn ? th.background
                                                  : th.text;
        ImGui::PushStyleColor(ImGuiCol_Button, vec(fill));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, vec(over));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, vec(over));
        ImGui::PushStyleColor(ImGuiCol_Text, vec(ink));
        ImGui::PushFont(strong);
        ImGui::PushID(name);
        const bool pressed = ImGui::Button(label, ImVec2(width, kButton * scale));
        ImGui::PopID();
        ImGui::PopFont();
        ImGui::PopStyleColor(4);
        focused(name);
        return pressed;
    }

    // A category of the left column, in the look of the launcher's tabs. Its
    // options show while it has the focus too, so moving down the list changes the
    // page as moving between tabs does.
    bool category_button(const char* name, const char* label, bool active) {
        const ImVec2 size(kSidebar * scale, kTab * scale);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::InvisibleButton(name, size, ImGuiButtonFlags_EnableNav);
        focused(name);
        const bool has_focus = ImGui::IsItemFocused();
        const float lit = moves.highlight(name, ImGui::IsItemHovered());
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 end(at.x + size.x, at.y + size.y);
        if (active) {
            draw->AddRectFilled(at, end, u32(th.accent), th.radius_sm * scale);
        } else if (lit > 0.0f) {
            LngColor fill = th.panel;
            fill.a *= lit;
            draw->AddRectFilled(at, end, u32(fill), th.radius_sm * scale);
        }
        const LngColor ink = active ? th.accent_text : blend(th.text_muted, th.text, lit);
        draw->AddText(strong, strong->FontSize,
                      ImVec2(at.x + 14.0f * scale, at.y + (size.y - strong->FontSize) * 0.5f),
                      u32(ink), label);
        return clicked || has_focus;
    }

    // A setting: its name and value on one line. Confirm or a click takes the
    // next value (1). With `steps` (more than two values) left and right step back
    // (-1) and forward (1); the others leave those keys to move the focus.
    int setting(const char* name, const char* label, const std::string& value, bool enabled,
                bool steps) {
        const float width = ImGui::GetContentRegionAvail().x, height = kRow * scale;
        ImGui::BeginDisabled(!enabled);
        ImGui::PushStyleColor(ImGuiCol_Button, vec(th.panel));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, vec(th.panel_hovered));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, vec(th.panel_hovered));
        ImGui::PushID(name);
        const bool pressed = ImGui::Button("##row", ImVec2(width, height));
        ImGui::PopID();
        ImGui::PopStyleColor(3);
        focused(name);
        const bool has_focus = ImGui::IsItemFocused();
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const float inset = 12.0f * scale;
        draw->AddText(body, body->FontSize, ImVec2(a.x + inset, a.y + (height - body->FontSize) * 0.5f),
                      u32(enabled ? th.text : th.text_muted), label);
        const std::string shown =
            enabled && steps ? "\xE2\x80\xB9   " + value + "   \xE2\x80\xBA" : value;
        const float wide =
            strong->CalcTextSizeA(strong->FontSize, FLT_MAX, 0.0f, shown.c_str()).x;
        draw->AddText(strong, strong->FontSize,
                      ImVec2(b.x - inset - wide, a.y + (height - strong->FontSize) * 0.5f),
                      u32(enabled ? th.accent2 : th.text_muted), shown.c_str());
        ImGui::EndDisabled();
        if (!enabled) return 0;
        if (pressed) return 1;
        if (!has_focus || !steps) return 0;
        const bool left = ImGui::IsKeyPressed(ImGuiKey_LeftArrow) ||
                          ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) ||
                          ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft);
        const bool right = ImGui::IsKeyPressed(ImGuiKey_RightArrow) ||
                           ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) ||
                           ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight);
        if (left == right) return 0;
        ImGui::NavMoveRequestCancel();   // the press stepped the value: it moves no focus
        if (!script.commands.empty()) {
            std::fprintf(stderr, "[fsr] pause menu: %s %s\n", name, left ? "back" : "forward");
        }
        return left ? -1 : 1;
    }

    void set_volume_to(int pct) {
        pct = std::clamp(pct, 0, 100);
        if (pct == volume) return;
        muted = false;
        volume = pct;
        volume_apply = true;
        volume_dirty = true;
    }

    // The game volume: a name on the left, a track and its value on the right.
    // Mouse: press or drag on the track. Keys and controller: Enter or A on the row
    // starts adjusting, left and right change it by 5, Enter or A or B or Escape
    // finish; the arrows then move no focus. Not adjusting, left goes back to the
    // categories as on every other row.
    void volume_row() {
        const float width = ImGui::GetContentRegionAvail().x, height = kRow * scale;
        ImGui::PushStyleColor(ImGuiCol_Button, vec(th.panel));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, vec(th.panel_hovered));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, vec(th.panel_hovered));
        ImGui::PushID("volume");
        const bool pressed = ImGui::Button("##row", ImVec2(width, height));
        const bool started = ImGui::IsItemActivated();
        ImGui::PopID();
        ImGui::PopStyleColor(3);
        focused("volume");
        const bool has_focus = ImGui::IsItemFocused();
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        const float inset = 12.0f * scale;

        char text[16];
        std::snprintf(text, sizeof(text), "%d%%", volume);
        const std::string shown =
            adjusting ? "\xE2\x80\xB9 " + std::string(text) + " \xE2\x80\xBA" : std::string(text);
        // Room for the widest value, so the track does not move as it changes.
        const float value_w =
            strong->CalcTextSizeA(strong->FontSize, FLT_MAX, 0.0f, "\xE2\x80\xB9 100% \xE2\x80\xBA").x;
        const float shown_w = strong->CalcTextSizeA(strong->FontSize, FLT_MAX, 0.0f, shown.c_str()).x;
        const float t1 = b.x - inset - value_w - 12.0f * scale;
        const float t0 = std::max(a.x + width * 0.42f, t1 - 210.0f * scale);
        const float mid = a.y + height * 0.5f;

        // The mouse: a press that begins on the track (a little taller than drawn)
        // holds the slider until it is let go; elsewhere on the row it is a plain
        // click, which starts adjusting.
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        if (started && mouse.x >= t0 - 8.0f * scale && mouse.x <= t1 + 8.0f * scale) {
            dragging = true;
            adjusting = false;
        }
        const bool held = dragging;   // this press went to the track, whatever follows
        if (dragging) {
            if (ImGui::IsMouseDown(0) && t1 > t0) {
                set_volume_to(static_cast<int>(std::lround((mouse.x - t0) / (t1 - t0) * 100.0f)));
            } else {
                dragging = false;
            }
        }
        if (!has_focus && !dragging) adjusting = false;

        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddText(body, body->FontSize, ImVec2(a.x + inset, mid - body->FontSize * 0.5f),
                      u32(th.text), tr("Game volume", "Volumen del juego"));
        const float rail = 6.0f * scale, fill = t0 + (t1 - t0) * volume / 100.0f;
        draw->AddRectFilled(ImVec2(t0, mid - rail * 0.5f), ImVec2(t1, mid + rail * 0.5f),
                            u32(th.control), rail * 0.5f);
        if (volume > 0) {
            draw->AddRectFilled(ImVec2(t0, mid - rail * 0.5f), ImVec2(fill, mid + rail * 0.5f),
                                u32(th.accent2), rail * 0.5f);
        }
        const float knob = (adjusting || dragging ? 9.0f : 7.0f) * scale;
        draw->AddCircleFilled(ImVec2(fill, mid), knob, u32(adjusting || dragging ? th.accent : th.text));
        draw->AddText(strong, strong->FontSize,
                      ImVec2(b.x - inset - (value_w + shown_w) * 0.5f, mid - strong->FontSize * 0.5f),
                      u32(adjusting ? th.accent : th.accent2), shown.c_str());

        if (has_focus && !held) {
            if (pressed) {
                adjusting = !adjusting;
            } else if (adjusting) {
                const bool left = ImGui::IsKeyPressed(ImGuiKey_LeftArrow) ||
                                  ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) ||
                                  ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft);
                const bool right = ImGui::IsKeyPressed(ImGuiKey_RightArrow) ||
                                   ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) ||
                                   ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight);
                if (left != right) {
                    ImGui::NavMoveRequestCancel();
                    set_volume_to(volume + (right ? 5 : -5));
                    if (!script.commands.empty()) {
                        std::fprintf(stderr, "[fsr] pause menu: volume %d\n", volume);
                    }
                }
            }
        }
        if (!volume_problem.empty()) {
            line(small, th.warn,
                 (std::string(tr("Could not be kept: ", "No se pudo conservar: ")) + volume_problem)
                     .c_str());
        }
    }

    void line(ImFont* font, const LngColor& colour, const char* text) {
        ImGui::PushFont(font);
        ImGui::PushStyleColor(ImGuiCol_Text, vec(colour));
        ImGui::TextWrapped("%s", text);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }

    void space(float units) { ImGui::Dummy(ImVec2(0.0f, units * scale)); }

    // "Name ————": a group of options, as in the reference menu.
    void section(const char* text) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        const float text_w = strong->CalcTextSizeA(strong->FontSize, FLT_MAX, 0.0f, text).x;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddText(strong, strong->FontSize, at, u32(th.text_muted), text);
        const float y = at.y + strong->FontSize * 0.5f;
        draw->AddRectFilled(ImVec2(at.x + text_w + 10.0f * scale, y),
                            ImVec2(at.x + width, y + 1.0f), u32(th.border));
        ImGui::Dummy(ImVec2(width, strong->FontSize + 6.0f * scale));
    }

    // The page's own title.
    void page_title(const char* text) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddText(title, title->FontSize, at, u32(th.text), text);
        ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, title->FontSize + 4.0f * scale));
    }

    // ---- the categories -------------------------------------------------------

    static const char* yes_no(bool on) { return on ? tr("On", "S\u00ed") : tr("Off", "No"); }

    void players_page() {
        page_title(tr("Players", "Jugadores"));
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const float width = ImGui::GetContentRegionAvail().x, height = kRow * 1.6f * scale;
        const float inset = 12.0f * scale;
        for (std::size_t i = 0; i < players.size(); ++i) {
            const PauseMenu::Player& p = players[i];
            const ImVec2 a = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(width, height));
            draw->AddRectFilled(a, ImVec2(a.x + width, a.y + height), u32(th.panel), th.radius_sm * scale);
            char name[32];
            std::snprintf(name, sizeof(name), tr("Player %d", "Jugador %d"), static_cast<int>(i) + 1);
            draw->AddText(strong, strong->FontSize, ImVec2(a.x + inset, a.y + 6.0f * scale), u32(th.text), name);
            char file[32];
            if (p.file < 0) std::snprintf(file, sizeof(file), "%s", tr("Guest", "Invitado"));
            else std::snprintf(file, sizeof(file), tr("File %d", "Partida %d"), p.file + 1);
            draw->AddText(small, small->FontSize,
                          ImVec2(a.x + inset, a.y + height - small->FontSize - 6.0f * scale), u32(th.text_muted), file);
            std::string how = p.pad;
            if (p.lost) how = tr("Controller disconnected", "Mando desconectado");
            if (p.keyboard) how = how.empty() ? tr("Keyboard", "Teclado") : how + tr(" + keyboard", " + teclado");
            if (how.empty()) how = tr("No controller", "Sin mando");
            const float left = a.x + 130.0f * scale, right = a.x + width - inset;
            const float wide = body->CalcTextSizeA(body->FontSize, FLT_MAX, 0.0f, how.c_str()).x;
            draw->PushClipRect(ImVec2(left, a.y), ImVec2(right, a.y + height), true);
            draw->AddText(body, body->FontSize,
                          ImVec2(std::max(left, right - wide), a.y + (height - body->FontSize) * 0.5f),
                          u32(p.lost ? th.warn : th.accent2), how.c_str());
            draw->PopClipRect();
        }
    }

    void controls_page() {
        page_title(tr("Controls", "Controles"));
        const controls::Device on =
            shown_controls < 0 ? device : static_cast<controls::Device>(shown_controls);
        const char* const names[] = {tr("Keyboard", "Teclado"), "Xbox", "Nintendo Switch", "PlayStation"};
        if (const int by = setting("controls_device", tr("Show", "Mostrar"), names[static_cast<int>(on)],
                                   true, true)) {
            shown_controls = (static_cast<int>(on) + by + 4) % 4;
        }
        space(6.0f);
        if (on != controls::Device::Keyboard) {
            controls::pad_map(th, small, strong, on, padbind::layout(controls::pad_family(on)));
            return;
        }
        // The keys by name, in two columns, and where they are.
        const float width = ImGui::GetContentRegionAvail().x, half = width * 0.5f;
        const float step = body->FontSize + 7.0f * scale;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const char* binds[controls::kInputs];
        for (int i = 0; i < controls::kInputs; ++i) {
            binds[i] = keys[i].c_str();
            const float x = at.x + (i / 5) * half + 4.0f * scale, y = at.y + (i % 5) * step;
            draw->AddText(body, body->FontSize, ImVec2(x, y), u32(th.text_muted), controls::control_name(i));
            char buffer[64];
            draw->AddText(strong, strong->FontSize, ImVec2(x + 145.0f * scale, y), u32(th.text),
                          controls::key_text(binds[i], buffer, sizeof(buffer)));
        }
        ImGui::Dummy(ImVec2(width, 5.0f * step + 4.0f * scale));
        const float high = controls::keyboard_height(width, ImGui::GetContentRegionAvail().y);
        if (high > 60.0f * scale) {
            const ImVec2 below = ImGui::GetCursorScreenPos();
            controls::keyboard_map(th, small, binds, -1, -1, below, width, high);
            ImGui::Dummy(ImVec2(width, high));
        }
    }

    void image_page() {
        page_title(tr("Image", "Imagen"));
        section(tr("Window", "Ventana"));
        if (setting("fullscreen", tr("Fullscreen", "Pantalla completa"), yes_no(display.fullscreen), true,
                    false)) {
            display.fullscreen = !display.fullscreen;
        }
        const int most = std::max(6, display.window_scale);
        const int step = setting(
            "window", tr("Window size", "Tama\u00f1o de ventana"),
            display.fullscreen ? std::string(tr("windowed only", "solo en ventana"))
                               : std::to_string(display.window_scale) + "\xC3\x97",
            !display.fullscreen, true);
        if (step) {
            // A click goes round; the arrows stop at the ends.
            const bool arrows = ImGui::IsKeyPressed(ImGuiKey_LeftArrow) ||
                                ImGui::IsKeyPressed(ImGuiKey_RightArrow) ||
                                ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) ||
                                ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) ||
                                ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft) ||
                                ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight);
            int to = display.window_scale + step;
            if (!arrows && to > most) to = 1;
            display.window_scale = std::clamp(to, 1, most);
        }

        section(tr("Picture", "Aspecto"));
        if (setting("pixels", tr("Pixels", "P\u00edxeles"),
                    display.soft_pixels ? tr("Smoothed", "Suavizados") : tr("Sharp", "N\u00edtidos"), true,
                    false)) {
            display.soft_pixels = !display.soft_pixels;
        }
        if (setting("image", tr("Fit", "Ajuste"),
                    display.integer_scale ? tr("Exact pixels", "P\u00edxel exacto")
                                          : tr("Fill the window", "Llenar la ventana"),
                    true, false)) {
            display.integer_scale = !display.integer_scale;
        }
        const char* const screens[kScreenModelCount] = {
            tr("Original", "Originales"), tr("GBA, unlit", "GBA sin luz"),
            tr("GBA, front light", "GBA con luz frontal"), tr("GBA, backlit", "GBA retroiluminada"),
            tr("Classic", "Cl\u00e1sicos")};
        if (const int by = setting("screen", tr("Colors", "Colores"), screens[display.screen], true, true)) {
            display.screen = (display.screen + by + kScreenModelCount) % kScreenModelCount;
        }
        const bool can = display.smooth_available;
        if (setting("smooth", tr("Motion", "Movimiento"),
                    can && display.smooth ? tr("Smooth", "Fluido") : tr("Original", "Original"), can, false)) {
            display.smooth = !display.smooth;
        }
        if (!can) {
            space(2.0f);
            line(small, th.text_muted,
                 tr("Smooth motion does not work in 16:9 yet.",
                    "El movimiento fluido todav\u00eda no funciona en 16:9."));
        }
    }

    void sound_page() {
        page_title(tr("Sound", "Sonido"));
        volume_row();
        if (setting("mute", tr("Silence", "Silenciar"), yes_no(muted), true, false)) {
            muted = !muted;
            volume_apply = true;
        }
    }

    void advanced_page() {
        page_title(tr("Advanced", "Avanzado"));
        if (setting("speed", tr("Game speed", "Velocidad del juego"),
                    display.tick60 ? "60 Hz" : tr("Original", "Original"), true, false)) {
            display.tick60 = !display.tick60;
        }
        const std::string rate_name = display.smooth_hz ? std::to_string(display.smooth_hz)
                                                        : std::string(tr("Automatic", "Autom\u00e1tico"));
        if (const int by = setting("smooth_hz", tr("Pictures per second", "Im\u00e1genes por segundo"),
                                   rate_name, display.smooth_available && display.smooth, true)) {
            constexpr int kRates[] = {0, 120, 144, 240};
            int at = 0;
            for (int i = 0; i < 4; ++i) {
                if (kRates[i] == display.smooth_hz) at = i;
            }
            display.smooth_hz = kRates[(at + by + 4) % 4];
        }
        if (setting("fps", tr("FPS counter", "Contador de FPS"), yes_no(display.fps), true, false)) {
            display.fps = !display.fps;
        }
    }

    // What the control in focus does; one place for it, at the foot.
    const char* help() const {
        const std::string& on = focus_now;
        if (on == "resume") return tr("Back to the game.", "Volver a la partida.");
        if (on == "category.players") {
            return tr("Who is playing, on which file and with what.",
                      "Qui\u00e9n juega, en qu\u00e9 partida y con qu\u00e9.");
        }
        if (on == "category.controls") {
            return tr("What each button does in the game.", "Qu\u00e9 hace cada bot\u00f3n en el juego.");
        }
        if (on == "category.image") {
            return to_launcher
                       ? tr("Full screen, window size and motion are kept; the rest lasts until you leave the game.",
                            "Pantalla completa, tama\u00f1o de ventana y movimiento se conservan; lo dem\u00e1s, solo esta partida.")
                       : tr("These changes last until you leave the game.",
                            "Estos cambios duran hasta salir de la partida.");
        }
        if (on == "category.sound") {
            return to_launcher ? tr("The volume is the same as in the menu; it is kept.",
                                    "El volumen es el mismo que en el men\u00fa; se conserva.")
                               : tr("The volume is kept.", "El volumen se conserva.");
        }
        if (on == "category.advanced") {
            return tr("Speed, pictures per second and the FPS counter.",
                      "Velocidad, im\u00e1genes por segundo y contador de FPS.");
        }
        if (on == "controls_device") {
            return tr("Buttons cannot be changed during a game.",
                      "Los botones no se pueden cambiar durante la partida.");
        }
        if (on == "mute") {
            return tr("No sound until you leave the game or turn it back on.",
                      "Sin sonido hasta salir de la partida o volver a activarlo.");
        }
        if (on == "pixels") {
            return tr("Sharp keeps the squares of the original; smoothed softens their edges.",
                      "N\u00edtidos conserva los cuadros del original; suavizados difumina sus bordes.");
        }
        if (on == "volume") {
            return adjusting ? tr("Left and right change it. Enter, A, B or Escape to finish.",
                                  "Izquierda y derecha lo cambian. Enter, A, B o Escape para terminar.")
                             : tr("Enter or A to change it.", "Enter o A para cambiarlo.");
        }
        if (on == "fullscreen") return tr("The whole screen of the desktop.", "La pantalla entera del escritorio.");
        if (on == "window") {
            return tr("How many times the original size the window is.",
                      "Cu\u00e1ntas veces el tama\u00f1o original mide la ventana.");
        }
        if (on == "fps") {
            return tr("Frames a second, in a corner of the screen and in the window's title.",
                      "Fotogramas por segundo, en una esquina de la pantalla y en el t\u00edtulo.");
        }
        if (on == "image") {
            return tr("Exact pixels are all the same size. The aspect ratio is chosen before starting.",
                      "P\u00edxel exacto los deja todos iguales. La proporci\u00f3n se elige antes de empezar.");
        }
        if (on == "screen") {
            return tr("Imitates the colors of a Game Boy Advance screen.",
                      "Imita los colores de una pantalla de Game Boy Advance.");
        }
        if (on == "smooth" || on == "smooth_hz") {
            return tr("Extra pictures between the game's own. Applies when you close the menu.",
                      "Im\u00e1genes de m\u00e1s entre las del juego. Se aplica al cerrar el men\u00fa.");
        }
        if (on == "speed") {
            return tr("The original game runs at 59.73 Hz. Applies when you close the menu.",
                      "El juego original va a 59,73 Hz. Se aplica al cerrar el men\u00fa.");
        }
        if (on == "leave") {
            return to_launcher ? tr("Ends the game for every player and goes back to the menu. You are asked first.",
                                    "Termina la partida de todos y vuelve al men\u00fa. Antes se pide confirmaci\u00f3n.")
                               : tr("Closes the game for every player. You are asked first.",
                                    "Cierra el juego para todos. Antes se pide confirmaci\u00f3n.");
        }
        if (on == "quit") {
            return tr("Closes Pedestal. You are asked first.", "Cierra Pedestal. Antes se pide confirmaci\u00f3n.");
        }
        return "";
    }

    // ---- the frame -------------------------------------------------------------

    void header() {
        const float pad = kPadding * scale;
        ImGui::SetCursorPos(ImVec2(pad, pad));
        ImGui::BeginGroup();
        line(title, th.text, tr("Paused", "Pausa"));
        if (missing >= 0) {
            char text[96];
            std::snprintf(text, sizeof(text),
                          tr("Player %d: reconnect the controller.",
                             "Jugador %d: vuelve a conectar su mando."),
                          missing + 1);
            line(small, th.warn, text);
        } else if (save_problem) {
            line(small, th.warn,
                 tr("Progress could not be saved; trying again.",
                    "No se pudo guardar el progreso; se reintenta."));
        } else {
            line(small, th.text_muted,
                 tr("Every player is paused.", "Todos los jugadores están en pausa."));
        }
        ImGui::EndGroup();
    }

    void confirm_dialog(const ImVec2& centre) {
        if (ask_leave) {
            ask_leave = false;
            ImGui::OpenPopup("###leave");
        }
        ImGui::SetNextWindowPos(centre, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(430.0f * scale, 0.0f));
        const bool shown =
            ImGui::BeginPopupModal("###leave", nullptr,
                                   ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                       ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_AlwaysAutoResize);
        if (shown) {
            if (close_dialog) ImGui::CloseCurrentPopup();
            line(title, th.text,
                 asking_quit   ? tr("Quit Pedestal?", "¿Salir de Pedestal?")
                 : to_launcher ? tr("Back to the menu?", "¿Volver al menú?")
                             : tr("Quit the game?", "¿Cerrar el juego?"));
            line(body, th.text_muted,
                 tr("The session ends for every player. Progress the game has not saved is lost.",
                    "La partida termina para todos los jugadores. Se pierde lo que el juego no "
                    "haya guardado."));
            space(8.0f);
            const float half =
                (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
            if (button("cancel", tr("Cancel", "Cancelar"), Look::Plain, half)) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (button("confirm",
                       asking_quit   ? tr("Quit", "Salir")
                       : to_launcher ? tr("Back to the menu", "Volver al menú")
                                     : tr("Quit", "Cerrar"),
                       Look::Warn, half)) {
                if (asking_quit) quit = true;
                else leave = true;
            }
            ImGui::EndPopup();
        }
        close_dialog = false;
        leave_shown = shown;
    }

    // The save cannot be written and the player is leaving: Retry or leave and lose
    // what was not saved. Escape does not close it, so it cannot be dismissed by
    // accident; the focus starts on Retry.
    void unsaved_dialog(const ImVec2& centre) {
        if (ask_unsaved) {
            ask_unsaved = false;
            ImGui::OpenPopup("###unsaved");
            ask("retry");
        }
        ImGui::SetNextWindowPos(centre, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(460.0f * scale, 0.0f));
        const bool shown =
            ImGui::BeginPopupModal("###unsaved", nullptr,
                                   ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                       ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_AlwaysAutoResize);
        if (shown) {
            line(title, th.text, tr("Progress not saved", "Progreso sin guardar"));
            line(body, th.text_muted,
                 tr("The game could not write the save file. Retry, or leave and lose what "
                    "was not saved.",
                    "El juego no pudo escribir el archivo de guardado. Reintenta, o sal y "
                    "pierde lo que no se guardó."));
            if (!save_detail.empty()) {
                space(4.0f);
                line(small, th.warn, save_detail.c_str());
            }
            space(8.0f);
            const float half =
                (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
            if (button("retry", tr("Retry", "Reintentar"), Look::Accent, half)) {
                unsaved_answer = 1;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (button("discard", tr("Leave without saving", "Salir sin guardar"), Look::Warn,
                       half)) {
                unsaved_answer = 2;
                ImGui::CloseCurrentPopup();
            }
            // A controller's B (a navigation cancel) leaves the dialog open but drops
            // the focus, and then Enter or A would go nowhere: back to Retry.
            if (focus_now.empty()) ask("retry");
            ImGui::EndPopup();
        }
        unsaved_shown = shown;
    }

    void panel() {
        const double now = ImGui::GetTime();
        const bool first = opened_now;
        if (opened_now) {
            opened_at = now;
            opened_now = false;
        }
        const float t = tween::progress(now, opened_at, kOpenSeconds);
        const float fade = kOpenFrom + (1.0f - kOpenFrom) * t;
        const ImVec2 screen = ImGui::GetIO().DisplaySize;
        ImGui::GetBackgroundDrawList()->AddRectFilled(
            ImVec2(0.0f, 0.0f), screen, IM_COL32(0, 0, 0, static_cast<int>(255.0f * kDim * fade)));

        const float margin = 8.0f;
        const float width = std::min(kPanelWidth * scale, screen.x - 2.0f * margin);
        const float height = std::min(kPanelHeight * scale, screen.y - 2.0f * margin);
        const ImVec2 centre(screen.x * 0.5f, screen.y * 0.5f);
        ImGui::SetNextWindowPos(ImVec2(centre.x, centre.y + (1.0f - t) * kOpenRise * scale),
                                ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(width, height));
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fade);
        ImGui::Begin("##pause", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
                         ImGuiWindowFlags_NoScrollWithMouse);
        moves.begin();
        device = controls::navigating(device);
        if (script.device >= 0) device = static_cast<controls::Device>(script.device);
        focus_prev = focus_now;
        focus_now.clear();
        navigate();

        // One press goes one step back: out of the confirmation, else to the game.
        // A controller's B already closed the dialog when the frame began.
        const bool back = escaped || (!first && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false));
        if (back) {
            // The dialog being opened this frame counts: Escape must not close the menu
            // under it (the unsaved dialog would then never be drawn).
            if (dialog_shown || ask_unsaved) {
                close_dialog = true;
            } else if (adjusting || dragging) {
                // Finishing the volume: the focus stays on its row, the game stays paused.
                adjusting = false;
                dragging = false;
                ask("volume");
            } else {
                open = false;
            }
        }
        escaped = false;

        // LB/RB or Q/E: the category beside this one.
        const bool before = ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) ||
                            ImGui::IsKeyPressed(ImGuiKey_Q, false);
        const bool after = ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) ||
                           ImGui::IsKeyPressed(ImGuiKey_E, false);
        if (!dialog_shown && before != after) {
            const int to = std::clamp(static_cast<int>(category) + (after ? 1 : -1), 0,
                                      kCategoryCount - 1);
            if (to != static_cast<int>(category)) {
                category = static_cast<Category>(to);
                ask(kCategoryNames[to]);
            }
        }

        const float pad = kPadding * scale;
        const float rule = pad + kHeaderHeight * scale;
        const ImVec2 origin = ImGui::GetWindowPos();
        header();
        ImGui::GetWindowDrawList()->AddRectFilled(
            ImVec2(origin.x + pad, origin.y + rule), ImVec2(origin.x + width - pad, origin.y + rule + 1.0f),
            u32(th.border));

        // The left column: resume, the categories, and at its foot the ways out.
        const float top = rule + 14.0f * scale;
        const float column = pad + kSidebar * scale + kColumnGap * scale;
        const float body_h = height - top - pad - (kFooter + kHelp) * scale;
        const float side_w = kSidebar * scale;
        ImGui::SetCursorPos(ImVec2(pad, top));
        if (button("resume", tr("Resume", "Reanudar"), Look::Plain, side_w)) open = false;
        const float tabs = top + (kButton + 2.0f * kGap) * scale;
        const char* const names[kCategoryCount] = {
            tr("Players", "Jugadores"), tr("Controls", "Controles"), tr("Image", "Imagen"),
            tr("Sound", "Sonido"), tr("Advanced", "Avanzado")};
        for (int i = 0; i < kCategoryCount; ++i) {
            ImGui::SetCursorPos(ImVec2(pad, tabs + i * (kTab + kGap) * scale));
            if (category_button(kCategoryNames[i], names[i], category == static_cast<Category>(i))) {
                category = static_cast<Category>(i);
            }
        }
        const float ways = std::max(
            height - pad - kFooter * scale - (to_launcher ? 2.0f : 1.0f) * (kButton + kGap) * scale,
            tabs + kCategoryCount * (kTab + kGap) * scale);
        ImGui::SetCursorPos(ImVec2(pad, ways));
        const bool leaving = button("leave",
                                    to_launcher ? tr("Back to the menu", "Volver al men\u00fa")
                                                : tr("Quit the game", "Cerrar el juego"),
                                    Look::Plain, side_w);
        bool quitting = false;
        if (to_launcher) {   // without a menu to go back to, the button above closes
            ImGui::SetCursorPos(ImVec2(pad, ways + (kButton + kGap) * scale));
            quitting = button("quit", tr("Quit Pedestal", "Salir de Pedestal"), Look::Plain, side_w);
        }
        if (leaving || quitting) {
            asking_quit = quitting;
            ask_leave = true;
            ask("cancel");
        }
        ImGui::GetWindowDrawList()->AddRectFilled(
            ImVec2(origin.x + column - kColumnGap * 0.5f * scale, origin.y + top),
            ImVec2(origin.x + column - kColumnGap * 0.5f * scale + 1.0f,
                   origin.y + height - pad - kFooter * scale),
            u32(th.border));

        if (category != Category::Sound) adjusting = dragging = false;
        moves.page(static_cast<int>(category));
        ImGui::SetCursorPos(ImVec2(column, top));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f * scale, 6.0f * scale));
        if (ImGui::BeginChild("##options", ImVec2(width - column - pad, body_h),
                              ImGuiChildFlags_NavFlattened | ImGuiChildFlags_AlwaysUseWindowPadding,
                              ImGuiWindowFlags_NoBackground)) {
            switch (category) {
                case Category::Players: players_page(); break;
                case Category::Controls: controls_page(); break;
                case Category::Image: image_page(); break;
                case Category::Sound: sound_page(); break;
                case Category::Advanced: advanced_page(); break;
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();

        ImGui::SetCursorPos(ImVec2(column + 6.0f * scale, top + body_h + 4.0f * scale));
        ImGui::PushTextWrapPos(width - pad);
        line(small, th.text_muted, help());
        ImGui::PopTextWrapPos();

        // The hints of the device in use, along the foot of the panel.
        const float row = std::max(kFooter * scale, 26.0f);
        ImGui::SetCursorPos(ImVec2(pad, height - pad - row));
        const ImVec2 at = ImGui::GetCursorScreenPos();
        // Not under the unsaved-progress dialog: Escape does nothing there.
        if (!unsaved_shown) controls::draw_hints(th, small, device, ImVec2(origin.x + width - pad, at.y + row * 0.5f),
                             dialog_shown ? tr("Cancel", "Cancelar")
                             : adjusting  ? tr("Done", "Listo")
                                          : tr("Resume", "Reanudar"),
                             !dialog_shown, tr("Categories", "Categorías"), false);
        ImGui::Dummy(ImVec2(0.0f, row));

        confirm_dialog(ImVec2(origin.x + width * 0.5f, origin.y + height * 0.5f));
        unsaved_dialog(ImVec2(origin.x + width * 0.5f, origin.y + height * 0.5f));
        dialog_shown = leave_shown || unsaved_shown;
        // A control that is not there to take it (a disabled row) is not waited for.
        if (want_focus && ++want_age > 3) want_focus = nullptr;
        ImGui::End();
        ImGui::PopStyleVar();
        moves.end();
    }

    // Test aid: the commands of FSR_PAUSE_SCRIPT for this frame (see Script).
    void run_script(SDL_Window* window) {
        Script& s = script;
        if (!s.active()) return;
        // Let go of what was pressed on the frame before.
        if (context) {
            const Current use(context);
            for (const ImGuiKey key : s.release) ImGui::GetIO().AddKeyEvent(key, false);
            if (s.release_click) ImGui::GetIO().AddMouseButtonEvent(0, false);
        }
        s.release.clear();
        s.release_click = false;
        if (s.wait > 0) {
            --s.wait;
            return;
        }
        while (s.next < s.commands.size()) {
            const std::string cmd = s.commands[s.next++];
            const std::size_t colon = cmd.find(':');
            const std::string name = cmd.substr(0, colon);
            const std::string arg = colon == std::string::npos ? "" : cmd.substr(colon + 1);
            if (name == "wait") {
                s.wait = std::atoi(arg.c_str());
                return;
            } else if (name == "size") {
                int w = 0, h = 0;
                if (std::sscanf(arg.c_str(), "%dx%d", &w, &h) == 2) SDL_SetWindowSize(window, w, h);
                return;   // let the window settle for a frame
            } else if (name == "open") {
                show();
            } else if (name == "close") {
                open = false;
            } else if (name == "escape") {   // the Escape key, as event() takes it
                if (open) escaped = true;
                else show();
                return;
            } else if (name == "launcher") {   // as in a session started from the launcher
                to_launcher = arg != "0";
            } else if (name == "category") {
                category = static_cast<Category>(std::clamp(std::atoi(arg.c_str()), 0, kCategoryCount - 1));
            } else if (name == "device") {
                s.device = arg == "xbox" ? 1 : arg == "switch" ? 2 : arg == "playstation" ? 3
                           : arg == "keyboard" ? 0 : -1;
            } else if (name == "shot") {
                s.shot = arg;
                return;
            } else if ((name == "key" || name == "pad") && context) {
                const Current use(context);
                const ImGuiKey key = name == "key" ? key_named(arg) : pad_named(arg);
                if (key != ImGuiKey_None) {
                    ImGui::GetIO().AddKeyEvent(key, true);
                    s.release.push_back(key);
                }
                return;
            } else if (name == "click" && context) {
                const Current use(context);
                float x = 0.0f, y = 0.0f;
                if (std::sscanf(arg.c_str(), "%f,%f", &x, &y) == 2) {
                    ImGui::GetIO().AddMousePosEvent(x, y);
                    ImGui::GetIO().AddMouseButtonEvent(0, true);
                    s.release_click = true;
                }
                return;
            }
        }
    }

    void take_shot(SDL_Renderer* renderer) {
        if (script.shot.empty()) return;
        int w = 0, h = 0;
        SDL_GetRendererOutputSize(renderer, &w, &h);
        SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 24, SDL_PIXELFORMAT_BGR24);
        if (surface && SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_BGR24, surface->pixels,
                                            surface->pitch) == 0) {
            SDL_SaveBMP(surface, script.shot.c_str());
            std::fprintf(stderr, "[fsr] pause menu: shot %s (%dx%d)\n", script.shot.c_str(), w, h);
        }
        if (surface) SDL_FreeSurface(surface);
        script.shot.clear();
    }

    // Fonts and style for the window as it is now: they grow with a tall window
    // and shrink to fit a short one, down to a limit.
    void fit(SDL_Window* window, SDL_Renderer* renderer) {
        int w = 0, h = 0, out_w = 0, out_h = 0;
        SDL_GetWindowSize(window, &w, &h);
        SDL_GetRendererOutputSize(renderer, &out_w, &out_h);
        const float fits = std::min((h - 16.0f) / kPanelHeight, (w - 16.0f) / kPanelWidth);
        float to = std::min({fits, std::max(1.0f, h / 720.0f), kBiggestScale});
        to = std::floor(std::max(to, kSmallestScale) * 20.0f + 0.001f) / 20.0f;
        if (to != scale) {
            build(to, w > 0 ? std::max(1.0f, static_cast<float>(out_w) / w) : 1.0f);
        }
    }

    // The pictures presented in the last half second, in the top left corner while
    // the game runs. The window's cursor is left as it is.
    void counter(SDL_Window* window, SDL_Renderer* renderer) {
        const auto now = std::chrono::steady_clock::now();
        ++frames;
        const double span = std::chrono::duration<double>(now - counted).count();
        if (span >= 0.5) {
            rate = span < 2.0 ? static_cast<int>(std::lround(frames / span)) : 0;
            frames = 0;
            counted = now;
        }
        if (rate <= 0) return;
        if (!start(window, renderer)) {
            broken = true;
            return;
        }
        const Current use(context);
        fit(window, renderer);
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        char text[16];
        std::snprintf(text, sizeof(text), "%d FPS", rate);
        const ImVec2 extent = strong->CalcTextSizeA(strong->FontSize, FLT_MAX, 0.0f, text);
        const float m = 6.0f * scale;
        ImDrawList* draw = ImGui::GetForegroundDrawList();
        draw->AddRectFilled(ImVec2(m, m), ImVec2(3.0f * m + extent.x, 2.0f * m + extent.y),
                            IM_COL32(0, 0, 0, 170), 4.0f * scale);
        draw->AddText(strong, strong->FontSize, ImVec2(2.0f * m, 1.5f * m), IM_COL32(255, 255, 255, 255), text);
        ImGui::Render();
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
        io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    }

    void draw(SDL_Window* window, SDL_Renderer* renderer) {
        if (!script.commands.empty() && !start(window, renderer)) broken = true;
        run_script(window);
        if (!open) {
            if (display.fps && !broken) counter(window, renderer);
            take_shot(renderer);
            return;
        }
        if (!start(window, renderer)) {
            broken = true;
            open = false;
            return;
        }
        const Current use(context);
        fit(window, renderer);
        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        // Without a controller the backend says there is none, and Dear ImGui would
        // ignore the test aid's pad commands as it ignores a pad that is not there.
        if (script.pad) ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_HasGamepad;
        ImGui::NewFrame();
        panel();
        ImGui::Render();
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
        take_shot(renderer);
    }
};

PauseMenu::PauseMenu(const std::filesystem::path& program_dir, bool to_launcher,
                     const Display& display)
    : impl_(std::make_unique<Impl>()) {
    impl_->directory = program_dir;
    impl_->to_launcher = to_launcher;
    impl_->display = display;
    ui::load(program_dir / ui::kFileName, impl_->prefs);
    ui::set_language(impl_->prefs.language);
    impl_->th = launcher_theme_default();
    sala::theme_colours(impl_->prefs.theme, impl_->th);
    impl_->read_keys(program_dir / "keybinds.ini");
}

void PauseMenu::set_players(const std::vector<Player>& players) { impl_->players = players; }
bool PauseMenu::muted() const { return impl_->muted; }
void PauseMenu::unmute() { impl_->muted = false; }

PauseMenu::~PauseMenu() {
    if (!impl_->context) return;
    const Current use(impl_->context);
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext(impl_->context);
}

gbarecomp::HostUiHooks PauseMenu::hooks() {
    gbarecomp::HostUiHooks hooks;
    hooks.context = impl_.get();
    hooks.event = [](void* c, const SDL_Event& e) { return static_cast<Impl*>(c)->event(e); };
    hooks.draw = [](void* c, SDL_Window* window, SDL_Renderer* renderer) {
        static_cast<Impl*>(c)->draw(window, renderer);
    };
    return hooks;
}

bool PauseMenu::open() const { return impl_->open; }
const PauseMenu::Display& PauseMenu::display() const { return impl_->display; }
void PauseMenu::set_display(const Display& display) { impl_->display = display; }

int PauseMenu::volume() const { return impl_->volume; }
void PauseMenu::set_volume(int pct) { impl_->volume = std::clamp(pct, 0, 100); }

bool PauseMenu::take_volume(int* pct) {
    Impl& m = *impl_;
    if (!m.volume_apply) return false;
    m.volume_apply = false;
    if (pct) *pct = m.muted ? 0 : m.volume;
    return true;
}

bool PauseMenu::take_volume_store(int* pct, bool force) {
    Impl& m = *impl_;
    if (!m.volume_dirty) return false;
    if (!force && m.open && (m.adjusting || m.dragging)) return false;
    m.volume_dirty = false;
    if (pct) *pct = m.volume;
    return true;
}

void PauseMenu::set_volume_problem(const std::string& detail) { impl_->volume_problem = detail; }

bool PauseMenu::take_leave() {
    const bool leave = impl_->leave;
    impl_->leave = false;
    return leave;
}

bool PauseMenu::take_quit() {
    const bool quit = impl_->quit;
    impl_->quit = false;
    return quit;
}

void PauseMenu::set_missing_player(int player) { impl_->missing = player; }
void PauseMenu::set_save_problem(bool problem, const std::string& detail) {
    impl_->save_problem = problem;
    impl_->save_detail = problem ? detail : std::string();
}

bool PauseMenu::ask_unsaved() {
    Impl& m = *impl_;
    if (m.broken) return false;
    if (!m.open) m.show();   // show() clears the flags: set this one after it
    m.ask_unsaved = true;
    m.unsaved_answer = 0;
    return true;
}

int PauseMenu::take_unsaved() {
    // Its drawing failed to start after it was asked (it is known only then): the
    // dialog will never come, so the answer is 3, "could not ask".
    if (impl_->broken && !impl_->unsaved_answer) return 3;
    const int answer = impl_->unsaved_answer;
    impl_->unsaved_answer = 0;
    return answer;
}

}  // namespace fsr
