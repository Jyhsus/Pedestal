#include "fs_discord.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <optional>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fsr::discord {

namespace {

constexpr std::uint32_t kHandshake = 0, kFrame = 1, kClose = 2, kPing = 3, kPong = 4;

// What the game keeps in its internal RAM: the mode, the stage being played and
// its floor, and the team's rupees (four bytes). Each player's life is at 0x6CE0
// (DESIGN section 12); it is not shown, as several play on this screen.
constexpr std::size_t kMode = 0x6D10, kStage = 0x6C87, kFloor = 0x6C84, kRupees = 0x6C88;
constexpr std::uint8_t kStageMode = 2;
constexpr int kZones = 5;
// The game's own names, in the order of the stage byte.
constexpr const char* kZoneNames[kZones] = {"Talus Cave", "Death Mountain", "Vaati's Palace", "Sea of Trees",
                                            "Chambers of Insight"};

#ifdef _WIN32
// The first of Discord's ten pipe names that opens.
HANDLE open_pipe(const std::string& pipes) {
    for (int number = 0; number < 10; ++number) {
        // Identification only: whoever holds the pipe cannot act as the player.
        const HANDLE h = CreateFileA((pipes + std::to_string(number)).c_str(), GENERIC_READ | GENERIC_WRITE,
                                     0, nullptr, OPEN_EXISTING,
                                     FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION,
                                     nullptr);
        if (h != INVALID_HANDLE_VALUE) return h;
    }
    return INVALID_HANDLE_VALUE;
}

// A read or a write that gives up after a second, so closing never hangs.
bool transfer(HANDLE pipe, bool write, void* data, DWORD size, DWORD* done) {
    OVERLAPPED over{};
    over.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!over.hEvent) return false;
    const BOOL started = write ? WriteFile(pipe, data, size, nullptr, &over)
                               : ReadFile(pipe, data, size, nullptr, &over);
    bool ok = started || GetLastError() == ERROR_IO_PENDING;
    if (ok && WaitForSingleObject(over.hEvent, 1000) != WAIT_OBJECT_0) CancelIo(pipe);
    ok = ok && GetOverlappedResult(pipe, &over, done, TRUE);
    CloseHandle(over.hEvent);
    return ok;
}

bool send(HANDLE pipe, std::uint32_t opcode, std::string_view json) {
    std::string bytes = frame(opcode, json);
    DWORD done = 0;
    return transfer(pipe, true, bytes.data(), static_cast<DWORD>(bytes.size()), &done) && done == bytes.size();
}

// Takes what has arrived and answers it. False: the connection is over.
bool receive(HANDLE pipe, std::string& got, bool& ready) {
    DWORD waiting = 0;
    if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &waiting, nullptr)) return false;
    if (waiting) {
        std::string part(waiting < 4096 ? waiting : 4096, '\0');
        DWORD done = 0;
        if (!transfer(pipe, false, part.data(), static_cast<DWORD>(part.size()), &done)) return false;
        got.append(part, 0, done);
    }
    int pings = 0;
    while (got.size() >= 8) {
        std::uint32_t opcode = 0, length = 0;
        std::memcpy(&opcode, got.data(), 4);
        std::memcpy(&length, got.data() + 4, 4);
        if (length > 65536) return false;
        if (got.size() < 8 + length) break;
        const std::string json = got.substr(8, length);
        got.erase(0, 8 + length);
        if (opcode == kClose) return false;
        // Discord pings now and then; a flood of them must not hold up closing.
        if (opcode == kPing && (++pings > 4 || !send(pipe, kPong, json))) return false;
        if (opcode == kFrame && json.find("\"READY\"") != std::string::npos) ready = true;
    }
    return true;
}
#endif

bool digits(const std::string& text) {
    return !text.empty() && text.find_first_not_of("0123456789") == std::string::npos;
}

struct Program {
    std::mutex mutex;
    Activity activity;
    std::unique_ptr<Presence> presence;
};

Program& program() {
    static Program p;
    return p;
}

}  // namespace

void read_game(const std::uint8_t* iwram, Activity& activity) {
    // USA cartridge (docs/DESIGN.md section 12), offsets from 0x03000000.
    const bool in_stage = iwram[kMode] == kStageMode && iwram[kStage] < kZones;
    activity.stage = in_stage ? iwram[kStage] : -1;
    activity.floor = in_stage ? iwram[kFloor] : 0;
    activity.rupees = 0;
    if (in_stage) {
        for (int byte = 0; byte < 4; ++byte) {
            activity.rupees |= static_cast<unsigned>(iwram[kRupees + byte]) << (8 * byte);
        }
    }
}

void game(const std::uint8_t* iwram) {
    Program& p = program();
    const std::lock_guard<std::mutex> lock(p.mutex);
    Activity now = p.activity;
    read_game(iwram, now);
    if (now == p.activity) return;
    p.activity = now;
    if (p.presence) p.presence->set(p.activity);
}

std::string frame(std::uint32_t opcode, std::string_view json) {
    std::string bytes;
    const std::uint32_t length = static_cast<std::uint32_t>(json.size());
    for (const std::uint32_t value : {opcode, length}) {
        for (int shift = 0; shift < 32; shift += 8) bytes += static_cast<char>((value >> shift) & 0xFF);
    }
    bytes += json;
    return bytes;
}

