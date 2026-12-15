#pragma once
// fs_update_check.h — asks GitHub for the latest release on a thread of its own
// (docs/DESIGN.md section 12). Nothing about the player is sent: the request
// carries only the name "Pedestal". No answer, or an odd one, is silence.

#include <optional>
#include <string>

#include "fs_update.h"

namespace fsr::update {

constexpr const char* kPage = "https://github.com/Jyhsus/Pedestal/releases/latest";

// Starts the request, once per process. With FSR_UPDATE_FEED set, that file is
// the answer and nothing is asked; a scripted run (LNG_SCRIPT) without it asks
// nothing either.
void start_check(const std::string& current);
// The newer release found, or nothing (yet, or once put off).
std::optional<Release> found();
// The same, even after "Not now": what the corner notice keeps offering.
std::optional<Release> available();
// "Not now": nothing more is said of it until the program closes.
void dismiss();

}  // namespace fsr::update
