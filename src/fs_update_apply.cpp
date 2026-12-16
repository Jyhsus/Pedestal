#include "fs_update_apply.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <vector>

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#endif

namespace fsr::update {

namespace fs = std::filesystem;

namespace {

constexpr const char* kFolder = "update";
constexpr const char* kJournal = "en-curso.txt";
constexpr const char* kProgram = "Pedestal.exe";

std::string lower(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
}

std::string utf8(const fs::path& path) {
    const auto text = path.generic_u8string();   // a u8string from C++20 on
    return std::string(text.begin(), text.end());
}

// A path an update may write to: relative, going down only, not the player's.
bool ours(const fs::path& relative) {
    if (relative.empty() || relative.has_root_path()) return false;
    for (const fs::path& part : relative) {
        if (part == "..") return false;
    }
    return !player_file(relative);
}

// The whole list is on the disk before the first file is moved: one forced
// write for all of them (one for each took over 20 s on a 5,400 rpm disk).
bool write_list(const fs::path& file, const std::string& list) {
    fs::path aside = file;
    aside += ".tmp";
#ifdef _WIN32
    std::FILE* out = _wfopen(aside.c_str(), L"wb");
#else
    std::FILE* out = std::fopen(aside.c_str(), "wb");
#endif
    if (!out) return false;
    bool ok = std::fwrite(list.data(), 1, list.size(), out) == list.size() && !std::fflush(out);
#ifdef _WIN32
    ok = ok && !_commit(_fileno(out));
#endif
    ok = !std::fclose(out) && ok;
    std::error_code ec;
    if (ok) fs::rename(aside, file, ec);
    return ok && !ec;
}

}  // namespace

bool safe_listing(std::string_view entry) {
    if (entry.rfind("Pedestal/", 0) != 0 || entry.find('\\') != std::string_view::npos ||
        entry.find(':') != std::string_view::npos) {
        return false;
    }
    for (std::size_t from = 0; from < entry.size();) {
        const std::size_t end = std::min(entry.find('/', from), entry.size());
        if (entry.substr(from, end - from) == "..") return false;
        from = end + 1;
    }
    return true;
}

bool player_file(const fs::path& relative) {
    if (relative.empty()) return false;
    const std::string first = lower(utf8(*relative.begin()));
    if (first == "saves" || first == "sessions" || first == kFolder) return true;
    const std::string extension = lower(utf8(relative.extension()));
    // ".ini" alone is a name, not an extension, to std::filesystem.
    const std::string name = lower(utf8(relative.filename()));
    return extension == ".sav" || extension == ".ini" || name == ".sav" || name == ".ini";
}

bool apply(const fs::path& root, const fs::path& fresh, std::string* error) {
    const fs::path work = root / kFolder, previous = work / "anterior";
    const auto fail = [&](const std::string& text) {
        if (error) *error = text;
        return false;
    };
    recover(root);
    std::error_code ec;
    if (fs::exists(work / kJournal, ec)) return fail("an earlier update could not be undone");

    std::vector<fs::path> files;
    for (fs::recursive_directory_iterator it(fresh, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const fs::path relative = it->path().lexically_relative(fresh);
        if (ours(relative)) files.push_back(relative);
    }
    if (ec || files.empty()) return fail("the new files cannot be read");
    // The program that starts everything goes in last, when the rest is there.
    std::stable_partition(files.begin(), files.end(), [](const fs::path& p) { return p != kProgram; });

    fs::remove_all(previous, ec);
    // Something left from before would be taken for this update's and put back.
    if (fs::exists(previous, ec)) return fail("an earlier update left files that are in use; try again after a restart");
    fs::create_directories(previous, ec);
    if (ec) return fail("cannot write in the program's folder");
    if (fs::is_directory(root / "saves", ec)) {
        fs::remove_all(work / "saves-copia", ec);
        fs::copy(root / "saves", work / "saves-copia", fs::copy_options::recursive, ec);
        if (ec) return fail("cannot copy the saves first: " + ec.message());
    }

    // M: a file that is replaced; N: one that was not there.
    std::string list;
    for (const fs::path& relative : files) {
        list += fs::exists(root / relative, ec) ? "M " : "N ";
        list += utf8(relative) + '\n';
    }
    if (!write_list(work / kJournal, list)) return fail("cannot write in the program's folder");
    std::string problem;
    for (const fs::path& relative : files) {
        const fs::path target = root / relative, kept = previous / relative;
        ec.clear();
        if (fs::exists(target, ec)) {
            fs::create_directories(kept.parent_path(), ec);
            if (!ec) fs::rename(target, kept, ec);
        }
        if (!ec) fs::create_directories(target.parent_path(), ec);
        if (!ec) fs::rename(fresh / relative, target, ec);
        if (ec) {
            problem = "cannot replace " + utf8(relative) + ": " + ec.message();
            break;
        }
    }
    if (!problem.empty()) {
        recover(root);
        return fail(problem);
    }
    // With the list still there, the next start would undo the update.
    if (!fs::remove(work / kJournal, ec)) {
        recover(root);
        return fail("cannot finish the update");
    }
    return true;
}

void recover(const fs::path& root) {
    const fs::path work = root / kFolder;
    std::vector<std::string> lines;
    {
        std::ifstream in(work / kJournal, std::ios::binary);
        if (!in) return;
        // A line without its end was cut while being written: it names nothing.
        for (std::string line; std::getline(in, line) && !in.eof();) lines.push_back(line);
    }
    std::error_code ec;
    bool all = true;
    for (auto line = lines.rbegin(); line != lines.rend(); ++line) {
        if (line->size() < 3 || (*line)[1] != ' ') continue;
        const std::string text = line->substr(2);
        const fs::path relative = fs::u8path(text);
        if (!ours(relative)) continue;
        const fs::path target = root / relative, kept = work / "anterior" / relative;
        const bool moved = (*line)[0] == 'M';
        // A replaced file that is not in the folder was never moved.
        if (moved && !fs::exists(kept, ec)) continue;
        if (fs::exists(target, ec) && !fs::remove(target, ec)) {
            // A program that is running cannot be removed, but can be renamed.
            fs::path aside = target;
            aside += ".nuevo";
            fs::rename(target, aside, ec);
        }
        if (moved) {
            fs::rename(kept, target, ec);
            if (ec) all = false;
        } else if (fs::exists(target, ec)) {
            all = false;
        }
    }
    // What could not be put back is tried again at the next start.
    if (all) fs::remove(work / kJournal, ec);
}

bool tidy(const fs::path& root) {
    const fs::path work = root / kFolder;
    std::error_code ec;
    if (!fs::is_directory(work, ec)) return false;
    const Lock lock(root);
    if (!lock.held()) return false;
    const bool cut = fs::exists(work / kJournal, ec);
    recover(root);
    if (fs::exists(work / kJournal, ec)) return false;
    fs::remove_all(work / "anterior", ec);
    fs::remove_all(work / "nuevo", ec);
    std::vector<fs::path> downloads;
    for (fs::directory_iterator it(work, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() == ".zip") downloads.push_back(it->path());
    }
    for (const fs::path& file : downloads) fs::remove(file, ec);
    return cut;
}

#ifdef _WIN32
namespace {

// A file opened with no sharing, gone when closed: nullptr if another has it.
void* hold(const fs::path& file) {
    for (int attempt = 0; attempt < 20; ++attempt) {
        const HANDLE h = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                                     FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (h != INVALID_HANDLE_VALUE) return h;
        // A lock just closed answers "access denied" while it is being removed.
        if (GetLastError() != ERROR_ACCESS_DENIED) break;
        Sleep(25);
    }
    return nullptr;
}

}  // namespace
#endif

Lock::Lock(const fs::path& root) {
    std::error_code ec;
    fs::create_directories(root / kFolder, ec);
#ifdef _WIN32
    handle_ = hold(root / kFolder / "lock");
    // prepare.lock (fs_prepare.h): the game is not made while files are replaced,
    // nor files replaced while it is made.
    if (handle_) preparing_ = hold(root / "prepare.lock");
    if (handle_ && !preparing_) {
        CloseHandle(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }
#else
    handle_ = this;
#endif
}

Lock::~Lock() {
#ifdef _WIN32
    if (preparing_) CloseHandle(static_cast<HANDLE>(preparing_));
    if (handle_) CloseHandle(static_cast<HANDLE>(handle_));
#endif
}

}  // namespace fsr::update
