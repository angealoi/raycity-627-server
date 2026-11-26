// rc627gs area "anticheat" (round 12): ONE test switch for every check of the 580 GameServer that distrusts what the
// client reports about position, distance, speed, time or its own files.
//
//   rc627.ini   [test] anticheat=1   default (also without the file): nothing is patched, every site below is only
//                                    compared with its expected bytes. The server behaves exactly as before.
//               [test] anticheat=0   TEST MODE. Each listed check counts as passed: the first instruction of the
//                                    block the server runs after "suspect" becomes `jmp thunk`, and the thunk logs
//                                    and continues where the satisfied check continues (..\common\skipsite.h).
//                                    Start-up log: `TEST MODE: anti-cheat checks disabled (N sites)`; per site the
//                                    first 5 skips (then every 1000th): `anticheat off: skipped <name>`.
//
// This is a test aid for driving a client by teleport (missions, lucky spots, destinations), not a 627 feature and
// not configuration: a server that players reach must not run with anticheat=0.
//
// What is NOT in the switch (on purpose): ownership / permission checks (`security: ... dropped`, rowowner, GM gate,
// deal password), protocol state checks (mission state, "Unexpected mission success packet", tutorial step ids,
// item / inventory consistency), and game rules (gauge empty = failure, time limits, cool-downs).
//
// Two checks of the DLL itself follow the same switch through h_anticheat.h: the forced log-out of PqHackSuspect
// (h_hacksuspect.cpp) and the 500 ms hit interval of PlayAlone (h_playalone.cpp).
#include <windows.h>

#include "../common/ini.h"
#include "../common/log.h"
#include "../common/skipsite.h"
#include "gs.h"
#include "h_anticheat.h"
#include "hook_table_anticheat.h"

namespace rc627 {
namespace gs {
namespace {

struct Check {
    const char* name;  // what the log line says
    const Site* fail;
    const Site* pass;
};

const Check kChecks[] = {
    {"mission success: duration under 3 s (Mission_ExtInterface 1196)", &kAcMissionDurationFail, &kAcMissionDurationPass},
    {"mission success: over 450 km/h (Mission_ExtInterface 1218)", &kAcMissionSpeedFail, &kAcMissionSpeedPass},
    {"mission success: elapsed time mismatch (Mission_ExtInterface 1242)", &kAcMissionElapsedFail, &kAcMissionElapsedPass},
    {"mission success: driven mileage (position hack suspect)", &kAcMissionMileageFail, &kAcMissionMileagePass},
    {"mission gauge mismatch (Mission_Gauge 123)", &kAcMissionGaugeFail, &kAcMissionGaugePass},
    {"destination arrival: position within 50 m", &kAcArrivePositionFail, &kAcArrivePositionPass},
    {"destination arrival: delay is zero", &kAcArriveDelayFail, &kAcArriveAcceptPass},
    {"destination arrival: too fast (over 120 m/s)", &kAcArriveFastFail, &kAcArriveAcceptPass},
    {"destination arrival: invalid mileage", &kAcArriveMileageFail, &kAcArriveAcceptPass},
    {"lucky spot: no time since the previous spot", &kAcLuckySpotZeroFail, &kAcLuckySpotPass},
    {"lucky spot: speed between two spots (over 0.5 m/ms)", &kAcLuckySpotSpeedFail, &kAcLuckySpotPass},
    {"PqMoveField: client file hash (Sos)", &kAcMoveFieldSosFail, &kAcMoveFieldSosPass},
    {"PqMoveField: client clock (field speed-hack)", &kAcMoveFieldClockFail, &kAcMoveFieldClockPass},
    {"field info: client file hash (Field Info Change Suspect)", &kAcFieldInfoSosFail, &kAcFieldInfoSosPass},
    {"PcPlayCarMove: mileage of one packet 987 m or more (MIL)", &kAcCarMoveMileageFail, &kAcCarMoveMileagePass},
    {"PqDealSellItem: speed since PqDealBuyItem (GameSystem 1402)", &kAcDealSellSpeedFail, &kAcDealSellSpeedPass},
};
const int kCheckCount = (int)(sizeof(kChecks) / sizeof(kChecks[0]));
const int kDllChecks = 2;  // PqHackSuspect forced log-out, PlayAlone hit interval

volatile LONG g_skips[kCheckCount] = {};
int g_state = -1;  // -1 = not read yet, 0 = off (test mode), 1 = on

void log_skip(const char* name, LONG count) {
    if (skipsite::should_log((uint32_t)count))
        log_printf("anticheat off: skipped %s (#%ld%s)", name, count,
                   (uint32_t)count == skipsite::kLoggedSkips ? ", from now on every 1000th is logged" : "");
}

// Called by the thunks: cdecl, one argument; every register is saved around the call by the thunk.
void __cdecl note_skip(uint32_t index) {
    if (index >= (uint32_t)kCheckCount) return;
    log_skip(kChecks[index].name, InterlockedIncrement(&g_skips[index]));
}

// names of the DLL's own checks (anticheat_skipped): a small table filled on first use
SRWLOCK g_named_lock = SRWLOCK_INIT;
struct Named {
    const char* name;
    LONG count;
} g_named[8] = {};

}  // namespace

bool anticheat_on() {
    if (g_state < 0) {
        const int value = ini_int(L"test", L"anticheat", 1);
        if (value != 0 && value != 1)
            log_printf("ini: [test] anticheat has unrecognised value %d, using the default 1 (checks on)", value);
        g_state = value == 0 ? 0 : 1;
    }
    return g_state != 0;
}

void anticheat_skipped(const char* name) {
    LONG count = 0;
    AcquireSRWLockExclusive(&g_named_lock);
    for (Named& n : g_named) {
        if (n.name == nullptr) n.name = name;
        if (n.name == name) {
            count = ++n.count;
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_named_lock);
    if (count) log_skip(name, count);
}

bool install_anticheat() {
    const bool on = anticheat_on();
    bool ok = true;
    // both sites of every check are compared in either mode: a build with other code is refused, switch or not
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
    log_printf("TEST MODE: anti-cheat checks disabled (%d sites) - [test] anticheat=0 in rc627.ini: %d checks of the "
               "server patched to \"passed\", %d checks of the DLL (PqHackSuspect forced log-out, PlayAlone 500 ms hit "
               "interval) off. NOT for a server that players reach",
               patched + kDllChecks, patched, kDllChecks);
    return ok;
}

}  // namespace gs
}  // namespace rc627
