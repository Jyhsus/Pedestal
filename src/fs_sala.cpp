#include "fs_sala.h"

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <initializer_list>
#include <string>
#include <system_error>

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_internal.h"
#include "launcher_backend.h"
#include "launcher_binds.h"
#include "launcher_model.h"
#include "launcher_panels.h"
#include "launcher_system_types.h"
#include "launcher_theme.h"

#include "fs_activity.h"
#include "fs_controls.h"
#include "fs_sounds.h"
#include "fs_tween.h"
#include "fs_gl_notice.h"
#include "fs_backdrop.h"
#include "fs_logo_data.h"
#include "launcher_platform.h"
#include "fs_link_sprites.h"
#include "fs_menu.h"
#include "fs_modes.h"
#include "fs_prepare.h"
#include "fs_motion.h"
#include "fs_save.h"
#include "fs_slots_ui.h"
#include "fs_prefs.h"
#include "fs_manage.h"
#include "fs_manage_page.h"
#include "fs_select.h"
#include "fs_update_check.h"
#include "fs_update_job.h"
#include "fs_discord.h"
#include "fs_crystal.h"
#include "fs_fairy.h"
#include "fs_select_page.h"
#include "fs_ui_prefs.h"
#include "fs_window.h"

// Layout units are the launcher's logical units: it scales the whole frame, so
// nothing here multiplies by the display scale.

namespace fsr::sala {
namespace {

using ui::tr;

constexpr float kColumnMax = 1180.0f;   // pages stay this wide on large windows
constexpr float kHeaderHeight = 52.0f;
constexpr float kFooterHeight = 62.0f;
constexpr float kLocalFooterHeight = 52.0f;   // the player columns need the height
constexpr float kControlWidth = 290.0f;

// OriginalFiles: the stock panel, reached from Game files for the save row.
enum class Section { Home, Local, Files, Controls, GameFiles, OriginalFiles, Prepare };
enum class Tab { Play, Settings, Controls, GameFiles, Mods };
enum class Confirm { None, SkipLauncher, RestoreDefaults, Quit };

constexpr LngColor rgb(int r, int g, int b, float a = 1.0f) {
    return LngColor{r / 255.0f, g / 255.0f, b / 255.0f, a};
}
ImVec4 vec(const LngColor& c) { return ImVec4(c.r, c.g, c.b, c.a); }
ImU32 u32(const LngColor& c) { return ImGui::GetColorU32(vec(c)); }
// `a` turning into `b` as `t` goes from 0 to 1.
LngColor blend(const LngColor& a, const LngColor& b, float t) {
    return LngColor{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
                    a.a + (b.a - a.a) * t};
}


void palette(ui::Theme theme, LauncherTheme& t) {
    const bool light = theme == ui::Theme::Light;
    t.background      = light ? rgb(188, 185, 210) : rgb(27, 27, 45);
    t.background2     = t.background;
    t.panel           = light ? rgb(226, 224, 240) : rgb(47, 48, 72);
    t.panel_hovered   = light ? rgb(214, 210, 234) : rgb(58, 59, 88);
    t.control         = light ? rgb(208, 204, 232) : rgb(68, 70, 100);
    t.control_hovered = light ? rgb(193, 186, 224) : rgb(84, 86, 120);
    t.border          = light ? rgb(158, 152, 192) : rgb(66, 67, 94);
    t.accent          = light ? rgb(106, 78, 190) : rgb(188, 170, 238);
    t.accent_dim      = light ? rgb(84, 58, 160) : rgb(143, 123, 200);
    t.accent_text     = light ? rgb(255, 255, 255) : rgb(35, 27, 58);
    t.accent2         = light ? rgb(94, 66, 176) : rgb(188, 170, 238);
    t.text            = light ? rgb(31, 26, 52) : rgb(244, 243, 255);
    t.text_muted      = light ? rgb(58, 53, 86) : rgb(196, 194, 218);
    t.good            = light ? rgb(12, 90, 56) : rgb(127, 224, 176);
    t.warn            = light ? rgb(108, 60, 0) : rgb(242, 192, 96);
    t.focus_ring      = light ? rgb(112, 82, 205) : rgb(214, 201, 255);
    t.scanline        = rgb(0, 0, 0, 0.0f);
    t.scanlines       = 0;
    t.radius_sm       = 8.0f;
    t.radius_lg       = 14.0f;
    t.focus_ring_width = 3.0f;
}

std::string asset_path(const char* relative) {
    char* base = SDL_GetBasePath();
    std::string path = base ? base : "";
    SDL_free(base);
    return path + relative;
}

}  // namespace

void draw_emblem(ImDrawList* draw, ImVec2 at, float size);

LngColor seat_colour(int seat, bool light);   // with the Local page, below
LauncherTheme navy_theme(const LauncherTheme& th);

void theme_colours(ui::Theme theme, LauncherTheme& colours) { palette(theme, colours); }

struct Launcher::Impl {
    explicit Impl(Setup s);

    Setup setup;
    Result result;
    ui::Prefs prefs;
    LauncherHostUi hooks{};

    Section section = Section::Home;
    std::unique_ptr<SlotPanel> panel;   // the file screen, while the launcher runs
    std::string panel_rom;              // the ROM it was made for

    motion::Motion moves;   // transitions; they only change the picture
    bool restyle = true;
    ImFont* title_font = nullptr;
    ImFont* card_font = nullptr;
    ImFont* strong_font = nullptr;
    ImFont* small_font = nullptr;

    // Keyboard and pad focus. Dear ImGui returns it from a dialog or a list to
    // the control that opened it; `restore` names the item to focus after a
    // change of page.
    std::string restore;
    bool files_from_settings = false;   // the Game files page was opened by Settings
    // Game files: the ROM it last showed, to move the focus on when a pick is
    // accepted, and whether that file's details have been copied.
    std::string shown_rom;
    bool rom_page_seen = false;
    bool details_copied = false;
    // The panel holds a plan of local play: coming back keeps who plays which.
    bool local_planned = false;
    LinkSprites sprites;   // its four seats' pictures, from the player's ROM
    std::optional<fairy::Sprite> fairy_picture;   // the card's fairies, from the same ROM
    std::string sprites_rom;   // the path they were last read from
    backdrop::Painter painter;
    int backdrop_frames = 0;   // drawn, and since when: the rate is reported on closing
    std::uint64_t backdrop_since = 0;
    InputActivity activity;   // which devices are sending the game's input
    // The character-select page (fs_select.h). What each controller held last
    // frame: a press is what was not.
    std::map<int, unsigned> pad_was;
    select::State choosing;   // who is ready, and the countdown
    manage::State managing;   // the file panel over the columns
    int local_frame = -2;     // the last frame the Local page was drawn
    bool local_nav = false;   // Dear ImGui's controllers and keys are kept off
    double leave_at = -1.0;   // when the countdown began fading to the game, or -1
    // --slot is the developer's single-player route and keeps working.
    bool single_offered() const { return kSinglePlayerOffered || setup.fixed_slot >= 0; }
    // What the last frame left under way, read before this one takes its input:
    // a Back press that ends one of these must not also leave the page.
    int popups_open = 0;        // open dialogs and lists
    bool editing = false;       // a control being adjusted
    bool in_panel = false;      // focus inside a stock panel
    bool was_capturing = false; // a key or button being bound
    // The selection, for a Back on Home: there is nowhere to go, and Dear ImGui
    // would drop it, leaving the next confirm with nothing to press.
    ImGuiID selected = 0;
    ImGuiID selected_scope = 0;
    ImGuiWindow* selected_window = nullptr;
    LngView last_view = LNG_VIEW_DASHBOARD;
    Confirm confirm = Confirm::None;
    bool confirm_opening = false;
    bool mods_asked = false;    // the notice about Mods is to be opened
    // Two devices, kept apart: the one navigating (the footer's hints) and the
    // one chosen on Controls (its map).
    controls::Device nav_device = controls::Device::Keyboard;
    controls::Device map_device = controls::Device::Keyboard;
    // Preparing the game (docs/DESIGN.md section 12).
    std::unique_ptr<prepare::Job> job;
    bool cancel_asked = false;
    bool busy_other = false;     // another window holds the folder's lock
    bool busy_asked = false;
    // Option B, once the game is made: the pages go on as the game's own.
    bool made = false, adopted = false;
    double continue_at = -1.0;   // when the way back to the menu began (ImGui's clock)
    bool continue_offered = false;
    void make_ready();
    void continue_to_menu(LauncherModel* m);
    prepare::Stage seen_stage = prepare::Stage::Idle;
    int bind_in_view = -1;      // the keyboard assignment last scrolled into view
    int pad_capture = -1;       // the input waiting for a controller button, or -1
    bool pad_armed = false;     // what started it was let go: the next press is the answer
    sounds::MenuSounds menu_sounds;
    float opening = 0.0f;   // seconds of the fade from black shown so far
    void opening_fade();
    bool controls_seen = false; // the Controls page was drawn this frame
    std::string notice;         // shown on the page it was raised for
    float column_x = 0.0f;
    float column_w = 0.0f;

    // ---- hooks --------------------------------------------------------------
    int theme_hook(LauncherTheme* theme);
    void fonts_hook(float density);
    void style_hook();
    int header(LauncherModel* m, const LauncherTheme& th);
    int body(LauncherModel* m, const LauncherTheme& th);
    float footer_height(const LauncherModel* m) const;
    void footer(LauncherModel* m, const LauncherTheme& th);
    void closing();

    // ---- helpers ------------------------------------------------------------
    static bool netplay_view(LngView v) {
        return v == LNG_VIEW_NETPLAY || v == LNG_VIEW_NETPLAY_MODE ||
               v == LNG_VIEW_NETPLAY_SIGNIN || v == LNG_VIEW_LOBBY;
    }
    static bool playable(const LauncherModel* m) {
        return launcher_model_can_launch(m) || launcher_model_bios_blocks_play(m);
    }
    void measure_column();
    void focus_before(const char* name);
    // The menu's entry that starts a game, where the focus opens.
    const char* play_focus() const {
        menu::Offer offer;
        offer.single = kSinglePlayerOffered;
        offer.fixed_slot = setup.fixed_slot >= 0;
        return menu::play_entry(offer) == menu::Item::Single ? "menu.single" : "menu.play";
    }
    void go(LauncherModel* m, Tab tab);
    void go_back(LauncherModel* m);
    void keep_selection();
    SlotPanel& files(const LauncherModel* m);
    void load_sprites(const std::string& rom);
    void backdrop_draw(const LauncherModel* m, const LauncherTheme& th);
    bool crystal_page(const LauncherModel* m) const;
    float crystal_mix = 0.0f;   // 0: the stage pictures, 1: the crystal; glides between them
    void start(LauncherModel* m, Pick pick, int slot);
    void need_game_files(LauncherModel* m);
    void show_local(LauncherModel* m, const char* focus);
    void local_page(LauncherModel* m, const LauncherTheme& th);
    // This frame's presses, each on its own device's column.
    select::Outcome local_input(const std::vector<LocalPad>& pads, const select::Used& used);
    manage::Flags used_flags() const;
    manage::Flags writable_flags() const;
    // Does what the panel asks and tells it how it went.
    void write_file(const manage::Request& request);
    // What one press or click does; `pad` is the controller's position, or -1
    // for the keyboard and the mouse, and `seat` the column it acts on.
    select::Outcome act(const std::vector<LocalPad>& pads, const select::Used& used,
                        select::Action action, int seat, int pad);
    void release_nav();   // Dear ImGui's own controller and keyboard again
    void save_prefs();

    void text(ImFont* font, const LngColor& c, const char* s);
    void note(const LauncherTheme& th, ImFont* font, const LngColor& c, const char* s);
    // A card of notes at `at`, `width` wide: the first line in `first`, the rest
    // muted. Returns its height; with no `draw` it only measures.
    float info_card(ImDrawList* draw, const LauncherTheme& th, ImVec2 at, float width,
                    std::initializer_list<const char*> lines, const LngColor& first);
    void heading(const LauncherTheme& th, const char* s, bool ribbon = false);
    bool menu_row(const LauncherTheme& th, const char* name, const char* label, const char* note,
                  bool enabled, float width);
    int settings_tab = 1;           // Controls, Image, Sound, Advanced, General
    const char* row_help = nullptr;  // of the setting under the focus or the mouse
    bool on_categories = false;      // a category has the focus
    bool row_steps = false;          // left and right belong to the focused row
    bool choice(const LauncherTheme& th, const char* name, const char* label, const char* help,
                const char* const* items, int count, int& value, bool enabled = true,
                bool wraps = true);

