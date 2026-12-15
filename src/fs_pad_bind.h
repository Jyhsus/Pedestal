#pragma once
// fs_pad_bind.h — which controller buttons press the game's A, B, L, R, Start and
// Select, one layout for each family of pad (docs/DESIGN.md section 12). The D-pad
// and the left stick always move. The one table local play reads (fs_pads.cpp) and
// the launcher's Controls page draws and edits (fs_controls.cpp, fs_sala.cpp).
//
// The game's A is the right-hand face button and its B the lower one, whatever the
// maker's lettering (as on the GBA, where A sits to the right of B); L and R
// answer to the shoulder button and to the trigger beside it. Parts are named by
// position, so a layout means the same thing on every pad of its family.
//
// The layouts are kept in fsr_pad_buttons.ini next to the program:
//
//   version = 1
//   [xbox]                 or [playstation], [nintendo]
//   a = east
//   l = lshoulder, ltrigger     up to two parts; "none" for no button
//
// parts: south east west north back start guide lshoulder rshoulder lstick
// rstick ltrigger rtrigger. An input that is absent or has a bad value keeps its
// default.

#include <SDL_gamecontroller.h>

#include <filesystem>
#include <string>

namespace fsr::padbind {

constexpr const char* kFileName = "fsr_pad_buttons.ini";

enum class Family { Xbox, PlayStation, Nintendo };

enum class Part : unsigned char {
    None, South, East, West, North, Back, Start, Guide, LeftShoulder, RightShoulder, LeftStick,
    RightStick, LeftTrigger, RightTrigger
};

// The six inputs a pad can press besides moving, in the order the page lists them.
enum class Input : int { A, B, L, R, Start, Select };
constexpr int kInputs = 6;

struct Binding {
    Part part[2] = {Part::None, Part::None};
    bool has(Part p) const { return p != Part::None && (part[0] == p || part[1] == p); }
};
struct Layout {
    Binding input[kInputs];
};

// SDL's own type of a controller to its family; unknown pads are Xbox.
Family family_of(SDL_GameControllerType type);

Layout defaults(Family family);
const Layout& layout(Family family);

// Gives `input` the part. A part has one use: the input that had it takes what
// `input` had (they swap), so nothing is left pressing two things by accident.
// A part the input already has changes nothing; another one replaces both of its.
void assign(Family family, Input input, Part part);
void reset(Family family);

// ---- the file -------------------------------------------------------------------

void set_file(const std::filesystem::path& file);
// Reads the file set. A missing or unreadable file leaves the layouts as they are.
void load();
// Writes it through a temporary one. False, with *error set, when it cannot be.
bool save(std::string* error = nullptr);
// The file's text for the layouts held, and the reverse (for the tests).
std::string to_text();
void from_text(const std::string& text);

// ---- on a controller -------------------------------------------------------------

// Whether the part of `pad`, of that SDL type, is held. Face buttons are by
// position: in the game SDL names a Nintendo pad's by their letters (the
// launcher's by-position hint is cleared once it closes), the others by position.
// The hint is read at each call, so the launcher's Local page is right too.
bool part_down(SDL_GameController* pad, Part part, SDL_GameControllerType type);
// Whether a button event of a pad of that type is one the layout reads.
bool reads(SDL_GameControllerButton button, SDL_GameControllerType type);

// The part a button is while the launcher's by-position hint is on (None for the
// D-pad, the Guide button, which the system keeps, and anything else that cannot be
// bound), and the one of a trigger axis.
Part part_of_button(SDL_GameControllerButton button);
Part part_of_axis(SDL_GameControllerAxis axis);

// How far a trigger goes down before it counts as a press (SDL's axis is 0..32767).
constexpr int kTriggerPress = 12000;

}  // namespace fsr::padbind
