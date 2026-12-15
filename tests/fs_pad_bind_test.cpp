// fs_pad_bind_test.cpp — the controller layouts (src/fs_pad_bind.h, docs/DESIGN.md
// section 12): defaults, swapping, the file's text and a bad file. No controller.
//
//   ctest --test-dir build -R fs_pad_bind

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "fs_pad_bind.h"

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (ok) return;
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
}
#define CHECK(x) check((x), #x, __LINE__)

using namespace fsr::padbind;

const Binding& of(Family f, Input i) { return layout(f).input[static_cast<int>(i)]; }

}  // namespace

int main() {
    // The defaults: A on the right-hand button, B on the lower one, L and R on the
    // shoulder and the trigger.
    for (const Family f : {Family::Xbox, Family::PlayStation, Family::Nintendo}) {
        CHECK(of(f, Input::A).part[0] == Part::East && of(f, Input::A).part[1] == Part::None);
        CHECK(of(f, Input::B).part[0] == Part::South);
        CHECK(of(f, Input::L).has(Part::LeftShoulder) && of(f, Input::L).has(Part::LeftTrigger));
        CHECK(of(f, Input::R).has(Part::RightShoulder) && of(f, Input::R).has(Part::RightTrigger));
        CHECK(of(f, Input::Start).has(Part::Start) && of(f, Input::Select).has(Part::Back));
    }
    CHECK(family_of(SDL_CONTROLLER_TYPE_PS4) == Family::PlayStation);
    CHECK(family_of(SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO) == Family::Nintendo);
    CHECK(family_of(SDL_CONTROLLER_TYPE_UNKNOWN) == Family::Xbox);

    // A part has one use: assigning the lower button to A swaps with B.
    // Pressing what an input already has keeps its trigger.
    const Binding shoulders = layout(Family::PlayStation).input[static_cast<int>(Input::L)];
    assign(Family::PlayStation, Input::L, Part::LeftShoulder);
    if (!(layout(Family::PlayStation).input[static_cast<int>(Input::L)].part[1] == shoulders.part[1] &&
          shoulders.part[1] == Part::LeftTrigger)) {
        std::fprintf(stderr, "FAIL: assigning what L has must keep the trigger\n");
        return 1;
    }
    assign(Family::PlayStation, Input::A, Part::South);
    CHECK(of(Family::PlayStation, Input::A).part[0] == Part::South);
    CHECK(of(Family::PlayStation, Input::B).part[0] == Part::East);
    // Another family is not touched.
    CHECK(of(Family::Xbox, Input::A).part[0] == Part::East);
    // A part of a pair: L gives up its shoulder to Start, which keeps what it had.
    assign(Family::PlayStation, Input::Start, Part::LeftShoulder);
    CHECK(of(Family::PlayStation, Input::Start).part[0] == Part::LeftShoulder);
    CHECK(!of(Family::PlayStation, Input::L).has(Part::LeftShoulder));
    CHECK(of(Family::PlayStation, Input::L).has(Part::LeftTrigger));
    CHECK(of(Family::PlayStation, Input::L).has(Part::Start));

    // Written and read back.
    const std::string text = to_text();
    reset(Family::PlayStation);
    CHECK(of(Family::PlayStation, Input::A).part[0] == Part::East);
    from_text(text);
    CHECK(of(Family::PlayStation, Input::A).part[0] == Part::South);
    CHECK(of(Family::PlayStation, Input::B).part[0] == Part::East);
    CHECK(of(Family::PlayStation, Input::L).has(Part::Start));

    // A bad file keeps the defaults of what it gets wrong, and ignores the rest.
    reset(Family::PlayStation);
    from_text("[playstation]\na = triangle\nb = west, north\nl = lshoulder, lstick, rstick\n"
              "junk\n[nobody]\na = south\n[xbox]\nstart = guide\n");
    CHECK(of(Family::PlayStation, Input::A).part[0] == Part::East);      // bad value: default
    CHECK(of(Family::PlayStation, Input::B).has(Part::West) && of(Family::PlayStation, Input::B).has(Part::North));
    CHECK(of(Family::PlayStation, Input::L).has(Part::LeftShoulder) && of(Family::PlayStation, Input::L).has(Part::LeftStick));
    CHECK(of(Family::Xbox, Input::Start).part[0] == Part::Guide);
    CHECK(of(Family::Nintendo, Input::A).part[0] == Part::East);

    // The file on disk.
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "fsr_pad_bind_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    set_file(dir / kFileName);
    reset(Family::Xbox);
    assign(Family::Xbox, Input::Select, Part::RightStick);
    std::string error;
    CHECK(save(&error));
    reset(Family::Xbox);
    load();
    CHECK(of(Family::Xbox, Input::Select).part[0] == Part::RightStick);
    CHECK(!fs::exists(dir / (std::string(kFileName) + ".tmp")));
    fs::remove_all(dir);

    // The launcher's by-position buttons.
    CHECK(part_of_button(SDL_CONTROLLER_BUTTON_B) == Part::East);
    CHECK(part_of_button(SDL_CONTROLLER_BUTTON_DPAD_UP) == Part::None);
    CHECK(part_of_axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) == Part::RightTrigger);
    CHECK(part_of_axis(SDL_CONTROLLER_AXIS_LEFTX) == Part::None);

    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::puts("fs_pad_bind: ok");
    return 0;
}
