#pragma once
// fs_update_apply.h — puts an extracted release over an installation, and takes
// it back if that cannot be finished (docs/DESIGN.md section 12). The player's
// files are never touched. Files only, no network: tests/fs_update_apply_test.cpp.
//
// Everything is kept in <root>/update/: the new files (nuevo/), the ones they
// replace (anterior/), the list of what was done (en-curso.txt) and a copy of
// the saves (saves-copia/).

#include <filesystem>
#include <string>
#include <string_view>

namespace fsr::update {

// An entry of the release's ZIP as `tar -tf` lists it: inside "Pedestal/" and
// with nowhere else to go.
bool safe_listing(std::string_view entry);

// What is the player's, or the update's own: saves/, sessions/, update/, *.sav,
// *.ini. An update leaves it alone.
bool player_file(const std::filesystem::path& relative);

// Moves every file of `fresh` over `root`, Pedestal.exe last. False, with
// `error`, after putting back what had been changed.
bool apply(const std::filesystem::path& root, const std::filesystem::path& fresh,
           std::string* error);

// Undoes an apply() that was cut short.
void recover(const std::filesystem::path& root);

// Called when the program starts: recover(), then removes what a finished update
// left, but the copy of the saves. Nothing while another program is updating or
// preparing. True if it undid a change: the program then starts itself again.
bool tidy(const std::filesystem::path& root);

// Held while an update runs: one at a time, never with the game being made, and
// nothing is cleared under it.
class Lock {
public:
    explicit Lock(const std::filesystem::path& root);
    ~Lock();
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
    bool held() const { return handle_ != nullptr; }

private:
    void* handle_ = nullptr;
    void* preparing_ = nullptr;
};

}  // namespace fsr::update
