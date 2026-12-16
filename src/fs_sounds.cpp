#include "fs_sounds.h"

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <algorithm>

#include <cstdio>
#include <cstdlib>
#include <system_error>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace fsr::sounds {
namespace {

constexpr int kRate = 48000;
constexpr const char* kNames[3] = {"move.wav", "accept.wav", "back.wav"};
// The sounds the game's own menus play: moving the stage cursor, accepting it,
// and closing the menu of a stage.
constexpr const char* kFromRom[3] = {"song061.wav", "song062.wav", "song068.wav"};
constexpr const char* kJobs = "61:40,62:70,68:70";
constexpr const char* kFrames = "520";   // fs_rip.h's warm-up, then the three

void set_env(const char* name, const std::string& value) {
    SDL_setenv(name, value.c_str(), 1);
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#endif
}

}  // namespace

bool take_rip_argument(std::vector<std::string>& args) {
    for (std::size_t i = 1; i + 1 < args.size(); ++i) {
        if (args[i] != "--rip-sounds") continue;
        const std::string folder = args[i + 1];
        args.erase(args.begin() + static_cast<std::ptrdiff_t>(i),
                   args.begin() + static_cast<std::ptrdiff_t>(i) + 2);
        set_env("FSR_RIP", folder + "|" + kJobs);
        set_env("SDL_VIDEODRIVER", "dummy");
        set_env("SDL_AUDIODRIVER", "dummy");
        for (const char* word : {"--local", "guest,guest", "--frames", kFrames, "--fullscreen=0",
                                 "--volume", "0", "--save-path"}) {
            args.push_back(word);
        }
        args.push_back(folder + "/scratch.sav");
        return true;
    }
    return false;
}

MenuSounds::MenuSounds() { SDL_AddEventWatch(&MenuSounds::watch, this); }

MenuSounds::~MenuSounds() {
    SDL_DelEventWatch(&MenuSounds::watch, this);
    if (device_) SDL_CloseAudioDevice(device_);
}

int MenuSounds::watch(void* self, SDL_Event* event) {
    static_cast<MenuSounds*>(self)->seen(*event);
    return 0;
}

void MenuSounds::seen(const SDL_Event& event) {
    Cue cue = Cue::None;
    if (event.type == SDL_KEYDOWN) {
        const SDL_Keycode key = event.key.keysym.sym;
        if (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_LEFT || key == SDLK_RIGHT) {
            cue = Cue::Move;
        } else if (!event.key.repeat && (key == SDLK_RETURN || key == SDLK_KP_ENTER)) {
            cue = Cue::Accept;
        } else if (!event.key.repeat && key == SDLK_ESCAPE) {
            cue = Cue::Back;
        }
    } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
        switch (event.cbutton.button) {
            case SDL_CONTROLLER_BUTTON_DPAD_UP:
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
            case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
            case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: cue = Cue::Move; break;
            case SDL_CONTROLLER_BUTTON_A: cue = Cue::Accept; break;
            case SDL_CONTROLLER_BUTTON_B: cue = Cue::Back; break;
            default: break;
        }
    } else if (event.type == SDL_CONTROLLERAXISMOTION && event.caxis.axis <= SDL_CONTROLLER_AXIS_LEFTY) {
        bool& out = stick_out_[event.caxis.axis];
        const bool now = event.caxis.value > 16000 || event.caxis.value < -16000;
        if (now && !out) cue = Cue::Move;
        out = now;
    }
    if (cue != Cue::None) asked_.store(static_cast<int>(cue));
}

void MenuSounds::source(const std::filesystem::path& folder, const std::string& rom, bool can_rip) {
    if (folder.empty()) return;
    folder_ = folder;
    // Called every frame: the disk is asked once a second, until all are there.
    const std::uint64_t now = SDL_GetTicks64();
    if (have_ || now < next_check_) return;
    next_check_ = now + 1000;
    std::error_code ec;
    bool missing = false;
    for (const char* name : kFromRom) missing |= !std::filesystem::exists(folder_ / "rom" / name, ec);
    if (!missing) {
        have_ = true;
        // What the recording run needed and left behind.
        for (const char* name : {"scratch.sav", "scratch.sav.4", "fsr_local_last.log",
                                 "fsr_local_last.inputs", "fsr_local_last.sav", "sessions"}) {
            std::filesystem::remove_all(folder_ / "rom" / name, ec);
        }
    } else if (can_rip && !rom.empty() && !recording_) {
        record(rom);
    }
}

