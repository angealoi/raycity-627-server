// Area "pcbang" (round 11, specs-20261125\reward-chat-pcbang-talisman.md): the rules of wire_pcbang.h and the bytes of
// the original EXE the three stubs, the replaced call and the two immediates rely on.
#include "../src/gs/hook_table_core.h"
#include "../src/gs/hook_table_pcbang.h"
#include "../src/gs/hook_table_reg.h"
#include "../src/gs/hook_table_skillparam.h"
#include "../src/gs/wire_pcbang.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

RC627_TEST(pcbang_login_list) {
    CHECK(!pcbang_login_listed("", "testuser") && !pcbang_login_listed(nullptr, "testuser"));
    CHECK(!pcbang_login_listed("testuser", "") && !pcbang_login_listed("testuser", nullptr));
    CHECK(pcbang_login_listed("testuser", "testuser"));
    CHECK(pcbang_login_listed("TestUser", "testuser") && pcbang_login_listed("testuser", "TESTUSER"));
    CHECK(pcbang_login_listed("a,testuser,b", "testuser") && pcbang_login_listed("a, testuser ,b", "testuser"));
    CHECK(pcbang_login_listed(" testuser", "testuser") && pcbang_login_listed("testuser\t", "testuser"));
    CHECK(pcbang_login_listed("a,b,testuserkr", "testuserkr") && pcbang_login_listed("a,b,testuserkr", "a"));
    // whole items only
    CHECK(!pcbang_login_listed("testuserkr", "testuser") && !pcbang_login_listed("testuser", "testuserkr"));
    CHECK(!pcbang_login_listed("xtestuser", "testuser") && !pcbang_login_listed("test user", "testuser"));
    // empty items never match, also not an empty id; the client's old PC room texts are ordinary ids here
    CHECK(!pcbang_login_listed(",,", "") && !pcbang_login_listed(", ,", " ") && !pcbang_login_listed(",", ","));
    CHECK(!pcbang_login_listed("testuser", "0") && !pcbang_login_listed("testuser", "_"));
    CHECK(pcbang_login_listed(",,testuser,,", "testuser"));
    // bytes above 7Fh (code page text) compare as they are
    CHECK(pcbang_login_listed("a,\xC5\xD7\xBD\xBA\xC6\xAE", "\xC5\xD7\xBD\xBA\xC6\xAE"));
    CHECK(!pcbang_login_listed("\xC5\xD7\xBD\xBA", "\xC5\xD7\xBD\xBA\xC6\xAE"));
}

RC627_TEST(pcbang_minutes_rule) {
    CHECK(pcbang_minutes(kPcBangDefaultMinutes) == 1440 && pcbang_minutes(1) == 1 && pcbang_minutes(60) == 60);
    CHECK(pcbang_minutes(0) == 1440 && pcbang_minutes(-5) == 1440);
    CHECK(pcbang_minutes(kPcBangMaxMinutes) == 525600 && pcbang_minutes(kPcBangMaxMinutes + 1) == 1440);
}

RC627_TEST(pcbang_using_skill_rule) {
    // 580 behaviour for everything that is not "PC room without an iCafe grade"
    CHECK(pcbang_using_skill(0, false, false) == 0 && pcbang_using_skill(0, false, true) == 0);
    CHECK(pcbang_using_skill(1, false, true) == 601 && pcbang_using_skill(2, false, true) == 602);
    CHECK(pcbang_using_skill(1, true, true) == 601 && pcbang_using_skill(2, true, true) == 602);  // iCafe first
    CHECK(pcbang_using_skill(3, false, true) == 0 && pcbang_using_skill(255, false, true) == 0);
    // the PC room entry, only with a definition row
    CHECK(pcbang_using_skill(0, true, true) == 605 && pcbang_using_skill(0, true, false) == 0);
    CHECK(pcbang_using_skill(3, true, true) == 605);
    // the tick loop writes none of the synthetic entries to the database
    CHECK(pcbang_tick_skipped(601) && pcbang_tick_skipped(602) && pcbang_tick_skipped(605));
    CHECK(!pcbang_tick_skipped(603) && !pcbang_tick_skipped(604) && !pcbang_tick_skipped(606) &&
          !pcbang_tick_skipped(1003) && !pcbang_tick_skipped(1006) && !pcbang_tick_skipped(0));
}

