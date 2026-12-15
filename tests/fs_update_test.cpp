// fs_update_test.cpp — whether a release is newer (src/fs_update.h).
//
//   ctest --test-dir build -R fs_update

#include <cstdio>
#include <string>

#include "fs_update.h"

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (ok) return;
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
}
#define CHECK(x) check((x), #x, __LINE__)

using fsr::update::newer_release;
using fsr::update::parse_version;

std::string release(const char* tag) {
    return std::string("{\"url\":\"x\",\"tag_name\": \"") + tag + "\",\"name\":\"Pedestal\"}";
}

// The version of a newer release, or "".
std::string newer(const std::string& json, const char* current) {
    const auto r = newer_release(json, current);
    return r ? r->version : std::string();
}

const std::string kSum(64, 'a');
const std::string kUrl = "https://github.com/Jyhsus/Pedestal/releases/download/v9.9.9/Pedestal-win64.zip";

// GitHub's answer, cut down to what matters, with the two files of a release.
std::string with_asset(const std::string& name, const std::string& url, const std::string& digest) {
    return "{\"tag_name\":\"v9.9.9\",\"body\":\"a \\\"quoted\\\" note, {braces} and \\u00e1\",\"draft\":false,"
           "\"assets\":[{\"name\":\"Pedestal-sources-win64.zip\",\"browser_download_url\":\"" + kUrl +
           "x\",\"digest\":\"sha256:" + std::string(64, 'b') + "\",\"size\":7},"
           "{\"uploader\":{\"login\":\"x\",\"name\":\"no\"},\"name\":\"" + name + "\",\"size\":42358888,"
           "\"digest\":" + (digest.empty() ? std::string("null") : "\"" + digest + "\"") +
           ",\"browser_download_url\":\"" + url + "\"}]}";
}

}  // namespace

int main() {
    const auto v = parse_version("v0.0.3-alpha");
    CHECK(v && v->major == 0 && v->minor == 0 && v->patch == 3);
    CHECK(parse_version("1.2.3").has_value());
    CHECK(!parse_version("v"));
    CHECK(!parse_version("0.3"));
    CHECK(!parse_version(""));
    CHECK(!parse_version("1.2.99999999999999999999"));

    CHECK(newer(release("v0.0.3-alpha"), "0.0.2") == "0.0.3");
    CHECK(newer(release("v1.0.0"), "0.9.9") == "1.0.0");
    CHECK(newer(release("v0.0.10"), "0.0.9") == "0.0.10");
    CHECK(!newer_release(release("v0.0.2-alpha"), "0.0.2"));
    CHECK(!newer_release(release("v0.0.1-alpha"), "0.0.2"));
    CHECK(!newer_release(release("nightly"), "0.0.2"));
    CHECK(!newer_release("{\"message\":\"API rate limit exceeded\"}", "0.0.2"));
    CHECK(!newer_release("<html>v9.9.9</html>", "0.0.2"));
    CHECK(!newer_release("", "0.0.2"));
    CHECK(!newer_release("{\"tag_name\":", "0.0.2"));
    CHECK(!newer_release("{\"tag_name\": 9}", "0.0.2"));
    CHECK(!newer_release(release("v9.9.9") + std::string(fsr::update::kMostJson, ' '), "0.0.2"));

    CHECK(!newer_release(std::string(100000, '['), "0.0.2"));
    CHECK(!newer_release("{\"a\":" + std::string(100000, '['), "0.0.2"));

    const auto full = newer_release(with_asset("Pedestal-win64.zip", kUrl, "sha256:" + kSum), "0.0.2");
    CHECK(full && full->version == "9.9.9" && full->url == kUrl && full->sha256 == kSum &&
          full->size == 42358888u);
    // Anything not as expected: still announced, but nothing to install.
    const std::string bad[] = {
        with_asset("Other.zip", kUrl, "sha256:" + kSum),
        with_asset("Pedestal-win64.zip", "https://example.com/Pedestal-win64.zip", "sha256:" + kSum),
        with_asset("Pedestal-win64.zip", "http://github.com/Jyhsus/Pedestal/releases/download/a", "sha256:" + kSum),
        with_asset("Pedestal-win64.zip", kUrl, ""),
        with_asset("Pedestal-win64.zip", kUrl, "sha256:abc"),
        with_asset("Pedestal-win64.zip", kUrl, "md5:" + kSum),
        with_asset("Pedestal-win64.zip", kUrl, "sha256:" + std::string(64, 'z')),
        release("v9.9.9")};
    for (const std::string& json : bad) {
        const auto r = newer_release(json, "0.0.2");
        CHECK(r && r->version == "9.9.9" && r->url.empty() && r->sha256.empty());
    }
    const auto local = newer_release(with_asset("Pedestal-win64.zip", "C:/x/y.zip", "sha256:" + kSum), "0.0.2", true);
    CHECK(local && local->url == "C:/x/y.zip");

    if (!failures) std::puts("fs_update: all checks passed");
    return failures ? 1 : 0;
}
