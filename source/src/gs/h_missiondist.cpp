// rc627gs area "missiondist" (round 12): the mileage a mission success needs, and the log line of that test.
//   mission_mileage_rule   0x676DEC..0x676E30 of the MqSuccess handler (the computation of the needed mileage,
//                          max(0.7 x expected, 300)) becomes a call of mission_need below; the server's comparison
//                          at 0x676E31.. is unchanged. Rule and reason: wire_missiondist.h (ARBITRARY rule).
//                          Without it mission 1 (objectives of kind 6 / 14 only) fails for every player.
//   mission_mileage_log    the format of "position hack suspect!!" prints the two 64 bit mileages with %I64d (the
//                          operand of the push at 0x676F82 points to the DLL's text). Log only.
// This is the normal behaviour (test switch `[test] anticheat=1`); with anticheat=0 the comparison's failure branch
// is skipped as a whole (h_anticheat.cpp), whatever this rule says.
// Reads of the mission object: +836 f32 expected distance, +656 f32 distance of the accept (the client's, or the
// route length the eat item area stores), +528 / +532 the vector of objective pointers, objective +13 = kind (the
// same fields h_eatitem.cpp reads). Called on the connection's thread inside the mission lock the handler holds.
#include "../common/log.h"
#include "gs.h"
#include "hook_table_missiondist.h"
#include "wire_missiondist.h"

namespace rc627 {
namespace gs {
namespace {

const uintptr_t kMissionDefId = 520, kMissionObjBegin = 528, kMissionObjEnd = 532, kMissionDistance = 656,
                kMissionExpected = 836;
const uintptr_t kObjKind = 13;

volatile LONG g_logged = 0;

bool has_move_objective(const uint8_t* m) {
    const uint32_t begin = *(const uint32_t*)(m + kMissionObjBegin), end = *(const uint32_t*)(m + kMissionObjEnd);
    if (!begin || end < begin) return false;
    for (uint32_t at = begin; at + 4 <= end; at += 4) {
        const uint8_t* objective = *(const uint8_t* const*)(uintptr_t)at;
        if (objective && is_move_objective_kind(objective[kObjKind])) return true;
    }
    return false;
}

// Called from the patched block: cdecl, one argument, result in st0.
double __cdecl mission_need(const uint8_t* m) {
    const float expected = *(const float*)(m + kMissionExpected), distance = *(const float*)(m + kMissionDistance);
    const bool move = has_move_objective(m);
    const double need = required_mileage(expected, distance, move), before = required_mileage_580(expected);
    if (need != before && InterlockedIncrement(&g_logged) <= 8)
        log_printf("mission mileage: mission definition %u needs %.1f m (580 rule: %.1f m; expected %.1f, accept "
                   "distance %.1f, %s) (first 8 logged)",
                   (unsigned)*(const uint32_t*)(m + kMissionDefId), need, before, (double)expected, (double)distance,
                   move ? "has a destination / eat item objective" : "no objective that moves the player");
    return need;
}

const wchar_t kFormat[] = RC627_POSITION_HACK_FORMAT;

}  // namespace

bool install_missiondist() {
    bool ok = true;
    if (dev_switch(L"mission_mileage_rule")) {
        uint8_t block[kNeedBlockLen];
        if (kMissionNeedBlock.len != kNeedBlockLen ||
            !build_need_block(block, (uint32_t)kMissionNeedBlock.addr, (uint32_t)(uintptr_t)&mission_need,
                              (uint32_t)kMissionNeedResume.addr)) {
            log_printf("missiondist: the block and the table differ");
            ok = false;
        } else if (expect(kMissionNeedResume) && expect(kMissionNeedFactor) && expect(kMissionNeedFloor)) {
            ok = patch_bytes("mission_need(0x676DEC)", kMissionNeedBlock.addr, kMissionNeedBlock.bytes, block,
                             kMissionNeedBlock.len) && ok;
        } else {
            ok = false;
        }
    }
    if (dev_switch(L"mission_mileage_log")) {
        uint8_t push[5] = {0x68, 0, 0, 0, 0};
        const uint32_t text = (uint32_t)(uintptr_t)kFormat;
        memcpy(push + 1, &text, 4);
        ok = patch_bytes("position_hack_format(0x676F82)", kPositionHackFormatPush.addr, kPositionHackFormatPush.bytes,
                         push, kPositionHackFormatPush.len) && ok;
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