    void home(LauncherModel* m, const LauncherTheme& th);
    // Left and right between the menu and the update card: `item` has the focus.
    void step_across(ImGuiKey arrow, ImGuiKey dpad, const char* to);
    // "A new version is available", to the right of the menu: its rows do not move.
    // `fairies`: there is room round it for them.
    // `popup`: the card inside the corner notice's dialog, which "Not now" only closes.
    void update_card(const LauncherTheme& th, ImVec2 at, float width, bool fairies, bool popup = false);
    void update_badge(const LauncherModel* m, const LauncherTheme& th, float top);
    void update_badge_window(const LauncherTheme& th);
    bool badge_on = false;   // the corner notice is wanted this frame
    bool badge_focus = false;   // its stand-in in the header has the keyboard / pad focus
    ImVec2 badge_pos{}, badge_size{};
    void draw_fairies(ImDrawList* draw, ImVec2 at, float width, float height);
    void update_notice(const LauncherTheme& th);
    bool update_popup_asked = false;   // the badge was pressed; open the dialog
    bool update_popup_open = false;
    update::Job updater;   // downloads and installs the new version
    bool update_restarting = false;
    bool update_working = false;   // last frame, to give the focus back when it stops
    void file_page(LauncherModel* m, const LauncherTheme& th);
    void settings(LauncherModel* m, const LauncherTheme& th);
    void game_files(LauncherModel* m, const LauncherTheme& th);
    // The file and preparing pages: one navy column under the purple ribbon.
    float open_column(const char* title);
    void close_column();
    void runners(ImVec2 at, ImVec2 size, const LauncherTheme& navy, bool running);
    // The end of a preparation: when the four reach the middle (ImGui's clock),
    // negative while none is under way.
    double party_at = -1.0;
    // Option B: the launcher-only program makes the game on the player's PC.
    bool prepare_mode() const { return !setup.prepare_root.empty() && !made; }
    bool preparing() const { return job && job->running(); }
    // Asked at every frame of the file pages. is_ready() reads the whole program to check its
    // digest, so the answer is kept while the marker and the program keep the same time and size.
    bool prepared() const {
        if (setup.ignore_marker) return false;
        namespace fs = std::filesystem;
        std::error_code ec;
        std::string key;
        for (const char* name : {prepare::kMarkerName, prepare::kProgramName}) {
            const fs::path file = fs::path(setup.prepare_root) / name;
            const auto when = fs::last_write_time(file, ec);
            key += ec ? std::string("-") : std::to_string(when.time_since_epoch().count());
            const auto bytes = fs::file_size(file, ec);
            key += ec ? std::string("/-;") : "/" + std::to_string(bytes) + ";";
        }
        if (ready_valid && ready_key == key) return ready_value;
        ready_value = prepare::is_ready(setup.prepare_root, setup.rom_sha1, setup.build);
        ready_key = key;
        ready_valid = true;
        return ready_value;
    }
    mutable bool ready_valid = false;
    mutable bool ready_value = false;
    mutable std::string ready_key;
    void enter_prepare(LauncherModel* m);
    void start_prepare(LauncherModel* m);
    void prepare_page(LauncherModel* m, const LauncherTheme& th);
    void stock_page(LauncherModel* m, const LauncherTheme& th, const char* title,
                    const char* const* panels);
    void controls_page(LauncherModel* m, const LauncherTheme& th);
    void keyboard_assignments(LauncherModel* m, const LauncherTheme& th, float width);
    void pad_assignments(const LauncherTheme& th, controls::Device device);
    void poll_pad_capture(padbind::Family family);
    void hotkeys(LauncherModel* m, const LauncherTheme& th, float width);
    bool pill(const LauncherTheme& th, const char* name, const char* label, bool active,
              float width, float height = 40.0f);
    void confirm_dialog(LauncherModel* m, const LauncherTheme& th);
    void mods_notice(const LauncherTheme& th);
};

Launcher::Impl::Impl(Setup s) : setup(std::move(s)) {
    ui::load(setup.ui_file, prefs);
    ui::set_language(prefs.language);
    discord::speak(prefs.language == ui::Language::Spanish);
    discord::show(false, 0);
    discord::enable(prefs.discord);
    if (prefs.check_updates) update::start_check(setup.version);
    result.local = setup.local;
    // The main action starts with the focus.
    restore = play_focus();

    hooks.ctx = this;
    hooks.min_width = 800;
    hooks.min_height = 600;
    hooks.theme = [](void* c, LauncherTheme* t) { return static_cast<Impl*>(c)->theme_hook(t); };
    hooks.fonts = [](void* c, float d) { static_cast<Impl*>(c)->fonts_hook(d); };
    hooks.style = [](void* c) { static_cast<Impl*>(c)->style_hook(); };
    hooks.header = [](void* c, LauncherModel* m, const LauncherTheme* t) {
        return static_cast<Impl*>(c)->header(m, *t);
    };
    hooks.body = [](void* c, LauncherModel* m, const LauncherTheme* t) {
        return static_cast<Impl*>(c)->body(m, *t);
    };
    hooks.footer_height = [](void* c, const LauncherModel* m) {
        return static_cast<Impl*>(c)->footer_height(m);
    };
    hooks.footer = [](void* c, LauncherModel* m, const LauncherTheme* t) {
        static_cast<Impl*>(c)->footer(m, *t);
    };
    hooks.closing = [](void* c) { static_cast<Impl*>(c)->closing(); };
    // No OpenGL 3.3: the notice in the language chosen above, then the launcher closes.
    hooks.gl_failed = [](void*, const char* detail) { report_gl_failure("launcher", detail); };
}

Launcher::Launcher(Setup setup) : impl_(std::make_unique<Impl>(std::move(setup))) {
    launcher_backend_set_host_ui(&impl_->hooks);
    // A quarter larger than the desktop asks, where the window has room.
    launcher_platform_set_ui_zoom(1.25f, impl_->hooks.min_width, impl_->hooks.min_height);
}

Launcher::~Launcher() {
    launcher_backend_set_host_ui(nullptr);
    launcher_platform_set_ui_zoom(1.0f, 0, 0);
}

const Result& Launcher::result() const { return impl_->result; }

// ---- theme, fonts, style ------------------------------------------------------

// Runs before every frame, which makes it the place to see what the last one
// left under way: Dear ImGui acts on a cancel press as the new frame starts.
int Launcher::Impl::theme_hook(LauncherTheme* theme) {
    const ImGuiContext& g = *ImGui::GetCurrentContext();
    result.shown = true;
    popups_open = g.OpenPopupStack.Size;
    editing = g.ActiveId != 0;
    selected = g.NavCursorVisible ? g.NavId : 0;
    selected_scope = g.NavFocusScopeId;
    selected_window = g.NavWindow;
    // The stock pages' panels are entered and left like windows of their own.
    const ImGuiWindow* nav = g.NavWindow;
    in_panel = nav && (nav->Flags & ImGuiWindowFlags_ChildWindow) &&
               !(nav->ChildFlags & ImGuiChildFlags_NavFlattened);
    palette(prefs.theme, *theme);
    const bool changed = restyle;
    restyle = false;
    return changed ? 1 : 0;
}

void Launcher::Impl::fonts_hook(float density) {
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    static const ImWchar kLatin[] = {0x0020, 0x00FF, 0x0152, 0x0153, 0x2010, 0x2027, 0};
    static const ImWchar kLigatures[] = {0x0152, 0x0153, 0x2019, 0x2019, 0};
    const std::string regular = asset_path("assets/fonts/LatoLatin-Regular.ttf");
    const std::string bold = asset_path("assets/fonts/LatoLatin-Bold.ttf");
    const auto add = [&](const std::string& file, float size, const ImWchar* ranges, bool merge) {
        if (!std::ifstream(file).good()) return static_cast<ImFont*>(nullptr);
        ImFontConfig config;
        config.OversampleH = 2;
        config.OversampleV = 2;
        config.RasterizerDensity = density;
        config.MergeMode = merge;
        return atlas->AddFontFromFileTTF(file.c_str(), size, &config, ranges);
    };
    // The name grid uses two letters the launcher's own font does not load.
    add(regular, 18.0f, kLigatures, true);
    title_font = add(bold, 38.0f, kLatin, false);
    card_font = add(bold, 27.0f, kLatin, false);
    strong_font = add(bold, 19.0f, kLatin, false);
    small_font = add(regular, 15.0f, kLatin, false);
}

// What the stock style leaves in Dear ImGui's dark defaults.
void Launcher::Impl::style_hook() {
    LauncherTheme t = launcher_theme_default();
    palette(prefs.theme, t);
    ImGuiStyle& style = ImGui::GetStyle();
    // The page reaches the window's edges with no outline; dialogs keep their
    // rounded corners (WindowRounding) over a dimmed page.
    style.WindowBorderSize = 0.0f;
    style.PopupRounding = t.radius_lg;
    style.PopupBorderSize = 1.0f;
    ImVec4* c = style.Colors;
    c[ImGuiCol_TitleBg] = vec(t.panel);
    c[ImGuiCol_TitleBgActive] = vec(t.control);
    c[ImGuiCol_TitleBgCollapsed] = vec(t.panel);
    c[ImGuiCol_PopupBg] = vec(t.panel);
    c[ImGuiCol_ButtonActive] = vec(t.accent_dim);
    c[ImGuiCol_HeaderActive] = vec(t.control_hovered);
    c[ImGuiCol_SliderGrab] = vec(t.accent);
    c[ImGuiCol_SliderGrabActive] = vec(t.accent_dim);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.55f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(t.accent.r, t.accent.g, t.accent.b, 0.35f);
    c[ImGuiCol_Tab] = vec(t.control);
    c[ImGuiCol_TabHovered] = vec(t.control_hovered);
    c[ImGuiCol_TabSelected] = vec(t.control_hovered);
    c[ImGuiCol_TableHeaderBg] = vec(t.control);
    c[ImGuiCol_TableBorderStrong] = vec(t.border);
    c[ImGuiCol_TableBorderLight] = vec(t.border);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(t.text.r, t.text.g, t.text.b, 0.04f);
    c[ImGuiCol_PlotHistogram] = vec(t.accent);
}

// ---- navigation ---------------------------------------------------------------

void Launcher::Impl::measure_column() {
    float available = ImGui::GetContentRegionAvail().x;
    // The scrollbar's room is kept on a page that has none, so that the column
    // does not move aside when a long page brings one.
    if (!ImGui::GetCurrentWindow()->ScrollbarY) available -= ImGui::GetStyle().ScrollbarSize;
    column_w = std::min(available, kColumnMax);
    column_x = ImGui::GetCursorPosX() + (available - column_w) * 0.5f;
}

void Launcher::Impl::focus_before(const char* name) {
    if (restore != name) return;
    // Left the columns with a button still held: the focus waits for Dear
    // ImGui's navigation to be back (release_nav).
    if (local_nav && section != Section::Local) return;
    ImGui::SetKeyboardFocusHere();
    ImGui::SetNavCursorVisible(true);   // show where the focus went
    restore.clear();
}

void Launcher::Impl::go(LauncherModel* m, Tab tab) {
    if (preparing()) return;   // the tools are running: stay on their page
    launcher_model_cancel_capture(m);
    launcher_model_cancel_hk_capture(m);
    launcher_model_cancel_camera_capture(m);
    result.pick = Pick::None;
    files_from_settings = false;
    notice.clear();
    switch (tab) {
        case Tab::Play:
            section = Section::Home;
            launcher_model_set_view(m, LNG_VIEW_DASHBOARD);
            break;
        case Tab::Settings:
            launcher_model_set_view(m, LNG_VIEW_SETTINGS);
            break;
        case Tab::Controls:
            settings_tab = 0;
            launcher_model_set_view(m, LNG_VIEW_SETTINGS);
            break;
        case Tab::GameFiles:
            section = Section::GameFiles;
            launcher_model_set_view(m, LNG_VIEW_DASHBOARD);
            break;
        case Tab::Mods:
            launcher_model_set_view(m, LNG_VIEW_MODS);
            break;
    }
}

void Launcher::Impl::go_back(LauncherModel* m) {
    if (preparing()) return;   // only Cancel leaves a running preparation
    if (m->view == LNG_VIEW_DASHBOARD && section == Section::Prepare) {
        job.reset();
        const bool from_settings = files_from_settings;
        go(m, Tab::GameFiles);
        files_from_settings = from_settings;
        restore = "files.browse";
        return;
    }
    if (m->view == LNG_VIEW_CONTROLLER) {
        go(m, Tab::Controls);
        restore = "ctl.more";
        return;
    }
    if (m->view == LNG_VIEW_DASHBOARD && section == Section::OriginalFiles) {
        const bool from_settings = files_from_settings;
        go(m, Tab::GameFiles);
        files_from_settings = from_settings;
        restore = "files.original";
        return;
    }
    if (m->view == LNG_VIEW_DASHBOARD && section == Section::GameFiles && files_from_settings) {
        go(m, Tab::Settings);
        restore = "set.files";
        return;
    }
    // Back to the menu, on the entry that was taken.
    const char* first = play_focus();
    const char* from = first;
    if (m->view == LNG_VIEW_SETTINGS) {
        from = "menu.settings";
    } else if (m->view == LNG_VIEW_MODS) {
        from = "menu.mods";
    } else if (m->view == LNG_VIEW_DASHBOARD) {
        if (section == Section::Home) return;   // nowhere further back
        if (section == Section::Local) from = "menu.play";
    }
    go(m, Tab::Play);
    restore = from;
}

// Puts the selection back as it was before this frame's cancel.
void Launcher::Impl::keep_selection() {
    if (!selected || !selected_window) return;
    ImGui::FocusWindow(selected_window);
    ImGui::SetNavID(selected, ImGuiNavLayer_Main, selected_scope,
                    selected_window->NavRectRel[ImGuiNavLayer_Main]);
    ImGui::SetNavCursorVisible(true);
}

SlotPanel& Launcher::Impl::files(const LauncherModel* m) {
    const char* rom = launcher_model_effective_rom_path(m);
    const std::string chosen = rom ? rom : "";
    // Another ROM may mean another .sav, and a new save is built from it.
    if (!panel || panel_rom != chosen) {
        if (panel) result.local = panel->local();
        SlotScreen screen;
        screen.save_path = setup.save_path(chosen);
        screen.rom_path = std::filesystem::path(chosen);
        screen.local = result.local;
        panel = std::make_unique<SlotPanel>(screen);
        panel_rom = chosen;
        load_sprites(chosen);
        local_planned = false;
    }
    return *panel;
}

// Reading them hashes the whole ROM, so only when the path changes.
void Launcher::Impl::load_sprites(const std::string& rom) {
    if (rom == sprites_rom) return;
    sprites_rom = rom;
    sprites.load(std::filesystem::path(rom), setup.rom_sha1);
    fairy_picture.reset();
    if (const auto& image = sprites.image()) fairy_picture = fairy::decode(image->data(), image->size());
    painter.release();   // its textures are of the pictures before
}

// Behind every one of these pages: the stage areas and, over them, the four Links.
// The pages that take the original game's look: choosing a player, and the files.
bool Launcher::Impl::crystal_page(const LauncherModel* m) const {
    return m->view == LNG_VIEW_DASHBOARD &&
           (section == Section::Local || section == Section::Files ||
            section == Section::GameFiles || section == Section::Prepare);
}

void Launcher::Impl::backdrop_draw(const LauncherModel* m, const LauncherTheme& th) {
    const char* rom = launcher_model_effective_rom_path(m);
    load_sprites(rom ? rom : "");
    const bool light = prefs.theme == ui::Theme::Light;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRectFullScreen();
    // Faint: they fill the page without competing with what is on it.
    // The other pages are full of text: the areas behind them are fainter still.
    const bool home = m->view == LNG_VIEW_DASHBOARD && section == Section::Home;
    const float area = (light ? 0.30f : 0.26f) * (home ? 1.0f : 0.55f);
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    // The two backgrounds trade places over about three quarters of a second, not in one frame.
    const float step = std::min(ImGui::GetIO().DeltaTime, 0.05f) / 0.75f;
    crystal_mix = std::clamp(crystal_mix + (crystal_page(m) ? step : -step), 0.0f, 1.0f);
    const float t = crystal_mix;
    const float eased = t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);   // smootherstep: gentle at both ends
    if (eased < 1.0f) {
        painter.draw(draw, size, area, light ? 0.45f : 0.30f, sprites, SDL_GetTicks64());
    }
    if (eased > 0.0f) crystal::backdrop(draw, size, light ? 0.0f : 0.6f, eased);
    if (home) {   // the menu's column, shaded so that its words stand out
        const ImU32 solid = u32(th.background) & IM_COL32(255, 255, 255, 204);
        const ImU32 none = u32(th.background) & IM_COL32(255, 255, 255, 0);
        draw->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(size.x * 0.45f, size.y), solid,
                                      none, none, solid);
    }
    draw->PopClipRect();
    if (!backdrop_frames++) backdrop_since = SDL_GetTicks64();
    // At the display's rate while the window is in front (pace_frame): with only
    // the loop's own wait the frames come unevenly and the drift stutters.
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    if (window && (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)) {
        motion::wake_loop();
    }
}

// The player chose how to play: the launcher's own PLAY does the rest.
void Launcher::Impl::start(LauncherModel* m, Pick pick, int slot) {
    if (prepare_mode() && !prepared()) {   // nothing to run yet
        enter_prepare(m);
        return;
    }
    result.pick = pick;
    result.slot = slot;
    // Or the count, still at zero, would start the fade again.
    if (pick == Pick::Local) choosing = {};
    if (!launcher_backend_request_play(m)) need_game_files(m);
}

void Launcher::Impl::need_game_files(LauncherModel* m) {
    go(m, Tab::GameFiles);
    // The page says what the ROM lacks; the reference build (section 8.2) also
    // asks for a BIOS.
    if (m->has_bios) {
        notice = tr("Choose your game ROM and GBA BIOS first.",
                    "Elige primero la ROM del juego y la BIOS de GBA.");
    }
    restore = "files.browse";
}

// The Local play page. The first time, player N gets the N-th file in use; from
// then on the plan is as it was left.
void Launcher::Impl::show_local(LauncherModel* m, const char* focus) {
    if (prepare_mode()) {
        if (!prepared()) {
            enter_prepare(m);   // the game is made first
            return;
        }
        make_ready();   // made meanwhile (by another window)
    }
    go(m, Tab::Play);
    SlotPanel& local = files(m);
    if (local_planned) local.reopen_local();
    else local.open_local();
    local_planned = true;
    section = Section::Local;
    restore = focus;
}

void Launcher::Impl::enter_prepare(LauncherModel* m) {
    if (!preparing()) {
        job.reset();
        cancel_asked = false;
    }
    const bool from_settings = files_from_settings;
    go(m, Tab::GameFiles);
    files_from_settings = from_settings;
    section = Section::Prepare;
    notice.clear();
    restore = "prepare.start";
}

// The game is made: from here the pages are those of the full program.
void Launcher::Impl::make_ready() {
    if (made) return;
    adopted = setup.adopt && setup.adopt();
    made = true;
}

// From the finished preparation to the menu: dark, the menu, light again.
void Launcher::Impl::continue_to_menu(LauncherModel* m) {
    if (continue_at < 0.0) return;
    constexpr double kEach = 0.35;
    const double since = ImGui::GetTime() - continue_at;
    if (since >= kEach && section == Section::Prepare) {
        make_ready();
        job.reset();
        go(m, Tab::Play);
        restore = "menu.play";
    }
    const double dark = since < kEach ? since / kEach : 2.0 - since / kEach;
    if (dark <= 0.0) {
        continue_at = -1.0;
        return;
    }
    ImGui::GetForegroundDrawList()->AddRectFilled(
        ImVec2(0.0f, 0.0f), ImGui::GetIO().DisplaySize,
        IM_COL32(0, 0, 0, static_cast<int>(255.0 * std::min(dark, 1.0) + 0.5)));
    motion::wake_loop();
}

void Launcher::Impl::start_prepare(LauncherModel* m) {
    if (!launcher_model_rom_verified(m)) return;   // the marker names the accepted ROM
    prepare::Request request;
    request.root = setup.prepare_root;
    request.rom = std::filesystem::path(m->rom_full);
    request.rom_sha1 = setup.rom_sha1;
    request.build = setup.build;
    job = std::make_unique<prepare::Job>(request);
    cancel_asked = false;
    continue_offered = false;
    seen_stage = prepare::Stage::Idle;
    job->start();
    restore = "prepare.cancel";
}

void Launcher::Impl::save_prefs() {
    std::string error;
    if (!ui::save_choices(setup.ui_file, prefs, &error)) {
        std::fprintf(stderr, "[fsr] launcher look not saved: %s\n", error.c_str());
        notice = tr("The settings could not be saved.", "No se pudieron guardar los ajustes.");
    }
}

// ---- widgets --------------------------------------------------------------------

void Launcher::Impl::text(ImFont* font, const LngColor& c, const char* s) {
    ImGui::PushFont(font);
    ImGui::PushStyleColor(ImGuiCol_Text, vec(c));
    ImGui::TextUnformatted(s);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

// A line of text that stands on the picture behind the page: a near-opaque
// backing hugs it (as wide as the text, wrapped at the edge of the room).
void Launcher::Impl::note(const LauncherTheme& th, ImFont* font, const LngColor& c, const char* s) {
    ImFont* face = font ? font : ImGui::GetFont();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float room = std::max(ImGui::GetContentRegionAvail().x, 1.0f);
    const ImVec2 size = face->CalcTextSizeA(face->FontSize, FLT_MAX, room, s);
    LngColor backing = th.background;
    backing.a = 0.9f;
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(at.x - 4.0f, at.y - 3.0f),
        ImVec2(at.x + std::min(size.x + 10.0f, room + 4.0f), at.y + size.y + 3.0f), u32(backing),
        th.radius_sm);
    text(font, c, s);
}

float Launcher::Impl::info_card(ImDrawList* draw, const LauncherTheme& th, ImVec2 at, float width,
                                std::initializer_list<const char*> lines, const LngColor& first) {
    ImFont* face = ImGui::GetFont();
    constexpr float kSide = 18.0f, kEnd = 14.0f, kGap = 6.0f;
    const float room = std::max(width - 2.0f * kSide, 1.0f);
    float total = 2.0f * kEnd - kGap;
    for (const char* line : lines) {
        total += face->CalcTextSizeA(face->FontSize, FLT_MAX, room, line).y + kGap;
    }
    if (!draw) return total;
    LngColor backing = th.panel;
    backing.a = 0.94f;
    draw->AddRectFilled(at, ImVec2(at.x + width, at.y + total), u32(backing), th.radius_sm);
    if (prefs.theme == ui::Theme::Light) {
        draw->AddRect(at, ImVec2(at.x + width, at.y + total), u32(th.border), th.radius_sm);
    }
    float y = at.y + kEnd;
    bool muted = false;
    for (const char* line : lines) {
        draw->AddText(face, face->FontSize, ImVec2(at.x + kSide, y), u32(muted ? th.text_muted : first),
                      line, nullptr, room);
        y += face->CalcTextSizeA(face->FontSize, FLT_MAX, room, line).y + kGap;
        muted = true;
    }
    return total;
}

void Launcher::Impl::heading(const LauncherTheme& th, const char* s, bool ribbon) {
    if (ribbon) {
        ImFont* face = title_font ? title_font : ImGui::GetFont();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        crystal::ribbon(ImGui::GetWindowDrawList(), at, face, s);
        ImGui::Dummy(crystal::ribbon_size(face, s));
        if (!notice.empty()) text(nullptr, th.warn, notice.c_str());
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        return;
    }
    // Over the picture behind the page: a near-opaque backing hugs the title.
    {
        ImFont* face = title_font ? title_font : ImGui::GetFont();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const ImVec2 size = face->CalcTextSizeA(face->FontSize, FLT_MAX, 0.0f, s);
        LngColor backing = th.background;
        backing.a = 0.9f;
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x - 8.0f, at.y - 2.0f),
                                                  ImVec2(at.x + size.x + 12.0f, at.y + size.y + 4.0f),
                                                  u32(backing), th.radius_sm);
    }
    text(title_font, th.text, s);
    if (!notice.empty()) text(nullptr, th.warn, notice.c_str());
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
}

// One entry of the menu: the lit one, under the mouse or the focus, is solid.
bool Launcher::Impl::menu_row(const LauncherTheme& th, const char* name, const char* label,
                              const char* note, bool enabled, float width) {
    constexpr float kRow = 48.0f, kPad = 18.0f;
    const bool installing = updater.busy() || update_restarting;
    enabled = enabled && !installing;
    focus_before(name);
    ImGui::BeginDisabled(!enabled);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool clicked =
        ImGui::InvisibleButton(name, ImVec2(width, kRow), ImGuiButtonFlags_EnableNav);
    // The solid row is its own focus mark; no second outline around it.
    if (ImGui::IsItemFocused()) moves.own_mark();
    const bool nav = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
    if (prefs.check_updates && update::found()) {
        step_across(ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight, "update.get");
    }
    const float lit =
        moves.highlight(name, enabled && (ImGui::IsItemHovered() || nav));
    ImGui::EndDisabled();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (lit > 0.0f) {
        LngColor fill = th.text;
        fill.a *= lit;
        draw->AddRectFilled(at, ImVec2(at.x + width, at.y + kRow), u32(fill), th.radius_sm);
    }
    ImFont* big = card_font ? card_font : ImGui::GetFont();
    const float y = at.y + (kRow - big->FontSize) * 0.5f;
    draw->AddText(big, big->FontSize, ImVec2(at.x + kPad, y),
                  u32(blend(enabled ? th.text : blend(th.background, th.text_muted, 0.6f),
                            th.background, lit)),
                  label);
    if (note) {
        ImFont* small = small_font ? small_font : ImGui::GetFont();
        const float x =
            at.x + kPad + big->CalcTextSizeA(big->FontSize, FLT_MAX, 0.0f, label).x + 12.0f;
        draw->AddText(small, small->FontSize,
                      ImVec2(x, y + big->FontSize - small->FontSize - 3.0f), u32(th.text_muted),
                      note);
    }
    return clicked && enabled;
}

