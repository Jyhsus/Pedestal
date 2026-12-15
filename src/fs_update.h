#pragma once
// fs_update.h — whether GitHub's latest release is newer than this program
// (docs/DESIGN.md section 12). Text in, answer out: tests/fs_update_test.cpp.
// The request itself is fs_update_check.h.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace fsr::update {

constexpr std::size_t kMostJson = 1 << 20;   // a longer answer is not read

struct Version {
    int major = 0, minor = 0, patch = 0;
};

// "0.0.3", or a tag such as "v0.0.3-alpha". Three numbers, or nothing.
std::optional<Version> parse_version(std::string_view text);

// The version of the release in `json` (its "tag_name"), if it is newer than
// `current`: "0.0.3". Nothing for any other answer.
std::optional<std::string> newer_in(std::string_view json, std::string_view current);

}  // namespace fsr::update