// The four charm combinations of the task (none / experience only / popping only / both), each for a plain session
// and for a PC room session. The shares follow 0x670999..0x670D00: experience charm -> +48 > 0; the popping charm adds
// to +48 / +52 only when the session has the experience charm, a PC room or an iCafe grade.
RC627_TEST(pcbang_popping_notice_table) {
    struct Row { bool popping, exp_charm, pcbang; uint8_t f580, f627; };
    static const Row rows[] = {
        {false, false, false, 1, 0},  // nothing in use: 580 printed the line for everybody
        {false, true, false, 0, 0},   // experience charm only
        {true, false, false, 0, 1},   // popping charm alone: it has no effect, the line belongs here
        {true, true, false, 0, 0},    // both: the popping charm works
        {false, false, true, 1, 0},   // PC room, nothing in use
        {false, true, true, 0, 0},
        {true, false, true, 0, 0},    // PC room: the popping charm works without the experience charm
        {true, true, true, 0, 0},
    };
    for (const Row& r : rows) {
        const int32_t base = 100;
        int32_t exp_share = r.exp_charm ? 30 : 0, car_share = 0;
        if (r.popping && (r.exp_charm || r.pcbang)) { exp_share += base; car_share += base; }
        CHECK(popping_notice_580(r.popping, exp_share, car_share) == r.f580);
        CHECK(popping_notice_627(r.popping, exp_share, car_share) == r.f627);
    }
    // the car experience charm alone clears it as well (unchanged part of the rule)
    CHECK(popping_notice_627(true, 0, 5) == 0 && popping_notice_627(false, 0, 5) == 0);
    // a share that rounds to 0 leaves the popping charm "without effect": the line is printed
    CHECK(popping_notice_627(true, 0, 0) == 1);
}

// Round 14 (specs-20261125\native-round14-pcbang-nw.md): which entries of the list are the NW ones.
RC627_TEST(pcbang_nw_entry_rule) {
    CHECK(pcbang_nw_entry(0, 1005, 0) && pcbang_nw_entry(0, 1002, 0) && pcbang_nw_entry(0, 1004, 0));
    // a stored charm: the IDX of its row, or (rows with SkillUsingIDX 0 exist) the tick it was loaded at
    CHECK(!pcbang_nw_entry(13, 1005, 0) && !pcbang_nw_entry(0, 1005, 123456) && !pcbang_nw_entry(13, 1002, 99));
    CHECK(!pcbang_nw_entry(0xFFFFFFFF, 1004, 0));
    // other effects are never NW entries
    CHECK(!pcbang_nw_entry(0, 1003, 0) && !pcbang_nw_entry(0, 1006, 0) && !pcbang_nw_entry(0, 1001, 0) &&
          !pcbang_nw_entry(0, 605, 0) && !pcbang_nw_entry(0, 821, 0) && !pcbang_nw_entry(0, 0, 0) &&
          !pcbang_nw_entry(0, 505, 0));
}