// A settings row chosen in place: "< value >". Left and right change it; A,
// Enter or a click take the next one, round. `count` 0: the row only opens
// something. True when the value changed or the row was taken.
bool Launcher::Impl::choice(const LauncherTheme& th, const char* name, const char* label,
                            const char* help, const char* const* items, int count, int& value,
                            bool enabled, bool wraps) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImFont* strong = strong_font ? strong_font : ImGui::GetFont();
    const float height = 46.0f;
    // Off and on, and the like: left and right are not theirs, so that left goes
    // back to the categories.
    const bool steps = count > 2;
    focus_before(name);
    ImGui::BeginDisabled(!enabled);
    bool clicked = ImGui::InvisibleButton(name, ImVec2(width, height), ImGuiButtonFlags_EnableNav);
    const bool focused = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
    const bool hovered = ImGui::IsItemHovered();
    const ImGuiID id = ImGui::GetItemID();
    if (ImGui::IsItemFocused()) moves.own_mark();
    int step = 0;
    if (focused && steps) {
        row_steps = true;
        // Left and right are the row's: they do not move the focus away.
        for (const ImGuiKey key : {ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft}) {
            if (ImGui::IsKeyPressed(key, false)) step = -1;
            ImGui::SetKeyOwner(key, id);
        }
        for (const ImGuiKey key : {ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight}) {
            if (ImGui::IsKeyPressed(key, false)) step = 1;
            ImGui::SetKeyOwner(key, id);
        }
    }
    const float right = at.x + width - 18.0f, left = right - kControlWidth;
    bool taken = false;
    if (clicked && enabled) {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const bool by_mouse = !focused && ImGui::GetIO().MouseReleased[0];
        if (count == 0) taken = true;
        else step = by_mouse && mouse.x >= left && mouse.x < left + 40.0f ? -1 : 1;
        if (count > 0 && !by_mouse) wraps = true;   // one button must reach every value
    }
    const float lit = moves.highlight(name, enabled && (focused || hovered));
    if (help && (hovered || (focused && !ImGui::IsAnyItemHovered()))) row_help = help;
    ImGui::EndDisabled();

    bool changed = false;
    if (step && count > 1 && enabled) {
        const int next = wraps ? (value + step + count) % count
                               : std::clamp(value + step, 0, count - 1);
        changed = next != value;
        value = next;
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, ImVec2(at.x + width, at.y + height), u32(th.panel), th.radius_sm);
    if (lit > 0.0f) {
        LngColor fill = th.text;
        fill.a *= lit;
        draw->AddRectFilled(at, ImVec2(at.x + width, at.y + height), u32(fill), th.radius_sm);
    } else if (prefs.theme == ui::Theme::Light) {
        draw->AddRect(at, ImVec2(at.x + width, at.y + height), u32(th.border), th.radius_sm);
    }
    const LngColor ink = blend(enabled ? th.text : th.text_muted, th.panel, lit);
    const float label_y = at.y + (height - strong->FontSize) * 0.5f;
    draw->AddText(strong, strong->FontSize, ImVec2(at.x + 18.0f, label_y), u32(ink), label);
    const float middle = std::floor(at.y + height * 0.5f);
    const auto arrow = [&](float x, float to) {   // pointing to `to` * right
        draw->AddTriangleFilled(ImVec2(x - 4.0f * to, middle - 7.0f),
                                ImVec2(x - 4.0f * to, middle + 7.0f),
                                ImVec2(x + 5.0f * to, middle), u32(ink));
    };
    if (count == 0 && !items) {
        arrow(right - 8.0f, 1.0f);
    } else {
        if (enabled && steps && (wraps || value > 0)) arrow(left + 12.0f, -1.0f);
        if (enabled && steps && (wraps || value < count - 1)) arrow(right - 8.0f, 1.0f);
        const char* shown = items[count ? std::clamp(value, 0, count - 1) : 0];
        const float w = strong->CalcTextSizeA(strong->FontSize, FLT_MAX, 0.0f, shown).x;
        draw->AddText(strong, strong->FontSize,
                      ImVec2(left + (kControlWidth - w) * 0.5f, middle - strong->FontSize * 0.5f),
                      u32(ink), shown);
    }
    return count == 0 ? taken : changed;
}

// ---- header and footer ----------------------------------------------------------

int Launcher::Impl::header(LauncherModel* m, const LauncherTheme& th) {
    if (!kModsOffered && m->view == LNG_VIEW_MODS) {
        // The stock launcher sends the player there when a patch or a mod cannot
        // be prepared: stay on the page and show the notice instead.
        launcher_model_set_view(m, last_view == LNG_VIEW_MODS ? LNG_VIEW_DASHBOARD : last_view);
        result.pick = Pick::None;
        mods_asked = true;
    }
    if (!kOnlineOffered && netplay_view(m->view)) {
        // The one way into the netplay pages, whatever asked for them.
        launcher_model_set_view(m, LNG_VIEW_DASHBOARD);
        section = Section::Home;
        restore = "menu.play";
    }
    const LngView previous = last_view;
    last_view = m->view;
    window::pace_frame(SDL_GL_GetCurrentWindow());   // every page's frames pass here
    opening_fade();
    continue_to_menu(m);
    if (netplay_view(m->view)) {
        // The stock pages keep their own header and Back.
        section = Section::Home;
        return 0;
    }
    if (netplay_view(previous)) restore = "menu.online";
    backdrop_draw(m, th);   // first, so that it lies behind the rest
    moves.begin();
    nav_device = controls::navigating(nav_device);
    {
        const char* rom = launcher_model_effective_rom_path(m);
        menu_sounds.source(setup.install_root.empty() ? std::filesystem::path()
                                                      : setup.install_root / "sounds",
                           rom && launcher_model_rom_verified(m) ? rom : "",
                           prefs.sounds && (!prepare::launcher_only() || adopted));
        const bool clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsAnyItemHovered();
        menu_sounds.frame(prefs.sounds, clicked, m->s.volume);
    }

    ImGuiIO& io = ImGui::GetIO();
    if (window::handle()) {
        // F11 or Alt+Enter, as in the game. While Alt is held the keyboard does
        // not press what has the focus.
        if (ImGui::IsKeyPressed(ImGuiKey_F11, false) ||
            (io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_Enter, false))) {
            window::set_fullscreen(!window::fullscreen());
        }
        if (io.KeyAlt) io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
        else if (!local_nav) io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        // The game starts in the mode the window has.
        launcher_model_set_fullscreen(m, window::fullscreen() ? 1 : 0);
    }
    if (window::handle()) {
        // From black when the menus open, to black before the game.
        const double now = ImGui::GetTime();
        double black = 1.0 - now / window::kFadeSeconds;
        if (leave_at >= 0.0) {
            black = (now - leave_at) / window::kFadeSeconds;
            if (black >= 1.0) {
                leave_at = -1.0;
                black = 1.0;
                start(m, Pick::Local, -1);
            }
        }
        if (black > 0.0) {
            ImGui::GetForegroundDrawList()->AddRectFilled(
                ImVec2(0.0f, 0.0f), io.DisplaySize,
                IM_COL32(0, 0, 0, static_cast<int>(std::min(black, 1.0) * 255.0 + 0.5)));
        }
    }
    const bool back = ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                      ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
    // Not when the press closed a list or a dialog, left a panel, ended an edit
    // or was the button being bound: that capture ends before the frame, and a
    // pad's B then reads as a new press.
    // A controller button being bound on Controls: given up when the page is not drawn.
    if (pad_capture >= 0 && !controls_seen) pad_capture = -1;
    controls_seen = false;
    const bool capturing = m->capturing || m->hk_capturing || m->camera_capturing || pad_capture >= 0;
    const bool on_local = m->view == LNG_VIEW_DASHBOARD && section == Section::Local;
    if (!on_local && pad_capture < 0) release_nav();
    if (!on_local && back && popups_open == 0 && !in_panel && !editing && !io.WantTextInput &&
               !capturing && !was_capturing) {
        // From the first page there is nowhere to go back to: ask to close the
        // program, which in fullscreen has no button of its own.
        if (m->view == LNG_VIEW_DASHBOARD && section == Section::Home) {
            keep_selection();
            confirm = Confirm::Quit;
            confirm_opening = true;
        } else {
            go_back(m);
        }
    }
    was_capturing = capturing;

    measure_column();
    const float top = ImGui::GetCursorPosY();
    update_badge(m, th, top);
    // The menu carries the name itself; the other pages keep it small up here.
    if (m->view != LNG_VIEW_DASHBOARD || section != Section::Home) {
        ImGui::SetCursorPosX(column_x);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        constexpr float kMark = 34.0f;
        draw_emblem(draw, ImVec2(at.x, at.y + 18.0f - kMark * 0.5f), kMark);
        ImFont* strong = strong_font ? strong_font : ImGui::GetFont();
        draw->AddText(strong, strong->FontSize,
                      ImVec2(at.x + kMark + 12.0f, at.y + 18.0f - strong->FontSize * 0.5f), u32(th.text),
                      "Pedestal");
        const ImVec2 line(at.x, at.y + kHeaderHeight);
        draw->AddRectFilled(line, ImVec2(line.x + column_w, line.y + 1.0f), u32(th.border));
    }
    ImGui::SetCursorPos(ImVec2(column_x, top + kHeaderHeight));
    ImGui::Dummy(ImVec2(column_w, 10.0f));
    return 1;
}

float Launcher::Impl::footer_height(const LauncherModel* m) const {
    if (netplay_view(m->view)) return -1.0f;
    return m->view == LNG_VIEW_DASHBOARD && section == Section::Local ? kLocalFooterHeight
                                                                     : kFooterHeight;
}

void Launcher::Impl::footer(LauncherModel* m, const LauncherTheme& th) {
    // A window of its own: with Back in the launcher's window, Down from a tab
    // would always pick it over anything inside the page's panels.
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::BeginChild("sala_foot", ImVec2(0.0f, footer_height(m) - 10.0f),
                      ImGuiChildFlags_NavFlattened | ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    measure_column();
    const float top = 2.0f;
    const bool home = m->view == LNG_VIEW_DASHBOARD && section == Section::Home;
    if (!home) {
        ImGui::SetCursorPos(ImVec2(column_x + 4.0f, top));
        focus_before("foot.back");
        ImGui::BeginDisabled(preparing());
        if (ImGui::Button(tr("< Back", "< Volver"), ImVec2(130.0f, 38.0f))) go_back(m);
        ImGui::EndDisabled();
    }
    ImGui::SetCursorPos(ImVec2(column_x + column_w - 4.0f, top + 19.0f));
    controls::draw_hints(th, small_font ? small_font : ImGui::GetFont(), nav_device,
                         ImGui::GetCursorScreenPos(),
                         home ? tr("Quit", "Salir") : nullptr,
                         m->view == LNG_VIEW_SETTINGS,
                         tr("Categories", "Categor\xC3\xAD""as"));
    if (home) {
        ImGui::SetCursorPos(ImVec2(column_x + 4.0f, top + 10.0f));
        text(small_font, th.text_muted, ("v" + setup.version).c_str());
    }
    ImGui::EndChild();
    mods_notice(th);   // here so that it can open over any of the pages
    update_badge_window(th);
    update_notice(th);
    moves.end();       // the footer is the last thing these pages draw
}

// ---- pages ----------------------------------------------------------------------

int Launcher::Impl::body(LauncherModel* m, const LauncherTheme& th) {
    if (netplay_view(m->view)) return 0;
    moves.page(static_cast<int>(m->view) * 16 + static_cast<int>(section));
    const bool ours = m->view == LNG_VIEW_DASHBOARD || m->view == LNG_VIEW_SETTINGS;
    if (!ours) return 0;   // Controller and Mods: the stock pages

    // Another window is preparing in this folder: say so, on the Prepare page.
    if (setup.busy && !busy_asked) {
        busy_asked = true;
        busy_other = true;
        enter_prepare(m);
    }

    measure_column();
    // The page is drawn straight into the launcher's body, narrowed to the
    // column. A child window of its own would sit two levels down, and Dear
    // ImGui's directional navigation only weighs the first level: arrows and
    // the D-pad would skip the page for the footer.
    constexpr float kMargin = 6.0f;   // room for the focus ring
    ImGuiWindow* page = ImGui::GetCurrentWindow();
    const float work_max = page->WorkRect.Max.x;
    const float region_max = page->ContentRegionRect.Max.x;
    const float indent = std::max(column_x - ImGui::GetCursorPosX(), 0.0f) + kMargin;
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
    ImGui::Indent(indent);
    const float right = ImGui::GetCursorScreenPos().x + column_w - kMargin * 2.0f;
    page->WorkRect.Max.x = page->ContentRegionRect.Max.x = right;

    if (m->view == LNG_VIEW_SETTINGS) {
        settings(m, th);
    } else if (section == Section::Home) {
        home(m, th);
    } else if (section == Section::Local) {
        local_page(m, th);
    } else if (section == Section::Files) {
        file_page(m, th);
    } else if (section == Section::GameFiles) {
        game_files(m, th);
    } else if (section == Section::Prepare) {
        prepare_page(m, th);
    } else {
        static const char* const panels[] = {"game", nullptr};
        stock_page(m, th, tr("Game files", "Archivos del juego"), panels);
    }
    confirm_dialog(m, th);
    page->WorkRect.Max.x = work_max;
    page->ContentRegionRect.Max.x = region_max;
    ImGui::Unindent(indent);
    return 1;
}

// The project's emblem, `size` high, on a disc of the icon's dark green.
void draw_emblem(ImDrawList* draw, ImVec2 at, float size) {
    const float unit = size / logo::kHeight;
    const ImVec2 centre(at.x + logo::kWidth * unit * 0.5f, at.y + size * 0.5f);
    draw->AddCircleFilled(centre, size * 0.5f, ImGui::GetColorU32(vec(rgb(23, 40, 36))), 64);
    std::vector<ImVec2> points;
    for (const logo::Shape& shape : logo::kShapes) {
        points.clear();
        for (int i = 0; i < shape.count; ++i) {
            points.push_back({at.x + shape.points[i][0] * unit, at.y + shape.points[i][1] * unit});
        }
        draw->AddConcavePolyFilled(points.data(), static_cast<int>(points.size()),
                                   u32(rgb(shape.red, shape.green, shape.blue)));
    }
}

void Launcher::Impl::home(LauncherModel* m, const LauncherTheme& th) {
    const float height = ImGui::GetIO().DisplaySize.y;
    ImGui::Dummy(ImVec2(0.0f, std::max(0.0f, height * 0.09f - 40.0f)));
    // The emblem beside the name and what it is.
    constexpr float kEmblem = 76.0f;
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    draw_emblem(ImGui::GetWindowDrawList(), corner, kEmblem);
    ImGui::Indent(kEmblem + 16.0f);
    text(title_font, th.text, "Pedestal");
    text(nullptr, th.text_muted, tr("Four Swords on PC", "Four Swords para PC"));
    ImGui::Unindent(kEmblem + 16.0f);
    ImGui::SetCursorScreenPos(ImVec2(corner.x, std::max(ImGui::GetCursorScreenPos().y,
                                                         corner.y + kEmblem)));
    ImGui::Dummy(ImVec2(0.0f, 20.0f));

    menu::Offer offer;
    offer.single = kSinglePlayerOffered;
    offer.online = kOnlineOffered && m->netplay_supported;
    offer.mods = kModsOffered && m->mods != nullptr;
    offer.fixed_slot = setup.fixed_slot >= 0;
    const float width = std::min(340.0f, ImGui::GetContentRegionAvail().x);
    const char* soon = tr("coming soon", "muy pronto");
    const ImVec2 rows = ImGui::GetCursorScreenPos();
    const float room = ImGui::GetContentRegionAvail().x;
    for (const menu::Entry& entry : menu::entries(offer)) {
        switch (entry.item) {
            case menu::Item::Single:
                if (menu_row(th, "menu.single", tr("Single player", "Un jugador"), nullptr,
                             entry.enabled, width)) {
                    if (!playable(m)) {
                        need_game_files(m);
                    } else {
                        files(m).reload();
                        notice.clear();
                        section = Section::Files;
                    }
                }
                break;
            case menu::Item::Play:
                if (menu_row(th, "menu.play", tr("Play", "Jugar"), nullptr, entry.enabled, width)) {
                    if (!playable(m)) need_game_files(m);
                    else if (setup.fixed_slot >= 0) start(m, Pick::Slot, setup.fixed_slot);
                    else show_local(m, "local.files");
                }
                break;
            case menu::Item::Online:
                if (menu_row(th, "menu.online", tr("Play online", "Jugar en l\xC3\xADnea"),
                             kOnlineOffered ? nullptr : soon, entry.enabled, width)) {
                    result.pick = Pick::None;
                    launcher_model_set_view(m, LNG_VIEW_NETPLAY_MODE);
                }
                break;
            case menu::Item::Settings:
                if (menu_row(th, "menu.settings", tr("Settings", "Ajustes"), nullptr, true, width)) {
                    go(m, Tab::Settings);
                    restore = "set.mode";
                }
                break;
            case menu::Item::Mods:
                if (menu_row(th, "menu.mods", "Mods", nullptr, true, width)) go(m, Tab::Mods);
                break;
            case menu::Item::Quit:
                if (menu_row(th, "menu.quit", tr("Quit", "Salir"), nullptr, true, width)) {
                    confirm = Confirm::Quit;
                    confirm_opening = true;
                }
                break;
        }
    }
    constexpr float kGap = 32.0f;
    const float card = std::min(380.0f, room - width - kGap);
    if (card >= 230.0f) {
        const ImVec2 below = ImGui::GetCursorScreenPos();
        update_card(th, ImVec2(rows.x + width + kGap, rows.y), card, true);
        ImGui::SetCursorScreenPos(below);
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
    } else {
        update_card(th, ImGui::GetCursorScreenPos(), width, false);
    }
}

namespace {

// What the corner notice says and how big it is; the same in the header, which
// places it, and in the window that draws and answers it.
struct BadgeLook {
    std::string title, line;
    float title_size = 0.0f, width = 0.0f, height = 0.0f;
};

constexpr float kBadgeIcon = 30.0f, kBadgePadX = 22.0f, kBadgePadY = 13.0f, kBadgeGap = 14.0f,
                kBadgeChevron = 0.0f, kBadgeMinWidth = 380.0f;

BadgeLook badge_look(ImFont* big, ImFont* small, const std::string& version, float room) {
    BadgeLook look;
    look.title = tr("Update available", "Actualizaci\xC3\xB3n disponible");
    look.line = "Pedestal " + version;
    look.title_size = big->FontSize * 0.7f;   // a step under the page titles
    const float title_w =
        big->CalcTextSizeA(look.title_size, FLT_MAX, 0.0f, look.title.c_str()).x;
    const float line_w = small->CalcTextSizeA(small->FontSize, FLT_MAX, 0.0f, look.line.c_str()).x;
    look.width = std::min(std::max(kBadgePadX * 2.0f + kBadgeIcon + kBadgeGap +
                                       std::max(title_w, line_w) + kBadgeGap + kBadgeChevron,
                                   kBadgeMinWidth),
                          room);
    look.height = kBadgePadY * 2.0f + look.title_size + 3.0f + small->FontSize;
    return look;
}

}  // namespace

// The corner notice: where it goes. The header only places it (the page's own
// window would take the clicks over its lower part); `update_badge_window` draws it.
void Launcher::Impl::update_badge(const LauncherModel* m, const LauncherTheme&, float top) {
    badge_on = false;
    if (!prefs.check_updates) return;
    const auto newer = update::available();
    if (!newer) return;
    // Not while the menu shows the same news on its own card.
    if (m->view != LNG_VIEW_DASHBOARD || section != Section::Home || update::found()) return;
    ImFont* big = title_font ? title_font : ImGui::GetFont();
    ImFont* small = small_font ? small_font : ImGui::GetFont();
    const BadgeLook look = badge_look(big, small, newer->version, column_w);
    // Room above for the fairies that hover over it.
    constexpr float kAbove = 56.0f;
    const ImVec2 saved = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(column_x + column_w - look.width, top + kAbove));
    badge_pos = ImGui::GetCursorScreenPos();
    badge_size = ImVec2(look.width, look.height);
    badge_on = true;
    // Keyboard and pad reach the card through this stand-in, in the page's own window (the
    // navigation does not cross to another window); the mouse is answered by the window over it.
    ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4(0, 0, 0, 0));   // the card shows its own focus
    if (ImGui::InvisibleButton("update.nav", badge_size, ImGuiButtonFlags_EnableNav)) update_popup_asked = true;
    ImGui::PopStyleColor();
    if (ImGui::IsItemFocused()) moves.own_mark();   // its white fill is the mark; no ring around it
    badge_focus = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
    ImGui::SetCursorPos(saved);
}

