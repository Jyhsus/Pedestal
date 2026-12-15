#pragma once
// fs_discord.h — "playing Pedestal" on the player's Discord profile
// (docs/DESIGN.md section 12). Discord's own local pipe, no library: if Discord
// is not open, nothing happens. What is sent is what the text below says and the
// program's process number; nothing about the player, the ROM or the saves.
// tests/fs_discord_test.cpp plays the Discord end of the pipe.

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

namespace fsr::discord {

// The maintainer's application in Discord's developer portal (not a secret).
// Empty: nothing is connected. FSR_DISCORD_APP replaces it, to try another.
constexpr const char* kApplication = "1582227154295595191";

struct Activity {
    bool playing = false;   // else in the menus
    int players = 0;        // shown while playing
    bool spanish = false;
    // In a level (read_game): stage 0 to 4, else -1 and the rest unused. The
    // floor from 0 and the team's rupees.
    int stage = -1;
    int floor = 0;
    unsigned rupees = 0;
    bool operator==(const Activity& o) const {   // the launcher library is C++17
        return playing == o.playing && players == o.players && spanish == o.spanish && stage == o.stage &&
               floor == o.floor && rupees == o.rupees;
    }
};

// Fills the level's fields from a GBA's 32 KiB of internal RAM (0x03000000).
void read_game(const std::uint8_t* iwram, Activity& activity);

// A frame of the pipe's protocol: opcode and length, little endian, then JSON.
std::string frame(std::uint32_t opcode, std::string_view json);
std::string handshake_json(std::string_view application);
// `since` is the Unix time play began (0: none shown).
std::string activity_json(const Activity& activity, unsigned long pid, long long since, unsigned nonce);

// One connection, on a thread of its own. It keeps trying while it lives;
// closing it takes the activity off the profile.
class Presence {
public:
    // `pipes` is the pipe's name without its number (0 to 9).
    Presence(std::string application, std::string pipes,
             std::chrono::milliseconds between_sends = std::chrono::seconds(4),
             std::chrono::milliseconds between_tries = std::chrono::seconds(15));
    ~Presence();
    Presence(const Presence&) = delete;
    Presence& operator=(const Presence&) = delete;

    void set(const Activity& activity);

private:
    void run();

    const std::string application_, pipes_;
    const std::chrono::milliseconds between_sends_, between_tries_;
    std::mutex mutex_;
    std::condition_variable wake_;
    Activity wanted_;
    bool stop_ = false;
    std::thread thread_;
};

// True when there is an application to connect as.
bool available();

// The program's own connection. enable() makes or closes it (nothing without an
// application, nor in a scripted run without FSR_DISCORD_APP); show() and
// speak() change what it says.
void enable(bool on);
void show(bool playing, int players);
// What the game is doing now, from player 1's machine; cheap to call often.
void game(const std::uint8_t* iwram);
void speak(bool spanish);

}  // namespace fsr::discord