// What the mission success pays an NW PC room session, as 0x6703C0 computes it (the table of the specification).
RC627_TEST(pcbang_nw_reward_table) {
    // user experience: base + int(base * 0.30001 + 0.5)
    struct Row { int32_t base, user, car, rain; };
    static const Row rows[] = {
        {0, 0, 0, 0},         {1, 1, 2, 2},         {2, 3, 4, 4},          {3, 4, 6, 6},
        {4, 5, 8, 8},         {5, 7, 10, 10},       {6, 8, 12, 12},        {7, 9, 14, 14},
        {8, 10, 16, 16},      {9, 12, 18, 18},      {10, 13, 20, 20},      {15, 20, 30, 30},
        {25, 33, 50, 50},     {50, 65, 100, 100},   {100, 130, 200, 200},  {164, 213, 328, 328},
        {196, 255, 392, 392}, {1000, 1300, 2000, 2000}, {12345, 16049, 24690, 24690},
        {49999, 64999, 99999, 99999}, {50000, 65001, 100001, 100001}, {1000000, 1300010, 2000010, 2000010},
    };
    for (const Row& r : rows) {
        CHECK(nw_user_exp(r.base) == r.user);
        CHECK(nw_car_exp(r.base) == r.car);
        CHECK(nw_rain(r.base) == r.rain);
    }
    // the shares alone, and a stored charm for comparison (1005 level 1 = 150, 1004 = 200)
    CHECK(charm_share_exp(100, 130.001f) == 30 && charm_share_exp(100, 200.001f) == 100);
    CHECK(charm_share_exp(100, 150.0f) == 50 && charm_share_rain(164, 200.0f) == 164);
    CHECK(charm_share_rain(164, 200.001f) == 164 && charm_share_exp(5, 130.001f) == 2);
    // never below twice / 1.3 times, and at most one more than the exact product up to a million
    for (int32_t base = 0; base <= 1000000; base += 7) {
        const int32_t user = nw_user_exp(base), car = nw_car_exp(base), rain = nw_rain(base);
        if (rain < 2 * base || rain > 2 * base + 11 || car < 2 * base || car > 2 * base + 11 || user < base + (base * 3) / 10 ||
            user > base + (base * 3 + 5) / 10 + 11) {
            CHECK(rain >= 2 * base && rain <= 2 * base + 11); CHECK(car >= 2 * base); CHECK(user >= base + (base * 3) / 10);
            CHECK(car <= 2 * base + 11); CHECK(user <= base + (base * 3 + 5) / 10 + 11);
            break;
        }
    }
}