std::string handshake_json(std::string_view application) {
    return "{\"v\":1,\"client_id\":\"" + std::string(application) + "\"}";
}

std::string activity_json(const Activity& activity, unsigned long pid, long long since, unsigned nonce) {
    const bool es = activity.spanish;
    std::string json = "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(pid) + ",\"activity\":{";
    const bool level = activity.playing && activity.stage >= 0 && activity.stage < kZones;
    std::string details, state;
    if (!activity.playing) {
        details = es ? "En el menú" : "In the menu";
    } else if (level) {
        details = std::string(kZoneNames[activity.stage]) + (es ? " · Piso " : " · Floor ") +
                  std::to_string(activity.floor + 1);
        state = std::to_string(activity.rupees) + " " +
                (es ? (activity.rupees == 1 ? "rupia" : "rupias") : (activity.rupees == 1 ? "rupee" : "rupees"));
    } else {
        details = es ? "Jugando Four Swords" : "Playing Four Swords";
    }
    if (activity.playing && activity.players > 0) {
        if (!state.empty()) state += " · ";
        state += std::to_string(activity.players) + " ";
        state += es ? (activity.players == 1 ? "jugador" : "jugadores")
                    : (activity.players == 1 ? "player" : "players");
    }
    json += "\"details\":\"" + details + "\"";
    if (!state.empty()) json += ",\"state\":\"" + state + "\"";
    if (activity.playing && since > 0) json += ",\"timestamps\":{\"start\":" + std::to_string(since) + "}";
    json += ",\"assets\":{\"large_image\":\"logo\",\"large_text\":\"Pedestal\"}}},";
    json += "\"nonce\":\"" + std::to_string(nonce) + "\"}";
    return json;
}

Presence::Presence(std::string application, std::string pipes, std::chrono::milliseconds between_sends,
                   std::chrono::milliseconds between_tries)
    : application_(std::move(application)), pipes_(std::move(pipes)), between_sends_(between_sends),
      between_tries_(between_tries) {
    thread_ = std::thread(&Presence::run, this);
}

Presence::~Presence() {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

void Presence::set(const Activity& activity) {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        wanted_ = activity;
    }
    wake_.notify_all();
}

void Presence::run() {
#ifdef _WIN32
    using Clock = std::chrono::steady_clock;
    HANDLE pipe = INVALID_HANDLE_VALUE;
    std::string got;
    bool ready = false;
    std::optional<Activity> sent;
    Clock::time_point next_send{}, next_try{};
    long long since = 0;
    unsigned nonce = 0;
    const auto drop = [&] {
        CloseHandle(pipe);
        pipe = INVALID_HANDLE_VALUE;
        next_try = Clock::now() + between_tries_;
    };
    std::unique_lock<std::mutex> lock(mutex_);
    while (!stop_) {
        const Activity wanted = wanted_;
        lock.unlock();
        if (!wanted.playing) since = 0;
        else if (!since) since = static_cast<long long>(std::time(nullptr));
        if (pipe == INVALID_HANDLE_VALUE && Clock::now() >= next_try) {
            pipe = open_pipe(pipes_);
            got.clear();
            ready = false;
            sent.reset();
            next_send = {};
            if (pipe == INVALID_HANDLE_VALUE) next_try = Clock::now() + between_tries_;
            else if (!send(pipe, kHandshake, handshake_json(application_))) drop();
        }
        if (pipe != INVALID_HANDLE_VALUE) {
            if (!receive(pipe, got, ready)) {
                drop();
            } else if (ready && (!sent || !(*sent == wanted)) && Clock::now() >= next_send) {
                if (send(pipe, kFrame, activity_json(wanted, GetCurrentProcessId(), since, ++nonce))) {
                    sent = wanted;
                    next_send = Clock::now() + between_sends_;
                } else {
                    drop();
                }
            }
        }
        lock.lock();
        if (!stop_) wake_.wait_for(lock, std::chrono::milliseconds(pipe != INVALID_HANDLE_VALUE ? 100 : 500));
    }
    if (pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe);
#endif
}

namespace {

std::string chosen_application() {
    const char* tried = std::getenv("FSR_DISCORD_APP");
    return tried ? tried : kApplication;
}

}  // namespace

bool available() { return digits(chosen_application()); }

void enable(bool on) {
    const char* tried = std::getenv("FSR_DISCORD_APP");
    const std::string application = chosen_application();
    // A scripted run stays off the maintainer's profile unless it asks.
    if (!tried && std::getenv("LNG_SCRIPT")) on = false;
    Program& p = program();
    const std::lock_guard<std::mutex> lock(p.mutex);
    if (!on || !digits(application)) {
        p.presence.reset();
    } else if (!p.presence) {
        p.presence = std::make_unique<Presence>(application, "\\\\.\\pipe\\discord-ipc-");
        p.presence->set(p.activity);
    }
}

void show(bool playing, int players) {
    Program& p = program();
    const std::lock_guard<std::mutex> lock(p.mutex);
    p.activity.playing = playing;
    p.activity.players = players;
    p.activity.stage = -1;
    p.activity.floor = 0;
    p.activity.rupees = 0;
    if (p.presence) p.presence->set(p.activity);
}

void speak(bool spanish) {
    Program& p = program();
    const std::lock_guard<std::mutex> lock(p.mutex);
    p.activity.spanish = spanish;
    if (p.presence) p.presence->set(p.activity);
}

}  // namespace fsr::discord
