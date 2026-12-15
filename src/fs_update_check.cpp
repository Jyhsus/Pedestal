#include "fs_update_check.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#endif

namespace fsr::update {

namespace {

// Outlives the thread, which may still be waiting when the program ends.
struct State {
    std::mutex lock;
    std::optional<Release> newer;
    bool started = false;
    bool dismissed = false;
};

State& state() {
    static State* const one = new State;
    return *one;
}

void answer(const std::string& json, const std::string& current, bool test_feed) {
    const auto newer = newer_release(json, current, test_feed);
    const std::lock_guard<std::mutex> hold(state().lock);
    state().newer = newer;
}

#ifdef _WIN32
std::string ask_github() {
    std::string out;
    HINTERNET session = WinHttpOpen(L"Pedestal", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return out;
    WinHttpSetTimeouts(session, 5000, 5000, 5000, 5000);
    HINTERNET connection =
        WinHttpConnect(session, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET request =
        connection ? WinHttpOpenRequest(connection, L"GET",
                                        L"/repos/Jyhsus/Pedestal/releases/latest", nullptr,
                                        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                        WINHTTP_FLAG_SECURE)
                   : nullptr;
    DWORD status = 0, size = sizeof(status);
    if (request &&
        WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr) &&
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) &&
        status == 200) {
        char part[4096];
        DWORD got = 0;
        while (out.size() <= kMostJson && WinHttpReadData(request, part, sizeof(part), &got) && got) {
            out.append(part, got);
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return out;
}
#endif

}  // namespace

void start_check(const std::string& current) {
    {
        const std::lock_guard<std::mutex> hold(state().lock);
        if (state().started) return;
        state().started = true;
    }
    if (const char* feed = std::getenv("FSR_UPDATE_FEED")) {
        std::ifstream in(feed, std::ios::binary);
        answer(std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()),
               current, true);
        return;
    }
    if (std::getenv("LNG_SCRIPT")) return;
#ifdef _WIN32
    std::thread([current] { answer(ask_github(), current, false); }).detach();
#endif
}

std::optional<Release> found() {
    const std::lock_guard<std::mutex> hold(state().lock);
    if (state().dismissed) return std::nullopt;
    return state().newer;
}

std::optional<Release> available() {
    const std::lock_guard<std::mutex> hold(state().lock);
    return state().newer;
}

void dismiss() {
    const std::lock_guard<std::mutex> hold(state().lock);
    state().dismissed = true;
}

}  // namespace fsr::update
