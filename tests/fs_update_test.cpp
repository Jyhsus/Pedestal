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

using fsr::update::newer_in;
using fsr::update::parse_version;

std::string release(const char* tag) {
    return std::string("{\"url\":\"x\",\"tag_name\": \"") + tag + "\",\"name\":\"Pedestal\"}";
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

    CHECK(newer_in(release("v0.0.3-alpha"), "0.0.2") == "0.0.3");
    CHECK(newer_in(release("v1.0.0"), "0.9.9") == "1.0.0");
    CHECK(newer_in(release("v0.0.10"), "0.0.9") == "0.0.10");
    CHECK(!newer_in(release("v0.0.2-alpha"), "0.0.2"));
    CHECK(!newer_in(release("v0.0.1-alpha"), "0.0.2"));
    CHECK(!newer_in(release("nightly"), "0.0.2"));
    CHECK(!newer_in("{\"message\":\"API rate limit exceeded\"}", "0.0.2"));
    CHECK(!newer_in("<html>v9.9.9</html>", "0.0.2"));
    CHECK(!newer_in("", "0.0.2"));
    CHECK(!newer_in("{\"tag_name\":", "0.0.2"));
    CHECK(!newer_in("{\"tag_name\": 9}", "0.0.2"));
    CHECK(!newer_in(release("v9.9.9") + std::string(fsr::update::kMostJson, ' '), "0.0.2"));

    if (!failures) std::puts("fs_update: all checks passed");
    return failures ? 1 : 0;
}
