#include "fs_pads.h"

#include <SDL.h>

#include <algorithm>
#include <climits>
#include <cstdio>

#include "fs_pad_bind.h"

namespace fsr {
namespace {

constexpr Sint16 kStickDeadzone = 16000;

std::string device_guid(int device) {
    char text[40] = "";
    SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(device), text, sizeof(text));
    return text;
}

int device_of(int instance) {
    for (int device = 0; device < SDL_NumJoysticks(); ++device) {
        if (SDL_JoystickGetDeviceInstanceID(device) == instance) return device;
    }
    return -1;
}

}  // namespace

std::vector<LocalPad> local_pads() {
    std::vector<LocalPad> pads;
    for (int device = 0; device < SDL_NumJoysticks(); ++device) {
        if (!SDL_IsGameController(device)) continue;
        LocalPad pad;
        pad.instance = static_cast<int>(SDL_JoystickGetDeviceInstanceID(device));
        pad.light = SDL_JoystickGetDevicePlayerIndex(device);
        const char* name = SDL_GameControllerNameForIndex(device);
        pad.name = name ? name : "Controller";
        pad.guid = device_guid(device);
        pad.type = SDL_GameControllerTypeForIndex(device);
#if SDL_VERSION_ATLEAST(2, 24, 0)
        const char* path = SDL_JoystickPathForIndex(device);
        pad.path = path ? path : "";
#endif
        pads.push_back(std::move(pad));
    }
    std::stable_sort(pads.begin(), pads.end(), [](const LocalPad& a, const LocalPad& b) {
        const int la = a.light < 0 ? INT_MAX : a.light, lb = b.light < 0 ? INT_MAX : b.light;
        return la != lb ? la < lb : a.instance < b.instance;
    });
    return pads;
}

PadSeats::PadSeats(const std::array<int, kPadPlayers>& plan, unsigned players, Log log)
    : players_(std::min<unsigned>(players, kPadPlayers)), log_(std::move(log)) {
    const std::vector<LocalPad> pads = local_pads();
    say(std::to_string(pads.size()) + " controller(s) connected");
    for (std::size_t i = 0; i < pads.size(); ++i) {
        say("  controller " + std::to_string(i + 1) + ": \"" + pads[i].name + "\" light=" +
            std::to_string(pads[i].light < 0 ? 0 : pads[i].light + 1) +
            " instance=" + std::to_string(pads[i].instance) + " path=" + pads[i].path);
    }
    for (unsigned p = 0; p < players_; ++p) {
        seats_[p].wanted = plan[p] != kNoPad;
        if (plan[p] >= 0 && plan[p] < static_cast<int>(pads.size())) {
            open(p, pads[plan[p]].instance);
        } else if (seats_[p].wanted) {
            say("player " + std::to_string(p + 1) + ": no controller yet");
        }
    }
    for (const LocalPad& pad : pads) {
        if (!bound(pad.instance)) {
            ignored_.insert(pad.instance);
            say("controller \"" + pad.name + "\" (instance " + std::to_string(pad.instance) +
                ") belongs to nobody and is left alone");
        }
    }
}

PadSeats::~PadSeats() {
    for (Seat& seat : seats_) {
        if (seat.pad) SDL_GameControllerClose(seat.pad);
    }
}

void PadSeats::say(const std::string& text) const {
    if (log_) log_(text);
}

bool PadSeats::bound(int instance) const {
    for (const Seat& seat : seats_) {
        if (seat.pad && seat.instance == instance) return true;
    }
    return false;
}

bool PadSeats::open(unsigned player, int instance) {
    const int device = device_of(instance);
    SDL_GameController* pad = device >= 0 ? SDL_GameControllerOpen(device) : nullptr;
    if (!pad) {
        say("player " + std::to_string(player + 1) + ": cannot open controller instance " +
            std::to_string(instance) + ": " + SDL_GetError());
        return false;
    }
    Seat& seat = seats_[player];
    seat.pad = pad;
    seat.instance = instance;
    seat.guid = device_guid(device);
    seat.light = SDL_GameControllerGetPlayerIndex(pad);
    const char* name = SDL_GameControllerName(pad);
    say("player " + std::to_string(player + 1) + ": controller \"" + (name ? name : "unknown") +
        "\" (light " + std::to_string(seat.light + 1) + ", instance " + std::to_string(instance) + ")");
    return true;
}

