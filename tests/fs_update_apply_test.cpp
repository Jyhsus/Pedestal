// fs_update_apply_test.cpp — replacing an installation's files and taking the
// change back (src/fs_update_apply.h), in a temporary folder.
//
//   ctest --test-dir build -R fs_update_apply

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

#include "fs_update_apply.h"

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (ok) return;
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
}
#define CHECK(x) check((x), #x, __LINE__)

namespace fs = std::filesystem;
using namespace fsr::update;

void put(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

std::string get(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return "(none)";
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// An installation with the player's files, and a release to put over it.
fs::path make(const char* name) {
    const fs::path top = fs::temp_directory_path() / "fs_update_apply_test" / name;
    fs::remove_all(top);
    const fs::path root = top / "Pedestal", fresh = root / "update" / "nuevo" / "Pedestal";
    put(root / "Pedestal.exe", "old exe");
    put(root / "assets" / "a.txt", "old a");
    put(root / "mine.txt", "mine");
    put(root / "saves" / "four.sav", "my save");
    put(root / "fsr_settings.ini", "my choices");
    put(fresh / "Pedestal.exe", "new exe");
    put(fresh / "assets" / "a.txt", "new a");
    put(fresh / "assets" / "b.txt", "new b");
    put(fresh / "saves" / "four.sav", "not mine");
    put(fresh / "fsr_settings.ini", "not mine");
    return root;
}

void unchanged(const fs::path& root) {
    CHECK(get(root / "Pedestal.exe") == "old exe");
    CHECK(get(root / "assets" / "a.txt") == "old a");
    CHECK(get(root / "assets" / "b.txt") == "(none)");
    CHECK(get(root / "saves" / "four.sav") == "my save");
    CHECK(!fs::exists(root / "update" / "en-curso.txt"));
}

}  // namespace

int main() {
    CHECK(safe_listing("Pedestal/"));
    CHECK(safe_listing("Pedestal/assets/a.tga"));
    CHECK(!safe_listing("Other/a"));
    CHECK(!safe_listing("Pedestal/../a"));
    CHECK(!safe_listing("Pedestal/a/../../b"));
    CHECK(!safe_listing("Pedestal\\..\\a"));
    CHECK(!safe_listing("/Pedestal/a"));
    CHECK(!safe_listing("C:/Pedestal/a"));
    CHECK(!safe_listing("Pedestal/C:x"));
    CHECK(!safe_listing(""));

    CHECK(player_file("saves/four.sav"));
    CHECK(player_file("Saves/x"));
    CHECK(player_file("sessions/1/session.log"));
    CHECK(player_file("update/x"));
    CHECK(player_file("a/b.SAV"));
    CHECK(player_file("keybinds.ini"));
    CHECK(!player_file("Pedestal.exe"));
    CHECK(!player_file("assets/savesmith.tga"));

    std::string error;
    {
        const fs::path root = make("plain");
        CHECK(apply(root, root / "update" / "nuevo" / "Pedestal", &error));
        CHECK(get(root / "Pedestal.exe") == "new exe");
        CHECK(get(root / "assets" / "a.txt") == "new a");
        CHECK(get(root / "assets" / "b.txt") == "new b");
        CHECK(get(root / "mine.txt") == "mine");
        CHECK(get(root / "saves" / "four.sav") == "my save");
        CHECK(get(root / "fsr_settings.ini") == "my choices");
        CHECK(get(root / "update" / "saves-copia" / "four.sav") == "my save");
        CHECK(!fs::exists(root / "update" / "en-curso.txt"));
        recover(root);   // nothing to undo
        CHECK(get(root / "assets" / "a.txt") == "new a");
        tidy(root);
        CHECK(!fs::exists(root / "update" / "anterior"));
        CHECK(!fs::exists(root / "update" / "nuevo"));
        CHECK(fs::exists(root / "update" / "saves-copia" / "four.sav"));
    }
#ifdef _WIN32
    {   // a file another program holds: everything goes back
        const fs::path root = make("held");
        const HANDLE held = CreateFileW((root / "Pedestal.exe").c_str(), GENERIC_READ, 0, nullptr,
                                        OPEN_EXISTING, 0, nullptr);
        CHECK(held != INVALID_HANDLE_VALUE);
        error.clear();
        CHECK(!apply(root, root / "update" / "nuevo" / "Pedestal", &error));
        CHECK(!error.empty());
        CloseHandle(held);
        unchanged(root);
    }
#endif
    {   // cut short: the next start puts it back
        const fs::path root = make("cut");
        put(root / "update" / "anterior" / "assets" / "a.txt", "old a");
        put(root / "assets" / "a.txt", "new a");
        put(root / "assets" / "b.txt", "new b");
        // the last line was written, but that file was not yet moved
        put(root / "update" / "en-curso.txt", "M assets/a.txt\nN assets/b.txt\nM Pedestal.exe\nN ../mine.txt\n");
        put(root.parent_path() / "mine.txt", "outside");
        {   // not while another program is at it
            const Lock other(root);
            tidy(root);
            CHECK(fs::exists(root / "update" / "en-curso.txt"));
        }
        tidy(root);
        CHECK(!fs::exists(root / "update" / "anterior"));
        unchanged(root);
        CHECK(get(root.parent_path() / "mine.txt") == "outside");
    }
    {   // one update at a time
        const fs::path root = make("lock");
        const Lock first(root);
        CHECK(first.held());
        const Lock second(root);
        CHECK(!second.held());
        tidy(root);
        CHECK(fs::exists(root / "update" / "nuevo"));
    }
#ifdef _WIN32
    {   // what an earlier update left and cannot be removed is never put back later
        const fs::path root = make("stale");
        put(root / "update" / "anterior" / "assets" / "a.txt", "very old");
        const HANDLE held = CreateFileW((root / "update" / "anterior" / "assets" / "a.txt").c_str(),
                                        GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(held != INVALID_HANDLE_VALUE);
        CHECK(!apply(root, root / "update" / "nuevo" / "Pedestal", &error));
        CloseHandle(held);
        unchanged(root);
    }
    {   // never while the game is being made, and the other way round (prepare.lock)
        const fs::path root = make("preparing");
        const HANDLE preparing = CreateFileW((root / "prepare.lock").c_str(), GENERIC_READ | GENERIC_WRITE,
                                             0, nullptr, OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        CHECK(!Lock(root).held());
        CloseHandle(preparing);
        const Lock lock(root);
        CHECK(lock.held());
        const HANDLE other = CreateFileW((root / "prepare.lock").c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                                         nullptr, OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        CHECK(other == INVALID_HANDLE_VALUE);
        if (other != INVALID_HANDLE_VALUE) CloseHandle(other);
    }
#endif
    {   // a list cut short while being written: its last, unfinished line is not a file
        const fs::path root = make("cutline");
        put(root / "update" / "en-curso.txt", "N assets/b.txt\nN assets");
        CHECK(tidy(root));
        CHECK(get(root / "assets" / "a.txt") == "old a");
        CHECK(!tidy(root));   // nothing left to undo
    }
    fs::remove_all(fs::temp_directory_path() / "fs_update_apply_test");
    if (!failures) std::puts("fs_update_apply: all checks passed");
    return failures ? 1 : 0;
}
