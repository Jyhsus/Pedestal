#pragma once
// fs_local.h — local multiplayer (docs/DESIGN.md section 10).
//
// 2-4 virtual GBAs on one GbaLinkHub cable in this process, like
// FourSwordsLinkProbe, in one split-screen window laid out by fs_layout.h.
//
// One number means one player everywhere: player N is machine N-1, cable port
// N-1 (so the game calls that GBA "P<N>": port 0 is the cable's parent, P1),
// view N in the window, entry N-1 of the plan's files and controllers, and
// player 1's GBA is the one heard. Nothing is reordered after the plan.
//
// Saves: every GBA starts from a copy of the .sav that holds that player's file
// (the cartridge's for files 1-3, file 4's own: fs_save.h), with its system
// block pointing at the file, and only that file's blocks are merged back
// (fs_save Image::copy_file). Two players never share a file; a guest gets a
// one-file first-boot save that is never written. Built with
// GBAGAME_RECOMP_UI only.

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "fs_join.h"
#include "fs_pads.h"
#include "fs_save.h"

namespace gbarecomp { struct GbaNetplayLaunch; }

namespace fsr {

constexpr int kGuestFile = -1;
constexpr int kLocalMaxPlayers = 4;

struct LocalPlan {
    int players = 2;                                   // 2-4
    std::array<int, kLocalMaxPlayers> file{0, 1, kGuestFile, kGuestFile};  // 0-3 or kGuestFile
    // Each player's controller: a position in local_pads(), or kNoPad.
    std::array<int, kLocalMaxPlayers> pad{0, 1, 2, 3};
    int keyboard = 0;                                  // the player who also has the keyboard, or -1
    // Sala: who joined by pressing a button (fs_join.h). With by_join, the
    // controllers come from here and `pad` is not read. Not kept on disk.
    Board joined{};
    bool by_join = false;
    bool integer_scale = false;                        // whole-number scale, larger bars
    bool wide = false;                                 // 16:9 views (fs_wide.h); needs the netplay build
    bool soft_pixels = false;                          // neighbouring pixels mixed (fs_layout.h)
    bool fps = false;                                  // the FPS counter on screen and in the title
    // Picture and pace, also changed from the pause menu (DESIGN section 10).
    bool smooth = false;   // interpolated pictures between ticks, 3:2 only (fs_interp.h)
    int smooth_hz = 0;     // pictures per second, or 0: the first display's refresh rate
    bool tick60 = false;   // the game at 60.00 Hz, 0.46% faster than the console's 59.73
    std::filesystem::path save_path;                   // the shared .sav (files 1-3)
    bool from_launcher = false;   // the pause menu can go back to it; not kept
};

// 2-4 players, each on a file in use or a guest, no file and no controller
// twice.
bool valid_local_plan(const LocalPlan& plan, const std::array<save::Slot, save::kFileCount>& slots);

// A launch for RunOptions::netplay with no network: run_game() resolves and
// checks the ROM, BIOS and window settings, then hands them to this runner
// instead of starting single player.
std::shared_ptr<gbarecomp::GbaNetplayLaunch> make_local_launch(const LocalPlan& plan);

}  // namespace fsr