// A run of this same program with no window, at below normal priority.
void MenuSounds::record(const std::string& rom) {
    recording_ = true;
#if defined(_WIN32)
    std::error_code ec;
    const std::filesystem::path into = folder_ / "rom";
    std::filesystem::create_directories(into, ec);
    wchar_t exe[32768];
    const DWORD length = GetModuleFileNameW(nullptr, exe, 32768);
    if (ec || length == 0 || length >= 32768) return;
    std::wstring command = L"\"" + std::wstring(exe) + L"\" --rip-sounds \"" + into.wstring() +
                           L"\" --rom \"" + std::filesystem::u8path(rom).wstring() + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe, command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &startup,
                        &process)) {
        std::fprintf(stderr, "[fsr] menu sounds not recorded: cannot start (%lu)\n", GetLastError());
        return;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
#else
    (void)rom;
#endif
}

void MenuSounds::load() {
    if (!device_) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return;
        SDL_AudioSpec want{};
        want.freq = kRate;
        want.format = AUDIO_S16SYS;
        want.channels = 1;
        want.samples = 512;
        device_ = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
        if (!device_) return;
        SDL_PauseAudioDevice(device_, 0);
    }
    for (int i = 0; i < kCues; ++i) {
        if (!sound_[i].empty()) continue;
        std::error_code ec;
        std::filesystem::path file = folder_ / kNames[i];
        if (!std::filesystem::exists(file, ec)) file = folder_ / "rom" / kFromRom[i];
        SDL_AudioSpec spec{};
        Uint8* data = nullptr;
        Uint32 bytes = 0;
        if (!SDL_LoadWAV(file.u8string().c_str(), &spec, &data, &bytes)) continue;
        SDL_AudioCVT cvt;
        if (SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq, AUDIO_S16SYS, 1, kRate) >= 0) {
            std::vector<std::uint8_t> buffer(static_cast<std::size_t>(bytes) *
                                             (cvt.needed ? cvt.len_mult : 1));
            std::copy(data, data + bytes, buffer.begin());
            cvt.buf = buffer.data();
            cvt.len = static_cast<int>(bytes);
            cvt.len_cvt = static_cast<int>(bytes);
            if (!cvt.needed || SDL_ConvertAudio(&cvt) == 0) {
                buffer.resize(static_cast<std::size_t>(cvt.len_cvt));
                sound_[i] = std::move(buffer);
            }
        }
        SDL_FreeWAV(data);
    }
}

void MenuSounds::play(Cue cue, int volume) {
    const std::vector<std::uint8_t>& sound = sound_[static_cast<int>(cue)];
    if (!device_ || sound.empty() || volume <= 0) return;
    std::vector<std::uint8_t> out(sound.size(), 0);
    SDL_MixAudioFormat(out.data(), sound.data(), AUDIO_S16SYS, static_cast<Uint32>(sound.size()),
                       SDL_MIX_MAXVOLUME * (volume > 100 ? 100 : volume) / 100);
    SDL_ClearQueuedAudio(device_);
    SDL_QueueAudio(device_, out.data(), static_cast<Uint32>(out.size()));
}

void MenuSounds::frame(bool enabled, bool clicked, int volume) {
    Cue cue = static_cast<Cue>(asked_.exchange(static_cast<int>(Cue::None)));
    if (clicked) cue = Cue::Accept;
    if (!enabled || folder_.empty()) return;
    // The recording may still be running: look again each second until all are in.
    const std::uint64_t now = SDL_GetTicks64();
    if (now >= next_look_) {
        next_look_ = now + 1000;
        load();
    }
    if (cue != Cue::None) play(cue, volume);
}

}  // namespace fsr::sounds
