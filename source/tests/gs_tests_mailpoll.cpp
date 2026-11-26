// Area "mailpoll" (round 22): the rules of wire_mailpoll.h and the bytes of the original EXE the replaced call and
// the "two callers never announce one mail twice" argument rely on.
#include "../src/gs/hook_table_mailpoll.h"
#include "../src/gs/hook_table_time.h"
#include "../src/gs/hook_table_vipskill.h"
#include "../src/gs/wire_mailpoll.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

RC627_TEST(mailpoll_ticks) {
    CHECK(kMailTimerMinute == 0x17D4 && kMailTimerHalfSecond == 0x17D5 && kMailTickMs == 500 && kMailTimerMinuteMs == 60000);
    CHECK(kMailPollDefaultMs == 5000 && mail_poll_ticks(kMailPollDefaultMs) == 10);
    CHECK(mail_poll_ticks(500) == 1 && mail_poll_ticks(1000) == 2 && mail_poll_ticks(2500) == 5 && mail_poll_ticks(30000) == 60);
    // rounded to the nearest tick
    CHECK(mail_poll_ticks(749) == 1 && mail_poll_ticks(750) == 2 && mail_poll_ticks(5249) == 10 && mail_poll_ticks(5250) == 11);
    // held inside one tick .. just under the server's own minute
    CHECK(mail_poll_ticks(0) == 1 && mail_poll_ticks(-5) == 1 && mail_poll_ticks(1) == 1 && mail_poll_ticks(499) == 1);
    CHECK(mail_poll_ticks(59500) == 119 && mail_poll_ticks(60000) == 119 && mail_poll_ticks(0x7FFFFFFF) == 119);
    CHECK(mail_poll_ms_valid(500) && mail_poll_ms_valid(5000) && mail_poll_ms_valid(59500));
    CHECK(!mail_poll_ms_valid(499) && !mail_poll_ms_valid(0) && !mail_poll_ms_valid(-1) && !mail_poll_ms_valid(59501));
    for (int ms = -1000; ms <= 70000; ms += 37) {
        const uint32_t ticks = mail_poll_ticks(ms);
        CHECK(ticks >= 1 && ticks * kMailTickMs < kMailTimerMinuteMs);
    }
}

RC627_TEST(mailpoll_counter) {
    // every tenth tick, again and again
    uint32_t counter = 0;
    int due = 0;
    for (int tick = 1; tick <= 100; tick++) {
        const bool now = mail_poll_tick(&counter, 10, true);
        CHECK(now == (tick % 10 == 0));
        if (now) { due++; CHECK(counter == 0); }
    }
    CHECK(due == 10);
    // a minute of 500 ms ticks at the default: 12 checks (580: 1)
    counter = 0; due = 0;
    for (int tick = 0; tick < 120; tick++) due += mail_poll_tick(&counter, mail_poll_ticks(kMailPollDefaultMs), true) ? 1 : 0;
    CHECK(due == 12);
    // every tick when the interval is one tick
    counter = 0;
    for (int tick = 0; tick < 5; tick++) CHECK(mail_poll_tick(&counter, 1, true));
    // a session without a character does not count and starts again: the first check is a full interval after
    // the character came
    counter = 0;
    for (int tick = 0; tick < 9; tick++) CHECK(!mail_poll_tick(&counter, 10, true));
    CHECK(counter == 9);
    CHECK(!mail_poll_tick(&counter, 10, false) && counter == 0);
    for (int tick = 0; tick < 50; tick++) CHECK(!mail_poll_tick(&counter, 10, false) && counter == 0);
    for (int tick = 0; tick < 9; tick++) CHECK(!mail_poll_tick(&counter, 10, true));
    CHECK(mail_poll_tick(&counter, 10, true));
    // two sessions count on their own
    uint32_t a = 0, b = 0;
    for (int tick = 0; tick < 4; tick++) mail_poll_tick(&a, 10, true);
    for (int tick = 0; tick < 9; tick++) CHECK(!mail_poll_tick(&b, 10, true));
    CHECK(mail_poll_tick(&b, 10, true) && a == 4);
    // a counter at or above the interval fires at once and starts again
    counter = 50;
    CHECK(mail_poll_tick(&counter, 10, true) && counter == 0);
}

