// fs_priority_test.cpp — SessionPriority: the process runs above normal while a
// local session lasts, and a priority the player chose is left alone.

#include "fs_sysinfo.h"

#include <cstdio>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

int main() {
#if defined(_WIN32)
    int failures = 0;
    const HANDLE self = GetCurrentProcess();
    const struct {
        const char* name;
        DWORD before;
        DWORD during;
    } cases[] = {
        {"normal is raised", NORMAL_PRIORITY_CLASS, ABOVE_NORMAL_PRIORITY_CLASS},
        {"below normal is kept", BELOW_NORMAL_PRIORITY_CLASS, BELOW_NORMAL_PRIORITY_CLASS},
        {"high is kept", HIGH_PRIORITY_CLASS, HIGH_PRIORITY_CLASS},
    };
    for (const auto& c : cases) {
        SetPriorityClass(self, c.before);
        DWORD during = 0;
        bool raised = false;
        {
            const fsr::SessionPriority priority;
            during = GetPriorityClass(self);
            raised = priority.raised();
        }
        const DWORD after = GetPriorityClass(self);
        const bool ok = during == c.during && after == c.before && raised == (c.before != c.during);
        std::printf("%s %s: during 0x%lx, after 0x%lx\n", ok ? "ok  " : "FAIL", c.name, during, after);
        if (!ok) ++failures;
    }
    // A priority chosen while the session runs is kept when it ends.
    SetPriorityClass(self, NORMAL_PRIORITY_CLASS);
    {
        const fsr::SessionPriority priority;
        SetPriorityClass(self, HIGH_PRIORITY_CLASS);
    }
    const DWORD chosen = GetPriorityClass(self);
    const bool kept = chosen == HIGH_PRIORITY_CLASS;
    std::printf("%s chosen during the session is kept: after 0x%lx\n", kept ? "ok  " : "FAIL", chosen);
    if (!kept) ++failures;
    SetPriorityClass(self, NORMAL_PRIORITY_CLASS);
    return failures ? 1 : 0;
#else
    return 0;
#endif
}
