// fs_sounds.h — the launcher's menu sounds: move, accept and back. They are not
// shipped. A second, windowless run of the game records them from the player's
// own ROM (fs_rip.h) into sounds/rom/ beside the program; a sounds/move.wav,
// accept.wav or back.wav of the player's own is used instead.
#pragma once

// No SDL.h here: main.cpp includes this, and SDL would rename its main().
union SDL_Event;

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fsr::sounds {

enum class Cue { Move, Accept, Back, None };

// Whether `args` asks for the recording run (--rip-sounds FOLDER). Recording:
// the arguments and environment are set for it. Busy: another run is already
// recording into that folder, and this one should end at once.
enum class Rip { No, Recording, Busy };
Rip take_rip_argument(std::vector<std::string>& args);

class MenuSounds {
public:
    MenuSounds();
    ~MenuSounds();
    MenuSounds(const MenuSounds&) = delete;
    MenuSounds& operator=(const MenuSounds&) = delete;

    // `folder` is the program's sounds folder; `rom` may be empty. `can_rip`
    // is false in a program without the game.
    void source(const std::filesystem::path& folder, const std::string& rom, bool can_rip);
    // Once a frame: plays what the controllers and keys asked for since the
    // last one, or `clicked` for the mouse. `volume` is 0..100.
    void frame(bool enabled, bool clicked, int volume);

private:
    static int watch(void* self, SDL_Event* event);
    void seen(const SDL_Event& event);
    void load();
    void record(const std::string& rom);
    void play(Cue cue, int volume);

    static constexpr int kCues = 3;
    std::filesystem::path folder_;
    std::array<std::vector<std::uint8_t>, kCues> sound_;
    std::uint32_t device_ = 0;   // SDL_AudioDeviceID
    std::atomic<int> asked_{static_cast<int>(Cue::None)};
    bool stick_out_[2] = {};
    bool have_ = false;   // every recording is there
    std::uint64_t next_check_ = 0;
    std::uint64_t next_look_ = 0;
};

}  // namespace fsr::sounds
