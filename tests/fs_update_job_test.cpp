// fs_update_job_test.cpp — a whole update from a local file (src/fs_update_job.h),
// in a temporary folder: no network.
//
//   ctest --test-dir build -R fs_update_job

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

#include "fs_update_job.h"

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

// A ZIP holding `folder` (made under `top`), by the system's tar.
fs::path zip(const fs::path& top, const std::string& folder, const std::string& name) {
    fs::current_path(top);
    const std::string command = "%SystemRoot%\\System32\\tar.exe -a -cf " + name + " " + folder;
    CHECK(std::system(command.c_str()) == 0);
    return top / name;
}

Progress finish(Job& job, const Release& release, const fs::path& root) {
    job.start(release, root);
    for (int i = 0; i < 600 && job.busy(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    return job.progress();
}

}  // namespace

int main() {
    const fs::path top = fs::temp_directory_path() / "fs_update_job_test";
    const fs::path start = fs::current_path();
    fs::remove_all(top);
    put(top / "abc", "abc");
    CHECK(sha256_file(top / "abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256_file(top / "nothing").empty());

    put(top / "Pedestal" / "Pedestal.exe", "new exe");
    put(top / "Pedestal" / "assets" / "b.txt", "new b");
    put(top / "Pedestal" / "prebuilt" / "link.txt", "new link");
    put(top / "Elsewhere" / "Pedestal.exe", "not this");
    const fs::path good = zip(top, "Pedestal", "good.zip");
    const fs::path other = zip(top, "Elsewhere", "other.zip");
    put(top / "cut.zip", get(good).substr(0, get(good).size() / 2));

    const fs::path root = top / "with space" / "Jos\xc3\xa9" / "Pedestal";
    CHECK(!installable(root));
    put(root / "prebuilt" / "link.txt", "old link");
    put(root / "Pedestal.exe", "old exe");
    put(root / "saves" / "four.sav", "my save");
    CHECK(installable(root));

    const auto release = [](const fs::path& file, const std::string& sum) {
        Release r;
        r.version = "9.9.9";
        r.url = file.string();
        r.sha256 = sum;
        return r;
    };
    Job job;
    CHECK(job.progress().step == Step::Idle);
    const Release bad[] = {release(good, std::string(64, '0')), release(other, sha256_file(other)),
                           release(top / "cut.zip", sha256_file(top / "cut.zip")),
                           release(top / "nothing.zip", std::string(64, '0'))};
    for (const Release& one : bad) {
        const Progress p = finish(job, one, root);
        CHECK(p.step == Step::Failed && !p.error.empty());
        CHECK(get(root / "Pedestal.exe") == "old exe");
        CHECK(!fs::exists(root / "assets"));
        CHECK(!fs::exists(root / "update" / "nuevo"));
        CHECK(!fs::exists(root / "update" / "Pedestal-win64.zip"));
    }
    // And after failing, the good one goes in.
    const Progress p = finish(job, release(good, sha256_file(good)), root);
    CHECK(p.step == Step::Done);
    if (p.step != Step::Done) std::fprintf(stderr, "%s\n", p.error.c_str());
    CHECK(get(root / "Pedestal.exe") == "new exe");
    CHECK(get(root / "assets" / "b.txt") == "new b");
    CHECK(get(root / "prebuilt" / "link.txt") == "new link");
    CHECK(get(root / "saves" / "four.sav") == "my save");

    fs::current_path(start);
    fs::remove_all(top);
    if (!failures) std::puts("fs_update_job: all checks passed");
    return failures ? 1 : 0;
}