// A window of its own, made last so that it lies over the page and takes the
// clicks over all of its area; pressing it opens the card in a dialog.
void Launcher::Impl::update_badge_window(const LauncherTheme& th) {
    if (!badge_on) return;
    const auto newer = update::available();
    if (!newer || !prefs.check_updates) return;
    ImFont* big = title_font ? title_font : ImGui::GetFont();
    ImFont* small = small_font ? small_font : ImGui::GetFont();
    const BadgeLook look = badge_look(big, small, newer->version, badge_size.x);
    ImGui::SetNextWindowPos(badge_pos);
    ImGui::SetNextWindowSize(badge_size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const bool open = ImGui::Begin("###update_badge", nullptr,
                                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                                       ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoScrollWithMouse |
                                       ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    ImGui::PopStyleVar(2);
    if (open) {
        // Over the page even after a click on it brings the page's window to the front.
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
        const bool pressed = ImGui::InvisibleButton("update.badge", badge_size);
        if (pressed) update_popup_asked = true;
        const bool hovered = ImGui::IsItemHovered();
        const bool focused = badge_focus;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 at = badge_pos, end(at.x + look.width, at.y + look.height);
        const float radius = th.radius_lg;
        // A flat card in the accent colour, like the chosen button of the menus. Nothing is drawn
        // outside it: the window is cut at its edge, and a shadow there showed as a rectangle.
        const bool lit = hovered || focused;
        draw->AddRectFilled(at, end, u32(lit ? blend(th.accent, th.text, 0.9f) : th.accent), radius);
        // A four-point sparkle, a nod to the fairies.
        const ImU32 ink = u32(th.accent_text);
        const ImVec2 c(at.x + kBadgePadX + kBadgeIcon * 0.5f, at.y + look.height * 0.5f);
        const float breathe = 1.0f + 0.12f * std::sin(static_cast<float>(ImGui::GetTime()) * 2.2f);
        const float r = 13.0f * breathe, w = 4.0f * breathe;
        draw->AddQuadFilled(ImVec2(c.x, c.y - r), ImVec2(c.x + w, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - w, c.y), ink);
        draw->AddQuadFilled(ImVec2(c.x - r, c.y), ImVec2(c.x, c.y - w), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + w), ink);
        const float text_x = at.x + kBadgePadX + kBadgeIcon + kBadgeGap;
        draw->AddText(big, look.title_size, ImVec2(text_x, at.y + kBadgePadY), ink, look.title.c_str());
        LngColor soft = th.accent_text;
        soft.a = 0.78f;
        draw->AddText(small, small->FontSize, ImVec2(text_x, at.y + kBadgePadY + look.title_size + 3.0f),
                      u32(soft), look.line.c_str());
        // Over the page, so that the ones below the card are not hidden by its rows; not over a dialog.
        if (popups_open == 0) draw_fairies(ImGui::GetForegroundDrawList(), at, look.width, look.height);
    }
    ImGui::End();
    badge_on = false;   // the header places it again every frame
}

// The card of the menu, in a dialog of its own, from the corner notice.
void Launcher::Impl::update_notice(const LauncherTheme& th) {
    if (update_popup_asked) {
        ImGui::OpenPopup("###update");
        update_popup_asked = false;
        update_popup_open = true;
    }
    if (!update_popup_open && !ImGui::IsPopupOpen("###update")) return;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0, 0, 0, 0));
    const bool open = ImGui::BeginPopupModal("###update", nullptr,
                                             ImGuiWindowFlags_NoTitleBar |
                                                 ImGuiWindowFlags_AlwaysAutoResize |
                                                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
    if (!open) {
        update_popup_open = false;
        return;
    }
    const bool appearing = ImGui::IsWindowAppearing();
    if (appearing) {
        ImGui::SetKeyboardFocusHere();
        ImGui::SetNavCursorVisible(true);
    }
    const float width = std::min(400.0f, ImGui::GetIO().DisplaySize.x - 40.0f);
    update_card(th, ImGui::GetCursorScreenPos(), width, false, true);
    // Escape or B closes it, but not while a download or installation is under way.
    const bool working = updater.busy() || update_restarting;
    bool close = !update_popup_open || !prefs.check_updates || !update::available();
    close |= !appearing && !working &&
             (ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
              ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false));
    if (close) {
        ImGui::CloseCurrentPopup();
        update_popup_open = false;
        ImGui::SetNavCursorVisible(true);   // show where the focus went back to
    }
    ImGui::EndPopup();
}

void Launcher::Impl::step_across(ImGuiKey arrow, ImGuiKey dpad, const char* to) {
    if (!ImGui::IsItemFocused()) return;
    for (const ImGuiKey key : {arrow, dpad}) {
        if (ImGui::IsKeyPressed(key, false)) restore = to;
        ImGui::SetKeyOwner(key, ImGui::GetItemID());
    }
}

void Launcher::Impl::update_card(const LauncherTheme& th, ImVec2 at, float width, bool fairies,
                                bool popup) {
    // In the dialog the release stays even after "Not now" on the menu's card.
    const auto newer = popup ? update::available() : update::found();
    if (!newer || !prefs.check_updates) return;
    const update::Progress progress = updater.progress();
    // Installed: the new program takes over.
    if (progress.step == update::Step::Done && !update_restarting) {
        update_restarting = true;
        if (update::start_program(setup.install_root)) {
            SDL_Event close{};   // as the window's own close button
            close.type = SDL_QUIT;
            SDL_PushEvent(&close);
        }
    }
    const bool working = updater.busy() || update_restarting;
    // The buttons it had are gone: the focus goes to the card's first one.
    if (update_working && !working) restore = "update.get";
    update_working = working;
    const bool failed = !working && progress.step == update::Step::Failed;
    const bool cancellable = updater.busy() && progress.step != update::Step::Install;

    std::string title = tr("A new version is available", "Hay una versi\xC3\xB3n nueva");
    std::string line = "Pedestal " + newer->version;
    float done = -1.0f;   // the bar, 0 to 1; none below 0
    if (update_restarting) {
        title = tr("Installed", "Instalada");
        line = tr("Opening the new version. If it does not open, start Pedestal.exe.",
                  "Abriendo la versi\xC3\xB3n nueva. Si no se abre, inicia Pedestal.exe.");
    } else if (working && progress.step == update::Step::Download) {
        title = tr("Downloading", "Descargando") + std::string(" Pedestal ") + newer->version;
        char text[64];
        if (progress.total) {
            std::snprintf(text, sizeof(text), "%.1f / %.1f MB", progress.got / 1048576.0, progress.total / 1048576.0);
            done = std::min(1.0f, static_cast<float>(static_cast<double>(progress.got) / progress.total));
        } else {
            std::snprintf(text, sizeof(text), "%.1f MB", progress.got / 1048576.0);
        }
        line = text;
    } else if (working) {
        title = tr("Installing", "Instalando") + std::string(" Pedestal ") + newer->version;
        line = tr("Your saves and settings stay as they are.", "Tus partidas y ajustes no cambian.");
        done = 1.0f;
    } else if (failed) {
        title = tr("The update could not be installed", "No se pudo instalar la actualizaci\xC3\xB3n");
        line = tr("Detail: ", "Detalle: ") + progress.error;
    }

    ImFont* strong = strong_font ? strong_font : ImGui::GetFont();
    ImFont* small = small_font ? small_font : ImGui::GetFont();
    constexpr float kPad = 18.0f, kButton = 36.0f, kBar = 8.0f, kBetween = 10.0f;
    const float inner = width - kPad * 2.0f;
    const float title_h = strong->CalcTextSizeA(strong->FontSize, FLT_MAX, inner, title.c_str()).y;
    const float line_h = small->CalcTextSizeA(small->FontSize, FLT_MAX, inner, line.c_str()).y;
    const bool buttons = !working || cancellable;
    const float height = kPad * 2.0f + title_h + 6.0f + line_h + (done >= 0.0f ? 12.0f + kBar : 0.0f) +
                         (buttons ? 14.0f + kButton : 0.0f);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(at.x + width, at.y + height);
    draw->AddRectFilled(at, end, u32(th.panel), th.radius_lg);
    draw->AddRect(at, end, u32(th.accent), th.radius_lg, 0, 2.0f);
    draw->AddText(strong, strong->FontSize, ImVec2(at.x + kPad, at.y + kPad), u32(th.text), title.c_str(),
                  nullptr, inner);
    float y = at.y + kPad + title_h + 6.0f;
    draw->AddText(small, small->FontSize, ImVec2(at.x + kPad, y), u32(th.text_muted), line.c_str(), nullptr,
                  inner);
    if (done >= 0.0f) {
        y += line_h + 12.0f;
        LngColor empty = th.text;
        empty.a *= 0.15f;
        draw->AddRectFilled(ImVec2(at.x + kPad, y), ImVec2(at.x + kPad + inner, y + kBar), u32(empty), kBar * 0.5f);
        if (done > 0.0f) {
            draw->AddRectFilled(ImVec2(at.x + kPad, y), ImVec2(at.x + kPad + inner * done, y + kBar),
                                u32(th.accent), kBar * 0.5f);
        }
    }
    y = end.y - kPad - kButton;
    const float half = std::floor((inner - kBetween) * 0.5f);
    ImGui::SetCursorScreenPos(ImVec2(at.x + kPad, y));
    if (working) {
        if (cancellable) {
            if (pill(th, "update.cancel", tr("Cancel", "Cancelar"), false, inner, kButton)) {
                updater.cancel();
                restore = "update.get";
            }
        }
    } else {
        const char* get = failed ? tr("Try again", "Reintentar") : tr("Update", "Actualizar");
        if (pill(th, "update.get", get, true, half, kButton)) {
            // Only the package installs itself; elsewhere the page is opened.
            if (update::installable(setup.install_root) && !newer->url.empty()) {
                updater.start(*newer, setup.install_root);
                restore = "update.cancel";
            } else {
                SDL_OpenURL(update::kPage);
            }
        }
        if (!popup) step_across(ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft, play_focus());
        ImGui::SetCursorScreenPos(ImVec2(at.x + kPad + half + kBetween, y));
        if (failed) {
            if (pill(th, "update.page", tr("Downloads", "Descargas"), false, half, kButton)) {
                SDL_OpenURL(update::kPage);
            }
        } else if (pill(th, "update.later", tr("Not now", "Ahora no"), false, half, kButton)) {
            if (popup) {
                update_popup_open = false;   // the corner notice stays
            } else {
                update::dismiss();
                restore = play_focus();
            }
        }
    }
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy(ImVec2(width, height));
    if (fairies) draw_fairies(draw, at, width, height);
}

// The game's four small fairies hovering above and below a box at `at`.
void Launcher::Impl::draw_fairies(ImDrawList* draw, ImVec2 at, float width, float height) {
    if (!fairy_picture) return;
    constexpr float kDot = 3.0f;
    for (int i = 0; i < fairy::kCount; ++i) {
        const fairy::Place place = fairy::hover(i, ImGui::GetTime(), width, height, kDot);
        const ImVec2 corner(std::floor(at.x + place.x), std::floor(at.y + place.y));
        for (int y = 0; y < fairy::kSide; ++y) {
            for (int x = 0; x < fairy::kSide; ++x) {
                const std::uint8_t ink = fairy_picture->frames[place.frame][y * fairy::kSide + x];
                if (!ink) continue;
                const std::uint32_t c = fairy_picture->palettes[i][ink];
                const ImVec2 a(corner.x + x * kDot, corner.y + y * kDot);
                draw->AddRectFilled(a, ImVec2(a.x + kDot, a.y + kDot),
                                    IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, 255));
            }
        }
    }
}

// ---- local play -----------------------------------------------------------------

// A seat's colour, whoever sits there: P1 green, P2 red, P3 blue, P4 purple.
LngColor seat_colour(int seat, bool light) {
    static const LngColor kDark[4] = {rgb(104, 214, 134), rgb(242, 112, 104),
                                      rgb(110, 172, 248), rgb(196, 138, 244)};
    static const LngColor kLight[4] = {rgb(28, 122, 62), rgb(188, 42, 42), rgb(34, 92, 188),
                                       rgb(120, 52, 176)};
    return (light ? kLight : kDark)[seat & 3];
}

// The cards of the original-looking pages are navy in either theme, like its
// file bars (fs_crystal.h).
LauncherTheme navy_theme(const LauncherTheme& th) {
    LauncherTheme navy = th;
    navy.panel = rgb(24, 40, 150);
    navy.background = rgb(10, 22, 95);
    navy.text = rgb(255, 255, 255);
    navy.text_muted = rgb(184, 204, 255);
    navy.control = rgb(40, 62, 180);
    navy.control_hovered = rgb(56, 84, 205);
    navy.border = rgb(130, 160, 255);
    navy.accent = rgb(214, 88, 58);
    navy.accent_text = rgb(255, 255, 255);
    navy.good = rgb(127, 224, 176);   // the dark theme's, for the light theme too
    navy.warn = rgb(242, 192, 96);
    return navy;
}

// The character-select page: a column for each of the four players.
void Launcher::Impl::local_page(LauncherModel* m, const LauncherTheme& th) {
    SlotPanel& panel = files(m);
    LocalPlan& plan = panel.local();
    const auto& slots = panel.slots();
    const std::vector<LocalPad> pads = local_pads();
    const bool light = prefs.theme == ui::Theme::Light;
    ImFont* strong = strong_font ? strong_font : ImGui::GetFont();
    ImFont* small = small_font ? small_font : ImGui::GetFont();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float width = ImGui::GetContentRegionAvail().x;
    const float page_h = ImGui::GetContentRegionAvail().y;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.0f, 4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f, 6.0f));

    // The columns take the height the rest leaves, up to a size; on a tall
    // window the whole page stands in the middle.
    constexpr float kBar = 36.0f;
    const float kHead =
        crystal::ribbon_size(title_font ? title_font : ImGui::GetFont(), "Elige jugador").y + 8.0f;
    const ImVec2 page = ImGui::GetCursorScreenPos();   // the file panel's room
    const float around = kHead + kBar + 20.0f;
    const float card_h = std::clamp(page_h - around, 270.0f, 560.0f);
    const float spare = std::max(page_h - around - card_h, 0.0f);
    if (spare > 1.0f) ImGui::Dummy(ImVec2(0.0f, std::floor(spare * 0.4f)));
    const ImVec2 head = ImGui::GetCursorScreenPos();
    // The title and the line below the columns sit over the picture behind the
    // page: each gets a near-opaque backing so the Links do not cross the words.
    LngColor backing = th.background;
    backing.a = 0.9f;
    {
        ImFont* face = title_font ? title_font : ImGui::GetFont();
        crystal::ribbon(draw, head, face, tr("Choose your player", "Elige jugador"));
    }
    ImGui::SetCursorScreenPos(head);
    ImGui::Dummy(ImVec2(width, kHead));

    select::Used used{};
    for (int i = 0; i < save::kFileCount; ++i) used[i] = slots[i].used;
    // Who plays is who has joined.
    plan.by_join = true;
    select::Outcome outcome = local_input(pads, used);

    // A .sav that cannot be read leaves every player a guest, and the session
    // would end with an error; the files page says why.
    const bool folder_ok = panel.folder_problem().empty();
    const std::uint64_t now = SDL_GetTicks64();
    int ready = ready_players(plan.joined);
    plan.players = ready ? ready : 2;
    plan.keyboard = keyboard_seat(plan.joined);
    const bool startable = !panel.broken() && folder_ok &&
                           select::can_start(choosing, plan.joined, pads) &&
                           valid_local_plan(plan, slots);
    // A panel over the columns holds the start.
    const bool panel_open = managing.screen != manage::Screen::Closed;
    const int left =
        leave_at >= 0.0 ? -1 : select::countdown(choosing, startable && !panel_open, now);

    // The keys the game reads, as keybinds.ini gives them to the launcher.
    const char* keys_bound[controls::kInputs];
    for (int b = 0; b < controls::kInputs; ++b) keys_bound[b] = m->binds[0][b];
    activity.watch(keys_bound, controls::kInputs);
    const bool key_lit = activity.keyboard(SDL_GetKeyboardState(nullptr), now);
    const auto at = resolve(plan.joined, pads);

    std::array<select::Column, kPadPlayers> columns;
    for (int p = 0; p < kPadPlayers; ++p) {
        select::Column& c = columns[p];
        c.colour = seat_colour(p, false);   // on navy, the bright set
        const Device device = plan.joined[p].device;
        c.joined = device != Device::None;
        if (!c.joined) continue;
        c.ready = choosing.ready[p];
        c.keyboard = device == Device::Keyboard;
        c.connected = device == Device::Pad && at[p] >= 0 && at[p] < static_cast<int>(pads.size());
        const int file = plan.file[p];
        c.file = file == kGuestFile || !used[file]
                     ? std::string(tr("Guest", "Invitado"))
                     : std::to_string(file + 1) + ". " + slots[file].name;
        if (c.keyboard) {
            c.device = tr("Keyboard", "Teclado");
            c.lit = key_lit;
        } else if (c.connected) {
            const LocalPad& pad = pads[at[p]];
            c.device = pad.name;
            c.lit = activity.pad(pad.instance, SDL_GameControllerFromInstanceID(pad.instance), now);
            c.identifying = panel.pad_held(pad, SDL_CONTROLLER_BUTTON_BACK);
        } else {
            c.device = tr("Controller not connected", "Mando sin conectar");
        }
    }

    const LauncherTheme navy = navy_theme(th);
    const ImVec2 cards = ImGui::GetCursorScreenPos();
    const select::Look look{navy, card_font ? card_font : ImGui::GetFont(), strong, small,
                            plan.keyboard < 0, panel_open};
    const select::Click click = select::draw_columns(look, columns, sprites, cards,
                                                     ImVec2(width, card_h), now, left);
    if (managing.screen != manage::Screen::Closed) {
        // The columns stay faint behind it.
        LngColor veil = th.background;
        veil.a = 0.55f;
        draw->AddRectFilled(cards, ImVec2(cards.x + width, cards.y + card_h), u32(veil), th.radius_lg);
        const manage::Flags made = used_flags(), open_to = writable_flags();
        const manage::View view{navy, card_font ? card_font : ImGui::GetFont(), strong, small,
                                seat_colour(managing.seat, false), made, open_to, panel.error(),
                                managing.seat == plan.keyboard};
        const int picked =
            manage::draw_panel(view, managing, page, ImVec2(width, page_h));
        if (picked >= 0) write_file(manage::click(managing, picked, made, open_to));
    }
    ImGui::SetCursorScreenPos(cards);
    ImGui::Dummy(ImVec2(width, card_h + 4.0f));
    if (click.action != select::Action::None && leave_at < 0.0) {
        const int pad = click.action == select::Action::Join ? -1 : click.seat;
        act(pads, used, click.action, pad < 0 ? -1 : click.seat, -1);
    }
    // Left to its own pace, the launcher would show a step of the walk or of the
    // count early or late; not while minimized, where no one sees them.
    const std::uint64_t change = sprites.until_change(now);
    if (left >= 0 || (change && change <= 34)) {
        SDL_Window* window = SDL_GL_GetCurrentWindow();
        if (window && !(SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) motion::wake_loop();
    }

    // The files, and whatever the players should know before starting.
    std::string status;
    LngColor ink = th.warn;
    const auto add = [&](const std::string& line) {
        status += status.empty() ? line : "\n" + line;
    };
    if (panel.broken()) {
        add(tr("The save file cannot be read, so local play cannot start.",
               "El guardado no se puede leer: el juego local no puede empezar."));
    }
    // Progress would be lost from the first minute: say where and why, before.
    if (!folder_ok) {
        add(tr("Progress cannot be saved: ", "No se puede guardar el progreso: ") +
            panel.folder_problem());
    }
    ready = ready_players(plan.joined);
    if (!ready) {
        int gap = -1;
        bool after = false;
        for (int p = 0; p < kLocalMaxPlayers; ++p) {
            if (plan.joined[p].device == Device::None) {
                if (gap < 0) gap = p;
            } else if (gap >= 0) {
                after = true;
            }
        }
        if (after) {
            add("P" + std::to_string(gap + 1) + tr(" is free: somebody has to take it.",
                                                   " est\xC3\xA1 libre: alguien tiene que ocuparlo."));
        }
    }
    const int missing = missing_seat(plan.joined, pads);
    if (missing >= 0) {
        add("P" + std::to_string(missing + 1) +
            tr(": controller not connected. Connect it, or press Y (Delete on the keyboard) to take the player out.",
               ": mando sin conectar. Con\xC3\xA9\x63talo o pulsa Y (Supr en el teclado) para sacar al jugador."));
    }
    // Measured 19 Nov 2026 (docs/DESIGN.md section 11): four GBAs in 16:9 need
    // about as much time per frame as the GBA gives.
    if (plan.wide && ready == 4) {
        add(tr("4 players in 16:9 may run below full speed.",
               "4 jugadores en 16:9 pueden ir por debajo de la velocidad completa."));
    }
    if (status.empty()) {
        ink = th.text_muted;
        add(tr("The game starts when 2 or more players are all ready. X creates, renames and erases save "
               "files. A guest's progress is not saved.",
               "Empieza cuando 2 o m\xC3\xA1s jugadores est\xC3\xA9n listos. X crea, renombra y borra partidas. "
               "Lo de un invitado no se guarda."));
    }

    const ImVec2 bar = ImGui::GetCursorScreenPos();
    const float room = width - 12.0f;
    const float tall =
        small->CalcTextSizeA(small->FontSize, FLT_MAX, room, status.c_str()).y;
    const float top = bar.y + std::max((kBar - tall) * 0.5f, 0.0f);
    float longest = 0.0f;   // the plate hugs the words, as the title's does
    {
        size_t from = 0;
        while (from <= status.size()) {
            const size_t to = std::min(status.find('\n', from), status.size());
            const std::string line = status.substr(from, to - from);
            longest = std::max(longest, small->CalcTextSizeA(small->FontSize, FLT_MAX, room,
                                                             line.c_str()).x);
            from = to + 1;
        }
    }
    draw->AddRectFilled(ImVec2(bar.x, top - 4.0f),
                        ImVec2(bar.x + std::min(longest + 18.0f, width), top + tall + 4.0f),
                        u32(backing), th.radius_sm);
    draw->AddText(small, small->FontSize, ImVec2(bar.x + 6.0f, top), u32(ink), status.c_str(),
                  nullptr, room);
    ImGui::SetCursorScreenPos(bar);
    ImGui::Dummy(ImVec2(width, std::max(kBar, tall)));
    ImGui::PopStyleVar(2);

    if (leave_at >= 0.0) return;   // the game is on its way
    if (left == 0) {
        result.local = plan;
        if (window::handle()) leave_at = ImGui::GetTime();
        else start(m, Pick::Local, -1);
    } else if (outcome == select::Outcome::ToMenu) {
        go_back(m);
    }
}

