// rc627ra (0.5.0): the TEST switch `[test] anticheat` of rc627.ini next to RaceAgent.exe, the same switch as
// rc627gs area "anticheat" (..\gs\h_anticheat.cpp, ..\common\skipsite.h).
//
//   anticheat=1  default (also without the file): nothing is patched, the eight sites are only compared.
//   anticheat=0  TEST MODE: the four checks below count as passed. The first instruction of the block RaceAgent runs
//                after "suspect" becomes `jmp thunk`; the thunk logs and continues where the satisfied check
//                continues. Start-up log `TEST MODE: anti-cheat checks disabled (4 sites)`, per site the first 5
//                skips (then every 1000th) `anticheat off: skipped <name>`.
//
// The checks (PqRaceCheckPoint handler 0x4461F0 and PqRaceGoalIn handler 0x446C60; static, see NOTES.md):
//   speed   0x446120: server time since the start >= 30 s and track distance of (lap, checkpoint) >
//           elapsed ms x 500 / 3600 (500 km/h) -> "Speed Hack Found", PcRaceHackSuspect(3), the request is dropped
//           (both handlers skip the test themselves when the byte 0x7F4084 is set)
//   clock   the client's time field > server elapsed x 1.01 + 200 (checkpoint, packet +1Ch) or x 1.11 + 200 (goal,
//           packet +14h) -> "Checkpoint speedhack suspected", PcRaceHackSuspect(2), the request is dropped
// NOT in the switch: the order rule of 0x4458B0 (a checkpoint may only go one step forward; the goal needs the last
// lap's checkpoint) and the checkpoint bound of a lap ("to many checkpoint"): rules of the protocol and a bound of
// an array, not a judgement about speed or time. PqCheatCode stays ignored.
#include "../common/ini.h"
#include "../common/log.h"
#include "../common/skipsite.h"
#include "ra.h"

namespace rc627 {
namespace ra {
namespace {

struct Check {
    const char* name;
    const Site* fail;
    const Site* pass;
};
const Check kChecks[] = {
    {"checkpoint: speed over 500 km/h (Speed Hack Found)", &kAcCheckpointSpeedFail, &kAcCheckpointSpeedPass},
    {"checkpoint: client time ahead of the server (Checkpoint speedhack suspected)", &kAcCheckpointClockFail, &kAcCheckpointClockPass},
    {"goal in: speed over 500 km/h (Speed Hack Found)", &kAcGoalSpeedFail, &kAcGoalSpeedPass},
    {"goal in: client time ahead of the server (Checkpoint speedhack suspected)", &kAcGoalClockFail, &kAcGoalClockPass},
};
const int kCheckCount = (int)(sizeof(kChecks) / sizeof(kChecks[0]));
volatile LONG g_skips[kCheckCount] = {};

void __cdecl note_skip(uint32_t index) {
    if (index >= (uint32_t)kCheckCount) return;
    const LONG count = InterlockedIncrement(&g_skips[index]);
    if (skipsite::should_log((uint32_t)count))
        log_printf("anticheat off: skipped %s (#%ld%s)", kChecks[index].name, count,
                   (uint32_t)count == skipsite::kLoggedSkips ? ", from now on every 1000th is logged" : "");
}

}  // namespace

bool install_anticheat() {
    const int value = ini_int(L"test", L"anticheat", 1);
    if (value != 0 && value != 1)
        log_printf("ini: [test] anticheat has unrecognised value %d, using the default 1 (checks on)", value);
    const bool on = value != 0;
    bool ok = expect(kAcSpeedTest);
    for (const Check& c : kChecks) {
        const bool fail_ok = expect(*c.fail), pass_ok = expect(*c.pass);
        ok = fail_ok && pass_ok && ok;
    }
    if (on || !ok) return ok;

    uint8_t* thunks = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!thunks) {
        log_printf("anticheat: VirtualAlloc for the thunks failed (%lu)", GetLastError());
        return false;
    }
    int patched = 0;
    for (int i = 0; i < kCheckCount; i++) {
        const Check& c = kChecks[i];
        uint8_t* thunk = thunks + 32 * i;
        skipsite::build_thunk(thunk, (uintptr_t)thunk, (uint32_t)i, (uintptr_t)&note_skip, c.pass->addr);
        uint8_t jump[skipsite::kMaxPatch];
        if (!skipsite::build_jump(jump, c.fail->len, c.fail->addr, (uintptr_t)thunk) ||
            !patch_bytes(c.fail->name, c.fail->addr, c.fail->bytes, jump, c.fail->len)) {
            log_printf("anticheat: site %s could not be patched", c.fail->name);
            ok = false;
            continue;
        }
        patched++;
    }
    FlushInstructionCache(GetCurrentProcess(), thunks, 4096);
    log_printf("TEST MODE: anti-cheat checks disabled (%d sites) - [test] anticheat=0 in rc627.ini: the speed and "
               "clock checks of PqRaceCheckPoint / PqRaceGoalIn count as passed. NOT for a server that players reach",
               patched);
    return ok;
}

}  // namespace ra
}  // namespace rc627
