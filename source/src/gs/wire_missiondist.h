// rc627gs area "missiondist" (round 12): the Win32-free part, unit tested in tests\gs_tests_missiondist.cpp.
//
// The 580 MqSuccess handler (0x6762D0, last branch) accepts a success only when the team drove at least
//     max(0.7 x expected distance (mission +836), 300 m)
// since the accept. Mission 1 has no objective that moves the player (kinds 6 and 14 only), ends 3 seconds after the
// accept and so could never succeed, also in normal play (specs-20261125\harness-teleport-and-eat.md, 4).
// The rule of the DLL (ARBITRARY: the rule of the 627 server is not known):
//     accept distance d (mission +656, metres) > 0   need = max(0.7 x expected, min(300, 0.7 x d))
//     d == 0 and an objective of kind 1 or 30        need = max(0.7 x expected, 300)        (the 580 rule)
//     d == 0 and no such objective                   need = 0.7 x expected                  (0 in every known mission)
// The comparison itself (driven >= need) stays the server's.
#pragma once
#include <cstdint>

namespace rc627 {
namespace gs {

const double kMileageFactor = 0.7;   // qword 0x8FA400 of the server
const double kMileageFloor = 300.0;  // qword 0x8FA3F8 of the server
const uint8_t kObjKindDestination = 1, kObjKindEatItem = 30;

inline bool is_move_objective_kind(uint8_t kind) { return kind == kObjKindDestination || kind == kObjKindEatItem; }

// What the 580 code computes.
inline double required_mileage_580(float expected) {
    const double scaled = (double)expected * kMileageFactor;
    return scaled >= kMileageFloor ? scaled : kMileageFloor;
}

// `expected` = mission +836, `accept_distance` = mission +656. Values that are not positive numbers (0, negative,
// NaN) count as "no distance".
inline double required_mileage(float expected, float accept_distance, bool has_move_objective) {
    double scaled = (double)expected * kMileageFactor;
    if (!(scaled > 0.0)) scaled = 0.0;
    if (accept_distance > 0.0f) {
        double floor = (double)accept_distance * kMileageFactor;
        if (floor > kMileageFloor) floor = kMileageFloor;
        return scaled >= floor ? scaled : floor;
    }
    if (has_move_objective) return scaled >= kMileageFloor ? scaled : kMileageFloor;
    return scaled;
}

// The 0x45 bytes that replace the server's computation at `site` (0x676DEC):
//   mov ecx,[ebp-2B8h] / push ecx / call fn / add esp,4 / fstp qword [ebp-2D8h] / jmp short resume / nop ...
// `fn` is `double __cdecl (const uint8_t* mission)` (result in st0). `resume` must be site + len.
const unsigned kNeedBlockLen = 0x45;
inline bool build_need_block(uint8_t* out, uint32_t site, uint32_t fn, uint32_t resume) {
    if (resume != site + kNeedBlockLen) return false;
    static const uint8_t kHead[7] = {0x8B, 0x8D, 0x48, 0xFD, 0xFF, 0xFF, 0x51};
    static const uint8_t kTail[9] = {0x83, 0xC4, 0x04, 0xDD, 0x9D, 0x28, 0xFD, 0xFF, 0xFF};
    unsigned o = 0;
    for (uint8_t b : kHead) out[o++] = b;
    out[o++] = 0xE8;
    const uint32_t rel = fn - (site + o + 4);
    for (int i = 0; i < 4; i++) out[o++] = (uint8_t)(rel >> (8 * i));
    for (uint8_t b : kTail) out[o++] = b;
    out[o++] = 0xEB;
    out[o] = (uint8_t)(kNeedBlockLen - (o + 1));
    o++;
    while (o < kNeedBlockLen) out[o++] = 0x90;
    return true;
}

// Log format of the failed mileage check with the two mileages as 64 bit values (the server's text at 0x8FA318
// prints them with %d, so every later column shows the wrong argument).
#define RC627_POSITION_HACK_FORMAT \
    L"position hack suspect!! - ID:%s - Dest Mileage:%I64d, Start Mileage:%I64d - Mission id: %d, isParty: %d, isOwner: %d"

}  // namespace gs
}  // namespace rc627
