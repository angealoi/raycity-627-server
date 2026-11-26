// Area "vipskill" (round 16): the rules of wire_vipskill.h and the bytes of the original EXE the three patches rely on.
#include "../src/gs/hook_table_pcbang.h"
#include "../src/gs/hook_table_vipskill.h"
#include "../src/gs/wire_vipskill.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

RC627_TEST(vipskill_charm_limit) {
    CHECK(kCharmLimitMs == 100u * 3600u * 1000u && kCharmLimitMs == 0x15752A00u);
    CHECK(kVipCardLimitMs == 1209600000u && kVipCardLimitMs == 0x48190800u);
    CHECK(kVipCardLimitMs == 2u * 604800u * 1000u);        // two cards of the KR instance rows (604800 s)
    CHECK((int32_t)kVipCardLimitMs > 0);                   // also a positive i32 of milliseconds
    CHECK(is_vip_card_skill(603) && is_vip_card_skill(604));
    static const uint32_t plain[] = {0, 601, 602, 605, 606, 1001, 1006, 1303, 2001, 20001, 0xFFFF, 0x10000u | 603};
    for (uint32_t s : plain) {
        CHECK(!is_vip_card_skill(s) && charm_limit_ms(s) == kCharmLimitMs);
        CHECK(charm_within_limit(s, 0) && charm_within_limit(s, kCharmLimitMs) && !charm_within_limit(s, kCharmLimitMs + 1));
        CHECK(!charm_within_limit(s, 604800000u) && !charm_within_limit(s, 0xFFFFFFFFu));
    }
    for (uint32_t s = 603; s <= 604; s++) {
        CHECK(charm_limit_ms(s) == kVipCardLimitMs);
        CHECK(charm_within_limit(s, 604800000u) && charm_within_limit(s, kVipCardLimitMs));
        CHECK(!charm_within_limit(s, kVipCardLimitMs + 1) && !charm_within_limit(s, 0xFFFFFFFFu));
    }
    CHECK(kVipCardSkillClass == 1);
}

RC627_TEST(vipskill_timer_rules) {
    SkillTimerNote n = {false, 0};
    // nothing noted: never left out
    CHECK(!skill_timer_pending(n, 1000) && !skill_timer_skip(n, 1000, 301000));
    skill_timer_armed(&n, 1000, 301000);
    CHECK(n.pending && n.due == 302000 && skill_timer_pending(n, 1000) && skill_timer_pending(n, 301999));
    CHECK(!skill_timer_pending(n, 302000) && !skill_timer_pending(n, 400000));  // its time has passed: not trusted
    // the same expiry asked for again, later ones, and ones inside the slack: left out
    CHECK(skill_timer_skip(n, 2000, 300000) && skill_timer_skip(n, 2000, 301000) && skill_timer_skip(n, 300000, 301000));
    CHECK(skill_timer_skip(n, 2000, 300000 - kSkillTimerSlackMs));
    CHECK(!skill_timer_skip(n, 2000, 300000 - kSkillTimerSlackMs - 1));
    CHECK(!skill_timer_skip(n, 2000, 16000));
    CHECK(!skill_timer_skip(n, 302000, 1000) && !skill_timer_skip(n, 302001, 301000));
    // an earlier timer is armed: the note keeps the earliest; a later one armed over it changes nothing
    skill_timer_armed(&n, 2000, 16000);
    CHECK(n.pending && n.due == 18000);
    skill_timer_armed(&n, 3000, 301000);
    CHECK(n.due == 18000);
    CHECK(skill_timer_skip(n, 3000, 15000) && skill_timer_skip(n, 3000, 301000) && !skill_timer_skip(n, 3000, 10000));
    // an event long before the noted time is another (older) timer; one near it or after it is the noted one
    SkillTimerNote far = {true, 302000};
    skill_timer_fired(&far, 302000 - kSkillTimerFireMarginMs - 1);
    CHECK(far.pending);
    skill_timer_fired(&far, 302000 - kSkillTimerFireMarginMs);
    CHECK(!far.pending);
    skill_timer_fired(&n, 18004);
    CHECK(!n.pending && !skill_timer_skip(n, 18004, 301000));
    skill_timer_fired(&n, 18004);  // an event without a note
    CHECK(!n.pending);
    // armed after the old time has passed: the new time, also when it is "smaller" (clock wrap)
    SkillTimerNote w = {true, 0xFFFFFF00u};
    CHECK(skill_timer_pending(w, 0xFFFFF000u) && !skill_timer_pending(w, 0x00000010u));
    skill_timer_armed(&w, 0xFFFFFFF0u, 0x100);  // pending note (due in -0xF0: passed) -> replaced
    CHECK(w.pending && w.due == 0x000000F0u);
    CHECK(skill_timer_pending(w, 0xFFFFFFF8u) && skill_timer_skip(w, 0xFFFFFFF8u, 0x100));
    CHECK(skill_timer_skip(w, 0x00000010u, 301000) && !skill_timer_skip(w, 0x000000F0u, 301000));
    skill_timer_fired(&w, 0x000000F1u);
    CHECK(!w.pending);
}