select::Outcome Launcher::Impl::act(const std::vector<LocalPad>& pads, const select::Used& used,
                                    select::Action action, int seat, int pad) {
    LocalPlan& plan = panel->local();
    if (action == select::Action::Join) {
        const int at = pad >= 0 ? join_pad(plan.joined, pads, pad) : join_keyboard(plan.joined);
        if (at < 0) return select::Outcome::None;
        select::settle(plan.file, plan.joined, used, at);
        choosing.ready[at] = false;
        if (pad >= 0) {
            if (SDL_GameController* c = SDL_GameControllerFromInstanceID(pads[pad].instance)) {
                SDL_GameControllerRumble(c, 0x9000, 0x9000, 250);
            }
        }
        return select::Outcome::None;
    }
    if (action == select::Action::Manage) {
        // For a player still choosing: the panel acts on the file in their column.
        if (seat >= 0 && plan.joined[seat].device != Device::None && !choosing.ready[seat]) {
            const auto& slots = panel->slots();
            const int file = plan.file[seat];
            const bool real = file != kGuestFile && slots[file].used;
            panel->reload();   // and forgets an old error
            manage::open(managing, seat, real ? file : kGuestFile,
                         real ? std::string_view(slots[file].name) : std::string_view());
        }
        return select::Outcome::None;
    }
    if (action == select::Action::Drop) {
        select::drop_missing(choosing, plan.joined, pads);
        return select::Outcome::None;
    }
    return select::apply(choosing, plan.joined, plan.file, used, seat, action);
}

select::Outcome Launcher::Impl::local_input(const std::vector<LocalPad>& pads,
                                            const select::Used& used) {
    SlotPanel& panel = *this->panel;
    LocalPlan& plan = panel.local();
    const int frame = ImGui::GetFrameCount();
    const bool fresh = frame != local_frame + 1;
    local_frame = frame;
    // Each device acts on its own column, so Dear ImGui moves no focus here.
    if (!local_nav) {
        ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_Manual, nullptr, 0);
        local_nav = true;
    }
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
    if (fresh) {
        pad_was.clear();
        choosing = {};
        managing = {};
    }
    select::Outcome outcome = select::Outcome::None;
    if (leave_at >= 0.0 || popups_open != 0) return outcome;   // nobody changes
    // A panel whose player's controller has gone closes; nothing is written.
    if (managing.screen != manage::Screen::Closed &&
        (plan.joined[managing.seat].device == Device::None ||
         (plan.joined[managing.seat].device == Device::Pad &&
          resolve(plan.joined, pads)[managing.seat] < 0))) {
        managing = {};
    }
    const auto take = [&](unsigned pressed, int seat, int pad) {
        // With the panel open only its player's device does anything.
        if (managing.screen != manage::Screen::Closed) {
            if (seat == managing.seat) {
                write_file(manage::press(managing, pressed, used_flags(), writable_flags()));
            }
            return;
        }
        const bool joined = seat >= 0;
        const select::Action action = select::action_for(pressed, joined);
        if (action == select::Action::None) return;
        const select::Outcome one = act(pads, used, action, seat, pad);
        if (one != select::Outcome::None) outcome = one;
    };
    constexpr int kTilt = 16000;
    for (int i = 0; i < static_cast<int>(pads.size()); ++i) {
        const LocalPad& pad = pads[i];
        unsigned held = 0;
        const auto down = [&](int button) { return panel.pad_held(pad, button); };
        if (down(SDL_CONTROLLER_BUTTON_A)) held |= select::kConfirm;
        if (down(SDL_CONTROLLER_BUTTON_START)) held |= select::kConfirm | select::kStart;
        if (down(SDL_CONTROLLER_BUTTON_B)) held |= select::kCancel;
        if (down(SDL_CONTROLLER_BUTTON_X)) held |= select::kManage;
        if (down(SDL_CONTROLLER_BUTTON_Y)) held |= select::kDrop;
        SDL_GameController* c = SDL_GameControllerFromInstanceID(pad.instance);
        const int tilt = c ? SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY) : 0;
        if (down(SDL_CONTROLLER_BUTTON_DPAD_UP) || tilt < -kTilt) held |= select::kUp;
        if (down(SDL_CONTROLLER_BUTTON_DPAD_DOWN) || tilt > kTilt) held |= select::kDown;
        const int side = c ? SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX) : 0;
        if (down(SDL_CONTROLLER_BUTTON_DPAD_LEFT) || side < -kTilt) held |= select::kLeft;
        if (down(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || side > kTilt) held |= select::kRight;
        const unsigned pressed = select::pressed(pad_was, pad.instance, held);
        if (pressed) {
            nav_device = controls::family_of(pad.type);
            take(pressed, seat_of(plan.joined, pads, i), i);
        }
    }
    if (!fresh && !io.WantTextInput && !io.KeyAlt) {
        const auto key = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
        unsigned pressed = 0;
        if (key(ImGuiKey_Enter) || key(ImGuiKey_KeypadEnter)) pressed |= select::kConfirm;
        const bool panel_open = managing.screen != manage::Screen::Closed;
        if (key(ImGuiKey_Escape)) pressed |= panel_open ? select::kLeave : select::kCancel;
        if (panel_open && key(ImGuiKey_Backspace)) {
            pressed |= managing.screen == manage::Screen::Name ? select::kErase : select::kCancel;
        }
        if (key(ImGuiKey_UpArrow)) pressed |= select::kUp;
        if (key(ImGuiKey_DownArrow)) pressed |= select::kDown;
        if (key(ImGuiKey_LeftArrow)) pressed |= select::kLeft;
        if (key(ImGuiKey_RightArrow)) pressed |= select::kRight;
        if (key(ImGuiKey_X)) pressed |= select::kManage;
        if (key(ImGuiKey_Delete)) pressed |= select::kDrop;
        // Letters typed for a name go first: Enter after them accepts.
        if (managing.screen == manage::Screen::Name && managing.seat == keyboard_seat(plan.joined)) {
            SDL_StartTextInput();
            for (const ImWchar c : io.InputQueueCharacters) {
                char utf8[5] = {};
                ImTextCharToUtf8(utf8, c);
                manage::type(managing, utf8);
            }
        }
        if (pressed) take(pressed, keyboard_seat(plan.joined), -1);
    }
    return outcome;
}

manage::Flags Launcher::Impl::used_flags() const {
    manage::Flags flags{};
    for (int file = 0; file < save::kFileCount; ++file) flags[file] = panel->slots()[file].used;
    return flags;
}

manage::Flags Launcher::Impl::writable_flags() const {
    manage::Flags flags{};
    for (int file = 0; file < save::kFileCount; ++file) flags[file] = panel->writable(file);
    return flags;
}

void Launcher::Impl::write_file(const manage::Request& request) {
    using Kind = manage::Request::Kind;
    if (request.kind == Kind::None) return;
    LocalPlan& plan = panel->local();
    const int seat = managing.seat;
    bool ok = false;
    if (request.kind == Kind::Create) {
        ok = panel->create_file(request.file, request.name);
        if (ok) {
            // Nobody else is left pointing at it; its maker plays it.
            for (int& file : plan.file) {
                if (file == request.file) file = kGuestFile;
            }
            plan.file[seat] = request.file;
        }
    } else if (request.kind == Kind::Rename) {
        ok = panel->rename_file(request.file, request.name);
    } else {
        ok = panel->erase_file(request.file);   // its player becomes a guest
    }
    if (!ok) std::fprintf(stderr, "[fsr] save file not changed: %s\n", panel->error().c_str());
    manage::done(managing, ok);
}

void Launcher::Impl::release_nav() {
    if (!local_nav) return;
    // The press that left the page has to be let go first: Dear ImGui would
    // read it as a new one, and a B would go on to ask about quitting. Any button
    // or trigger: a shoulder just given to L or R would change the category.
    for (const LocalPad& pad : local_pads()) {
        SDL_GameController* c = SDL_GameControllerFromInstanceID(pad.instance);
        if (!c) continue;
        for (int button = 0; button < SDL_CONTROLLER_BUTTON_MAX; ++button) {
            if (SDL_GameControllerGetButton(c, static_cast<SDL_GameControllerButton>(button))) return;
        }
        for (const SDL_GameControllerAxis axis :
             {SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT}) {
            if (SDL_GameControllerGetAxis(c, axis) > 8000) return;
        }
    }
    local_nav = false;
    ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_AutoFirst);
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::SetNavCursorVisible(true);   // the page arrived at shows its focus
}

void Launcher::Impl::file_page(LauncherModel* m, const LauncherTheme& th) {
    const bool play = single_offered();
    heading(th, play ? tr("Choose a file", "Elige un archivo")
                     : tr("Save files", "Partidas guardadas"), true);
    if (!play) {
        note(th, nullptr, th.text_muted,
             tr("Create, rename and erase the files local play uses.",
                "Crea, renombra y borra las partidas del multijugador local."));
    }
    const int slot = files(m).draw_files(play);
    if (slot >= 0 && slot < save::kSlotCount) start(m, Pick::Slot, slot);
}

void Launcher::Impl::stock_page(LauncherModel* m, const LauncherTheme& th, const char* title,
                                const char* const* panels) {
    heading(th, title);
    for (; *panels; ++panels) {
        const LauncherPanel* p = launcher_panel_find(*panels);
        if (p && launcher_panel_available(p, m)) p->draw(m, &th);
    }
}

// The ROM the game needs, what became of the one chosen, and the way on to
// local play.
// A column in the middle of the page, under the ribbon. Returns its width.
float Launcher::Impl::open_column(const char* title) {
    const float room = ImGui::GetContentRegionAvail().x;
    const float width = std::min(room, 940.0f);
    ImGui::Indent(std::max(std::floor((room - width) * 0.5f), 1.0f));
    ImFont* face = title_font ? title_font : ImGui::GetFont();
    const ImVec2 head = ImGui::GetCursorScreenPos();
    crystal::ribbon(ImGui::GetWindowDrawList(), head, face, title);
    ImGui::Dummy(ImVec2(width, crystal::ribbon_size(face, title).y + 6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);
    return width;
}

void Launcher::Impl::close_column() {
    ImGui::PopStyleVar();
    ImGui::Unindent();
}

// The four Links on their road: running to the right while the game is made,
// else waiting. The road's marks go back under them.
void Launcher::Impl::runners(ImVec2 at, ImVec2 size, const LauncherTheme& navy, bool running) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(at.x + size.x, at.y + size.y);
    // The road is the top of its card, and takes its round corners.
    draw->AddRectFilled(at, end, u32(navy.background), 16.0f, ImDrawFlags_RoundCornersTop);
    const float ground = end.y - 22.0f;
    const double now = ImGui::GetTime();
    draw->PushClipRect(at, end, true);
    draw->AddRectFilled(ImVec2(at.x, ground), end, IM_COL32(8, 14, 62, 255));
    draw->AddLine(ImVec2(at.x, ground), ImVec2(end.x, ground), u32(navy.border), 2.0f);
    const float shift = running ? static_cast<float>(std::fmod(now * 190.0, 64.0)) : 0.0f;
    for (float x = at.x - shift; x < end.x; x += 64.0f) {
        draw->AddRectFilled(ImVec2(x, ground + 9.0f), ImVec2(x + 26.0f, ground + 12.0f),
                            IM_COL32(130, 160, 255, 90), 1.5f);
    }
    constexpr float kDot = 3.0f, kApart = 96.0f, kPace = 150.0f;
    const float wide = sprites.runner_width(kDot);
    if (wide > 0.0f) {
        const std::uint64_t ms = SDL_GetTicks64();
        const float loop = size.x + kApart * 3.0f + wide;
        // How far along the first stretch the four stand evenly about the middle.
        const float middle = size.x * 0.5f + wide * 0.5f - kApart * 1.5f;
        if (party_at == -2.0) {   // asked for: the moment their run brings them there
            float ahead = std::fmod(middle - static_cast<float>(std::fmod(now * kPace, loop)), loop);
            if (ahead < 0.0f) ahead += loop;
            party_at = now + ahead / kPace;
        }
        const bool arrived = party_at >= 0.0 && now >= party_at;
        for (int seat = 0; seat < 4; ++seat) {
            const float back = kApart * static_cast<float>(seat);
            float x = at.x + size.x * 0.5f + kApart * 1.5f - back - wide * 0.5f;
            if (arrived) {
                x = at.x - wide + middle + static_cast<float>(3 - seat) * kApart;
            } else if (running) {
                x = at.x - wide +
                    static_cast<float>(std::fmod(now * kPace + (3 - seat) * kApart, loop));
            }
            draw->AddEllipseFilled(ImVec2(x + wide * 0.5f, ground + 1.0f), ImVec2(wide * 0.34f, 4.0f),
                                   IM_COL32(0, 0, 0, 90));
            if (arrived) {
                sprites.draw_hero(draw, seat, sprites.runner_origin(std::floor(x), ground, kDot), kDot,
                                  now - party_at);
            } else {
                sprites.draw_runner(draw, seat, std::floor(x), ground, kDot, running ? ms : 0);
            }
        }
    }
    draw->PopClipRect();
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    if (running && window && !(SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) motion::wake_loop();
}

void Launcher::Impl::game_files(LauncherModel* m, const LauncherTheme& th) {
    const std::string rom = m->rom_present ? m->rom_full : "";
    const bool accepted = launcher_model_rom_verified(m);
    const bool ready = playable(m);
    // A file just chosen and accepted: the next press goes on.
    if (rom_page_seen && rom != shown_rom) {
        details_copied = false;
        if (ready) restore = "files.continue";
    }
    rom_page_seen = true;
    shown_rom = rom;
    if (ready) notice.clear();
    // Option B: the accepted ROM leads straight to the preparation, in this window.
    if (prepare_mode() && ready && accepted && !preparing() && !prepared() &&
        setup.fixed_slot < 0 && restore == "files.continue") {
        enter_prepare(m);
        return;
    }

    const LauncherTheme navy = navy_theme(th);
    ImFont* strong = strong_font ? strong_font : ImGui::GetFont();
    ImFont* small = small_font ? small_font : ImGui::GetFont();
    ImFont* plain = ImGui::GetFont();
    const float width = open_column(tr("Game files", "Archivos del juego"));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    constexpr float kPad = 24.0f, kButton = 44.0f;
    const float wrap = width - kPad * 2.0f;
    // A line of text centred in the card, wrapped where it must be.
    const auto centred = [&](ImFont* font, float x, float& y, const LngColor& c, const char* words) {
        const ImVec2 sz = font->CalcTextSizeA(font->FontSize, FLT_MAX, wrap, words);
        draw->AddText(font, font->FontSize, ImVec2(std::floor(x + (width - sz.x) * 0.5f), y), u32(c),
                      words, nullptr, wrap);
        y += sz.y + 6.0f;
    };
    const auto height_of = [&](ImFont* font, const char* words) {
        return font->CalcTextSizeA(font->FontSize, FLT_MAX, wrap, words).y + 6.0f;
    };

    // ---- the chosen file -----------------------------------------------------
    bool browse = false;
    const bool rejected = m->rom_present && !accepted;
    {
        const char* title = nullptr;
        std::string detail;
        if (!m->rom_present) {
            title = tr("Choose your game ROM", "Elige la ROM de tu juego");
            detail = tr("The .gba file of A Link to the Past & Four Swords, USA version.",
                        "El archivo .gba de A Link to the Past & Four Swords, versión de EE. UU.");
        } else if (accepted) {
            title = tr("ROM accepted", "ROM aceptada");
            detail = m->rom_file;
        } else {
            title = tr("ROM not accepted", "ROM no aceptada");
            detail = m->rom_file;
            detail += "\n";
            if (m->rom_verdict == LNG_ROM_ARCHIVE) {
                detail += tr("It is a compressed archive. Extract it, then choose the .gba file "
                             "inside.",
                             "Es un archivo comprimido. Descomprímelo y elige el .gba que "
                             "contiene.");
            } else if (m->rom_verdict == LNG_ROM_UNREADABLE) {
                detail += tr("The file could not be read: it may have been moved or deleted, or "
                             "be empty.",
                             "No se pudo leer: puede que se haya movido o borrado, o que esté "
                             "vacío.");
            } else {
                detail += tr("It does not match the ROM needed: it may be another game, region or "
                             "revision, a modified or translated version, or a bad copy.",
                             "No coincide con la ROM necesaria: puede ser otro juego, región o "
                             "revisión, una versión modificada o traducida, o una mala copia.");
            }
        }
        const LngColor& state = accepted ? navy.good : rejected ? navy.warn : navy.border;
        const char* yours = tr("Use a copy of your own cartridge. It is read where it is, never copied.",
                               "Usa una copia de tu propio cartucho. Se lee donde está; no se copia.");
        constexpr float kIcon = 96.0f;
        const float height = kPad + kIcon + 14.0f + height_of(strong, title) +
                             height_of(plain, detail.c_str()) + kButton + 14.0f +
                             height_of(small, yours) + kPad * 0.5f;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const ImVec2 end(at.x + width, at.y + height);
        draw->AddRectFilled(at, end, u32(navy.panel), 16.0f);
        draw->AddRect(at, end, u32(state), 16.0f, 0, 2.0f);
        // A file with its corner folded, and on it an arrow, a tick or a mark.
        const float cx = at.x + width * 0.5f, top = at.y + kPad;
        const ImVec2 page_at(cx - 34.0f, top), page_end(cx + 34.0f, top + kIcon);
        constexpr float kFold = 20.0f;
        const ImVec2 outline[5] = {page_at, ImVec2(page_end.x - kFold, page_at.y),
                                   ImVec2(page_end.x, page_at.y + kFold), page_end,
                                   ImVec2(page_at.x, page_end.y)};
        draw->AddConvexPolyFilled(outline, 5, u32(navy.control));
        draw->AddPolyline(outline, 5, u32(state), ImDrawFlags_Closed, 2.5f);
        draw->AddTriangleFilled(outline[1], ImVec2(outline[1].x, outline[2].y), outline[2], u32(state));
        const ImVec2 c(cx, top + kIcon * 0.6f);
        if (accepted) {
            const ImVec2 tick[3] = {ImVec2(c.x - 16.0f, c.y), ImVec2(c.x - 5.0f, c.y + 12.0f),
                                    ImVec2(c.x + 17.0f, c.y - 12.0f)};
            draw->AddPolyline(tick, 3, u32(state), 0, 6.0f);
        } else if (rejected) {
            draw->AddRectFilled(ImVec2(c.x - 3.5f, c.y - 18.0f), ImVec2(c.x + 3.5f, c.y + 4.0f), u32(state), 3.0f);
            draw->AddCircleFilled(ImVec2(c.x, c.y + 14.0f), 4.5f, u32(state));
        } else {
            draw->AddRectFilled(ImVec2(c.x - 3.5f, c.y - 4.0f), ImVec2(c.x + 3.5f, c.y + 18.0f), u32(navy.text), 3.0f);
            draw->AddTriangleFilled(ImVec2(c.x - 14.0f, c.y - 2.0f), ImVec2(c.x, c.y - 18.0f),
                                    ImVec2(c.x + 14.0f, c.y - 2.0f), u32(navy.text));
        }
        float y = top + kIcon + 14.0f;
        centred(strong, at.x, y, accepted || rejected ? state : navy.text, title);
        centred(plain, at.x, y, navy.text, detail.c_str());

        const float main_w = 260.0f, copy_w = rejected ? 200.0f : 0.0f;
        const float row = main_w + (rejected ? copy_w + 10.0f : 0.0f);
        ImGui::SetCursorScreenPos(ImVec2(std::floor(at.x + (width - row) * 0.5f), y + 4.0f));
        const bool main_action = !accepted;
        ImGui::PushStyleColor(ImGuiCol_Button, vec(main_action ? navy.accent : navy.control));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, vec(main_action ? navy.accent : navy.control_hovered));
        ImGui::PushStyleColor(ImGuiCol_Text, vec(navy.text));
        focus_before("files.browse");
        browse = ImGui::Button(m->rom_present
                                   ? tr("Choose another ROM...###browse", "Elegir otra ROM...###browse")
                                   : tr("Choose ROM...###browse", "Elegir ROM...###browse"),
                               ImVec2(main_w, kButton));
        if (rejected) {
            ImGui::SameLine(0.0f, 10.0f);
            if (ImGui::Button(details_copied ? tr("Details copied###copy", "Datos copiados###copy")
                                             : tr("Copy details###copy", "Copiar datos###copy"),
                              ImVec2(copy_w, kButton))) {
                char report[2048];
                launcher_model_rom_report(m, report, sizeof(report));
                ImGui::SetClipboardText(report);
                details_copied = true;
            }
        }
        ImGui::PopStyleColor(3);
        y += kButton + 14.0f;
        centred(small, at.x, y, navy.text_muted, yours);
        ImGui::SetCursorScreenPos(at);
        ImGui::Dummy(ImVec2(width, height));
    }
    if (m->setup_error[0]) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        text(nullptr, th.warn, m->setup_error);
        ImGui::PopTextWrapPos();
    }
    // The reference build's BIOS row, as the stock panel draws it.
    if (m->has_bios) {
        const LauncherPanel* system = launcher_panel_find("system");
        if (system && launcher_panel_available(system, m)) system->draw(m, &th);
    }

    // ---- on to local play ----------------------------------------------------
    const bool local_offered = setup.fixed_slot < 0;   // --slot is one player
    const bool can_go_on = ready && local_offered;
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    focus_before("files.continue");
    ImGui::BeginDisabled(!can_go_on);
    ImGui::PushStyleColor(ImGuiCol_Button, vec(can_go_on ? navy.accent : navy.control));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, vec(can_go_on ? navy.accent : navy.control));
    ImGui::PushStyleColor(ImGuiCol_Text, vec(can_go_on ? navy.accent_text : navy.text_muted));
    ImGui::PushFont(strong);
    const bool to_prepare = prepare_mode() && !prepared();
    const bool go_on = ImGui::Button(
        to_prepare ? tr("Prepare the game  >###continue", "Preparar el juego  >###continue")
                   : tr("Continue to local multiplayer  >###continue",
                        "Continuar a multijugador local  >###continue"),
        ImVec2(width, 50.0f));
    ImGui::PopFont();
    ImGui::PopStyleColor(3);
    ImGui::EndDisabled();
    if (!local_offered) {
        text(small, th.text_muted,
             tr("Not available with --slot", "No disponible con --slot"));
    } else if (ready == false && accepted) {
        text(small, th.text_muted, tr("The GBA BIOS is still missing.", "Falta la BIOS de GBA."));
    }

    // The stock save row names a fixed file: offered only where that is the one
    // the game uses.
    bool original = false;
    if (accepted && m->saves_supported && m->sram_path) {
        std::error_code ec;
        const auto resolved = [&](const std::filesystem::path& p) {
            return std::filesystem::weakly_canonical(std::filesystem::absolute(p, ec), ec);
        };
        if (resolved(m->sram_path) == resolved(setup.save_path(rom)) && !ec) {
            focus_before("files.original");
            original = ImGui::Button(
                tr("Import or clear the save (original panel)###original",
                   "Importar o borrar la partida (panel original, en inglés)###original"));
        }
    }

    close_column();

    if (browse) {
        details_copied = false;
        launcher_backend_browse_rom(m, tr("Choose the game ROM (.gba)",
                                          "Elige la ROM del juego (.gba)"));
    } else if (go_on) {
        show_local(m, "local.files");
    } else if (original) {
        notice.clear();
        section = Section::OriginalFiles;
    }
}

