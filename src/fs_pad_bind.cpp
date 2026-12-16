#include "fs_pad_bind.h"

#include <SDL.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <system_error>

namespace fsr::padbind {
namespace {

constexpr int kFamilies = 3;

Layout g_layout[kFamilies];
bool g_ready = false;
std::filesystem::path g_file;

struct PartName {
    Part part;
    const char* key;
};
constexpr PartName kParts[] = {
    {Part::None, "none"},         {Part::South, "south"},
    {Part::East, "east"},         {Part::West, "west"},
    {Part::North, "north"},       {Part::Back, "back"},
    {Part::Start, "start"},       {Part::Guide, "guide"},
    {Part::LeftShoulder, "lshoulder"}, {Part::RightShoulder, "rshoulder"},
    {Part::LeftStick, "lstick"},  {Part::RightStick, "rstick"},
    {Part::LeftTrigger, "ltrigger"},   {Part::RightTrigger, "rtrigger"}};

constexpr const char* kInputKeys[kInputs] = {"a", "b", "l", "r", "start", "select"};
constexpr const char* kFamilyKeys[kFamilies] = {"xbox", "playstation", "nintendo"};

void ensure() {
    if (g_ready) return;
    for (int f = 0; f < kFamilies; ++f) g_layout[f] = defaults(static_cast<Family>(f));
    g_ready = true;
}

const char* key_of(Part part) {
    for (const PartName& p : kParts) {
        if (p.part == part) return p.key;
    }
    return "none";
}

bool part_from(const std::string& key, Part* out) {
    for (const PartName& p : kParts) {
        if (key == p.key) {
            *out = p.part;
            return true;
        }
    }
    return false;
}

std::string trimmed(const std::string& s) {
    const std::size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// A pad's face buttons, by position, as SDL names them in the game.
SDL_GameControllerButton face_button(Part part, bool lettered) {
    switch (part) {
        case Part::South: return lettered ? SDL_CONTROLLER_BUTTON_B : SDL_CONTROLLER_BUTTON_A;
        case Part::East: return lettered ? SDL_CONTROLLER_BUTTON_A : SDL_CONTROLLER_BUTTON_B;
        case Part::West: return lettered ? SDL_CONTROLLER_BUTTON_Y : SDL_CONTROLLER_BUTTON_X;
        case Part::North: return lettered ? SDL_CONTROLLER_BUTTON_X : SDL_CONTROLLER_BUTTON_Y;
        default: return SDL_CONTROLLER_BUTTON_INVALID;
    }
}

bool lettered_like_nintendo(SDL_GameControllerType type) {
    return type == SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO ||
           type == SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT ||
           type == SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT ||
           type == SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR;
}

SDL_GameControllerButton button_of(Part part, SDL_GameControllerType type) {
    switch (part) {
        case Part::South: case Part::East: case Part::West: case Part::North:
            // By letter only while SDL does so: the launcher reads by position.
            return face_button(part, lettered_like_nintendo(type) &&
                                         SDL_GetHintBoolean(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS,
                                                            SDL_TRUE) == SDL_TRUE);
        case Part::Back: return SDL_CONTROLLER_BUTTON_BACK;
        case Part::Start: return SDL_CONTROLLER_BUTTON_START;
        case Part::Guide: return SDL_CONTROLLER_BUTTON_GUIDE;
        case Part::LeftShoulder: return SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
        case Part::RightShoulder: return SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
        case Part::LeftStick: return SDL_CONTROLLER_BUTTON_LEFTSTICK;
        case Part::RightStick: return SDL_CONTROLLER_BUTTON_RIGHTSTICK;
        default: return SDL_CONTROLLER_BUTTON_INVALID;
    }
}

}  // namespace

Family family_of(SDL_GameControllerType type) {
    switch (type) {
        case SDL_CONTROLLER_TYPE_PS3:
        case SDL_CONTROLLER_TYPE_PS4:
        case SDL_CONTROLLER_TYPE_PS5: return Family::PlayStation;
        default: return lettered_like_nintendo(type) ? Family::Nintendo : Family::Xbox;
    }
}

Layout defaults(Family) {
    Layout out;
    out.input[static_cast<int>(Input::A)].part[0] = Part::East;
    out.input[static_cast<int>(Input::B)].part[0] = Part::South;
    out.input[static_cast<int>(Input::L)] = {{Part::LeftShoulder, Part::LeftTrigger}};
    out.input[static_cast<int>(Input::R)] = {{Part::RightShoulder, Part::RightTrigger}};
    out.input[static_cast<int>(Input::Start)].part[0] = Part::Start;
    out.input[static_cast<int>(Input::Select)].part[0] = Part::Back;
    return out;
}

const Layout& layout(Family family) {
    ensure();
    return g_layout[static_cast<int>(family)];
}

void assign(Family family, Input input, Part part) {
    ensure();
    Layout& l = g_layout[static_cast<int>(family)];
    const int to = static_cast<int>(input);
    // What the input already has stays as it is, its trigger included.
    if (part == Part::None || l.input[to].has(part)) return;
    const Part old = l.input[to].part[0];
    for (int i = 0; i < kInputs; ++i) {
        if (i == to) continue;
        Binding& b = l.input[i];
        for (Part& p : b.part) {
            if (p == part) p = old;
        }
        if (b.part[0] == b.part[1]) b.part[1] = Part::None;
        if (b.part[0] == Part::None) std::swap(b.part[0], b.part[1]);
    }
    l.input[to] = Binding{{part, Part::None}};
}

void reset(Family family) {
    ensure();
    g_layout[static_cast<int>(family)] = defaults(family);
}

void set_file(const std::filesystem::path& file) { g_file = file; }

std::string to_text() {
    ensure();
    std::ostringstream out;
    out << "version = 1\n";
    for (int f = 0; f < kFamilies; ++f) {
        out << "\n[" << kFamilyKeys[f] << "]\n";
        for (int i = 0; i < kInputs; ++i) {
            const Binding& b = g_layout[f].input[i];
            out << kInputKeys[i] << " = " << key_of(b.part[0]);
            if (b.part[1] != Part::None) out << ", " << key_of(b.part[1]);
            out << "\n";
        }
    }
    return out.str();
}

void from_text(const std::string& text) {
    ensure();
    std::istringstream in(text);
    std::string line;
    int family = -1;
    while (std::getline(in, line)) {
        line = trimmed(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line[0] == '[') {
            const std::string name = lower(trimmed(line.substr(1, line.find(']') - 1)));
            family = -1;
            for (int f = 0; f < kFamilies; ++f) {
                if (name == kFamilyKeys[f]) family = f;
            }
            continue;
        }
        const std::size_t eq = line.find('=');
        if (family < 0 || eq == std::string::npos) continue;
        const std::string key = lower(trimmed(line.substr(0, eq)));
        int input = -1;
        for (int i = 0; i < kInputs; ++i) {
            if (key == kInputKeys[i]) input = i;
        }
        if (input < 0) continue;
        Binding b;
        std::istringstream values(line.substr(eq + 1));
        std::string value;
        int count = 0;
        bool ok = true;
        while (std::getline(values, value, ',') && count < 2) {
            Part part;
            if (!part_from(lower(trimmed(value)), &part)) {
                ok = false;
                break;
            }
            if (part != Part::None) b.part[count++] = part;
        }
        if (ok) g_layout[family].input[input] = b;
    }
}

void load() {
    if (g_file.empty()) return;
    std::ifstream in(g_file, std::ios::binary);
    if (!in) return;
    std::stringstream text;
    text << in.rdbuf();
    from_text(text.str());
}

bool save(std::string* error) {
    if (g_file.empty()) return true;
    const std::filesystem::path temporary = g_file.string() + ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << to_text();
        if (!out) {
            if (error) *error = "cannot write " + temporary.string();
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(temporary, g_file, ec);
    if (ec) {
        std::filesystem::remove(g_file, ec);
        std::filesystem::rename(temporary, g_file, ec);
    }
    if (ec) {
        if (error) *error = ec.message();
        return false;
    }
    return true;
}

bool part_down(SDL_GameController* pad, Part part, SDL_GameControllerType type) {
    if (part == Part::LeftTrigger) {
        return SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > kTriggerPress;
    }
    if (part == Part::RightTrigger) {
        return SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > kTriggerPress;
    }
    const SDL_GameControllerButton button = button_of(part, type);
    return button != SDL_CONTROLLER_BUTTON_INVALID && SDL_GameControllerGetButton(pad, button) != 0;
}

bool reads(SDL_GameControllerButton button, SDL_GameControllerType type) {
    switch (button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP: case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
            return true;
        default: break;
    }
    const Layout& l = layout(family_of(type));
    for (const Binding& b : l.input) {
        for (const Part p : b.part) {
            if (p != Part::None && button_of(p, type) == button) return true;
        }
    }
    return false;
}

Part part_of_button(SDL_GameControllerButton button) {
    switch (button) {
        case SDL_CONTROLLER_BUTTON_A: return Part::South;
        case SDL_CONTROLLER_BUTTON_B: return Part::East;
        case SDL_CONTROLLER_BUTTON_X: return Part::West;
        case SDL_CONTROLLER_BUTTON_Y: return Part::North;
        case SDL_CONTROLLER_BUTTON_BACK: return Part::Back;
        case SDL_CONTROLLER_BUTTON_START: return Part::Start;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return Part::LeftShoulder;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return Part::RightShoulder;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK: return Part::LeftStick;
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return Part::RightStick;
        default: return Part::None;
    }
}

Part part_of_axis(SDL_GameControllerAxis axis) {
    if (axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) return Part::LeftTrigger;
    if (axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) return Part::RightTrigger;
    return Part::None;
}

}  // namespace fsr::padbind
