#include "fs_update_job.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <vector>

#include "fs_update_apply.h"

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>
#endif

namespace fsr::update {

namespace fs = std::filesystem;

namespace {

constexpr std::uint64_t kMostDownload = 1ull << 30;       // no release is near this
constexpr std::uint64_t kLeastFree = 500ull << 20;        // the ZIP, its files and the old ones

#ifdef _WIN32
struct Internet {
    HINTERNET handle = nullptr;
    ~Internet() {
        if (handle) WinHttpCloseHandle(handle);
    }
};
#endif

}  // namespace

bool installable(const fs::path& root) {
    std::error_code ec;
    return fs::is_regular_file(root / "prebuilt" / "link.txt", ec);
}

bool start_program(const fs::path& root) {
#ifdef _WIN32
    const fs::path exe = root / "Pedestal.exe";
    std::wstring command = L"\"" + exe.wstring() + L"\"";
    STARTUPINFOW info{};
    info.cb = sizeof(info);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, root.c_str(),
                        &info, &process)) {
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
#else
    (void)root;
    return false;
#endif
}

std::string sha256_file(const fs::path& file) {
    std::string out;
#ifdef _WIN32
    std::ifstream in(file, std::ios::binary);
    if (!in) return out;
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return out;
    unsigned char sum[32];
    bool ok = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) == 0;
    std::vector<char> part(1 << 16);
    while (ok && in) {
        in.read(part.data(), static_cast<std::streamsize>(part.size()));
        if (in.gcount() > 0) {
            ok = BCryptHashData(hash, reinterpret_cast<PUCHAR>(part.data()),
                                static_cast<ULONG>(in.gcount()), 0) == 0;
        }
    }
    ok = ok && !in.bad() && BCryptFinishHash(hash, sum, sizeof(sum), 0) == 0;
    if (hash) BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!ok) return out;
    for (const unsigned char byte : sum) {
        char two[3];
        std::snprintf(two, sizeof(two), "%02x", byte);
        out += two;
    }
#else
    (void)file;
#endif
    return out;
}

Job::~Job() {
    cancel();
    if (thread_.joinable()) thread_.join();
}

void Job::start(const Release& release, const fs::path& root) {
    if (busy_) return;
    if (thread_.joinable()) thread_.join();
    cancel_ = false;
    busy_ = true;
    {
        const std::lock_guard<std::mutex> hold(mutex_);
        progress_ = Progress{};
        progress_.step = Step::Download;
        progress_.total = release.size;
    }
    thread_ = std::thread([this, release, root] { run(release, root); });
}

void Job::cancel() { cancel_ = true; }

Progress Job::progress() const {
    const std::lock_guard<std::mutex> hold(mutex_);
    return progress_;
}

void Job::set(Step step) {
    const std::lock_guard<std::mutex> hold(mutex_);
    progress_.step = step;
}

void Job::run(Release release, fs::path root) {
    const fs::path work = root / "update", zip = work / "Pedestal-win64.zip", out = work / "nuevo";
    std::error_code ec;
    std::string error;
    bool installed = false;
    try {
        const Lock lock(root);
        const auto work_it = [&]() -> bool {
            if (!lock.held()) {
                error = "another window is updating or preparing the game, or the folder cannot be written to";
                return false;
            }
            const fs::space_info space = fs::space(root, ec);
            if (!ec && space.available < std::max(kLeastFree, release.size * 4)) {
                error = "not enough free space: about 500 MB are needed";
                return false;
            }
            if (!download(release.url, zip, &error)) return false;
            set(Step::Check);
            if (release.sha256.empty() || sha256_file(zip) != release.sha256) {
                error = "the download does not match the release (SHA-256)";
                return false;
            }
            set(Step::Extract);
            std::string listing;
            if (!tar(work, L"-tf Pedestal-win64.zip", &listing, &error)) return false;
            std::istringstream lines(listing);
            for (std::string line; std::getline(lines, line);) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!line.empty() && !safe_listing(line)) {
                    error = "unexpected entry in the package: " + line;
                    return false;
                }
            }
            fs::remove_all(out, ec);
            fs::create_directories(out, ec);
            if (!tar(work, L"-xf Pedestal-win64.zip -C nuevo", nullptr, &error)) return false;
            if (!fs::is_regular_file(out / "Pedestal" / "Pedestal.exe", ec)) {
                error = "the package has no Pedestal.exe";
                return false;
            }
            if (cancel_) return false;
            set(Step::Install);
            return apply(root, out / "Pedestal", &error);
        };
        installed = work_it();
        if (lock.held()) {
            fs::remove(zip, ec);
            fs::remove_all(out, ec);
        }
    } catch (const std::exception& e) {
        error = e.what();
    }
    {
        const std::lock_guard<std::mutex> hold(mutex_);
        progress_.step = installed ? Step::Done : cancel_ ? Step::Cancelled : Step::Failed;
        if (progress_.step == Step::Failed) progress_.error = error;
    }
    busy_ = false;
}