bool PadSeats::poll() {
    bool changed = false;
    bool waiting = false;
    for (unsigned p = 0; p < players_; ++p) {
        Seat& seat = seats_[p];
        if (seat.pad && !SDL_GameControllerGetAttached(seat.pad)) {
            SDL_GameControllerClose(seat.pad);
            seat.pad = nullptr;
            seat.instance = -1;
            seat.lost = true;
            changed = true;
            say("player " + std::to_string(p + 1) + ": controller disconnected");
        }
        waiting |= seat.wanted && !seat.pad;
    }
    if (!waiting || ++since_scan_ < kScanInterval) return changed;
    since_scan_ = 0;
    for (int device = 0; device < SDL_NumJoysticks(); ++device) {
        if (!SDL_IsGameController(device)) continue;
        const int instance = static_cast<int>(SDL_JoystickGetDeviceInstanceID(device));
        if (bound(instance) || ignored_.count(instance)) continue;
        const int light = SDL_JoystickGetDevicePlayerIndex(device);
        const std::string guid = device_guid(device);
        int target = -1;
        const auto pick = [&](auto&& matches) {
            for (unsigned p = 0; p < players_ && target < 0; ++p) {
                const Seat& seat = seats_[p];
                if (seat.wanted && !seat.pad && matches(seat)) target = static_cast<int>(p);
            }
        };
        if (light >= 0) pick([&](const Seat& seat) { return seat.light == light; });
        pick([&](const Seat& seat) { return !seat.guid.empty() && seat.guid == guid; });
        pick([](const Seat&) { return true; });
        if (target < 0) break;
        changed |= open(static_cast<unsigned>(target), instance);
    }
    return changed;
}

int PadSeats::missing() const {
    for (unsigned p = 0; p < players_; ++p) {
        if (seats_[p].lost && !seats_[p].pad) return static_cast<int>(p);
    }
    return -1;
}

bool PadSeats::lost(unsigned player) const {
    return player < players_ && seats_[player].lost && !seats_[player].pad;
}

int PadSeats::instance(unsigned player) const {
    return player < players_ && seats_[player].pad ? seats_[player].instance : -1;
}

std::uint16_t PadSeats::buttons(unsigned player) const {
    if (player >= players_) return 0;
    SDL_GameController* pad = seats_[player].pad;
    return pad ? pad_buttons(pad) : 0;
}

std::uint16_t pad_buttons(SDL_GameController* pad) {
    std::uint16_t out = 0;
    const SDL_GameControllerType type = SDL_GameControllerGetType(pad);
    const padbind::Layout& layout = padbind::layout(padbind::family_of(type));
    // The game's A, B, Select, Start, R and L: bits 0, 1, 2, 3, 8 and 9.
    static constexpr struct {
        padbind::Input input;
        int bit;
    } kBits[] = {{padbind::Input::A, 0},      {padbind::Input::B, 1},
                 {padbind::Input::Select, 2}, {padbind::Input::Start, 3},
                 {padbind::Input::R, 8},      {padbind::Input::L, 9}};
    for (const auto& bind : kBits) {
        for (const padbind::Part part : layout.input[static_cast<int>(bind.input)].part) {
            if (part != padbind::Part::None && padbind::part_down(pad, part, type)) {
                out |= 1u << bind.bit;
            }
        }
    }
    // The D-pad and the left stick always move.
    static constexpr SDL_GameControllerButton kMove[4] = {
        SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SDL_CONTROLLER_BUTTON_DPAD_LEFT,
        SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN};
    for (int i = 0; i < 4; ++i) {
        if (SDL_GameControllerGetButton(pad, kMove[i])) out |= 1u << (4 + i);
    }
    const Sint16 x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
    const Sint16 y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
    if (x > kStickDeadzone) out |= 1u << 4;
    if (x < -kStickDeadzone) out |= 1u << 5;
    if (y < -kStickDeadzone) out |= 1u << 6;
    if (y > kStickDeadzone) out |= 1u << 7;
    return out;
}

}  // namespace fsr