// The bytes of the original EXE round 14 relies on.
RC627_TEST(pcbang_nw_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, pcbang NW EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kPcbNwDefaults, &kPcbNwFlagInit, &kPcbNwUserExp, &kPcbNwDouble, &kPcbNwSet, &kPcbNwLock,
                           &kPcbNwFlagWrite, &kPcbNwSetRet, &kPcbNwPost, &kPcbNwCheck, &kPcbNwAppend, &kPcbNwEntry,
                           &kPcbNwEntryStart, &kPcbNwInventory, &kPcbNwInvSlot, &kPcbNwInvTest, &kPcbNwInvEnterCall,
                           &kPcbNwInvEventCall};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));
    // the constants are the floats 130.001 and 200.001
    float user_exp, twice;
    memcpy(&user_exp, kPcbNwUserExp.bytes, 4);
    memcpy(&twice, kPcbNwDouble.bytes, 4);
    CHECK(user_exp == 130.001f && twice == 200.001f);
    // offsets of wire_pcbang.h against the instructions
    uint32_t v;
    memcpy(&v, kPcbNwDefaults.bytes + 8, 4);  CHECK(v == kConnNwUserExp);
    memcpy(&v, kPcbNwDefaults.bytes + 26, 4); CHECK(v == kConnNwCarExp);
    memcpy(&v, kPcbNwDefaults.bytes + 44, 4); CHECK(v == kConnNwRain);
    memcpy(&v, kPcbNwFlagWrite.bytes + 30, 4); CHECK(v == kConnNwPcBang);
    memcpy(&v, kPcbNwPost.bytes + 3, 4); CHECK(v == kNwEvent);
    memcpy(&v, kPcbNwInvSlot.bytes + 17, 4); CHECK(v + 5 * 4 == kConnPcInventory);
    CHECK(kPcbNwSet.addr + kPcbNwSet.len == kPcbStateNew.addr);  // the packet of P4 is built inside this function
    // conventions: 0x5A9460 (state, minutes) retn 8; the event post 0x5A95B0 (one argument) and 0x7652B0 (three);
    // 0x5A9030 without a stack argument; the two lock functions without one; 0x657590 / 0x657300 (effect, value)
    CHECK(exe_ret(0x5A95AB, 8) && exe_ret(0x5A95FE, 4) && exe_ret(0x7653F8, 0xC));
    CHECK(exe_ret(0x5A945C, 0) && exe_ret(0x73E50C, 0) && exe_ret(0x73E529, 0) && exe_ret(0x657613, 8));
    // state == 1 -> flag 1, anything else -> 0: movzx ecx,[ebp+8] / sub ecx,1 / neg / sbb / add ecx,1 / mov [ebp-9],cl
    static const uint8_t is_one[] = {0x0F, 0xB6, 0x4D, 0x08, 0x83, 0xE9, 0x01, 0xF7, 0xD9, 0x1B, 0xC9, 0x83, 0xC1, 0x01, 0x88, 0x4D, 0xF7};
    CHECK(exe_is(0x5A9528, is_one));
    // the lock calls around the flag, the event only when it changed, the send before all of it
    static const uint8_t lock[] = {0xE8, 0x33, 0x4F, 0x19, 0x00};     // 5A9548 call 73E480
    static const uint8_t unlock[] = {0xE8, 0x90, 0x4F, 0x19, 0x00};   // 5A957B call 73E510
    static const uint8_t send[] = {0xE8, 0x7C, 0x90, 0x1B, 0x00};     // 5A951F call 7625A0
    static const uint8_t changed[] = {0x0F, 0xB6, 0x45, 0xFF, 0x85, 0xC0, 0x74, 0x0C, 0x8A, 0x4D, 0xF7, 0x51, 0x8B, 0x4D, 0xC8, 0xE8, 0x1C, 0x00, 0x00, 0x00};
    CHECK(exe_is(0x5A9548, lock) && exe_is(0x5A957B, unlock) && exe_is(0x5A951F, send) && exe_is(0x5A9580, changed));
    // the flag has exactly two writers (constructor, 0x5A9572) and the three values one each (constructor)
    static const uint8_t store_user[] = {0xD9, 0x9A, 0xCC, 0x09, 0x00, 0x00};
    CHECK(exe_is(0x54F538, store_user));
    // the entry 0x657590 appends: IDX 0, 0, 0, 36000, the value, three zeros, start 0; under the list lock +0EA4h
    static const uint8_t fields[] = {0xC7, 0x45, 0xD8, 0x00, 0x00, 0x00, 0x00, 0xC7, 0x45, 0xDC, 0x00, 0x00, 0x00, 0x00,
                                     0xC7, 0x45, 0xE0, 0xA0, 0x8C, 0x00, 0x00, 0xD9, 0x45, 0x0C, 0xD9, 0x5D, 0xE4};
    static const uint8_t push_back[] = {0x8D, 0x45, 0xD0, 0x50, 0x8B, 0x4D, 0xBC, 0x81, 0xC1, 0xBC, 0x0E, 0x00, 0x00, 0xE8, 0x18, 0x3A, 0xF9, 0xFF};
    CHECK(exe_is(0x6575A8, fields) && exe_is(0x6575F6, push_back));
    // the three appends at the end of 0x656930 (effects 1005, 1002, 1004 with +9CCh, +9D0h, +9D4h)
    static const uint8_t add_user[] = {0xD9, 0x80, 0xCC, 0x09, 0x00, 0x00, 0xD9, 0x1C, 0x24, 0x68, 0xED, 0x03, 0x00, 0x00};
    static const uint8_t add_car[] = {0xD9, 0x82, 0xD0, 0x09, 0x00, 0x00, 0xD9, 0x1C, 0x24, 0x68, 0xEA, 0x03, 0x00, 0x00};
    static const uint8_t add_rain[] = {0xD9, 0x81, 0xD4, 0x09, 0x00, 0x00, 0xD9, 0x1C, 0x24, 0x68, 0xEC, 0x03, 0x00, 0x00};
    static const uint8_t add_call[] = {0xE8, 0xF5, 0x02, 0x00, 0x00};  // 657296 call 657590
    CHECK(exe_is(0x657282, add_user) && exe_is(0x6572AA, add_car) && exe_is(0x6572D2, add_rain) && exe_is(0x657296, add_call));
    // the mission success: fild base / fld value / fmul 0.01f / fsub 1.0f / fmulp / fadd 0.5f / call _ftol, for
    // 1005 into +30h and 1002 into +34h; rain: fsub 100.0f / fmulp / fmul 0.01f / fadd 0.5f
    static const uint8_t share_user[] = {0xDB, 0x45, 0x88, 0xD9, 0x85, 0x40, 0xFF, 0xFF, 0xFF, 0xD8, 0x0D, 0xE8, 0x86, 0x8E, 0x00,
                                         0xD8, 0x25, 0xA4, 0xBE, 0x8D, 0x00, 0xDE, 0xC9, 0xD8, 0x05, 0x24, 0x69, 0x8E, 0x00, 0xE8, 0x26, 0x29, 0x0C, 0x00};
    static const uint8_t share_car[] = {0xDB, 0x45, 0x8C, 0xD9, 0x85, 0x40, 0xFF, 0xFF, 0xFF, 0xD8, 0x0D, 0xE8, 0x86, 0x8E, 0x00,
                                        0xD8, 0x25, 0xA4, 0xBE, 0x8D, 0x00, 0xDE, 0xC9, 0xD8, 0x05, 0x24, 0x69, 0x8E, 0x00, 0xE8, 0xCE, 0x27, 0x0C, 0x00};
    static const uint8_t share_rain[] = {0xDB, 0x45, 0x90, 0xD9, 0x85, 0x40, 0xFF, 0xFF, 0xFF, 0xD8, 0x25, 0x9C, 0x83, 0x8E, 0x00,
                                         0xDE, 0xC9, 0xD8, 0x0D, 0xE8, 0x86, 0x8E, 0x00, 0xD8, 0x05, 0x24, 0x69, 0x8E, 0x00, 0xE8, 0x2D, 0x27, 0x0C, 0x00};
    CHECK(exe_is(0x6709B8, share_user) && exe_is(0x670B10, share_car) && exe_is(0x670BB1, share_rain));
    static const uint8_t f001[] = {0x0A, 0xD7, 0x23, 0x3C}, f1[] = {0x00, 0x00, 0x80, 0x3F}, f05[] = {0x00, 0x00, 0x00, 0x3F}, f100[] = {0x00, 0x00, 0xC8, 0x42};
    CHECK(exe_is(0x8E86E8, f001) && exe_is(0x8DBEA4, f1) && exe_is(0x8E6924, f05) && exe_is(0x8E839C, f100));
    static const uint8_t ask_user[] = {0x68, 0xED, 0x03, 0x00, 0x00}, ask_rain[] = {0x68, 0xEC, 0x03, 0x00, 0x00};
    CHECK(exe_is(0x6709A0, ask_user) && exe_is(0x670B99, ask_rain));
    // the character entry calls 0x5A9030 after the refresh of P4, in the same handler 0x55B3A0
    CHECK(kPcbNwInvEnterCall.addr > kPcbEnterCall.addr && kPcbNwInvEnterCall.addr < 0x55E400);
}

