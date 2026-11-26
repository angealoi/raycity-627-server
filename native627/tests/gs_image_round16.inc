// Part of gs_image_test.cpp (included there): round 16, area "vipskill", on the mapped GameServer image with the
// patches of the DLL applied (specs-20261125\native-round16-vip-skills.md).
//   V1 limit   the server code from 0x657CE3 (remaining + duration, 64 bit) is EXECUTED with the frame of the charm
//              handler 0x6578B0: its own test of the high dword, then the DLL's stub. The two exits 0x657D04
//              (PcItemCannotUse{8}) and 0x657E5F (go on) are `mov eax,N / ret` meanwhile.
//   V2 class   the detoured 0x4A8EF0 is called like its two callers call it: 603 / 604 are class 1, the ids of the
//              hard coded ranges are answered by the server's function through the trampoline.
//   V3 timer   the replaced call at 0x656FE7 is called like the refresh calls it, with the clock [0x96D350] and the
//              timer function 0x7657F0 replaced by recorders; the replaced call at 0x566E7E like the event handler.
//              The per-session note is not dropped through a session end here (the ring of area "core" is not run).
// Uses cm:: (gs_image_car_mission.inc), r11:: (gs_image_round11.inc), r12::read_log / log_has.
#include "../src/gs/hook_table_vipskill.h"
#include "../src/gs/wire_vipskill.h"

