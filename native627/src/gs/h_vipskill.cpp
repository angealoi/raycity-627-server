// rc627gs area "vipskill" (round 16, specs-20261125\charm-use-failures.md sections 2 and 3; result
// specs-20261125\native-round16-vip-skills.md). No JS prototype; nothing of this has been run against a live client.
//
// The KR items 20071 / 20072 (VIP cards) are charms of the skills 603 / 604, whose instance rows last 604800 s. The
// 580 handler of PqUseCharmItem (0x6578B0) refuses every charm whose time (remaining + new) is above 100 hours with
// PcItemCannotUse{8}, and it has no class for 603 / 604 (0x4A8EF0: int 3 in 580, class 0 with skill_class_unknown), so
// using a card again while one runs is PcItemCannotUse{6} and PqUnuseSkill answers 3.
//
//   vip_charm_limit     V1  0x657CF7 `cmp dword [ebp-10h],15752A00h / jbe 657E5F` -> `jmp stub`: for the skills 603 /
//                           604 the limit is 14 days (ARBITRARY VALUE, wire_vipskill.h kVipCardLimitMs: the 627
//                           server's own limit is not known), for every other skill the 580 limit of 100 hours.
//   vip_skill_class     V2  0x4A8EF0 detoured: 603 / 604 are class 1 (ARBITRARY: the class of the charm skills
//                           1001..1303), every other id runs the server's function. With class 1 the charm handler
//                           takes its "same skill in use" path (equal values: the times are added, subject to V1) and
//                           PqUnuseSkill{603|604} cancels the entry like any other charm.
//   skill_timer_dedupe  V3  580 arms the session timer 10000 at EVERY call of the "skills in use" refresh 0x656930
//                           (0x656FE7) and never removes one, so the timers pile up and each of them sends its own
//                           PcUpdateSkillUsing (and writes every entry to the database) at the same moment. The call
//                           is replaced: a timer is left out when the DLL knows of a pending one of the session that
//                           is due no later than the new one (+ 1 s). The note is dropped when the event 10000
//                           arrives (0x566E7E, the handler's call of the refresh, replaced), when its time has passed
//                           and at session end. Rules: wire_vipskill.h. Not what 580 does; what it changes for a
//                           client is the number of identical PcUpdateSkillUsing at one expiry (N -> 1).
//
// V1 is entered by `jmp` with the frame of the handler (ebp based, nothing pushed) and leaves by `push address / ret`.
#include <cstring>
#include <map>

#include "../common/log.h"
#include "gs.h"
#include "hook_table_pcbang.h"
#include "hook_table_vipskill.h"
#include "wire_vipskill.h"