RC627_TEST(pcbang_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, pcbang EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kPcbLoginIdCopy, &kPcbLoginClear, &kPcbLoginTest, &kPcbLoginYes,  &kPcbLoginNo,
                           &kPcbFlagGetter,  &kPcbRefresh,    &kPcbTickNext,  &kPcbTickLoad,  &kPcbTickTest,
                           &kPcbTickResume,  &kPcbPickInit,   &kPcbPick,      &kPcbPickResume, &kPcbPickLookup,
                           &kPcbPickPush,    &kPcbDefLookup,  &kPcbDefValue,  &kPcbEnterArgs, &kPcbEnterCall,
                           &kPcbStateVtbl,   &kPcbStateNew,   &kPcbStateFields, &kPopStart,   &kPopCharm,
                           &kPopShares,      &kSkillMapFind};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));
    // the patched bytes end where the next instruction starts
    CHECK(kPcbLoginTest.addr + kPcbLoginTest.len == kPcbLoginYes.addr && kPcbLoginTest.len == 29);
    CHECK(kPcbTickLoad.addr + kPcbTickLoad.len == kPcbTickTest.addr);
    CHECK(kPcbTickTest.addr + kPcbTickTest.len == kPcbTickResume.addr && kPcbTickTest.len == 13);
    CHECK(kPcbPickInit.addr + kPcbPickInit.len == kPcbPick.addr);
    CHECK(kPcbPick.addr + kPcbPick.len == kPcbPickResume.addr && kPcbPick.len == 32);
    CHECK(kPcbEnterArgs.addr + kPcbEnterArgs.len == kPcbEnterCall.addr);
    CHECK(kPopStart.addr + kPopStart.len - 1 == 0x67059F && kPopCharm.addr + kPopCharm.len - 1 == 0x670932);

    // P1: the handler keeps the packet at [ebp-8] and the session at [ebp-200h]; the "yes" path ends by setting the
    // flag and falls into the "no" address
    static const uint8_t frame[] = {0x89, 0x8D, 0x00, 0xFE, 0xFF, 0xFF, 0x8B, 0x45, 0x08, 0x89, 0x45, 0xF8};
    static const uint8_t set_flag[] = {0x8B, 0x85, 0x00, 0xFE, 0xFF, 0xFF, 0xC6, 0x80, 0x40, 0x09, 0x00, 0x00, 0x01};
    CHECK(exe_is(0x55594A, frame) && exe_is(0x555A8E, set_flag) && 0x555A8E + sizeof(set_flag) == kPcbLoginNo.addr);
    // the login id is copied by CStringA::operator=(const CStringA&) 0x41DA60 (it reads [argument] as the text
    // pointer with the header 10h in front): the field at +14h is a pointer to the characters
    static const uint8_t id_copy[] = {0xE8, 0xE6, 0x80, 0xEC, 0xFF};                          // call 41DA60
    static const uint8_t assign[] = {0x8B, 0x45, 0x08, 0x8B, 0x08, 0x83, 0xE9, 0x10};        // mov eax,[ebp+8] / mov ecx,[eax] / sub ecx,10h
    CHECK(exe_is(0x555975, id_copy) && exe_is(0x41DA69, assign));
    // the PC room path hands [packet+1Ch] (a text pointer of the same kind) to 0x462EB0, one argument
    static const uint8_t type_copy[] = {0x52, 0x8B, 0x8D, 0x74, 0xFF, 0xFF, 0xFF, 0xE8, 0x22, 0xD4, 0xF0, 0xFF};
    CHECK(exe_is(0x555A82, type_copy));

    // 0x656930: two stack arguments, the first loop's database write and its forced close, the clear, the early
    // return of the log-out call
    CHECK(exe_ret(0x6572F1, 8));
    static const uint8_t tick_write[] = {0xE8, 0x83, 0x62, 0xEE, 0xFF};                       // call 53CD00
    static const uint8_t tick_fail[] = {0x68, 0x2A, 0x03, 0x00, 0x00, 0x68, 0xC0, 0x8A, 0x8F, 0x00};
    static const uint8_t clear[] = {0x8B, 0x8D, 0xEC, 0xFC, 0xFF, 0xFF, 0x81, 0xC1, 0xBC, 0x0E, 0x00, 0x00, 0xE8, 0xB7, 0x2B, 0xEF, 0xFF};
    static const uint8_t logout_end[] = {0x0F, 0xB6, 0x45, 0x0C, 0x85, 0xC0, 0x74, 0x1A};
    CHECK(exe_is(0x656A78, tick_write) && exe_is(0x656A84, tick_fail) && exe_is(0x656AB8, clear) &&
          exe_is(0x656AC9, logout_end));
    // 601 is skipped by the instruction pair in front of the patched test
    static const uint8_t skip_601[] = {0x3D, 0x59, 0x02, 0x00, 0x00, 0x75, 0x02, 0xEB, 0x82};
    CHECK(exe_is(0x656A11, skip_601));
    // session end is the caller with logout = 1: push 1 / push 0 / mov ecx,[ebp-494h] / call 656930
    static const uint8_t end_call[] = {0x6A, 0x01, 0x6A, 0x00, 0x8B, 0x8D, 0x6C, 0xFB, 0xFF, 0xFF, 0xE8, 0xCF, 0x45, 0x10, 0x00};
    CHECK(exe_is(0x552352, end_call));
    // the iCafe grade is read once at the top into [ebp-0Ch], the session is [ebp-314h]
    static const uint8_t grade[] = {0xE8, 0xF3, 0xAA, 0xEF, 0xFF, 0x88, 0x45, 0xF4};
    static const uint8_t self[] = {0x89, 0x8D, 0xEC, 0xFC, 0xFF, 0xFF};
    CHECK(exe_is(0x656968, grade) && exe_is(0x65693A, self));
    // conventions of what the DLL calls or stands in for
    CHECK(exe_ret(0x661B04, 4));   // map find (key pointer)
    CHECK(exe_ret(0x7063DE, 4));   // definition lookup (skill)
    CHECK(exe_ret(0x551363, 0));   // PC room getter
    CHECK(exe_ret(0x5A95AB, 8));   // the cheat sender of PcUserInPcBang (flag, minutes)
    CHECK(exe_ret(0x439B08, 4));   // PcUserInPcBang write (serializer)
    // the definition lookup stops in int 3 when the id is unknown: sete / test / jne +1 / int 3
    static const uint8_t unknown[] = {0x75, 0x01, 0xCC};
    CHECK(exe_is(0x7063BA, unknown));
    // PcUserInPcBang: the class of the vftable, and its writer puts +14h as a byte and +18h as a dword
    CHECK(exe_rtti_name(0x8DB384) == "PcUserInPcBang");
    static const uint8_t write_flag[] = {0x8A, 0x51, 0x14};
    static const uint8_t write_minutes[] = {0x8B, 0x51, 0x18};
    CHECK(exe_is(0x439AC8, write_flag) && exe_is(0x439AE8, write_minutes));
    CHECK(exe_slot(0x8DB384 + 8, 0x439AB0));

    // PqUnuseSkill 0x656540 asks the class lookup before it searches the list, and 605 leaves the lookup through
    // its "unknown" tail (601 / 602 have a case: 0x4A90DB, class 0)
    static const uint8_t unuse_class[] = {0x50, 0xE8, 0x1B, 0x29, 0xE5, 0xFF, 0x83, 0xC4, 0x04, 0x0F, 0xB6, 0xC8, 0x85, 0xC9, 0x75, 0x6B};
    CHECK(exe_is(0x6565CF, unuse_class));
    CHECK(exe_is((uint32_t)kSkillClassUnknown.addr, kSkillClassUnknown.bytes, kSkillClassUnknown.len));

    // MrSuccess: constructed in the factory and in 0x6703C0 only (the vftable is stored by one instruction, in the
    // constructor 0x429A80, which has exactly these two callers), so +66 / +69 of every MrSuccess come from 0x6703C0
    CHECK(exe_dword_count(0x8D7D30) == 1);
    static const uint8_t ctor_call[] = {0xE8, 0xA3, 0x95, 0xDB, 0xFF};  // 0x6704D8: call 429A80
    CHECK(exe_is(0x6704D8, ctor_call));
    // +66 = [ebp-80h], +67 = [ebp-7Fh] (the two bytes 0x5980F0 copies from session +9ACh), +68 = 0
    static const uint8_t bonus[] = {0x8A, 0x55, 0x80, 0x88, 0x51, 0x42};
    static const uint8_t icafe[] = {0x8A, 0x4D, 0x81, 0x88, 0x48, 0x43};
    CHECK(exe_is(0x67100A, bonus) && exe_is(0x671016, icafe));
    // the popping factor is compared with 0 and the branch skips the store when it is 0
    static const uint8_t popping_skill[] = {0x68, 0xEE, 0x03, 0x00, 0x00};
    CHECK(exe_is(0x6708D8, popping_skill));
}
