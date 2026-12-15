// fs_discord_test.cpp — the Discord connection (src/fs_discord.h) against a
// pipe made here to stand in for Discord.
//
//   ctest --test-dir build -R fs_discord

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <windows.h>

#include "fs_discord.h"

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (ok) return;
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
}
#define CHECK(x) check((x), #x, __LINE__)

using namespace fsr::discord;
using namespace std::chrono_literals;

bool has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

HANDLE serve(const std::string& name) {
    return CreateNamedPipeA(name.c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE | PIPE_NOWAIT, 1, 4096, 4096,
                            0, nullptr);
}

bool connected(HANDLE pipe) {
    for (int i = 0; i < 500; ++i) {
        if (ConnectNamedPipe(pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED) return true;
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

// The next frame's JSON, and its opcode; "(nothing)" after 5 s or once closed.
std::string next(HANDLE pipe, std::uint32_t* opcode) {
    std::string got;
    for (int i = 0; i < 500; ++i) {
        DWORD waiting = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &waiting, nullptr)) break;
        std::size_t wanted = 8;
        if (got.size() >= 8) {
            std::uint32_t length = 0;
            std::memcpy(&length, got.data() + 4, 4);
            wanted = 8 + length;
            if (got.size() == wanted) {
                std::memcpy(opcode, got.data(), 4);
                return got.substr(8);
            }
        }
        if (waiting) {
            char part[4096];
            DWORD read = 0;
            const DWORD most = static_cast<DWORD>(wanted - got.size());
            if (ReadFile(pipe, part, most < sizeof(part) ? most : sizeof(part), &read, nullptr)) {
                got.append(part, read);
            }
        } else {
            std::this_thread::sleep_for(10ms);
        }
    }
    return "(nothing)";
}

void reply(HANDLE pipe, std::uint32_t opcode, const std::string& json) {
    const std::string bytes = frame(opcode, json);
    DWORD written = 0;
    WriteFile(pipe, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
}

}  // namespace

int main() {
    const std::string f = frame(1, "{}");
    CHECK(f.size() == 10 && f[0] == 1 && f[1] == 0 && f[4] == 2 && f[5] == 0 && f.substr(8) == "{}");
    CHECK(has(handshake_json("123"), "\"v\":1") && has(handshake_json("123"), "\"client_id\":\"123\""));

    const std::string menus = activity_json({false, 0, false}, 42, 0, 7);
    CHECK(has(menus, "\"cmd\":\"SET_ACTIVITY\"") && has(menus, "\"pid\":42") && has(menus, "\"nonce\":\"7\""));
    CHECK(has(menus, "\"details\":\"In the menu\"") && !has(menus, "\"state\"") && !has(menus, "timestamps"));
    CHECK(has(menus, "\"large_image\":\"logo\""));
    const std::string play = activity_json({true, 3, true}, 42, 1700000000, 8);
    CHECK(has(play, "\"details\":\"Jugando Four Swords\"") && has(play, "\"state\":\"3 jugadores\""));
    CHECK(has(play, "\"start\":1700000000"));
    CHECK(has(activity_json({true, 1, false}, 1, 0, 1), "\"state\":\"1 player\""));

    {   // in a level: where, then what the whole team shares (no one's life: several play here)
        std::vector<std::uint8_t> iwram(0x8000, 0);
        iwram[0x6D10] = 2;      // the mode of a stage
        iwram[0x6C87] = 3;      // Sea of Trees
        iwram[0x6C84] = 1;      // its second floor
        iwram[0x6C88] = 156;    // rupees, four bytes
        iwram[0x6C89] = 1;
        iwram[0x6CE0] = 44;     // player 1's life
        Activity in{true, 2, false};
        read_game(iwram.data(), in);
        CHECK(in.stage == 3 && in.floor == 1 && in.rupees == 412);
        const std::string en = activity_json(in, 1, 0, 1);
        CHECK(has(en, "\"details\":\"Sea of Trees · Floor 2\""));
        CHECK(has(en, "\"state\":\"412 rupees · 2 players\""));
        in.spanish = true;
        in.rupees = 1;
        const std::string es = activity_json(in, 1, 0, 1);
        CHECK(has(es, "\"details\":\"Sea of Trees · Piso 2\""));
        CHECK(has(es, "\"state\":\"1 rupia · 2 jugadores\""));
        const char* zones[] = {"Talus Cave", "Death Mountain", "Vaati's Palace", "Sea of Trees",
                               "Chambers of Insight"};
        for (int stage = 0; stage < 5; ++stage) {
            in.stage = stage;
            CHECK(has(activity_json(in, 1, 0, 1), zones[stage]));
        }
        iwram[0x6D10] = 9;      // the lobby: playing, no level
        read_game(iwram.data(), in);
        CHECK(in.stage == -1 && has(activity_json(in, 1, 0, 1), "Jugando Four Swords"));
        iwram[0x6D10] = 2;
        iwram[0x6C87] = 9;      // no such stage
        read_game(iwram.data(), in);
        CHECK(in.stage == -1);
        CHECK(!(Activity{true, 2, false} == in));
    }

    const std::string pipes = "\\\\.\\pipe\\fsr-test-discord-" + std::to_string(GetCurrentProcessId()) + "-";
    const HANDLE discord = serve(pipes + "1");   // not the first number: it looks further
    CHECK(discord != INVALID_HANDLE_VALUE);
    std::uint32_t opcode = 99;
    {
        Presence presence("123", pipes, 50ms, 100ms);
        presence.set({false, 0, false});
        CHECK(connected(discord));
        CHECK(has(next(discord, &opcode), "\"client_id\":\"123\"") && opcode == 0);
        reply(discord, 1, "{\"cmd\":\"DISPATCH\",\"evt\":\"READY\"}");
        CHECK(has(next(discord, &opcode), "In the menu") && opcode == 1);
        reply(discord, 3, "{\"ping\":1}");
        CHECK(has(next(discord, &opcode), "\"ping\":1") && opcode == 4);
        presence.set({true, 2, false});
        CHECK(has(next(discord, &opcode), "2 players") && opcode == 1);
        // Discord closed and opened again: it connects and says the same.
        DisconnectNamedPipe(discord);
        CHECK(connected(discord));
        CHECK(has(next(discord, &opcode), "client_id") && opcode == 0);
        reply(discord, 1, "{\"evt\":\"READY\"}");
        CHECK(has(next(discord, &opcode), "2 players"));
    }
    DWORD waiting = 0;   // closed with the program, not merely silent
    CHECK(!PeekNamedPipe(discord, nullptr, 0, nullptr, &waiting, nullptr));
    CloseHandle(discord);
    {   // no Discord at all: it can be closed at once
        const auto from = std::chrono::steady_clock::now();
        { Presence nobody("123", pipes + "none-"); }
        CHECK(std::chrono::steady_clock::now() - from < 2s);
    }
    if (!failures) std::puts("fs_discord: all checks passed");
    return failures ? 1 : 0;
}