bool Job::download(const std::string& url, const fs::path& to, std::string* error) {
    std::error_code ec;
    fs::remove(to, ec);
    // The test feed gives a file of this PC instead of an address.
    if (url.rfind("https://", 0) != 0) {
        fs::copy_file(fs::path(url), to, ec);
        if (ec) *error = "cannot read " + url + ": " + ec.message();
        return !ec;
    }
#ifdef _WIN32
    const std::wstring wide(url.begin(), url.end());   // GitHub's addresses are ASCII
    wchar_t host[256], path[2048], extra[2048];
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 2048;
    parts.lpszExtraInfo = extra;
    parts.dwExtraInfoLength = 2048;
    if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts)) {
        *error = "unexpected address";
        return false;
    }
    const std::wstring target = std::wstring(path) + extra;
    Internet session, connection, request;
    session.handle = WinHttpOpen(L"Pedestal", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session.handle) WinHttpSetTimeouts(session.handle, 10000, 10000, 10000, 10000);
    if (session.handle) connection.handle = WinHttpConnect(session.handle, host, parts.nPort, 0);
    if (connection.handle) {
        request.handle = WinHttpOpenRequest(connection.handle, L"GET", target.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                            WINHTTP_FLAG_SECURE);
    }
    DWORD status = 0, size = sizeof(status);
    if (!request.handle ||
        !WinHttpSendRequest(request.handle, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.handle, nullptr) ||
        !WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) ||
        status != 200) {
        *error = "cannot download the new version" + (status ? " (HTTP " + std::to_string(status) + ")" : std::string());
        return false;
    }
    std::ofstream file(to, std::ios::binary);
    std::vector<char> part(1 << 16);
    std::uint64_t got = 0;
    for (;;) {
        DWORD read = 0;
        if (cancel_) return false;
        if (!WinHttpReadData(request.handle, part.data(), static_cast<DWORD>(part.size()), &read)) {
            *error = "the download was cut off";
            return false;
        }
        if (!read) break;
        got += read;
        file.write(part.data(), read);
        if (!file || got > kMostDownload) {
            *error = "cannot write the download";
            return false;
        }
        const std::lock_guard<std::mutex> hold(mutex_);
        progress_.got = got;
    }
    file.close();
    if (!file) *error = "cannot write the download";
    return static_cast<bool>(file);
#else
    *error = "updates are only installed on Windows";
    return false;
#endif
}

bool Job::tar(const fs::path& folder, const wchar_t* arguments, std::string* output, std::string* error) {
#ifdef _WIN32
    wchar_t system[MAX_PATH];
    const UINT length = GetSystemDirectoryW(system, MAX_PATH);
    if (!length || length >= MAX_PATH) {
        *error = "cannot find Windows' tar.exe";
        return false;
    }
    const std::wstring exe = std::wstring(system) + L"\\tar.exe";
    std::wstring command = L"\"" + exe + L"\" " + arguments;
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    HANDLE read = nullptr, write = nullptr;
    if (!CreatePipe(&read, &write, &inherit, 0)) {
        *error = "cannot start tar.exe";
        return false;
    }
    SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW info{};
    info.cb = sizeof(info);
    info.dwFlags = STARTF_USESTDHANDLES;
    info.hStdOutput = write;
    info.hStdError = write;
    PROCESS_INFORMATION process{};
    const BOOL started = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE,
                                        CREATE_NO_WINDOW, nullptr, folder.c_str(), &info, &process);
    CloseHandle(write);
    if (!started) {
        CloseHandle(read);
        *error = "cannot start tar.exe";
        return false;
    }
    std::string said;
    for (;;) {
        DWORD waiting = 0;
        const bool open = PeekNamedPipe(read, nullptr, 0, nullptr, &waiting, nullptr);
        if (open && waiting) {
            char part[4096];
            DWORD got = 0;
            if (ReadFile(read, part, sizeof(part), &got, nullptr) && got && said.size() < (4u << 20)) {
                said.append(part, got);
            }
            continue;
        }
        if (!open || WaitForSingleObject(process.hProcess, 20) == WAIT_OBJECT_0) {
            if (open && PeekNamedPipe(read, nullptr, 0, nullptr, &waiting, nullptr) && waiting) continue;
            break;
        }
        if (cancel_) TerminateProcess(process.hProcess, 1);
    }
    DWORD code = 1;
    WaitForSingleObject(process.hProcess, INFINITE);
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    CloseHandle(read);
    if (code != 0) {
        *error = "the package cannot be opened" + (said.empty() ? std::string() : ": " + said.substr(0, 200));
        return false;
    }
    if (output) *output = std::move(said);
    return true;
#else
    (void)folder, (void)arguments, (void)output;
    *error = "updates are only installed on Windows";
    return false;
#endif
}

}  // namespace fsr::update
