#pragma once
// fs_update_job.h — downloads a release, checks it against GitHub's SHA-256,
// extracts it and installs it (fs_update_apply.h) on a thread of its own
// (docs/DESIGN.md section 12). Windows: WinHTTP, BCrypt and the system's
// tar.exe. tests/fs_update_job_test.cpp runs it on a local file.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

#include "fs_update.h"

namespace fsr::update {

enum class Step { Idle, Download, Check, Extract, Install, Done, Failed, Cancelled };

struct Progress {
    Step step = Step::Idle;
    std::uint64_t got = 0, total = 0;   // bytes downloaded; total 0 if unknown
    std::string error;                  // Failed: what happened, in English
};

// A folder made from the release's package (prebuilt/link.txt): the only kind
// that installs itself. A developer's build folder is left alone.
bool installable(const std::filesystem::path& root);

// Starts <root>/Pedestal.exe and returns at once: the new version, after an
// update. False when it cannot be started.
bool start_program(const std::filesystem::path& root);

// The file's SHA-256 as 64 lower-case hex digits, or "" if it cannot be read.
std::string sha256_file(const std::filesystem::path& file);

class Job {
public:
    Job() = default;
    ~Job();   // cancels and waits; an installation under way is finished
    Job(const Job&) = delete;
    Job& operator=(const Job&) = delete;

    void start(const Release& release, const std::filesystem::path& root);   // not while busy()
    void cancel();   // stops the download or the extraction
    bool busy() const { return busy_; }
    Progress progress() const;

private:
    void run(Release release, std::filesystem::path root);
    void set(Step step);
    bool download(const std::string& url, const std::filesystem::path& to, std::string* error);
    bool tar(const std::filesystem::path& folder, const wchar_t* arguments, std::string* output,
             std::string* error);

    std::thread thread_;
    std::atomic<bool> cancel_{false};
    std::atomic<bool> busy_{false};
    mutable std::mutex mutex_;
    Progress progress_;
};

}  // namespace fsr::update