// ---- preparing the game -----------------------------------------------------------

// Option B: the program holds no game. Its tools make it from the player's ROM; this
// page shows the steps and how many of the files are compiled.
void Launcher::Impl::prepare_page(LauncherModel* m, const LauncherTheme& th) {
    using prepare::Stage;
    prepare::Progress p;
    if (job) p = job->progress();
    if (p.stage == Stage::Failed && p.busy) {   // the lock was taken by another window meanwhile
        busy_other = true;
        job.reset();
        p = prepare::Progress();
    }
    const bool running = job && job->running();
    const bool finished = p.stage == Stage::Done;
    const bool failed = p.stage == Stage::Failed;
    const bool cancelled = p.stage == Stage::Cancelled;
    if (!running) cancel_asked = false;
    // A state that came about by itself: the keys and the pad follow it.
    if (p.stage != seen_stage) {
        if (failed || cancelled) restore = "prepare.retry";
        seen_stage = p.stage;
    }
    // Done: the four finish their run, turn and raise their swords.
    if (finished) {
        if (party_at == -1.0 && sprites.can_celebrate()) party_at = -2.0;
        motion::wake_loop();
    } else {
        party_at = -1.0;
    }

    const LauncherTheme navy = navy_theme(th);
    ImFont* strong = strong_font ? strong_font : ImGui::GetFont();
    ImFont* small = small_font ? small_font : ImGui::GetFont();
    ImFont* plain = ImGui::GetFont();
    ImFont* big = title_font ? title_font : strong;
    const float width = open_column(tr("Prepare the game", "Preparar el juego"));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    constexpr float kPad = 24.0f, kButton = 46.0f, kRoad = 148.0f;
    const float wrap = width - kPad * 2.0f;
    const auto centred = [&](ImFont* font, float x, float& y, const LngColor& c, const char* words) {
        const ImVec2 sz = font->CalcTextSizeA(font->FontSize, FLT_MAX, wrap, words);
        draw->AddText(font, font->FontSize, ImVec2(std::floor(x + (width - sz.x) * 0.5f), y), u32(c),
                      words, nullptr, wrap);
        y += sz.y + 6.0f;
    };
    const auto tall = [&](ImFont* font, const char* words) {
        return font->CalcTextSizeA(font->FontSize, FLT_MAX, wrap, words).y + 6.0f;
    };
    // A button of the column, centred on a row of `row` in all.
    const auto place = [&](float row) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::floor((width - row) * 0.5f));
    };
    const auto button = [&](const char* name, const char* label, float wide, bool main_one, bool enabled) {
        if (name) focus_before(name);
        ImGui::BeginDisabled(!enabled);
        ImGui::PushStyleColor(ImGuiCol_Button, vec(main_one ? navy.accent : navy.control));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, vec(main_one ? navy.accent : navy.control_hovered));
        ImGui::PushStyleColor(ImGuiCol_Text, vec(navy.text));
        ImGui::PushFont(strong);
        const bool hit = ImGui::Button(label, ImVec2(wide, kButton));
        ImGui::PopFont();
        ImGui::PopStyleColor(3);
        ImGui::EndDisabled();
        return hit;
    };

    if (busy_other) {
        const char* words = tr(
            "A preparation is already running in this folder (another Pedestal window). Wait for "
            "it to finish, or close that window, then press Check again.",
            "Ya hay una preparación en curso en esta carpeta (otra ventana de Pedestal). Espera a "
            "que termine, o cierra esa ventana, y pulsa Comprobar de nuevo.");
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float height = kRoad + kPad * 2.0f + tall(plain, words);
        draw->AddRectFilled(at, ImVec2(at.x + width, at.y + height), u32(navy.panel), 16.0f);
        runners(at, ImVec2(width, kRoad), navy, false);
        draw->AddRect(at, ImVec2(at.x + width, at.y + height), u32(navy.warn), 16.0f, 0, 2.0f);
        float y = at.y + kRoad + kPad;
        centred(plain, at.x, y, navy.warn, words);
        ImGui::Dummy(ImVec2(width, height + 8.0f));
        place(280.0f);
        if (button("prepare.again", tr("Check again###prepare.again", "Comprobar de nuevo###prepare.again"),
                   280.0f, true, true)) {
            busy_other = prepare::busy(setup.prepare_root);
            if (!busy_other) {
                if (prepared()) continue_at = ImGui::GetTime();
                else restore = "prepare.start";
            }
        }
        close_column();
        return;
    }

    const char* labels[4] = {tr("Checking", "Comprobar"), tr("Translating", "Traducir"),
                             tr("Compiling", "Compilar"), tr("Finishing", "Terminar")};
    const auto index_of = [](Stage s) {
        switch (s) {
            case Stage::Check: return 0;
            case Stage::Translate: return 1;
            case Stage::Compile: return 2;
            case Stage::Link:
            case Stage::Finish: return 3;
            case Stage::Done: return 4;
            default: return -1;
        }
    };
    const int current = index_of(failed ? p.failed_in : p.stage);
    const bool compiling_known = p.total > 0;

    // What the card says.
    const char* title = tr("Ready to prepare your game", "Todo listo para preparar tu juego");
    std::string words = tr(
        "Your ROM was accepted. The game is made on this PC, once, from your own ROM.",
        "Tu ROM fue aceptada. El juego se crea en este PC, una sola vez, a partir de tu propia ROM.");
    std::string note = tr(
        "It takes about 2 to 6 minutes and about 1 GB of free space. Your saves are not touched.",
        "Tarda de 2 a 6 minutos y necesita cerca de 1 GB libre. No se tocan tus partidas.");
    LngColor tint = navy.text;
    if (finished) {
        title = tr("Your game is ready!", "¡Tu juego está listo!");
        tint = navy.good;
        words = tr("All set. Your game is in this folder now.", "Todo listo. Tu juego ya está en esta carpeta.");
        note.clear();
    } else if (failed) {
        title = tr("The preparation stopped", "La preparación se detuvo");
        tint = navy.warn;
        words = tr("Your saves were not touched. You can try again; what was already done is kept.",
                   "No se tocaron tus partidas. Puedes reintentar; lo que ya estaba hecho se conserva.");
        note = p.error.size() > 260 ? p.error.substr(0, 260) + "..." : p.error;
        note += tr("\nDetails: prepare.log next to the program.",
                   "\nDetalles: prepare.log junto al programa.");
    } else if (cancelled) {
        title = tr("Preparation cancelled", "Preparación cancelada");
        words = tr("Your saves were not touched. Trying again continues where it left off.",
                   "No se tocaron tus partidas. Al reintentar continúa donde se quedó.");
        note.clear();
    } else if (job) {
        static const char* const english[5] = {"Checking the files", "Translating the ROM",
                                               "Compiling the game", "Linking and finishing", ""};
        static const char* const spanish[5] = {"Comprobando los archivos", "Traduciendo la ROM",
                                               "Compilando el juego", "Terminando", ""};
        const int step = std::clamp(current, 0, 3);
        title = cancel_asked ? tr("Cancelling...", "Cancelando...") : tr(english[step], spanish[step]);
        words = tr("Keep this window open until it is done.",
                   "Deja esta ventana abierta hasta que termine.");
        char line[128];
        const int sec = static_cast<int>(p.seconds);
        if (step == 2 && compiling_known) {
            std::snprintf(line, sizeof(line), tr("%d of %d files  ·  %d:%02d", "%d de %d archivos  ·  %d:%02d"),
                          p.done, p.total, sec / 60, sec % 60);
        } else {
            std::snprintf(line, sizeof(line), "%d:%02d", sec / 60, sec % 60);
        }
        note = line;
    } else if (!setup.prepare_note.empty()) {
        words = tr("The game prepared earlier cannot be used: it was damaged or does not match this "
                   "program. It will be made again.",
                   "El juego preparado antes no se puede usar: estaba dañado o no coincide con este "
                   "programa. Se creará de nuevo.");
        note = setup.prepare_note;
    }

    const bool steps = job != nullptr;
    constexpr float kSteps = 62.0f, kBar = 16.0f;
    const float height = kRoad + kPad + tall(big, title) + tall(plain, words.c_str()) +
                         (steps ? kBar + 18.0f + kSteps : 0.0f) +
                         (note.empty() ? 0.0f : tall(small, note.c_str())) + kPad * 0.6f;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 end(at.x + width, at.y + height);
    draw->AddRectFilled(at, end, u32(navy.panel), 16.0f);
    runners(at, ImVec2(width, kRoad), navy, running || finished);
    draw->AddRect(at, end, u32(failed ? navy.warn : navy.border), 16.0f, 0, 2.0f);
    float y = at.y + kRoad + kPad * 0.75f;
    centred(big, at.x, y, tint, title);
    centred(plain, at.x, y, navy.text, words.c_str());

    // The bar: a share of the whole job, the compiling step being nearly all of it.
    float fraction = 0.0f;
    switch (p.stage) {
        case Stage::Translate: fraction = 0.04f; break;
        case Stage::Compile:
            fraction = 0.08f + 0.84f * (p.total > 0 ? static_cast<float>(p.done) / p.total : 0.0f);
            break;
        case Stage::Link: fraction = 0.94f; break;
        case Stage::Finish: fraction = 0.98f; break;
        case Stage::Done: fraction = 1.0f; break;
        default:
            if ((failed || cancelled) && p.total > 0)
                fraction = 0.08f + 0.84f * static_cast<float>(p.done) / p.total;
            break;
    }
    if (steps) {
        y += 6.0f;
        const float shown = std::clamp(fraction, 0.0f, 1.0f);
        char percent[16];
        std::snprintf(percent, sizeof(percent), "%d%%", static_cast<int>(shown * 100.0f + 0.5f));
        const ImVec2 size = strong->CalcTextSizeA(strong->FontSize, FLT_MAX, 0.0f, percent);
        const ImVec2 a(at.x + kPad, y), b(end.x - kPad - 62.0f, y + kBar);
        draw->AddRectFilled(a, b, u32(navy.background), kBar * 0.5f);
        if (shown > 0.0f) {
            const ImVec2 full(a.x + std::max((b.x - a.x) * shown, kBar), b.y);
            draw->AddRectFilled(a, full, u32(failed ? navy.warn : navy.accent), kBar * 0.5f);
            draw->AddRectFilled(ImVec2(a.x + 6.0f, a.y + 3.0f), ImVec2(full.x - 6.0f, a.y + 6.0f),
                                IM_COL32(255, 255, 255, 70), 1.5f);
        }
        draw->AddText(strong, strong->FontSize,
                      ImVec2(end.x - kPad - size.x, y + (kBar - strong->FontSize) * 0.5f),
                      u32(navy.text), percent);
        y += kBar + 12.0f;

        // Four steps in a row, joined by a line.
        const float cell = (width - kPad * 2.0f) / 4.0f;
        for (int i = 0; i < 4; ++i) {
            const ImVec2 c(std::floor(at.x + kPad + cell * (static_cast<float>(i) + 0.5f)), y + 14.0f);
            const bool done_i = finished || current > i;
            const bool active_i = !done_i && current == i && !cancelled;
            const bool bad_i = failed && current == i;
            if (i < 3) {
                draw->AddLine(ImVec2(c.x + 20.0f, c.y), ImVec2(c.x + cell - 20.0f, c.y),
                              u32(done_i ? navy.good : navy.control_hovered), 3.0f);
            }
            if (done_i) {
                draw->AddCircleFilled(c, 13.0f, u32(navy.good));
                const ImVec2 tick[3] = {ImVec2(c.x - 6.0f, c.y), ImVec2(c.x - 2.0f, c.y + 5.0f),
                                        ImVec2(c.x + 6.5f, c.y - 5.0f)};
                draw->AddPolyline(tick, 3, u32(navy.panel), 0, 3.0f);
            } else {
                const LngColor& ring = bad_i ? navy.warn : active_i ? navy.text : navy.control_hovered;
                draw->AddCircleFilled(c, 13.0f, u32(active_i ? navy.accent : navy.background));
                draw->AddCircle(c, 13.0f, u32(ring), 0, 2.5f);
                char number[2] = {static_cast<char>('1' + i), 0};
                const ImVec2 n = small->CalcTextSizeA(small->FontSize, FLT_MAX, 0.0f, number);
                draw->AddText(small, small->FontSize, ImVec2(c.x - n.x * 0.5f, c.y - n.y * 0.5f),
                              u32(active_i ? navy.text : navy.text_muted), number);
            }
            const ImVec2 n = small->CalcTextSizeA(small->FontSize, FLT_MAX, 0.0f, labels[i]);
            draw->AddText(small, small->FontSize, ImVec2(std::floor(c.x - n.x * 0.5f), c.y + 20.0f),
                          u32(active_i || done_i ? navy.text : navy.text_muted), labels[i]);
        }
        y += kSteps;
    }
    if (!note.empty()) centred(small, at.x, y, failed ? navy.warn : navy.text_muted, note.c_str());
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy(ImVec2(width, height));
    ImGui::Dummy(ImVec2(0.0f, 6.0f));

    // ---- the buttons ----
    if (!job) {
        place(360.0f);
        if (button("prepare.start", tr("Prepare the game###prepare.start", "Preparar el juego###prepare.start"),
                   360.0f, true, true)) {
            start_prepare(m);
        }
    } else if (finished) {
        // Offered once the four stand with their swords up.
        const bool up = !sprites.can_celebrate() || (party_at >= 0.0 && ImGui::GetTime() >= party_at + 1.5);
        if (up) {
            if (!continue_offered) restore = "prepare.continue";
            continue_offered = true;
            place(260.0f);
            if (button("prepare.continue", tr("Continue###prepare.continue", "Continuar###prepare.continue"),
                       260.0f, true, continue_at < 0.0)) {
                continue_at = ImGui::GetTime();
            }
        }
    } else if (running) {
        place(200.0f);
        if (button("prepare.cancel", tr("Cancel###prepare.cancel", "Cancelar###prepare.cancel"), 200.0f,
                   false, !cancel_asked)) {
            cancel_asked = true;
            job->cancel();
        }
    } else if (failed || cancelled) {
        place(failed ? 470.0f : 260.0f);
        if (button("prepare.retry", tr("Try again###prepare.retry", "Reintentar###prepare.retry"), 260.0f,
                   true, true)) {
            start_prepare(m);
        }
        if (failed) {
            ImGui::SameLine(0.0f, 10.0f);
            if (button(nullptr, tr("Copy details###prepare.copy", "Copiar datos###prepare.copy"), 200.0f,
                       false, true)) {
                ImGui::SetClipboardText(p.error.c_str());
            }
        }
    }
    close_column();
}

