#include "fs_update.h"

#include <array>
#include <tuple>

namespace fsr::update {

namespace {

bool digit(char c) { return c >= '0' && c <= '9'; }

constexpr int kMostNumber = 100000;

}  // namespace

std::optional<Version> parse_version(std::string_view text) {
    if (!text.empty() && (text[0] == 'v' || text[0] == 'V')) text.remove_prefix(1);
    std::array<int, 3> numbers{};
    std::size_t at = 0;
    for (int i = 0; i < 3; ++i) {
        if (i && (at >= text.size() || text[at++] != '.')) return std::nullopt;
        if (at >= text.size() || !digit(text[at])) return std::nullopt;
        for (; at < text.size() && digit(text[at]); ++at) {
            numbers[i] = numbers[i] * 10 + (text[at] - '0');
            if (numbers[i] > kMostNumber) return std::nullopt;
        }
    }
    return Version{numbers[0], numbers[1], numbers[2]};
}

std::optional<std::string> newer_in(std::string_view json, std::string_view current) {
    if (json.size() > kMostJson || json.empty() || json[0] != '{') return std::nullopt;
    constexpr std::string_view kKey = "\"tag_name\"";
    std::size_t at = json.find(kKey);
    if (at == std::string_view::npos) return std::nullopt;
    at += kKey.size();
    const auto skip = [&] {
        while (at < json.size() && (json[at] == ' ' || json[at] == '\n' || json[at] == '\r' || json[at] == '\t')) ++at;
    };
    skip();
    if (at >= json.size() || json[at++] != ':') return std::nullopt;
    skip();
    if (at >= json.size() || json[at++] != '"') return std::nullopt;
    const std::size_t end = json.find('"', at);
    if (end == std::string_view::npos) return std::nullopt;
    const auto latest = parse_version(json.substr(at, end - at));
    const auto mine = parse_version(current);
    if (!latest || !mine) return std::nullopt;
    if (std::tie(latest->major, latest->minor, latest->patch) <=
        std::tie(mine->major, mine->minor, mine->patch)) {
        return std::nullopt;
    }
    return std::to_string(latest->major) + "." + std::to_string(latest->minor) + "." +
           std::to_string(latest->patch);
}

}  // namespace fsr::update