namespace r16 {

namespace vs = rc627::gs;

static volatile uint32_t g_esp_before = 0, g_esp_delta = 0x7FFFFFFF;
static volatile uint32_t g_regs[2];
static volatile uint32_t g_total[2];

// Frame of 0x6578B0: word [ebp-20h] = skill, [ebp-0ECh] = remaining ms; eax:edx = 1000 * duration as 0x733460 leaves
// it. Runs 657CE3 mov ecx,[ebp-0ECh] / xor esi,esi / add eax,ecx / adc edx,esi / mov [ebp-10h],eax /
// mov [ebp-0Ch],edx / jne 657D04 / <the patched 13 bytes>. Returns the marker of the exit taken.
__declspec(naked) static uint32_t __cdecl run_limit(uint32_t /*skill*/, uint32_t /*lo*/, uint32_t /*hi*/,
                                                    uint32_t /*remaining*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x680
        push ebx
        push esi
        push edi
        mov eax, [ebp + 8]
        mov word ptr [ebp - 0x20], ax
        mov eax, [ebp + 20]
        mov dword ptr [ebp - 0xEC], eax
        mov ebx, 0x0B0B0B0B
        mov edi, 0x0D0D0D0D
        mov g_esp_before, esp
        mov eax, [ebp + 12]
        mov edx, [ebp + 16]
        mov ecx, 0x657CE3
        call ecx
        mov ecx, g_esp_before
        sub ecx, esp
        mov g_esp_delta, ecx
        mov dword ptr [g_regs], ebx
        mov dword ptr [g_regs + 4], edi
        mov ecx, [ebp - 0x10]
        mov dword ptr [g_total], ecx
        mov ecx, [ebp - 0x0C]
        mov dword ptr [g_total + 4], ecx
        pop edi
        pop esi
        pop ebx
        mov esp, ebp
        pop ebp
        ret
    }
}

enum { kOver = 1, kGoOn = 2 };

static uint32_t limit_exit(uint32_t skill, uint32_t lo, uint32_t hi, uint32_t remaining) {
    g_esp_delta = 0x7FFFFFFF;
    const uint32_t exit_taken = run_limit(skill, lo, hi, remaining);
    CHECK(g_esp_delta == 0 && g_regs[0] == 0x0B0B0B0B && g_regs[1] == 0x0D0D0D0D);
    const uint64_t total = ((uint64_t)hi << 32 | lo) + remaining;
    CHECK(g_total[0] == (uint32_t)total && g_total[1] == (uint32_t)(total >> 32));
    return exit_taken;
}

static void test_limit() {
    CHECK(*(unsigned char*)0x657CF7 == 0xE9 && in_dll(call_target(0x657CF7)));
    for (uint32_t a = 0x657CFC; a < 0x657D04; a++) CHECK(*(unsigned char*)(uintptr_t)a == 0x90);
    // neighbours untouched: the store of the total and the high dword test in front, both exits behind
    CHECK(memcmp((void*)vs::kVsCharmTotal.addr, vs::kVsCharmTotal.bytes, vs::kVsCharmTotal.len) == 0);
    CHECK(memcmp((void*)vs::kVsCharmOver.addr, vs::kVsCharmOver.bytes, vs::kVsCharmOver.len) == 0);
    CHECK(memcmp((void*)vs::kVsCharmOk.addr, vs::kVsCharmOk.bytes, vs::kVsCharmOk.len) == 0);
    CHECK(memcmp((void*)vs::kVsCharmOverReply.addr, vs::kVsCharmOverReply.bytes, vs::kVsCharmOverReply.len) == 0);

    static const unsigned char over[] = {0xB8, kOver, 0, 0, 0, 0xC3};
    static const unsigned char go_on[] = {0xB8, kGoOn, 0, 0, 0, 0xC3};
    cm::Saved s_over, s_ok;
    cm::stub(&s_over, 0x657D04, over, sizeof(over));
    cm::stub(&s_ok, 0x657E5F, go_on, sizeof(go_on));

    const uint32_t h100 = 360000000u, d7 = 604800000u, d14 = 1209600000u;
    // every other skill: the 580 limit, to the millisecond
    static const uint32_t plain[] = {1001, 1002, 1006, 1303, 2001, 20001, 601, 602, 605, 0, 0xFFFF};
    for (uint32_t skill : plain) {
        CHECK(limit_exit(skill, 3600000, 0, 0) == kGoOn);
        CHECK(limit_exit(skill, h100, 0, 0) == kGoOn && limit_exit(skill, h100 + 1, 0, 0) == kOver);
        CHECK(limit_exit(skill, 3600000, 0, h100 - 3600000) == kGoOn);
        CHECK(limit_exit(skill, 3600000, 0, h100 - 3599999) == kOver);
        CHECK(limit_exit(skill, d7, 0, 0) == kOver && limit_exit(skill, 0xFFFFFFFF, 0, 0) == kOver);
    }
    // the VIP cards: 14 days
    for (uint32_t skill = 603; skill <= 604; skill++) {
        CHECK(limit_exit(skill, d7, 0, 0) == kGoOn);            // first use of the KR instance row (604800 s)
        CHECK(limit_exit(skill, 86400000u, 0, 0) == kGoOn);
        CHECK(limit_exit(skill, d7, 0, d7) == kGoOn);           // a second card on a fresh one: exactly 14 days
        CHECK(limit_exit(skill, d7, 0, d7 + 1) == kOver);
        CHECK(limit_exit(skill, d14, 0, 0) == kGoOn && limit_exit(skill, d14 + 1, 0, 0) == kOver);
        CHECK(limit_exit(skill, d7, 0, d7 - 1000) == kGoOn);    // the second card a second later
        CHECK(limit_exit(skill, d7, 0, d14) == kOver);          // a third card
        CHECK(limit_exit(skill, 0xFFFFFFFF, 0, 0) == kOver);
    }
    // the high dword is still the server's own test, for every skill
    CHECK(limit_exit(603, 0, 1, 0) == kOver && limit_exit(604, 1000, 1, 0) == kOver && limit_exit(1001, 0, 1, 0) == kOver);
    CHECK(limit_exit(603, 0xFFFFFFFF, 0, 1) == kOver);  // carry into the high dword
    CHECK(limit_exit(604, 0xFFFFF000, 0, 0x2000) == kOver);

    cm::restore(&s_over);
    cm::restore(&s_ok);
    CHECK(*(unsigned char*)0x657D04 == 0x6A && *(unsigned char*)0x657E5F == 0x8B);
}

typedef char(__cdecl * ClassFn)(uint32_t);

static void test_class() {
    CHECK(*(unsigned char*)0x4A8EF0 == 0xE9 && in_dll(call_target(0x4A8EF0)));
    CHECK(*(unsigned char*)0x4A8EF8 == 0x83 && *(unsigned char*)0x4A8EF9 == 0xF8);  // cmp eax,65h: where the trampoline resumes
    CHECK(call_target(0x6565D0) == (void*)0x4A8EF0 && call_target(0x657B0C) == (void*)0x4A8EF0);
    const ClassFn skill_class = (ClassFn)0x4A8EF0;
    // the callers push a register whose low word is the skill
    CHECK(skill_class(603) == 1 && skill_class(604) == 1);
    CHECK(skill_class(0xABCD0000u | 603) == 1 && skill_class(0x00010000u | 604) == 1);
    // everything else is the server's answer
    static const struct { uint32_t skill; char cls; } other[] = {
        {101, 0}, {501, 0}, {601, 0}, {602, 0}, {605, 0}, {701, 0}, {707, 0}, {1001, 1}, {1006, 1}, {1303, 1},
        {2001, 0}, {2200, 0}, {10000, 1}, {20001, 1}, {0, 0}, {606, 0}, {0xDEAD0000u | 1002, 1}, {0xFFFF, 0},
    };
    for (const auto& o : other) CHECK(skill_class(o.skill) == o.cls);
}

// ---- V3 ----------------------------------------------------------------------------------------------------------------
static uint32_t g_now = 0;
static uint32_t __cdecl fake_clock() { return g_now; }
static int g_adds = 0;
static void* g_add_conn = nullptr;
static uint32_t g_add_args[3];
static uint32_t g_add_answer = 1;
// stands for 0x7657F0: thiscall(ecx = session, event, delay, one_shot) retn 0Ch -> al
static uint32_t __fastcall fake_timer_add(void* conn, void*, uint32_t event, uint32_t delay, uint32_t one_shot) {
    g_adds++;
    g_add_conn = conn;
    g_add_args[0] = event;
    g_add_args[1] = delay;
    g_add_args[2] = one_shot;
    return 0xCCCCCC00u | g_add_answer;  // only al is the answer
}
typedef uint32_t(__fastcall * TimerAddFn)(void* conn, void* edx, uint32_t event, uint32_t delay, uint32_t one_shot);

static void test_timer() {
    void* add_hook = call_target(0x656FE7);
    void* fired_hook = call_target(0x566E7E);
    CHECK(*(unsigned char*)0x656FE7 == 0xE8 && in_dll(add_hook));
    CHECK(*(unsigned char*)0x566E7E == 0xE8 && in_dll(fired_hook));
    CHECK(memcmp((void*)vs::kVsTimerArgs.addr, vs::kVsTimerArgs.bytes, vs::kVsTimerArgs.len) == 0);
    CHECK(memcmp((void*)vs::kVsTimerFireArgs.addr, vs::kVsTimerFireArgs.bytes, vs::kVsTimerFireArgs.len) == 0);
    CHECK(memcmp((void*)vs::kVsTimerAdd.addr, vs::kVsTimerAdd.bytes, vs::kVsTimerAdd.len) == 0);  // not detoured
    // every other timer of the server still goes to 0x7657F0, every other caller of the refresh to 0x656930
    CHECK(call_target(0x55DB51) == (void*)0x7657F0 && call_target(0x566FDF) == (void*)0x7657F0);
    CHECK(call_target(0x657AD3) == (void*)0x656930 && call_target(0x6596E8) == (void*)0x656930);

    cm::Saved s_add, s_refresh;
    cm::jump_stub(&s_add, 0x7657F0, (void*)fake_timer_add);
    cm::jump_stub(&s_refresh, 0x656930, (void*)r11::fake_refresh);
    void* const clock_before = *(void**)0x96D350;
    *(void**)0x96D350 = (void*)fake_clock;
    const TimerAddFn add = (TimerAddFn)add_hook;
    unsigned char* a = (unsigned char*)calloc(1, 0x1200);
    unsigned char* b = (unsigned char*)calloc(1, 0x1200);
    put32at(a + 0xAA4, 12579);
    put32at(b + 0xAA4, 12669);

    // first refresh of a session: armed, with the caller's arguments
    g_now = 0xFFFF0000u;  // the clock wraps during the test
    g_adds = 0;
    g_add_answer = 1;
    CHECK((add(a, nullptr, 10000, 301000, 1) & 0xFF) == 1);
    CHECK(g_adds == 1 && g_add_conn == a && g_add_args[0] == 10000 && g_add_args[1] == 301000 && g_add_args[2] == 1);
    // the next refreshes (a charm is used: two calls; other handlers): the pending timer is early enough
    g_now += 5000;
    CHECK((add(a, nullptr, 10000, 301000, 1) & 0xFF) == 1 && g_adds == 1);
    g_now += 50;
    CHECK((add(a, nullptr, 10000, 296000, 1) & 0xFF) == 1 && g_adds == 1);   // due at the same moment
    CHECK((add(a, nullptr, 10000, 295100, 1) & 0xFF) == 1 && g_adds == 1);   // 900 ms earlier: inside the slack
    // a skill that ends sooner: a new timer
    CHECK((add(a, nullptr, 10000, 16000, 1) & 0xFF) == 1 && g_adds == 2 && g_add_args[1] == 16000);
    CHECK((add(a, nullptr, 10000, 16000, 1) & 0xFF) == 1 && g_adds == 2);
    CHECK((add(a, nullptr, 10000, 301000, 1) & 0xFF) == 1 && g_adds == 2);
    // another session has its own note
    CHECK((add(b, nullptr, 10000, 301000, 1) & 0xFF) == 1 && g_adds == 3 && g_add_conn == b);
    CHECK((add(b, nullptr, 10000, 301000, 1) & 0xFF) == 1 && g_adds == 3);
    // other events and repeating timers are not looked at
    CHECK((add(a, nullptr, 10001, 5000, 1) & 0xFF) == 1 && g_adds == 4 && g_add_args[0] == 10001);
    CHECK((add(a, nullptr, 10001, 5000, 1) & 0xFF) == 1 && g_adds == 5);
    CHECK((add(a, nullptr, 10000, 5000, 0) & 0xFF) == 1 && g_adds == 6 && g_add_args[2] == 0);
    CHECK((add(a, nullptr, 10000, 301000, 1) & 0xFF) == 1 && g_adds == 6);   // ... and did not touch the note

    // the 16 s timer comes back: the event handler's call reaches the refresh with its arguments; the refresh then
    // arms again (here: by hand, as 0x656930 is the recorder)
    g_now += 16000;
    r11::g_refreshes = 0;
    CHECK(r11::call_this2(fired_hook, a, 0, 0) == 0x1234);
    CHECK(r11::g_esp_delta == 0 && r11::g_regs[0] == 0x0B0B0B0B && r11::g_regs[1] == 0x0D0D0D0D);
    CHECK(r11::g_refreshes == 1 && r11::g_refresh_conn == a && r11::g_refresh_args[0] == 0 && r11::g_refresh_args[1] == 0);
    CHECK((add(a, nullptr, 10000, 280000, 1) & 0xFF) == 1 && g_adds == 7);   // the note was dropped: armed
    CHECK((add(a, nullptr, 10000, 280000, 1) & 0xFF) == 1 && g_adds == 7);
    // the older 301 s timer of the session comes back while the new one is far away: the note stays, and the
    // refresh it runs arms nothing (580: one more timer)
    g_now += 100000;
    CHECK(r11::call_this2(fired_hook, a, 0, 0) == 0x1234 && r11::g_refreshes == 2);
    CHECK((add(a, nullptr, 10000, 180000, 1) & 0xFF) == 1 && g_adds == 7);
    // session b never got its event (dropped: session state not 1). Once the time has passed the note is not trusted
    g_now += 250000;
    CHECK((add(b, nullptr, 10000, 301000, 1) & 0xFF) == 1 && g_adds == 8 && g_add_conn == b);
    // a session that is not in game: 0x7657F0 arms nothing and answers 0 - nothing is noted
    unsigned char* c = (unsigned char*)calloc(1, 0x1200);
    g_add_answer = 0;
    CHECK((add(c, nullptr, 10000, 301000, 1) & 0xFF) == 0 && g_adds == 9);
    CHECK((add(c, nullptr, 10000, 301000, 1) & 0xFF) == 0 && g_adds == 10);
    g_add_answer = 1;
    CHECK((add(c, nullptr, 10000, 301000, 1) & 0xFF) == 1 && g_adds == 11);
    CHECK((add(c, nullptr, 10000, 301000, 1) & 0xFF) == 1 && g_adds == 11);
    // an event without a note (a timer armed before the DLL knew the session) is just passed on
    unsigned char* d = (unsigned char*)calloc(1, 0x1200);
    CHECK(r11::call_this2(fired_hook, d, 0, 0) == 0x1234 && r11::g_refreshes == 3 && r11::g_refresh_conn == d);

    *(void**)0x96D350 = clock_before;
    cm::restore(&s_add);
    cm::restore(&s_refresh);
    free(a);
    free(b);
    free(c);
    free(d);
}

static void test_vipskill(size_t log_start) {
    test_limit();
    test_class();
    test_timer();
    char* log = r12::read_log(log_start);
    CHECK(log != nullptr);
    CHECK(r12::log_has(log, "vipskill: vip_charm_limit=1: PqUseCharmItem duration limit for the skills 603 / 604 (VIP "
                            "cards) is 1209600000 ms = 14 days (ARBITRARY VALUE"));
    CHECK(r12::log_has(log, "vipskill: vip_skill_class=1: skill class lookup 0x4A8EF0 answers 1 for the skills 603 / 604 "
                            "(ARBITRARY"));
    CHECK(r12::log_has(log, "vipskill: skill_timer_dedupe=1"));
    CHECK(r12::log_has(log, "vipskill: charm skill 603 passes the duration test #1: 604800000 ms in all"));
    CHECK(r12::log_has(log, "vipskill: charm skill 604 refused #"));
    CHECK(r12::log_has(log, "vipskill: skill class of 603 asked #1: 1"));
    CHECK(r12::log_has(log, "vipskill: skills-in-use timer left out #1 (character 12579): one is pending, due in 296000 ms; "
                            "asked for 301000 ms"));
    CHECK(!r12::log_has(log, "area vipskill: FAILED"));
    free(log);
}

}  // namespace r16