RC627_TEST(mailpoll_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, mailpoll EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kMailTimers, &kMailRecentInit, &kMailTimerDispatch, &kMailMinuteCall, &kMailTickArgs, &kMailTickCall,
                           &kMailTickLeave, &kMailHalfSecond, &kMailHalfSecondRet, &kMailCheck, &kMailCheckExec, &kMailCheckMail,
                           &kMailCheckGift, &kMailCheckRet, &kMailSelectCall, &kConnTimer, &kVsTimerAdd};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));

    std::vector<uint8_t> text;
    const uint32_t first = 0x401000, last = 0x8D1000;
    CHECK(rc627_test_exe_bytes(first, last - first, text) && text.size() == last - first);
    if (text.size() != last - first) return;
    auto at = [&](uint32_t va) { return &text[va - first]; };
    auto rel32_target = [&](uint32_t va) { int32_t r; memcpy(&r, at(va + 1), 4); return va + 5 + (uint32_t)r; };
    auto u32 = [](const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; };

    // ---- the two repeating timers: 6100 every 60 000 ms, 6101 every 500 ms, both through 0x7657F0 (retn 0Ch) ----------------
    CHECK(u32(kMailTimers.bytes + 3) == kMailTimerMinuteMs && u32(kMailTimers.bytes + 8) == kMailTimerMinute);
    CHECK(u32(kMailTimers.bytes + 26) == kMailTickMs && u32(kMailTimers.bytes + 31) == kMailTimerHalfSecond);
    CHECK(kMailTimers.bytes[1] == 0 && kMailTimers.bytes[24] == 0);  // one_shot = 0: repeating
    CHECK(rel32_target(0x5502A4) == kVsTimerAdd.addr && rel32_target(0x5502BB) == kVsTimerAdd.addr && exe_ret(0x765832, 12));
    // 6101 is pushed at two places only: armed here, and once more at 0x5506AB
    int push_tick_count = 0;
    static const uint8_t push_tick[] = {0x68, 0xD5, 0x17, 0x00, 0x00};
    for (uint32_t va = first; va + 5 <= last; va++)
        if (memcmp(at(va), push_tick, 5) == 0) { push_tick_count++; CHECK(va == 0x5502B0 || va == 0x5506AB); }
    CHECK(push_tick_count == 2);

    // ---- the timer function: one stack argument, the two cases, the minute case ends with the check --------------------------
    CHECK(exe_ret(0x5676DC, 4));
    CHECK(u32(kMailTimerDispatch.bytes + 6) == kMailTimerMinute && u32(kMailTimerDispatch.bytes + 18) == kMailTimerHalfSecond);
    CHECK(kMailTimerDispatch.addr + 12 + kMailTimerDispatch.bytes[11] == 0x566A85);  // je (6100)
    int32_t rel;
    memcpy(&rel, kMailTimerDispatch.bytes + 24, 4);
    CHECK(kMailTimerDispatch.addr + kMailTimerDispatch.len + rel == kMailTickArgs.addr);  // je (6101)
    CHECK(rel32_target(0x566E37) == kMailCheck.addr && kMailMinuteCall.addr + 6 == 0x566E37);
    // the 6101 case: session pushed, ecx = session + 0CE0h, the replaced call, then out
    CHECK(kMailTickArgs.addr + kMailTickArgs.len == kMailTickCall.addr && kMailTickCall.addr + 5 == kMailTickLeave.addr);
    CHECK(kMailTickArgs.bytes[6] == 0x51 && u32(kMailTickArgs.bytes + 15) == 0xCE0);
    CHECK(rel32_target((uint32_t)kMailTickCall.addr) == kMailHalfSecond.addr && rel32_target((uint32_t)kMailTickLeave.addr) == 0x5676BF);
    CHECK(rel32_target(0x566E52) == 0x5676BF);  // the minute case leaves to the same place
    // the function leaves before the cases when the session is not connected: call 765210 / movzx / test / jne +5 / jmp 5676D9
    static const uint8_t gate[] = {0xE8, 0x86, 0xE9, 0x1F, 0x00, 0x0F, 0xB6, 0xC0, 0x85, 0xC0, 0x75, 0x05, 0xE9, 0x43, 0x0E, 0x00, 0x00};
    CHECK(exe_is(0x566885, gate) && rel32_target(0x566885) == 0x765210 && rel32_target(0x566891) == 0x5676D9);

    // ---- 0x664CA0: one stack argument, one caller ---------------------------------------------------------------------------
    CHECK(exe_ret(0x664CDA, 4) && kMailHalfSecondRet.addr + 3 == 0x664CDA);
    int callers = 0;
    for (uint32_t va = first; va + 5 <= last; va++)
        if ((*at(va) == 0xE8 || *at(va) == 0xE9) && rel32_target(va) == kMailHalfSecond.addr) { callers++; CHECK(va == kMailTickCall.addr); }
    CHECK(callers == 1 && exe_dword_count((uint32_t)kMailHalfSecond.addr) == 0);

    // ---- the check 0x566780: no stack argument, two callers ------------------------------------------------------------------
    CHECK(exe_ret(0x56686D, 0) && kMailCheckRet.addr + 14 == 0x56686D);
    callers = 0;
    for (uint32_t va = first; va + 5 <= last; va++)
        if ((*at(va) == 0xE8 || *at(va) == 0xE9) && rel32_target(va) == kMailCheck.addr) { callers++; CHECK(va == 0x566E37 || va == 0x56F88C); }
    CHECK(callers == 2 && exe_dword_count((uint32_t)kMailCheck.addr) == 0 && kMailSelectCall.addr + 14 == 0x56F88C);
    // no character: straight to the end
    CHECK(u32(kMailCheck.bytes + 23) == kMailConnCharacter);
    memcpy(&rel, kMailCheck.bytes + 30, 4);
    CHECK(kMailCheck.addr + kMailCheck.len + rel == 0x56686A);
    // GetRecentIDX not executed: nothing compared, nothing sent
    CHECK(rel32_target(0x5667C9) == 0x551300 && exe_ret(0x551320, 4));
    memcpy(&rel, kMailCheckExec.bytes + 40, 4);
    CHECK(kMailCheckExec.addr + kMailCheckExec.len + rel == kMailCheckRet.addr && kMailCheckExec.addr + kMailCheckExec.len == kMailCheckMail.addr);
    // mail: read +0E34h, compare, `je` over the store and the send; the store comes before the call of 0x5723C0
    CHECK(u32(kMailCheckMail.bytes + 17) == kMailConnRecentMail && kMailCheckMail.bytes[21] == 0x3B && kMailCheckMail.bytes[27] == 0x74);
    CHECK(kMailCheckMail.addr + 29 + kMailCheckMail.bytes[28] == kMailCheckGift.addr && kMailCheckMail.addr + kMailCheckMail.len == kMailCheckGift.addr);
    CHECK(kMailCheckMail.bytes[50] == 0x89 && kMailCheckMail.bytes[51] == 0x88 && u32(kMailCheckMail.bytes + 52) == kMailConnRecentMail);
    CHECK(kMailCheckMail.bytes[62] == 0xE8 && rel32_target((uint32_t)kMailCheckMail.addr + 62) == 0x5723C0);
    // gift: the same with +0E38h and 0x572E00
    CHECK(u32(kMailCheckGift.bytes + 17) == kMailConnRecentGift && kMailCheckGift.bytes[21] == 0x3B && kMailCheckGift.bytes[27] == 0x74);
    CHECK(kMailCheckGift.addr + 29 + kMailCheckGift.bytes[28] == kMailCheckRet.addr && kMailCheckGift.addr + kMailCheckGift.len == kMailCheckRet.addr);
    CHECK(kMailCheckGift.bytes[50] == 0x89 && kMailCheckGift.bytes[51] == 0x88 && u32(kMailCheckGift.bytes + 52) == kMailConnRecentGift);
    CHECK(kMailCheckGift.bytes[62] == 0xE8 && rel32_target((uint32_t)kMailCheckGift.addr + 62) == 0x572E00);
    // Who else touches the two session fields: every `op [reg+0E34h]` / `[reg+0E38h]` (mod = 10, no SIB; mov, cmp and
    // the immediate groups) of the code section. Only the initialisation and the check itself.
    int mail_refs = 0, gift_refs = 0;
    for (uint32_t va = first + 2; va + 4 <= last; va++) {
        const uint32_t disp = u32(at(va));
        if (disp != kMailConnRecentMail && disp != kMailConnRecentGift) continue;
        const uint8_t modrm = *at(va - 1), opcode = *at(va - 2);
        if ((modrm & 0xC0) != 0x80 || (modrm & 7) == 4) continue;
        if (opcode != 0x8B && opcode != 0x89 && opcode != 0xC7 && opcode != 0x3B && opcode != 0x39 && opcode != 0x83 && opcode != 0x81) continue;
        const bool known = va - 2 == 0x5502D6 || va - 2 == 0x5502E6 || (va >= kMailCheck.addr && va < 0x56686E);
        CHECK(known);
        if (disp == kMailConnRecentMail) mail_refs++; else gift_refs++;
    }
    CHECK(mail_refs == 3 && gift_refs == 3);  // init, read, store - each
}