namespace rc627 {
namespace gs {
namespace {

// ---- V1 --------------------------------------------------------------------------------------------------------------------
volatile LONG g_vip_passed = 0, g_vip_refused = 0;

// `skill` = word [ebp-20h], `total_ms` = [ebp-10h] (the high dword is 0 here). 1 = within the limit.
int __cdecl charm_limit_check(uint32_t skill, uint32_t total_ms) {
    const bool ok = charm_within_limit(skill, total_ms);
    if (is_vip_card_skill(skill)) {
        if (!ok) {
            const LONG n = InterlockedIncrement(&g_vip_refused);
            if (n <= 20 || n % 1000 == 0)
                log_printf("vipskill: charm skill %u refused #%ld: %u ms in all is above the VIP card limit of %u ms "
                           "(14 days, ARBITRARY) -> PcItemCannotUse{8}", (unsigned)skill, n, (unsigned)total_ms,
                           (unsigned)kVipCardLimitMs);
        } else if (total_ms > kCharmLimitMs) {
            const LONG n = InterlockedIncrement(&g_vip_passed);
            if (n <= 20 || n % 1000 == 0)
                log_printf("vipskill: charm skill %u passes the duration test #%ld: %u ms in all, VIP card limit %u ms "
                           "(14 days, ARBITRARY; the 580 limit %u ms would refuse it)", (unsigned)skill, n,
                           (unsigned)total_ms, (unsigned)kVipCardLimitMs, (unsigned)kCharmLimitMs);
        }
    }
    return ok ? 1 : 0;
}

// At 0x657CF7. Replaced: cmp dword [ebp-10h],15752A00h / jbe 657E5F (falls through to 657D04).
__declspec(naked) void stub_charm_limit() {
    __asm {
        movzx eax, word ptr [ebp - 0x20]
        push dword ptr [ebp - 0x10]
        push eax
        call charm_limit_check
        add esp, 8
        test eax, eax
        jz over
        push 0x657E5F
        ret
    over:
        push 0x657D04
        ret
    }
}

bool install_charm_limit() {
    if (kVsCharmOver.addr != 0x657D04 || kVsCharmOk.addr != 0x657E5F ||
        kVsCharmLimit.addr + kVsCharmLimit.len != kVsCharmOver.addr ||
        kVsCharmTotal.addr + kVsCharmTotal.len != kVsCharmLimit.addr) {
        log_printf("vipskill: the stub's addresses differ from the table");
        return false;
    }
    if (!expect(kVsCharmSkill) || !expect(kVsCharmTotal) || !expect(kVsCharmOver) || !expect(kVsCharmOverReply) ||
        !expect(kVsCharmOk))
        return false;
    // the immediate the stub stands for, and the branch it takes over
    uint32_t imm, rel;
    memcpy(&imm, kVsCharmLimit.bytes + 3, 4);
    memcpy(&rel, kVsCharmLimit.bytes + 9, 4);
    if (imm != kCharmLimitMs || kVsCharmLimit.addr + kVsCharmLimit.len + rel != kVsCharmOk.addr) {
        log_printf("vipskill: the table and wire_vipskill.h disagree about the charm limit");
        return false;
    }
    uint8_t code[13];
    memset(code, 0x90, sizeof(code));
    code[0] = 0xE9;
    const int32_t jump = (int32_t)((uintptr_t)stub_charm_limit - (kVsCharmLimit.addr + 5));
    memcpy(code + 1, &jump, 4);
    if (kVsCharmLimit.len != sizeof(code)) return false;
    if (!patch_bytes("vip_charm_limit(0x657CF7)", kVsCharmLimit.addr, kVsCharmLimit.bytes, code, sizeof(code)))
        return false;
    log_printf("vipskill: vip_charm_limit=1: PqUseCharmItem duration limit for the skills 603 / 604 (VIP cards) is "
               "%u ms = 14 days (ARBITRARY VALUE, the 627 limit is not known); every other skill keeps the 580 limit "
               "%u ms = 100 hours", (unsigned)kVipCardLimitMs, (unsigned)kCharmLimitMs);
    return true;
}

// ---- V2 --------------------------------------------------------------------------------------------------------------------
typedef uint32_t(__cdecl* ClassFn)(uint32_t skill);  // cdecl, one stack argument (a pushed u16), answer in al
ClassFn g_class_original = nullptr;
volatile LONG g_class_answers = 0;

uint32_t __cdecl hook_skill_class(uint32_t pushed) {
    const uint32_t skill = pushed & 0xFFFF;  // the server reads `movzx eax, word [ebp+8]`
    if (is_vip_card_skill(skill)) {
        const LONG n = InterlockedIncrement(&g_class_answers);
        if (n <= 10 || n % 1000 == 0)
            log_printf("vipskill: skill class of %u asked #%ld: %u (ARBITRARY, the class of the charm skills)",
                       (unsigned)skill, n, (unsigned)kVipCardSkillClass);
        return kVipCardSkillClass;
    }
    return g_class_original(pushed);
}

bool install_skill_class() {
    if (!expect(kVsClassRet) || !expect(kVsClassCallUnuse) || !expect(kVsClassCallCharm) || !expect(kVsClassCharmTest))
        return false;
    if (!detour(kVsClassHook, hook_skill_class, &g_class_original)) return false;
    log_printf("vipskill: vip_skill_class=1: skill class lookup 0x4A8EF0 answers %u for the skills 603 / 604 (ARBITRARY: "
               "a VIP card can be used again while it runs and cancelled with PqUnuseSkill, like the charm skills "
               "1001..1303); every other id is answered by the server", (unsigned)kVipCardSkillClass);
    return true;
}

// ---- V3 --------------------------------------------------------------------------------------------------------------------
const uintptr_t kServerClock = 0x96D350;  // function pointer: the millisecond tick the timer manager adds the delay to
typedef uint32_t(__cdecl* ClockFn)();
// 0x7657F0: thiscall(ecx = session, event, delay, one_shot) retn 0Ch -> al
typedef uint32_t(__fastcall* TimerAddFn)(void* conn, void* edx, uint32_t event, uint32_t delay, uint32_t one_shot);
// 0x656930: thiscall(ecx = session, skill, logout) retn 8
typedef int(__fastcall* RefreshFn)(void* conn, void* edx, uint32_t skill, uint32_t logout);

SRWLOCK g_lock = SRWLOCK_INIT;
std::map<void*, SkillTimerNote>* g_notes = nullptr;
volatile LONG g_skipped = 0, g_armed = 0;

uint32_t __fastcall hook_timer_add(void* conn, void* edx, uint32_t event, uint32_t delay, uint32_t one_shot) {
    const ClockFn clock = *(ClockFn*)kServerClock;
    if (event != kSkillTimerEvent || (one_shot & 0xFF) != 1 || !clock || !g_notes)
        return ((TimerAddFn)kVsTimerAdd.addr)(conn, edx, event, delay, one_shot);
    const uint32_t now = clock();
    bool skip = false;
    uint32_t due = 0;
    AcquireSRWLockExclusive(&g_lock);
    {
        const auto it = g_notes->find(conn);
        if (it != g_notes->end()) {
            skip = skill_timer_skip(it->second, now, delay);
            due = it->second.due;
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (skip) {
        const LONG n = InterlockedIncrement(&g_skipped);
        if (n <= 10 || n % 10000 == 0)
            log_printf("vipskill: skills-in-use timer left out #%ld (character %u): one is pending, due in %d ms; "
                       "asked for %u ms (580 would arm a second one)", n,
                       (unsigned)*(const uint32_t*)((const uint8_t*)conn + kConnCharacter), (int)(due - now),
                       (unsigned)delay);
        return 1;  // what 0x7657F0 answers for an armed timer; the caller does not read it
    }
    const uint32_t answer = ((TimerAddFn)kVsTimerAdd.addr)(conn, edx, event, delay, one_shot);
    if (answer & 0xFF) {  // 0 = session state not 1: nothing was armed
        AcquireSRWLockExclusive(&g_lock);
        skill_timer_armed(&(*g_notes)[conn], now, delay);
        ReleaseSRWLockExclusive(&g_lock);
        InterlockedIncrement(&g_armed);
    }
    return answer;
}

// The handler of the session event 10000 calls the refresh: the timer came back.
int __fastcall hook_timer_fired(void* conn, void* edx, uint32_t skill, uint32_t logout) {
    const ClockFn clock = *(ClockFn*)kServerClock;
    if (clock && g_notes) {
        const uint32_t now = clock();
        AcquireSRWLockExclusive(&g_lock);
        const auto it = g_notes->find(conn);
        if (it != g_notes->end()) skill_timer_fired(&it->second, now);
        ReleaseSRWLockExclusive(&g_lock);
    }
    return ((RefreshFn)kPcbRefresh.addr)(conn, edx, skill, logout);
}

void timer_forget(void* conn) {
    if (!g_notes) return;
    AcquireSRWLockExclusive(&g_lock);
    g_notes->erase(conn);
    ReleaseSRWLockExclusive(&g_lock);
}

bool install_timer_dedupe() {
    if (!expect(kVsTimerArgs) || !expect(kVsTimerAdd) || !expect(kVsTimerAddRet) || !expect(kVsTimerClock) ||
        !expect(kVsTimerEvent) || !expect(kVsTimerFireArgs) || !expect(kPcbRefresh))
        return false;
    uint32_t event, clock_ptr;
    memcpy(&event, kVsTimerArgs.bytes + 12, 4);
    memcpy(&clock_ptr, kVsTimerClock.bytes + 2, 4);
    if (event != kSkillTimerEvent || clock_ptr != kServerClock ||
        kVsTimerArgs.addr + kVsTimerArgs.len != kVsTimerCall.addr ||
        kVsTimerFireArgs.addr + kVsTimerFireArgs.len != kVsTimerFireCall.addr) {
        log_printf("vipskill: the table and wire_vipskill.h disagree about the skill timer");
        return false;
    }
    g_notes = new std::map<void*, SkillTimerNote>();
    at_session_end(timer_forget);
    bool ok = call_replace("skill_timer_add(0x656FE7)", kVsTimerCall.addr, kVsTimerAdd.addr, (void*)hook_timer_add,
                           nullptr);
    ok = call_replace("skill_timer_fired(0x566E7E)", kVsTimerFireCall.addr, kPcbRefresh.addr, (void*)hook_timer_fired,
                      nullptr) && ok;
    if (ok)
        log_printf("vipskill: skill_timer_dedupe=1: the skills-in-use refresh 0x656930 arms its session timer 10000 "
                   "only when no timer of the session is pending that is due within %u ms of the new one (580: one "
                   "more timer at every call, never removed)", (unsigned)kSkillTimerSlackMs);
    return ok;
}

}  // namespace

// Switches of this area (development only): vip_charm_limit, vip_skill_class, skill_timer_dedupe.
bool install_vipskill() {
    bool ok = true;
    if (dev_switch(L"vip_charm_limit")) ok = install_charm_limit() && ok;
    if (dev_switch(L"vip_skill_class")) ok = install_skill_class() && ok;
    if (dev_switch(L"skill_timer_dedupe")) ok = install_timer_dedupe() && ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
