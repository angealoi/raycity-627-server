// rc627ra: the end of a race in rooms without reward cards, and race experience.
//
// 1. Result packet when room+470 == 0 (switch no_choice_result)
//    580 endRaceGame 0x4426B0 broadcasts PcRaceVictoryInfo, and in rooms without reward cards it stores THE SAME
//    packet in room+400 (call 0x5C3A20 at 0x442C5D), finalizes every member at once (call 0x443DE0 at 0x442C68) and
//    0x443F10 broadcasts room+400 again: the client gets PcRaceVictoryInfo twice and never a PcRaceResult.
//    The 627 client's result state machine (0xC0B4B8) leaves state 11 only when the stored result packet's class is
//    not PcRaceVictoryInfo (case 10: `opcode != dword_1188454`), and on entering state 10 (two seconds after the
//    victory packet) the stored packet must still be the victory packet (0xC085DC case 9). So:
//      - 0x442C5D: a PcRaceResult copy of the victory packet is stored in room+400, built exactly like the
//        room+470 != 0 branch builds it (0x442C7F..0x442D0D: new 0x78, 0x44CCC0, vftable 0x7920F0, 0x62A520, 0x44CC00)
//      - 0x442C68: the members are finalized by the room's timer 6204 after kNoChoiceResultDelayMs instead of at
//        once; the timer's handler (0x447E31) calls the same 0x443DE0, which then calls 0x443F10 (room+470 == 0).
//    A match room keeps its own packet (PcRaceResult_Match is already not a victory packet).
// 2. Match rooms (switch match_reward, h_match.cpp): the same call site offers the reward choices and waits
//    kMatchChoiceWaitMs; in the room+470 != 0 branch the timer call 0x442D2F does the same.
// 3. Race experience (switch race_exp, feature 36): after `call 0x449580` at 0x442AAD the entries' +68 / +72 are
//    filled; 0x449380 already carries them to the GameServer in PcNotifyRaceResult (+44 / +40).
#include "../common/log.h"
#include "ra.h"
#include "reg.h"
#include "room.h"

namespace rc627 {
namespace ra {
namespace {

bool g_no_choice_result = false, g_match_reward = false;

// ---- 0x442C5D ------------------------------------------------------------------------------------------------------
typedef void*(__fastcall* SmartAssignFn)(void* slot, void* edx, void** source);
void* g_smart_assign = nullptr;  // 0x5C3A20

void* __fastcall hook_store_result(void* slot, void*, void** source) {
    typedef void*(__cdecl * NewFn)(size_t);
    typedef void*(__fastcall * CtorFn)(void* self, void* edx);
    typedef void*(__fastcall * AssignFn)(void* slot, void* edx, void* object);
    typedef void*(__fastcall * CopyFn)(void* to, void* edx, void* from);
    void* victory = source ? *source : nullptr;
    if (!g_no_choice_result || !victory || *(const uintptr_t*)victory != kVictoryInfoVtbl)
        return ((SmartAssignFn)g_smart_assign)(slot, nullptr, source);
    void* result = ((NewFn)kOperatorNew.addr)(kResultPacketSize);
    ((CtorFn)kResultCtor.addr)(result, nullptr);
    *(uintptr_t*)result = kRaceResultVtbl;
    ((AssignFn)kRawAssign.addr)(slot, nullptr, result);
    ((CopyFn)kResultCopy.addr)((uint8_t*)result + kResultPacketData, nullptr, (uint8_t*)victory + kResultPacketData);
    log_printf("no_choice_result: PcRaceResult prepared for a room without reward cards");
    return slot;
}

// ---- 0x442C68 ------------------------------------------------------------------------------------------------------
void* g_finalize_all = nullptr;  // 0x443DE0

int __fastcall hook_finalize_all_now(void* room, void*) {
    typedef int(__fastcall * Fn)(void* room, void* edx);
    if (g_match_reward && match_offer_choices(room)) {
        reg::timer_set(room, reg::kTimerChoice, codec::race::kMatchChoiceWaitMs);
        return 0;
    }
    if (g_no_choice_result && !is_match_room(room)) {
        reg::timer_set(room, reg::kTimerChoice, codec::race::kNoChoiceResultDelayMs);
        log_printf("no_choice_result: members are finalized in %u ms, PcRaceResult follows",
                   (unsigned)codec::race::kNoChoiceResultDelayMs);
        return 0;
    }
    return ((Fn)g_finalize_all)(room, nullptr);
}

// ---- 0x442D2F ------------------------------------------------------------------------------------------------------
void* g_timer_set = nullptr;  // 0x693640

int __fastcall hook_card_timer(void* room, void*, uint32_t id, uint32_t ms, uint32_t flag) {
    typedef int(__fastcall * Fn)(void* room, void* edx, uint32_t id, uint32_t ms, uint32_t flag);
    if (g_match_reward && match_offer_choices(room) && ms < codec::race::kMatchChoiceWaitMs)
        ms = codec::race::kMatchChoiceWaitMs;
    return ((Fn)g_timer_set)(room, nullptr, id, ms, flag);
}

// ---- 0x442AAD ------------------------------------------------------------------------------------------------------
void* g_reward_base = nullptr;  // 0x449580
volatile LONG g_exp_count = 0;

int __fastcall hook_reward_base(void* room, void*, void* winner) {
    typedef int(__fastcall * Fn)(void* room, void* edx, void* winner);
    const int result = ((Fn)g_reward_base)(room, nullptr, winner);
    const int filled = fill_race_exp(room);
    const LONG n = InterlockedIncrement(&g_exp_count);
    if (n <= 5 || n % 1000 == 0)
        log_printf("race_exp: race #%ld, %u entries (%u finished), %d with experience", n, (unsigned)entry_count(room),
                   (unsigned)finished_count(room), filled);
    return result;
}

}  // namespace

bool install_result(const Features& f) {
    bool ok = true;
    g_no_choice_result = f.no_choice_result;
    g_match_reward = f.match_reward;
    if (f.no_choice_result) {
        ok = expect(kVictoryVtblStore) && ok;
        ok = expect(kResultVtblStore) && ok;
        ok = expect(kResultCtor) && ok;
        ok = expect(kRawAssign) && ok;
        ok = expect(kResultCopy) && ok;
        ok = replace_call(kStoreResultCall, kSmartAssign, (void*)hook_store_result, &g_smart_assign) && ok;
    }
    if (f.no_choice_result || f.match_reward) {
        ok = expect(kFinalizeAllChoiceFlag) && ok;
        ok = expect(kMatchFlagRead) && ok;
        ok = replace_call(kFinalizeAllCall, kFinalizeAll, (void*)hook_finalize_all_now, &g_finalize_all) && ok;
    }
    if (f.match_reward) {
        ok = expect(kCardTimerArgs) && ok;
        ok = replace_call(kCardTimerCall, kTimerSet, (void*)hook_card_timer, &g_timer_set) && ok;
    }
    if (f.race_exp) ok = replace_call(kRewardBaseCall, kRewardBase, (void*)hook_reward_base, &g_reward_base) && ok;
    return ok;
}

}  // namespace ra
}  // namespace rc627
