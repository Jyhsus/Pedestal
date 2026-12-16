// fs_ui_prefs_test.cpp — the launcher's theme and language file
// (src/fs_ui_prefs.h, docs/DESIGN.md section 12). No ROM, no SDL. Works in a
// folder of its own under the system's temporary directory.
//
//   ctest --test-dir build -R fs_ui_prefs

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include "fs_ui_prefs.h"

namespace {

namespace fs = std::filesystem;
using fsr::ui::Language;
using fsr::ui::Prefs;
using fsr::ui::Theme;

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (ok) return;
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
}
#define CHECK(x) check((x), #x, __LINE__)

Prefs loaded(const fs::path& file, const std::string& text) {
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << text;
    }
    Prefs prefs;
    fsr::ui::load(file, prefs);
    return prefs;
}

}  // namespace

int main() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path dir = fs::temp_directory_path() / ("fs_ui_prefs_test_" + std::to_string(stamp));
    fs::create_directories(dir);
    const fs::path file = dir / "ui.ini";

    // No file: dark and English.
    Prefs prefs;
    fsr::ui::load(file, prefs);
    CHECK(prefs.theme == Theme::Dark && prefs.language == Language::English);

    // Every combination survives a save and a load.
    for (const Theme theme : {Theme::Dark, Theme::Light}) {
        for (const Language language : {Language::English, Language::Spanish}) {
            CHECK(fsr::ui::save(file, {theme, language}));
            Prefs again{theme == Theme::Dark ? Theme::Light : Theme::Dark,
                        language == Language::English ? Language::Spanish : Language::English};
            fsr::ui::load(file, again);
            CHECK(again.theme == theme && again.language == language);
        }
    }
    CHECK(!fs::exists(dir / "ui.ini.tmp"));

    // Bad values and unknown keys leave the defaults; a good key still counts.
    const Prefs bad = loaded(file, "theme = blue\nlanguage = fr\nfuture = 1\n");
    CHECK(bad.theme == Theme::Dark && bad.language == Language::English);
    const Prefs mixed = loaded(file, "[ui]\r\n; note\r\ntheme=light # yes\r\nlanguage =\r\n");
    CHECK(mixed.theme == Theme::Light && mixed.language == Language::English);

    // The window: fullscreen until said otherwise, also with an older file.
    CHECK(mixed.fullscreen && mixed.window_x == -1 && mixed.window_y == -1);
    CHECK(mixed.window_w == 1280 && mixed.window_h == 720);
    const Prefs windowed = loaded(file, "screen = window\nwindow = -1920,40,1600,900\n");
    CHECK(!windowed.fullscreen && windowed.window_x == -1920 && windowed.window_y == 40);
    CHECK(windowed.window_w == 1600 && windowed.window_h == 900);
    for (const char* wrong : {"screen = tiny\nwindow = 1,2,0,0\n", "window = 1,2,800\n",
                              "window = 1,2,800,600,9\n", "window = a,b,c,d\n"}) {
        const Prefs kept = loaded(file, wrong);
        CHECK(kept.fullscreen && kept.window_x == -1 && kept.window_w == 1280 && kept.window_h == 720);
    }
    Prefs place;
    place.fullscreen = false;
    place.window_x = 100;
    place.window_y = 50;
    place.window_w = 1000;
    place.window_h = 700;
    CHECK(fsr::ui::save(file, place));
    Prefs restored;
    fsr::ui::load(file, restored);
    CHECK(!restored.fullscreen && restored.window_x == 100 && restored.window_y == 50 &&
          restored.window_w == 1000 && restored.window_h == 700);

    // Looking for updates: on unless turned off.
    CHECK(Prefs{}.discord);
    CHECK(!loaded(file, "discord = off\n").discord);
    CHECK(loaded(file, "discord = maybe\n").discord);
    {
        Prefs hidden;
        hidden.discord = false;
        std::string why;
        CHECK(save(file, hidden, &why));
        Prefs kept;
        load(file, kept);
        CHECK(!kept.discord);
    }
    {   // Settings' choices win over what the file had; the window's stay the file's.
        Prefs before;
        before.fullscreen = false;
        before.window_x = 7;
        std::string why;
        CHECK(save(file, before, &why));
        Prefs chosen;
        chosen.theme = Theme::Light;
        chosen.language = Language::Spanish;
        chosen.check_updates = false;
        chosen.discord = false;
        CHECK(save_choices(file, chosen, &why));
        Prefs kept;
        load(file, kept);
        CHECK(kept.theme == Theme::Light && kept.language == Language::Spanish);
        CHECK(!kept.check_updates && !kept.discord);
        CHECK(!kept.fullscreen && kept.window_x == 7);
    }
    CHECK(Prefs{}.check_updates);
    CHECK(!loaded(file, "updates = off\n").check_updates);
    CHECK(loaded(file, "updates = maybe\n").check_updates);
    Prefs quiet;
    quiet.check_updates = false;
    CHECK(fsr::ui::save(file, quiet));
    Prefs kept_off;
    fsr::ui::load(file, kept_off);
    CHECK(!kept_off.check_updates);

    std::string error;
    CHECK(!fsr::ui::save(dir / "no_such_folder" / "x.ini", {}, &error));
    CHECK(!error.empty());

    CHECK(std::strcmp(fsr::ui::tr("Play", "Jugar"), "Play") == 0);
    fsr::ui::set_language(Language::Spanish);
    CHECK(std::strcmp(fsr::ui::tr("Play", "Jugar"), "Jugar") == 0);

    std::error_code ec;
    fs::remove_all(dir, ec);
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("fs_ui_prefs: ok\n");
    return 0;
}