RC627_TEST(vipskill_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, vipskill EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kVsCharmSkill,     &kVsCharmTotal,     &kVsCharmLimit,    &kVsCharmOver,   &kVsCharmOverReply,
                           &kVsCharmOk,        &kVsClassHook,      &kVsClassRet,      &kVsClassCallUnuse,
                           &kVsClassCallCharm, &kVsClassCharmTest, &kVsTimerArgs,     &kVsTimerCall,   &kVsTimerAdd,
                           &kVsTimerAddRet,    &kVsTimerClock,     &kVsTimerEvent,    &kVsTimerFireArgs,
                           &kVsTimerFireCall,  &kPcbRefresh};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));

    // V1: the patched 13 bytes are the compare and the branch, between the high dword test and the "over" path
    CHECK(kVsCharmTotal.addr + kVsCharmTotal.len == kVsCharmLimit.addr && kVsCharmLimit.len == 13);
    CHECK(kVsCharmLimit.addr + kVsCharmLimit.len == kVsCharmOver.addr);
    uint32_t imm, rel;
    memcpy(&imm, kVsCharmLimit.bytes + 3, 4);
    memcpy(&rel, kVsCharmLimit.bytes + 9, 4);
    CHECK(imm == kCharmLimitMs && kVsCharmLimit.addr + 13 + rel == kVsCharmOk.addr);
    // the `jne` in front of them (2 bytes at the end of kVsCharmTotal) goes to the "over" path, not into them
    CHECK(kVsCharmTotal.bytes[6] == 0x75 && kVsCharmTotal.addr + 8 + kVsCharmTotal.bytes[7] == kVsCharmOver.addr);
    // what the total is: 657CD4 cdq / push 0 / push 3E8h / push edx / push eax / call 733460 (64 bit multiply),
    // then mov ecx,[ebp-0ECh] / xor esi,esi / add eax,ecx / adc edx,esi
    static const uint8_t total[] = {0x99, 0x6A, 0x00, 0x68, 0xE8, 0x03, 0x00, 0x00, 0x52, 0x50, 0xE8, 0x7D, 0xB7, 0x0D, 0x00,
                                    0x8B, 0x8D, 0x14, 0xFF, 0xFF, 0xFF, 0x33, 0xF6, 0x03, 0xC1, 0x13, 0xD6};
    CHECK(exe_is(0x657CD4, total) && 0x657CD4 + sizeof(total) == kVsCharmTotal.addr);
    // both exits load eax before they read it; the "over" path sends code 8 with the skill of [ebp-20h]
    CHECK(kVsCharmOver.bytes[0] == 0x6A && kVsCharmOk.bytes[0] == 0x8B && kVsCharmOk.bytes[1] == 0x85);
    CHECK(kVsCharmOverReply.bytes[3] == 8 && kVsCharmOverReply.bytes[7] == 0xE0 && kVsCharmSkill.bytes[7] == 0xE0);

    // V2: cdecl with one stack argument (both callers `add esp,4`, the function ends in a plain ret), and the
    // displaced bytes end where `cmp eax,65h` starts
    CHECK(exe_ret(0x4A912A, 0));
    CHECK(kVsClassRet.addr + 3 == 0x4A912A && kVsClassHook.len == 8);
    static const uint8_t resume[] = {0x83, 0xF8, 0x65};
    CHECK(exe_is(0x4A8EF8, resume));
    CHECK(kVsClassCallUnuse.addr + 5 + (int32_t)0xFFE5291B == kVsClassHook.addr);
    CHECK(kVsClassCallCharm.addr + 5 + (int32_t)0xFFE513DF == kVsClassHook.addr);
    static const uint8_t push_dx[] = {0x66, 0x8B, 0x55, 0xE0, 0x52};  // mov dx,[ebp-20h] / push edx
    CHECK(exe_is(0x657B07, push_dx));

    // V3: the replaced call has three stack arguments and ecx; the callee is retn 0Ch
    CHECK(kVsTimerArgs.addr + kVsTimerArgs.len == kVsTimerCall.addr && exe_ret(0x765832, 12));
    CHECK(kVsTimerAddRet.addr + 3 == 0x765832);
    memcpy(&imm, kVsTimerArgs.bytes + 12, 4);
    CHECK(imm == kSkillTimerEvent && kVsTimerArgs.bytes[1] == 1);
    CHECK(kVsTimerCall.addr + 5 + 0x0010E804 == kVsTimerAdd.addr);
    // the event handler: `je` to the two pushes and the call of the refresh (two stack arguments, retn 8 at 0x6572F1)
    memcpy(&rel, kVsTimerEvent.bytes + 12, 4);
    CHECK(kVsTimerEvent.addr + 16 + rel == kVsTimerFireArgs.addr);
    CHECK(kVsTimerFireArgs.addr + kVsTimerFireArgs.len == kVsTimerFireCall.addr);
    CHECK(kVsTimerFireCall.addr + 5 + 0x000EFAAD == kPcbRefresh.addr && exe_ret(0x6572F1, 8));
    // the timer manager adds the delay to the tick of [0x96D350]
    memcpy(&imm, kVsTimerClock.bytes + 2, 4);
    CHECK(imm == 0x96D350);

    // Timers are removed by event through 0x765840 only. None of its callers passes 2710h: the DLL's note of a
    // pending timer cannot outlive a timer the server removed. Every `call 765840` of the code section is looked at;
    // each is `push event / mov ecx,[ebp-N] / call`.
    std::vector<uint8_t> text;
    const uint32_t first = 0x401000, last = 0x8D1000;
    CHECK(rc627_test_exe_bytes(first, last - first, text) && text.size() == last - first);
    int removers = 0, understood = 0;
    for (size_t i = 16; text.size() == last - first && i + 5 <= text.size(); i++) {
        if (text[i] != 0xE8) continue;
        int32_t r;
        memcpy(&r, &text[i + 1], 4);
        if (first + (uint32_t)i + 5 + (uint32_t)r != 0x765840) continue;
        removers++;
        size_t push = 0;
        if (text[i - 3] == 0x8B && text[i - 2] == 0x4D && text[i - 8] == 0x68) push = i - 8;         // mov ecx,[ebp-N8]
        else if (text[i - 6] == 0x8B && text[i - 5] == 0x8D && text[i - 11] == 0x68) push = i - 11;  // mov ecx,[ebp-N32]
        if (!push) continue;
        uint32_t event;
        memcpy(&event, &text[push + 1], 4);
        if (event != kSkillTimerEvent) understood++;
    }
    CHECK(removers == 13 && understood == 13);
    // ... and 0x7684D0 (the manager's "add") is called by 0x7657F0 only
    int adders = 0;
    for (size_t i = 0; text.size() == last - first && i + 5 <= text.size(); i++) {
        if (text[i] != 0xE8) continue;
        int32_t r;
        memcpy(&r, &text[i + 1], 4);
        if (first + (uint32_t)i + 5 + (uint32_t)r == 0x7684D0) { adders++; CHECK(first + i == 0x76581B); }
    }
    CHECK(adders == 1);
}
