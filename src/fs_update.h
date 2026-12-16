#pragma once
// fs_update.h — whether GitHub's latest release is newer than this program, and
// what to download from it (docs/DESIGN.md section 12). Text in, answer out:
// tests/fs_update_test.cpp. The request itself is fs_update_check.h.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace fsr::update {

constexpr std::size_t kMostJson = 1 << 20;   // a longer answer is not read
// The one file an installation takes, and the only place it is taken from.
constexpr std::string_view kAssetName = "Pedestal-win64.zip";
constexpr std::string_view kAssetBase = "https://github.com/Jyhsus/Pedestal/releases/download/";

struct Version {
    int major = 0, minor = 0, patch = 0;
};

// "0.0.3", or a tag such as "v0.0.3-alpha". Three numbers, or nothing.
std::optional<Version> parse_version(std::string_view text);

struct Release {
    std::string version;     // "0.0.3"
    std::string url;         // empty when the release has nothing installable
    std::string sha256;      // 64 lower-case hex digits, with url
    std::uint64_t size = 0;  // bytes, 0 if not said
};

// The release in `json` (GitHub's answer), if it is newer than `current`.
// Nothing for any other answer. `any_url` takes the file from anywhere (the
// test feed, FSR_UPDATE_FEED).
std::optional<Release> newer_release(std::string_view json, std::string_view current,
                                     bool any_url = false);

}  // namespace fsr::update
