#pragma once
// fs_ui_prefs.h — the launcher's theme and language and the program's window,
// kept next to the executable (docs/DESIGN.md section 12). SDL-free so
// tests/fs_ui_prefs_test.cpp can check it.
//
//   version = 1
//   theme = dark         dark or light
//   language = en        en or es
//   screen = fullscreen  fullscreen or window
//   window = X,Y,W,H     the window's place when not fullscreen
//   updates = on         on or off
//   sounds = on          on or off
//
// Game settings stay where they were (config.ini, fsr_local_settings.ini).

#include <filesystem>
#include <string>

namespace fsr::ui {

constexpr const char* kFileName = "fsr_launcher_ui.ini";

enum class Theme { Dark, Light };
enum class Language { English, Spanish };

struct Prefs {
    Theme theme = Theme::Dark;
    Language language = Language::English;
    // The program's one window (fs_window.h): its mode and, when windowed, its
    // place. x and y of -1: none kept yet, the window is centred.
    bool fullscreen = true;
    int window_x = -1, window_y = -1, window_w = 1280, window_h = 720;
    // Ask GitHub for a newer release when the launcher opens (fs_update_check.h).
    bool check_updates = true;
    // Say on the player's Discord profile that they are playing (fs_discord.h).
    bool discord = true;
    // The menus' own sounds (fs_sounds.h).
    bool sounds = true;
};

// Reads the file into prefs. A missing or unreadable file, an absent key or a
// bad value leaves that field as it is.
void load(const std::filesystem::path& file, Prefs& prefs);

// Writes the file through a temporary one. False, with *error set, when it
// cannot be written; an older file then stays as it was.
bool save(const std::filesystem::path& file, const Prefs& prefs, std::string* error = nullptr);

// Writes what Settings chooses, keeping the window's mode and place as the file
// has them now (fs_window.h keeps those).
bool save_choices(const std::filesystem::path& file, const Prefs& prefs, std::string* error = nullptr);

// The language tr() answers in, for the launcher and the file screen.
void set_language(Language language);
Language language();

// Both texts are UTF-8 literals; returns the one in the current language.
const char* tr(const char* english, const char* spanish);

}  // namespace fsr::ui
