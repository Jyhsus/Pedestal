#pragma once
// fs_pause.h — the pause menu of local play (docs/DESIGN.md section 12): a wide
// Sala panel over the running picture, in the game's window, opened with Escape.
// A left column with Resume (in focus when it opens), the categories Players and
// Controls (to look at), Image, Sound and Advanced, and at its foot the ways out,
// each behind a confirmation; the options of the selected category on the right,
// and under them the help of the control in focus. With the FPS counter on, it
// also draws it in a corner while the game runs.
//
// The menu only asks. The runner (fs_local.cpp) stops every GBA while open() is
// true, applies display() to the window, and ends the session on take_leave().
// While it is open the window gets no key, button or hotkey.

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "host_window.h"

namespace fsr {

// The screen-colour models HostWindow takes, in the menu's order.
inline constexpr const char* kScreenModels[] = {"raw", "unlit", "frontlit", "backlit", "classic"};
inline constexpr int kScreenModelCount = 5;

class PauseMenu {
public:
    // What the menu can change during a session.
    struct Display {
        bool fullscreen = false;   // the desktop's own mode
        int window_scale = 1;      // 1-8, of the window when not fullscreen
        bool integer_scale = false;
        int screen = 0;            // into kScreenModels
        bool fps = false;          // frames a second, on screen and in the title bar
        bool soft_pixels = false;  // neighbouring pixels mixed, not sharp blocks
        // These three are kept for next time by the runner (fs_prefs.h).
        bool smooth = false;            // interpolated pictures
        int smooth_hz = 0;              // pictures per second, or 0: the display's
        bool tick60 = false;            // the game at 60.00 Hz instead of 59.73
        bool smooth_available = true;   // false in 16:9, which interpolation does not cover
    };

    // A player as the Players page shows them, in player order.
    struct Player {
        int file = -1;          // 0-3, or -1: a guest
        std::string pad;        // the controller's name, "" without one
        bool keyboard = false;  // also has the keyboard
        bool lost = false;      // its controller was unplugged during the session
    };

    // `program_dir` holds the launcher's theme and language (fs_ui_prefs.h) and
    // its fonts. `to_launcher`: there is a launcher to go back to; without one
    // the same button closes the game.
    PauseMenu(const std::filesystem::path& program_dir, bool to_launcher, const Display& display);
    ~PauseMenu();   // before the window it drew in goes
    PauseMenu(const PauseMenu&) = delete;
    PauseMenu& operator=(const PauseMenu&) = delete;

    // For HostWindow::set_host_ui().
    gbarecomp::HostUiHooks hooks();

    bool open() const;
    const Display& display() const;
    void set_players(const std::vector<Player>& players);
    // Silenced for this session; the volume it had stays kept.
    bool muted() const;
    void unmute();
    // The window's state, to be shown the next time it opens.
    void set_display(const Display& display);
    // The game volume, 0-100, the one the launcher shows (fs_volume.h). While the
    // menu is closed the runner keeps it equal to the window's, which the volume
    // hotkeys change; while it is open the slider owns it.
    int volume() const;
    void set_volume(int pct);
    // True once after the player moved the slider: the window is to take *pct.
    bool take_volume(int* pct);
    // True once when the changed volume is to be kept in config.ini: not while a
    // key is still adjusting it or the mouse is dragging it, unless `force`
    // (the session is ending).
    bool take_volume_store(int* pct, bool force = false);
    // Why the volume could not be kept ("" once it can), shown under the slider.
    void set_volume_problem(const std::string& detail);
    // True once, after the player confirmed leaving.
    bool take_leave();
    // True once, after the player confirmed closing the program.
    bool take_quit();
    // The player whose controller is missing, from 0, or -1.
    void set_missing_player(int player);
    // Progress that could not be written yet: the header says so while it is true.
    // `detail` (the file and the reason) is shown in the dialog that asks Retry or
    // Leave without saving.
    void set_save_problem(bool problem, const std::string& detail = {});
    // The save cannot be written and the player asked to leave: opens the menu
    // with a dialog, Retry (in focus) or Leave without saving. Every call opens it
    // again if it was answered.
    // False when the menu cannot be drawn: nothing was asked.
    bool ask_unsaved();
    // The answer since the last call: 0 none yet, 1 Retry, 2 Leave without saving,
    // 3 the menu could not be drawn, so nothing could be asked.
    int take_unsaved();

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace fsr