// A choice among a few, drawn as buttons side by side.
bool Launcher::Impl::pill(const LauncherTheme& th, const char* name, const char* label,
                          bool active, float width, float height) {
    focus_before(name);
    ImGui::PushStyleColor(ImGuiCol_Button, vec(active ? th.accent : th.control));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                          vec(active ? th.accent : th.control_hovered));
    ImGui::PushStyleColor(ImGuiCol_Text, vec(active ? th.accent_text : th.text));
    ImGui::PushID(name);
    const bool pressed = ImGui::Button(label, ImVec2(width, height));
    ImGui::PopID();
    ImGui::PopStyleColor(3);
    return pressed;
}

// The keyboard picture and, under it, each key beside the GBA control it
// presses. The picture and the column titles stay at the top of the page while the
// list scrolls beneath, so the key of the row in focus is always in sight.
void Launcher::Impl::keyboard_assignments(LauncherModel* m, const LauncherTheme& th, float width) {
    ImFont* small = small_font ? small_font : ImGui::GetFont();
    ImFont* strong = strong_font ? strong_font : ImGui::GetFont();
    // The bindings as the launcher holds them, which are keybinds.ini's.
    const char* binds[controls::kInputs];
    for (int b = 0; b < controls::kInputs; ++b) binds[b] = m->binds[0][b];
    const bool listening = m->capturing && !m->capture_pad && !m->capture_assist &&
                           m->cfg_player == 0;

    ImGuiWindow* page = ImGui::GetCurrentWindow();
    const float view_top = page->InnerClipRect.Min.y;
    constexpr float kRow = 46.0f, kGap = 6.0f, kAbove = 8.0f;
    const float map_h =
        controls::keyboard_height(width, std::max(page->InnerClipRect.GetHeight() * 0.4f, 170.0f));
    const char* const change = tr("Choose a row to change its key.",
                                  "Elige una fila para cambiar su tecla.");
    const char* const whose = tr("The keys are for the player with the keyboard.",
                                 "Las teclas las usa quien tenga el teclado.");
    // Measured with the longest first line, so that the rows do not move.
    const char* const pressing = tr("Press a key. Esc cancels, Backspace leaves it without one.",
                                    "Pulsa una tecla. Esc cancela, Retroceso la deja sin tecla.");
    const float card_h = info_card(nullptr, th, ImVec2(), width, {pressing, whose}, th.text);
    const float pinned_h = map_h + kAbove + card_h;
    const ImVec2 flow = ImGui::GetCursorScreenPos();
    // They stay while the list reaches the bottom of the page and leave with it,
    // so that what follows has the whole page.
    const float list_end = flow.y + pinned_h + ImGui::GetStyle().ItemSpacing.y +
                           (controls::kInputs + 1) * (kRow + kGap);
    const float pin_y =
        std::max(flow.y, view_top + std::min(0.0f, list_end - page->InnerClipRect.Max.y));
    const float cover = pin_y + pinned_h + 4.0f;
    // Scrolls so that the row at `row_y`, newly in focus, shows under the picture
    // and the picture shows too, also on the way back from what follows the list.
    const auto reveal = [&](float row_y) {
        // How far the picture has left the page with the end of the list.
        const float gone = flow.y < view_top
                               ? std::max(page->InnerClipRect.Max.y - list_end, 0.0f)
                               : 0.0f;
        const float picture_end = std::max(flow.y + gone, view_top) + pinned_h + 4.0f;
        const float up = gone + std::max(picture_end - (row_y + gone), 0.0f);
        if (up > 0.5f) ImGui::SetScrollY(ImGui::GetScrollY() - up);
    };
    // Rows scrolled under the picture must not take the mouse through it.
    ImGui::SetCursorScreenPos(ImVec2(flow.x, pin_y));
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
    ImGui::InvisibleButton("##keyboard_cover", ImVec2(width, pinned_h));
    ImGui::PopItemFlag();
    ImGui::SetCursorScreenPos(flow);
    ImGui::Dummy(ImVec2(width, pinned_h));

    int focused = -1, hovered = -1;
    static const int order[controls::kInputs] = {4, 5, 6, 7, 8, 9, 0, 1, 2, 3};
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.0f, kGap));
    int unused = 0;
    for (const int b : order) {
        char name[16], key[64];
        std::snprintf(name, sizeof(name), "ctl.bind%d", b);
        const bool this_one = listening && m->capture_btn == b;
        const char* const value[] = {this_one ? tr("press a key...", "pulsa una tecla...")
                                              : controls::key_text(binds[b], key, sizeof(key))};
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (choice(th, name, controls::control_name(b), nullptr, value, 0, unused)) {
            m->cfg_player = 0;
            launcher_model_begin_capture(m, b);
        }
        // Not a row the picture lies over.
        if (ImGui::IsItemHovered() && ImGui::GetIO().MousePos.y >= cover) hovered = b;
        if (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible) {
            focused = b;
            // Arrows reached a row under the picture: bring it out, once.
            if (bind_in_view != b) reveal(at.y);
            bind_in_view = b;
        }
    }
    const ImVec2 more_at = ImGui::GetCursorScreenPos();
    if (choice(th, "ctl.more", tr("More keyboard options", "M\xC3\xA1s opciones del teclado"), nullptr,
               nullptr, 0, unused)) {
        // The stock page: assign all in turn, restore the defaults.
        launcher_model_open_config(m, 0);
    }
    if (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible) {
        if (bind_in_view != controls::kInputs) reveal(more_at.y);
        bind_in_view = controls::kInputs;
    } else if (focused < 0) {
        bind_in_view = -1;
    }
    ImGui::PopStyleVar();
    const ImVec2 after = ImGui::GetCursorScreenPos();

    // Drawn after the rows, so that it lies over those scrolled beneath it.
    ImDrawList* draw = ImGui::GetWindowDrawList();
    // Only while the page has gone up under it: at rest it would be a box of its
    // own, unlike the other categories.
    if (pin_y > flow.y + 0.5f) {
        draw->AddRectFilled(ImVec2(flow.x, pin_y), ImVec2(flow.x + width, pin_y + pinned_h),
                            u32(th.background));
    }
    const int in_focus = hovered >= 0 ? hovered : focused;
    const bool on_picture = controls::keyboard_map(
        th, small, binds, in_focus, listening ? m->capture_btn : -1, ImVec2(flow.x, pin_y), width,
        map_h);
    const char* caption =
        listening ? pressing
        : in_focus >= 0 && !on_picture
            ? tr("That assignment has no key on this picture.",
                 "Esa asignación no tiene una tecla en este dibujo.")
            : change;
    info_card(draw, th, ImVec2(flow.x, pin_y + map_h + kAbove), width, {caption, whose},
              listening ? th.warn : th.text);
    ImGui::SetCursorScreenPos(after);
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
}

// The picture of the pad with its rows, which wait for the button to press, and
// one to go back to the defaults.
void Launcher::Impl::pad_assignments(const LauncherTheme& th, controls::Device device) {
    const padbind::Family family = controls::pad_family(device);
    ImFont* small = small_font ? small_font : ImGui::GetFont();
    ImFont* strong = strong_font ? strong_font : ImGui::GetFont();
    const int chosen = controls::pad_map(th, small, strong, device, padbind::layout(family),
                                         pad_capture, true, [this] {
                                             // its accent outline is the mark
                                             if (ImGui::IsItemFocused()) moves.own_mark();
                                         });
    if (chosen >= 0) {
        pad_capture = chosen;
        pad_armed = false;
    }
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    int unused = 0;
    if (choice(th, "ctl.padreset", tr("Restore this controller's buttons", "Restablecer los botones de este mando"),
               nullptr, nullptr, 0, unused)) {
        pad_capture = -1;
        padbind::reset(family);
        std::string error;
        if (!padbind::save(&error)) std::fprintf(stderr, "[fsr] pad buttons not saved: %s\n", error.c_str());
    }
}

// Waits for a press on any controller the launcher has: the answer of the row
// that asked. Dear ImGui's own controller navigation is off meanwhile, so the
// press is not also a click on the row.
void Launcher::Impl::poll_pad_capture(padbind::Family family) {
    if (pad_capture < 0) return;
    if (!local_nav) {
        ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_Manual, nullptr, 0);
        local_nav = true;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        pad_capture = -1;
        return;
    }
    if (!panel) return;
    bool held = false;
    padbind::Part got = padbind::Part::None;
    for (const LocalPad& pad : local_pads()) {
        for (int button = 0; button < SDL_CONTROLLER_BUTTON_MAX; ++button) {
            if (!panel->pad_held(pad, button)) continue;
            held = true;
            const padbind::Part part = padbind::part_of_button(static_cast<SDL_GameControllerButton>(button));
            if (got == padbind::Part::None) got = part;
        }
        if (SDL_GameController* c = SDL_GameControllerFromInstanceID(pad.instance)) {
            for (const SDL_GameControllerAxis axis :
                 {SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT}) {
                if (SDL_GameControllerGetAxis(c, axis) < 20000) continue;
                held = true;
                if (got == padbind::Part::None) got = padbind::part_of_axis(axis);
            }
        }
    }
    if (!pad_armed) {
        pad_armed = !held;   // what began it is let go first
        return;
    }
    if (got == padbind::Part::None) return;
    padbind::assign(family, static_cast<padbind::Input>(pad_capture), got);
    std::string error;
    if (!padbind::save(&error)) std::fprintf(stderr, "[fsr] pad buttons not saved: %s\n", error.c_str());
    pad_capture = -1;
}

void Launcher::Impl::controls_page(LauncherModel* m, const LauncherTheme& th) {
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12.0f, 6.0f));

    const char* const devices[4] = {tr("Keyboard", "Teclado"), "Xbox", "Nintendo Switch",
                                    "PlayStation"};
    int device = static_cast<int>(map_device);
    if (choice(th, "ctl.keyboard", tr("Show", "Mostrar"),
               nullptr, devices, 4, device)) {
        launcher_model_cancel_capture(m);
        pad_capture = -1;
        map_device = static_cast<controls::Device>(device);
    }
    ImFont* small = small_font ? small_font : ImGui::GetFont();
    ImFont* strong = strong_font ? strong_font : ImGui::GetFont();
    controls_seen = true;
    if (map_device != controls::Device::Keyboard) {
        launcher_model_cancel_capture(m);
    } else {
        pad_capture = -1;
    }
    if (map_device == controls::Device::Keyboard) {
        keyboard_assignments(m, th, width);
    } else {
        const padbind::Family family = controls::pad_family(map_device);
        poll_pad_capture(family);
        pad_assignments(th, map_device);
        // What to do, then what to know, on one card as wide as the rows above.
        const float high = info_card(
            ImGui::GetWindowDrawList(), th, ImGui::GetCursorScreenPos(), width, {
            pad_capture >= 0
                ? tr("Press the button on the controller. Esc cancels.",
                     "Pulsa el bot\xC3\xB3n en el mando. Esc cancela.")
                : tr("Choose a row and press the button you want. The stick and the D-pad always move.",
                     "Elige una fila y pulsa el bot\xC3\xB3n que quieras usar. El stick y la cruceta "
                     "siempre mueven."),
            tr("A is the right-hand button and B the lower one, as on the Game Boy Advance. "
               "These menus confirm with the lower one.",
               "A es el bot\xC3\xB3n de la derecha y B el de abajo, como en la Game Boy Advance. "
               "En estos men\xC3\xBAs se confirma con el de abajo."),
            tr("Each kind of controller keeps its own buttons.",
               "Cada tipo de mando guarda sus propios botones.")},
            pad_capture >= 0 ? th.warn : th.text);
        ImGui::Dummy(ImVec2(width, high));
    }
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0.0f, 8.0f));
    hotkeys(m, th, width);
    // The stock identity panel, for a build that offers it.
    const LauncherPanel* identity = launcher_panel_find("identity");
    if (identity && launcher_panel_available(identity, m)) identity->draw(m, &th);
}

// The launcher's keyboard shortcuts (config.ini [KeyMap]), set the way the stock
// panel sets them. Drawn in the page itself: arrows and the D-pad do not reach a
// panel's own window while it is below the edge.
void Launcher::Impl::hotkeys(LauncherModel* m, const LauncherTheme& th, float width) {
    const SystemProfile* profile = static_cast<const SystemProfile*>(m->profile);
    std::uint32_t mask = profile ? profile->hotkeys_mask : LNG_HOTKEYS_ALL;
    if (m->has_solar_sensor) mask |= LNG_HOTKEYS_SOLAR;
    if (m->has_open_launcher_hotkey) mask |= 1u << LNG_HK_OPEN_LAUNCHER;
    const auto name = [](LngHotkey h) {
        switch (h) {
            case LNG_HK_FULLSCREEN: return tr("Fullscreen", "Pantalla completa");
            case LNG_HK_PAUSE: return tr("Pause", "Pausa");
            case LNG_HK_TURBO: return tr("Fast-forward", "Avance rápido");
            case LNG_HK_WINDOW_BIGGER: return tr("Window bigger", "Agrandar ventana");
            case LNG_HK_WINDOW_SMALLER: return tr("Window smaller", "Reducir ventana");
            case LNG_HK_VOLUME_UP: return tr("Volume up", "Subir volumen");
            case LNG_HK_VOLUME_DOWN: return tr("Volume down", "Bajar volumen");
            case LNG_HK_DISPLAY_PERF: return tr("FPS readout", "Mostrar FPS");
            default: return launcher_hotkey_name(h);
        }
    };
    text(card_font, th.text, tr("Keyboard shortcuts", "Atajos del teclado"));
    if (m->hk_capturing) {
        text(nullptr, th.warn,
             tr("Press the keys. Esc cancels, Backspace leaves it without any.",
                "Pulsa las teclas. Esc cancela, Retroceso lo deja sin ninguna."));
    }
    int unused = 0;
    for (int h = 0; h < LNG_HK_COUNT; ++h) {
        if (!(mask & (1u << h))) continue;
        const bool this_one = m->hk_capturing && m->capture_hk == static_cast<LngHotkey>(h);
        const char* const value[] = {this_one ? tr("press the keys...", "pulsa las teclas...")
                                     : m->hotkeys[h][0] ? m->hotkeys[h]
                                                        : tr("(none)", "(ninguna)")};
        char id[16];
        std::snprintf(id, sizeof(id), "ctl.hotkey%d", h);
        if (choice(th, id, name(static_cast<LngHotkey>(h)), nullptr, value, 0, unused)) {
            launcher_model_begin_hk_capture(m, static_cast<LngHotkey>(h));
        }
    }
}

