#include "fs_update.h"

#include <array>
#include <tuple>
#include <vector>

namespace fsr::update {

namespace {

bool digit(char c) { return c >= '0' && c <= '9'; }

constexpr int kMostNumber = 100000;
constexpr int kMostDepth = 32;   // GitHub's answer nests three or four

// The little of JSON that the answer needs: it is walked once, keeping the tag
// and the files. Any fault spoils `ok`.
struct Json {
    std::string_view text;
    std::size_t at = 0;
    bool ok = true;

    void space() {
        while (at < text.size() && (text[at] == ' ' || text[at] == '\n' || text[at] == '\r' || text[at] == '\t')) ++at;
    }
    bool take(char c) {
        space();
        if (at >= text.size() || text[at] != c) return false;
        ++at;
        return true;
    }
    // A string's text; an escape is kept as the character after the backslash,
    // which is enough for names, addresses and sums.
    std::string string() {
        std::string out;
        if (!take('"')) {
            ok = false;
            return out;
        }
        while (at < text.size() && text[at] != '"') {
            if (text[at] == '\\') ++at;
            if (at < text.size()) out += text[at++];
        }
        if (!take('"')) ok = false;
        return out;
    }
    // "{ key: value, ... }": `member` reads the value of each key.
    template <class F>
    void object(F member) {
        if (!take('{')) {
            ok = false;
            return;
        }
        if (take('}')) return;
        do {
            const std::string key = string();
            if (!take(':')) ok = false;
            if (ok) member(key);
        } while (ok && take(','));
        if (!take('}')) ok = false;
    }
    template <class F>
    void array(F element) {
        if (!take('[')) {
            ok = false;
            return;
        }
        if (take(']')) return;
        do {
            element();
        } while (ok && take(','));
        if (!take(']')) ok = false;
    }
    // Passes over one value of any kind.
    void skip(int depth = 0) {
        space();
        if (!ok || at >= text.size() || depth > kMostDepth) {
            ok = false;
        } else if (text[at] == '"') {
            string();
        } else if (text[at] == '{') {
            object([&](const std::string&) { skip(depth + 1); });
        } else if (text[at] == '[') {
            array([&] { skip(depth + 1); });
        } else {
            const std::size_t from = at;
            while (at < text.size() && std::string_view(",]} \n\r\t").find(text[at]) == std::string_view::npos) ++at;
            if (at == from) ok = false;
        }
    }
    // A string's text, or "" for a value of another kind.
    std::string text_value() {
        space();
        if (at < text.size() && text[at] == '"') return string();
        skip();
        return {};
    }
};

struct Asset {
    std::string name, url, digest;
    std::uint64_t size = 0;
};

// "sha256:<64 hex>" -> the digits in lower case, or "".
std::string sha256_of(const std::string& digest) {
    constexpr std::string_view kPrefix = "sha256:";
    if (digest.size() != kPrefix.size() + 64 || digest.compare(0, kPrefix.size(), kPrefix) != 0) return {};
    std::string out = digest.substr(kPrefix.size());
    for (char& c : out) {
        if (c >= 'A' && c <= 'F') c = static_cast<char>(c - 'A' + 'a');
        if (!digit(c) && !(c >= 'a' && c <= 'f')) return {};
    }
    return out;
}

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

std::optional<Release> newer_release(std::string_view json, std::string_view current,
                                     bool any_url) {
    if (json.size() > kMostJson) return std::nullopt;
    Json in{json};
    std::string tag;
    std::vector<Asset> assets;
    in.object([&](const std::string& key) {
        if (key == "tag_name") {
            tag = in.text_value();
        } else if (key == "assets") {
            in.array([&] {
                Asset one;
                in.object([&](const std::string& field) {
                    if (field == "name") {
                        one.name = in.text_value();
                    } else if (field == "browser_download_url") {
                        one.url = in.text_value();
                    } else if (field == "digest") {
                        one.digest = in.text_value();
                    } else if (field == "size") {
                        in.space();
                        while (in.at < in.text.size() && digit(in.text[in.at]) && one.size < (1ull << 40)) {
                            one.size = one.size * 10 + static_cast<unsigned>(in.text[in.at++] - '0');
                        }
                    } else {
                        in.skip();
                    }
                });
                assets.push_back(std::move(one));
            });
        } else {
            in.skip();
        }
    });
    if (!in.ok) return std::nullopt;
    const auto latest = parse_version(tag);
    const auto mine = parse_version(current);
    if (!latest || !mine) return std::nullopt;
    if (std::tie(latest->major, latest->minor, latest->patch) <=
        std::tie(mine->major, mine->minor, mine->patch)) {
        return std::nullopt;
    }
    Release release;
    release.version = std::to_string(latest->major) + "." + std::to_string(latest->minor) + "." +
                      std::to_string(latest->patch);
    for (const Asset& asset : assets) {
        const std::string sum = sha256_of(asset.digest);
        if (asset.name != kAssetName || sum.empty() || asset.url.empty()) continue;
        if (!any_url && asset.url.compare(0, kAssetBase.size(), kAssetBase) != 0) continue;
        release.url = asset.url;
        release.sha256 = sum;
        release.size = asset.size;
        break;
    }
    return release;
}

}  // namespace fsr::update