void Launcher::Impl::settings(LauncherModel* m, const LauncherTheme& th) {
    heading(th, tr("Settings", "Ajustes"));
    // Coming to one row in particular opens its category.
    if (restore == "set.mode") settings_tab = 1;
    if (restore == "set.volume") settings_tab = 2;
    if (restore == "set.files") settings_tab = 4;
    const int current = settings_tab;
    row_help = nullptr;
    row_steps = false;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12.0f, 6.0f));

    // The categories down the left, in sight while a long page scrolls.
    constexpr float kSide = 180.0f, kBetween = 22.0f, kTabH = 40.0f;
    static const char* const ids[] = {"set.tab.controls", "set.tab.image", "set.tab.sound",
                                      "set.tab.advanced", "set.tab.general"};
    static const char* const firsts[] = {"ctl.keyboard", "set.mode", "set.volume", "set.speed",
                                         "set.files"};
    const char* const tabs[] = {tr("Controls", "Controles"), tr("Image", "Imagen"),
                                tr("Sound", "Sonido"), tr("Advanced", "Avanzado"),
                                tr("General", "General")};
    ImGuiWindow* page = ImGui::GetCurrentWindow();
    const ImVec2 flow = ImGui::GetCursorScreenPos();
    const float side_y = std::max(flow.y, page->InnerClipRect.Min.y + 4.0f);
    int chosen = current;
    // Up and down from a setting stay among the settings: to Dear ImGui a category
    // beside the next row is nearer than the row itself.
    bool vertical = false;
    for (const ImGuiKey key : {ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_GamepadDpadUp,
                               ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadLStickUp,
                               ImGuiKey_GamepadLStickDown}) {
        vertical = vertical || ImGui::IsKeyDown(key);
    }
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, vertical && !on_categories);
    bool on_one = false;
    for (int i = 0; i < 5; ++i) {
        ImGui::SetCursorScreenPos(ImVec2(flow.x, side_y + i * (kTabH + 6.0f)));
        if (pill(th, ids[i], tabs[i], current == i, kSide, kTabH)) chosen = i;
        on_one = on_one || ImGui::IsItemFocused();
    }
    ImGui::PopItemFlag();
    on_categories = on_one;
    // Q and E or the shoulder buttons: the category beside this one, on its page.
    bool by_key = false;
    if (popups_open == 0 && !m->capturing && !m->hk_capturing && pad_capture < 0) {
        const auto hit = [](ImGuiKey key) { return ImGui::IsKeyPressed(key, false); };
        if (hit(ImGuiKey_Q) || hit(ImGuiKey_GamepadL1)) chosen = (current + 4) % 5, by_key = true;
        if (hit(ImGuiKey_E) || hit(ImGuiKey_GamepadR1)) chosen = (current + 1) % 5, by_key = true;
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(ImVec2(flow.x + kSide + kBetween * 0.5f, side_y),
                        ImVec2(flow.x + kSide + kBetween * 0.5f + 1.0f, side_y + 5 * (kTabH + 6.0f)),
                        u32(th.border));
    ImGui::SetCursorScreenPos(flow);
    ImGui::Indent(kSide + kBetween);
    const float width = ImGui::GetContentRegionAvail().x;

    bool open_files = false;
    const char* const off_on[] = {tr("Off", "No"), tr("On", "S\xC3\xAD")};
    const char* const at_start =
        tr("Saved when you start a game.", "Se guarda al empezar a jugar.");
    const auto keep = [&](bool (*store)(const std::filesystem::path&, const LocalPlan&, std::string*),
                          const LocalPlan& plan) {
        std::string error;
        if (!setup.prefs_file.empty() && !store(setup.prefs_file, plan, &error)) {
            std::fprintf(stderr, "[fsr] local settings not saved: %s\n", error.c_str());
        }
    };

    if (current == 0) {
        controls_page(m, th);
    } else if (current == 1) {
        LocalPlan& plan = files(m).local();
        if (window::handle()) {
            int full = window::fullscreen() ? 1 : 0;
            if (choice(th, "set.mode", tr("Fullscreen", "Pantalla completa"),
                       tr("At once, for the menus and the game. F11 or Alt+Enter changes it too.",
                          "Al momento, para los men\xC3\xBAs y el juego. Tambi\xC3\xA9n con F11 o Alt+Intro."),
                       off_on, 2, full)) {
                window::set_fullscreen(full == 1);
                launcher_model_set_fullscreen(m, full);
            }
        } else {
            const char* const modes[] = {tr("Windowed", "En ventana"),
                                         tr("Borderless", "Completa sin bordes"),
                                         tr("Exclusive", "Completa exclusiva")};
            int mode = std::clamp(m->s.fullscreen, 0, 2);
            // Local play opens Exclusive as borderless (fs_local.cpp).
            if (choice(th, "set.mode", tr("Display mode", "Modo de pantalla"),
                       mode == 2 ? tr("Local play uses Borderless instead",
                                      "El juego local usa sin bordes en su lugar")
                                 : nullptr,
                       modes, 3, mode)) {
                launcher_model_set_fullscreen(m, mode);
            }
            // The program's window keeps the size the player leaves it at.
            static const char* const scales[] = {"1\xC3\x97", "2\xC3\x97", "3\xC3\x97",
                                                 "4\xC3\x97", "5\xC3\x97", "6\xC3\x97"};
            int scale = std::clamp(m->s.window_scale, 1, 6) - 1;
            // A saved value above 6 stays until the player picks another.
            if (choice(th, "set.scale", tr("Window size", "Tama\xC3\xB1o de ventana"),
                       tr("Applies in windowed mode", "Se aplica en modo ventana"), scales, 6, scale)) {
                launcher_model_set_scale(m, scale + 1);
            }
        }

        bool view = false, pace = false;
        const char* const pixels[] = {tr("Sharp", "N\xC3\xADtidos"), tr("Smoothed", "Suavizados")};
        int soft = plan.soft_pixels ? 1 : 0;
        if (choice(th, "set.pixels", tr("Pixels", "P\xC3\xADxeles"),
                   tr("Sharp keeps the squares of the original; smoothed softens their edges.",
                      "N\xC3\xADtidos conserva los cuadros del original; suavizados difumina sus bordes."),
                   pixels, 2, soft)) {
            plan.soft_pixels = soft == 1;
            view = true;
        }
        const char* const fits[] = {tr("Fill the window", "Llenar la ventana"),
                                    tr("Exact pixels", "P\xC3\xADxel exacto")};
        int fit = plan.integer_scale ? 1 : 0;
        if (choice(th, "set.image", tr("Fit", "Ajuste"),
                   tr("Exact pixels are all the same size, with larger borders.",
                      "P\xC3\xADxel exacto los deja todos iguales, con bordes mayores."),
                   fits, 2, fit)) {
            plan.integer_scale = fit == 1;
            view = true;
        }
        const char* const screens[] = {
            tr("Original", "Originales"), tr("GBA, unlit", "GBA sin luz"),
            tr("GBA, front light", "GBA con luz frontal"), tr("GBA, backlit", "GBA retroiluminada"),
            tr("Classic", "Cl\xC3\xA1sicos")};
        int screen = std::clamp(m->s.screen_kind, 0, 4);
        if (choice(th, "set.screen", tr("Colors", "Colores"), at_start, screens, 5, screen)) {
            m->s.screen_kind = screen;
        }
        const char* const ratios[] = {"3:2 (original)", tr("16:9 (experimental)", "16:9 (experimental)")};
        int ratio = plan.wide ? 1 : 0;
        if (choice(th, "set.aspect", tr("Aspect ratio", "Proporci\xC3\xB3n"),
                   tr("16:9 shows more of the stage. Some screens stay 3:2 with bands.",
                      "16:9 muestra m\xC3\xA1s escenario. Algunas pantallas siguen en 3:2 con bandas."),
                   ratios, 2, ratio)) {
            plan.wide = ratio == 1;
            view = true;
        }
        const char* const motions[] = {tr("Original", "Original"), tr("Smooth", "Fluido")};
        int motion = plan.smooth && !plan.wide ? 1 : 0;
        if (choice(th, "set.smooth", tr("Motion", "Movimiento"),
                   tr("Extra pictures between the game's own.",
                      "Im\xC3\xA1genes de m\xC3\xA1s entre las del juego."),
                   motions, 2, motion, !plan.wide)) {
            plan.smooth = motion == 1;
            pace = true;
        }
        // A row that is off cannot take the focus: why is written under it.
        if (plan.wide) {
            note(th, small_font, th.text_muted,
                 tr("Smooth motion does not work in 16:9 yet.",
                    "El movimiento fluido todav\xC3\xAD""a no funciona en 16:9."));
        }
        if (view) keep(&fsr::prefs::store_view, plan);
        if (pace) keep(&fsr::prefs::store_picture, plan);
        // Nothing reads it in local play; the saved value is kept.
        if (kSinglePlayerOffered || kOnlineOffered) {
            int linear = m->s.linear_filter ? 1 : 0;
            if (choice(th, "set.linear", tr("Linear filtering", "Filtrado lineal"),
                       tr("Single-player and online", "Un jugador y en l\xC3\xADnea"), off_on, 2, linear)) {
                launcher_model_toggle_filter(m);
            }
        }
    } else if (current == 2) {
        static const char* const levels[] = {"0%", "5%", "10%", "15%", "20%", "25%", "30%",
                                             "35%", "40%", "45%", "50%", "55%", "60%", "65%",
                                             "70%", "75%", "80%", "85%", "90%", "95%", "100%"};
        int level = std::clamp((m->s.volume + 2) / 5, 0, 20);
        if (choice(th, "set.volume", tr("Game volume", "Volumen del juego"), at_start, levels, 21, level,
                   true, false)) {
            m->s.volume = level * 5;
        }
        const char* const heard[] = {tr("Off", "No"), tr("On", "S\xC3\xAD")};
        int sounds_on = prefs.sounds ? 1 : 0;
        if (choice(th, "set.sounds", tr("Menu sounds", "Sonidos del men\xC3\xBA"),
                   tr("Taken from your own ROM. They follow the game volume.",
                      "Salen de tu propia ROM. Siguen el volumen del juego."), heard, 2, sounds_on)) {
            prefs.sounds = sounds_on == 1;
            save_prefs();
        }
    } else if (current == 3) {
        LocalPlan& plan = files(m).local();
        const char* const speeds[] = {tr("Original", "Original"), "60 Hz"};
        int speed = plan.tick60 ? 1 : 0;
        if (choice(th, "set.speed", tr("Game speed", "Velocidad del juego"),
                   tr("The original game runs at 59.73 Hz.", "El juego original va a 59,73 Hz."), speeds, 2,
                   speed)) {
            plan.tick60 = speed == 1;
            keep(&fsr::prefs::store_picture, plan);
        }
        constexpr int kRates[] = {0, 120, 144, 240};
        const char* rates[] = {tr("Automatic", "Autom\xC3\xA1tico"), "120", "144", "240"};
        int rate = 0;
        for (int i = 0; i < 4; ++i) {
            if (kRates[i] == plan.smooth_hz) rate = i;
        }
        // A rate written by hand in the file is shown as it is.
        const std::string by_hand = std::to_string(plan.smooth_hz);
        if (rate == 0 && plan.smooth_hz) rates[0] = by_hand.c_str();
        if (choice(th, "set.smooth_hz", tr("Pictures per second", "Im\xC3\xA1genes por segundo"),
                   tr("With smooth motion. Automatic follows the display.",
                      "Con movimiento fluido. Autom\xC3\xA1tico sigue a la pantalla."),
                   rates, 4, rate, plan.smooth && !plan.wide)) {
            plan.smooth_hz = kRates[rate];
            keep(&fsr::prefs::store_picture, plan);
        }
        if (!plan.smooth || plan.wide) {
            note(th, small_font, th.text_muted,
                 tr("Only with smooth motion (Image).", "Solo con movimiento fluido (Imagen)."));
        }
        int counter = plan.fps ? 1 : 0;
        if (choice(th, "set.fps", tr("FPS counter", "Contador de FPS"),
                   tr("In a corner of the screen while you play.", "En una esquina de la pantalla al jugar."),
                   off_on, 2, counter)) {
            plan.fps = counter == 1;
            keep(&fsr::prefs::store_view, plan);
        }
    } else {
        int unused = 0;
        open_files = choice(th, "set.files", tr("Game files", "Archivos del juego"),
                            tr("Your game ROM", "La ROM de tu juego"), nullptr, 0, unused);
        const char* const themes[] = {tr("Dark", "Oscuro"), tr("Light", "Claro")};
        int theme = prefs.theme == ui::Theme::Light ? 1 : 0;
        if (choice(th, "set.theme", tr("Theme", "Tema"),
                   tr("The colors of the menus.", "Los colores de los men\xC3\xBAs."), themes, 2, theme)) {
            prefs.theme = theme ? ui::Theme::Light : ui::Theme::Dark;
            restyle = true;
            save_prefs();
        }
        // Each language under its own name.
        static const char* const languages[] = {"English", "Espa\xC3\xB1ol"};
        int language = prefs.language == ui::Language::Spanish ? 1 : 0;
        if (choice(th, "set.language", tr("Language", "Idioma"),
                   tr("Of the menus. The game itself is not translated.",
                      "De los men\xC3\xBAs. El juego no se traduce."),
                   languages, 2, language)) {
            prefs.language = language ? ui::Language::Spanish : ui::Language::English;
            ui::set_language(prefs.language);
            discord::speak(prefs.language == ui::Language::Spanish);
            notice.clear();
            save_prefs();
        }
        int updates = prefs.check_updates ? 1 : 0;
        if (choice(th, "set.updates", tr("Check for updates", "Buscar actualizaciones"),
                   tr("Asks GitHub for a newer version when the program opens. Nothing about you is sent.",
                      "Pregunta a GitHub si hay una versi\xC3\xB3n nueva al abrir el programa. No se env\xC3\xAD""a nada tuyo."),
                   off_on, 2, updates)) {
            prefs.check_updates = updates == 1;
            if (prefs.check_updates) update::start_check(setup.version);
            save_prefs();
        }
        // Without an application of the maintainer's there is nothing to show.
        int shown = prefs.discord ? 1 : 0;
        if (discord::available() &&
            choice(th, "set.discord", tr("Show on Discord", "Mostrar en Discord"),
                   tr("Your friends see where you are: the menu, or the area, floor and rupees.",
                      "Tus amigos ven d\xC3\xB3nde est\xC3\xA1s: el men\xC3\xBA, o la zona, el piso y las rupias."),
                   off_on, 2, shown)) {
            prefs.discord = shown == 1;
            discord::enable(prefs.discord);
            save_prefs();
        }
        // Skipping leads to single player: not offered while that is not.
        if (kSinglePlayerOffered) {
            int skip = m->s.skip_launcher ? 1 : 0;
            if (choice(th, "set.skip", tr("Skip the launcher on start", "Saltar el launcher al iniciar"),
                       at_start, off_on, 2, skip)) {
                if (skip) {
                    confirm = Confirm::SkipLauncher;
                    confirm_opening = true;
                } else {
                    m->s.skip_launcher = 0;
                }
            }
        }
        if (launcher_model_can_restore_defaults(m)) {
            focus_before("set.restore");
            if (ImGui::Button(tr("Restore defaults", "Restablecer valores"), ImVec2(width, 40.0f))) {
                confirm = Confirm::RestoreDefaults;
                confirm_opening = true;
            }
        }
    }

    // Left goes to the category in use and right back to its settings. Dear ImGui
    // does not find the way from every row.
    if (popups_open == 0 && confirm == Confirm::None && !m->capturing && !m->hk_capturing &&
        chosen == current) {
        const auto hit = [](ImGuiKey a, ImGuiKey b) {
            return ImGui::IsKeyPressed(a, false) || ImGui::IsKeyPressed(b, false);
        };
        // Only from the settings: Back, below, is another window at the categories' side.
        const ImGuiWindow* at = GImGui->NavWindow;
        const float edge = flow.x + kSide + kBetween;
        const float from =
            at ? at->Pos.x + at->NavRectRel[ImGuiNavLayer_Main].Min.x : edge + width;
        const bool at_edge = from > edge - 8.0f && from < edge + 24.0f;
        if (!on_categories && !row_steps && at_edge &&
            hit(ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft)) {
            restore = ids[current];
        } else if (on_categories && hit(ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight)) {
            restore = firsts[current];
        }
    }

    // One place for what the focused setting does: the foot of the page.
    if (current != 0) {
        ImFont* small = small_font ? small_font : ImGui::GetFont();
        // As tall as the text, so that a short page does not scroll for an empty line.
        const float high =
            row_help ? small->CalcTextSizeA(small->FontSize, FLT_MAX, width, row_help).y
                     : small->FontSize;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float y = std::max(at.y, page->InnerClipRect.Max.y - high - 8.0f);
        ImGui::SetCursorScreenPos(ImVec2(at.x, y));
        if (row_help) {
            // Over the picture behind the page: a backing hugs the words.
            LngColor backing = th.background;
            backing.a = 0.9f;
            const float wide = std::min(
                small->CalcTextSizeA(small->FontSize, FLT_MAX, width, row_help).x + 14.0f, width);
            draw->AddRectFilled(ImVec2(at.x - 4.0f, y - 4.0f), ImVec2(at.x - 4.0f + wide, y + high + 4.0f),
                                u32(backing), th.radius_sm);
            draw->AddText(small, small->FontSize, ImVec2(at.x + 2.0f, y), u32(th.text_muted), row_help,
                          nullptr, width);
        }
        ImGui::Dummy(ImVec2(width, high));
    }
    ImGui::Unindent(kSide + kBetween);
    ImGui::PopStyleVar();

    if (chosen != current) {
        const int to = chosen;
        ImGui::SetScrollY(0.0f);   // each category from its top
        go(m, to == 0 ? Tab::Controls : Tab::Settings);
        settings_tab = to;
        restore = by_key ? firsts[to] : ids[to];
    }
    if (open_files) {
        go(m, Tab::GameFiles);
        files_from_settings = true;
        restore = "files.browse";
    }
}

// The program opens out of black: once for each run, not when a game gives the
// menus back. Nothing waits for it.
void Launcher::Impl::opening_fade() {
    constexpr float kSeconds = 0.9f;
    static bool shown = false;
    if (shown) return;
    // Taking over from the program that prepared the game: it keeps its last,
    // black, frame on screen until this window has drawn its own.
    static int waiting = -1;
    if (waiting < 0) waiting = SDL_getenv("FSR_HANDOFF") ? 3 : 0;
    if (waiting > 0) {
        ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), ImGui::GetIO().DisplaySize,
                                                      IM_COL32(0, 0, 0, 255));
        if (--waiting == 0) {
            if (SDL_Window* window = SDL_GL_GetCurrentWindow()) SDL_RaiseWindow(window);
            prepare::signal_ready();
        }
        motion::wake_loop();
        return;
    }
    // A slow first frame (fonts, pictures) does not eat the transition.
    opening += std::min(ImGui::GetIO().DeltaTime, 1.0f / 30.0f);
    if (opening >= kSeconds) {
        shown = true;
        return;
    }
    const float left = 1.0f - tween::ease_out(opening / kSeconds);
    ImGui::GetForegroundDrawList()->AddRectFilled(
        ImVec2(0.0f, 0.0f), ImGui::GetIO().DisplaySize,
        IM_COL32(0, 0, 0, static_cast<int>(255.0f * left + 0.5f)));
    motion::wake_loop();
}

void Launcher::Impl::confirm_dialog(LauncherModel* m, const LauncherTheme& th) {
    if (confirm == Confirm::None) return;
    const bool skip = confirm == Confirm::SkipLauncher;
    const bool quit = confirm == Confirm::Quit;
    if (confirm_opening) {
        ImGui::OpenPopup("###confirm");
        confirm_opening = false;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    const char* title =
        quit ? tr("Are you sure?###confirm", "¿Estás seguro?###confirm")
        : skip ? tr("Skip the launcher?###confirm", "¿Saltar el launcher?###confirm")
             : tr("Restore default settings?###confirm", "¿Restablecer los ajustes?###confirm");
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f, 20.0f));
    const bool open = ImGui::BeginPopupModal(
        title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
    ImGui::PopStyleVar();
    if (!open) {
        confirm = Confirm::None;
        return;
    }
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 440.0f);
    text(nullptr, th.text,
         quit ? tr("You are about to quit Pedestal.", "Vas a salir de Pedestal.")
         : skip ? tr("The game will open at the file screen. Go back from it to see the "
                   "launcher again.",
                   "El juego se abrirá en la pantalla de archivos. Vuelve atrás desde ella "
                   "para ver otra vez el launcher.")
              : tr("This resets display, sound, control and launcher settings. Your ROM, saves "
                   "and save states are not changed.",
                   "Se restablecen los ajustes de imagen, sonido, controles y launcher. La ROM, "
                   "las partidas y los estados guardados no cambian."));
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    const bool appearing = ImGui::IsWindowAppearing();
    if (appearing) ImGui::SetKeyboardFocusHere();
    // Not the press that opened it (Esc or B asks to quit).
    const bool cancel = ImGui::Button(tr("Cancel", "Cancelar"), ImVec2(150.0f, 38.0f)) ||
                        (!appearing && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                                        ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)));
    ImGui::SameLine();
    const bool accept = ImGui::Button(quit ? tr("Quit", "Salir")
                                      : skip ? tr("Skip it", "Saltarlo")
                                           : tr("Restore", "Restablecer"),
                                      ImVec2(150.0f, 38.0f));
    if (accept) {
        if (quit) {   // as the window's own close button
            SDL_Event close{};
            close.type = SDL_QUIT;
            SDL_PushEvent(&close);
        } else if (skip) {
            launcher_model_skip_confirm(m);
        } else {
            launcher_model_restore_defaults(m);
            // The local picture's choices are this program's own.
            LocalPlan& plan = files(m).local();
            plan.integer_scale = false;
            plan.wide = false;
            plan.soft_pixels = false;
            plan.fps = false;
            plan.smooth = false;
            plan.smooth_hz = 0;
            plan.tick60 = false;
            std::string error;
            if (!setup.prefs_file.empty() &&
                !(fsr::prefs::store_view(setup.prefs_file, plan, &error) &&
                  fsr::prefs::store_picture(setup.prefs_file, plan, &error))) {
                std::fprintf(stderr, "[fsr] local settings not saved: %s\n", error.c_str());
            }
        }
    }
    if (accept || cancel) {
        confirm = Confirm::None;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// Mods is not offered: whatever asks for it gets this over the page it was asked
// from, and Dear ImGui returns the focus to where it was.
void Launcher::Impl::mods_notice(const LauncherTheme& th) {
    if (mods_asked) {
        ImGui::OpenPopup("###mods");
        mods_asked = false;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f, 20.0f));
    const bool open = ImGui::BeginPopupModal(
        tr("Mods in development###mods", "Mods en desarrollo###mods"), nullptr,
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
    ImGui::PopStyleVar();
    if (!open) return;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 420.0f);
    text(nullptr, th.text,
         tr("Sorry, we’re still working on mod support.",
            "Lo sentimos, todavía estamos trabajando en la sección de mods."));
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    const bool appearing = ImGui::IsWindowAppearing();
    if (appearing) {
        ImGui::SetKeyboardFocusHere();
        ImGui::SetNavCursorVisible(true);
    }
    bool close = ImGui::Button(tr("Got it", "Entendido"), ImVec2(150.0f, 38.0f));
    close |= !appearing && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                            ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false));
    if (close) {
        ImGui::CloseCurrentPopup();
        ImGui::SetNavCursorVisible(true);   // show where the focus went back to
    }
    ImGui::EndPopup();
}

void Launcher::Impl::closing() {
    release_nav();   // before the controllers it was given are closed
    painter.release();
    const std::uint64_t shown = SDL_GetTicks64() - backdrop_since;
    if (backdrop_frames && shown > 1000) {
        std::fprintf(stderr, "[fsr] menu: %d frames in %.1f s (%.0f a second)\n", backdrop_frames,
                     shown / 1000.0, backdrop_frames * 1000.0 / shown);
    }
    backdrop_frames = 0;
    if (panel) {
        if (result.pick != Pick::Local) result.local = panel->local();
        panel.reset();   // while SDL is still up: it may hold controllers
    }
}

bool opengl_failed() { return launcher_backend_gl_failed() != 0; }

}  // namespace fsr::sala
