// Area "luckyjackpot" (round 13): the model of the jackpot judge and the bytes of the original EXE the patch relies on.
#include "../src/gs/hook_table_luckyjackpot.h"
#include "../src/gs/wire_luckyjackpot.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

RC627_TEST(luckyjackpot_rule) {
    // 580: no flag is ever set, so no jackpot roll is ever accepted
    uint8_t f[3] = {0, 0, 0};
    for (int round = 0; round < 3; round++)
        for (uint32_t g = 0; g < 3; g++) CHECK(lucky_jackpot_580(f, g) == 0);
    CHECK(f[0] == 0 && f[1] == 0 && f[2] == 0);
    // (a flag that is 1 would let every roll through: the test the 580 code has the wrong way round)
    f[1] = 1;
    CHECK(lucky_jackpot_580(f, 1) == 1 && lucky_jackpot_580(f, 1) == 1);
    // after the patch: the first roll of each grade wins, the grades do not share a flag
    uint8_t n[3] = {0, 0, 0};
    CHECK(lucky_jackpot_627(n, 2) == 1 && n[2] == 1 && n[0] == 0 && n[1] == 0);
    CHECK(lucky_jackpot_627(n, 2) == 0 && lucky_jackpot_627(n, 2) == 0);
    CHECK(lucky_jackpot_627(n, 0) == 1 && lucky_jackpot_627(n, 0) == 0);
    CHECK(lucky_jackpot_627(n, 1) == 1 && lucky_jackpot_627(n, 1) == 0);
    // the start of the next event clears the flags (the server does that itself): the first roll wins again
    n[0] = n[1] = n[2] = 0;
    CHECK(lucky_jackpot_627(n, 1) == 1 && lucky_jackpot_627(n, 1) == 0);
    // a grade without a flag: 1 and nothing set, before and after
    CHECK(lucky_jackpot_580(f, 3) == 1 && lucky_jackpot_627(n, 200) == 1);
    CHECK(lucky_jackpot_flag(0) == 0x123 && lucky_jackpot_flag(1) == 0x122 && lucky_jackpot_flag(2) == 0x121 &&
          lucky_jackpot_flag(3) == 0);
}

RC627_TEST(luckyjackpot_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, luckyjackpot EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kLjJudge,      &kLjGrade0Test, &kLjGrade0Zero, &kLjGrade1Test, &kLjGrade1Zero,
                           &kLjGrade2Test, &kLjGrade2Zero, &kLjSetFlags,   &kLjAnswerOne,  &kLjEventStartClear,
                           &kLjCallArgs,   &kLjJudgeCall,  &kLjCallResult, &kLjItemTable};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));
    // the three bytes that are patched are the `jnz` opcodes at 0x4F30BF / 0x4F30E3 / 0x4F3107
    CHECK(kLjGrade0Test.addr + kLjGrade0Test.len - 2 == 0x4F30BF && kLjGrade0Test.bytes[kLjGrade0Test.len - 2] == 0x75);
    CHECK(kLjGrade1Test.addr + kLjGrade1Test.len - 2 == 0x4F30E3 && kLjGrade1Test.bytes[kLjGrade1Test.len - 2] == 0x75);
    CHECK(kLjGrade2Test.addr + kLjGrade2Test.len - 2 == 0x4F3107 && kLjGrade2Test.bytes[kLjGrade2Test.len - 2] == 0x75);
    // each test is followed directly by its "answer 0" block
    CHECK(kLjGrade0Test.addr + kLjGrade0Test.len == kLjGrade0Zero.addr);
    CHECK(kLjGrade1Test.addr + kLjGrade1Test.len == kLjGrade1Zero.addr);
    CHECK(kLjGrade2Test.addr + kLjGrade2Test.len == kLjGrade2Zero.addr);
    // where the three jumps go: all end at 0x4F311A (grade 0 and 1 over a `jmp 4F311A` behind the "answer 0" block),
    // the change to the write lock that sets the flag and answers 1
    CHECK(0x4F30C1 + 0x14 == 0x4F30D5 && 0x4F30D5 + 2 + 0x43 == 0x4F311A);  // jnz +14h -> jmp +43h
    CHECK(0x4F30E5 + 0x14 == 0x4F30F9 && 0x4F30F9 + 2 + 0x1F == 0x4F311A);
    CHECK(0x4F3109 + 0x11 == 0x4F311A);
    static const uint8_t change[] = {0x8B, 0x4D, 0xFC, 0xE8, 0xCE, 0xB2, 0x24, 0x00};  // mov ecx,[ebp-4] / call 73E3F0
    CHECK(exe_is(0x4F311A, change));
    // the "answer 0" blocks leave through 0x4F3184 with al = the zero they stored
    CHECK(0x4F30D0 + 5 + 0xAF == 0x4F3184 && 0x4F30F4 + 5 + 0x8B == 0x4F3184 && 0x4F3118 + 2 + 0x6A == 0x4F3184);
    // conventions: the judge pops its one argument; the state function takes none
    CHECK(exe_ret(0x4F3187, 4));
    CHECK(exe_ret(0x4F306B, 0));
    // the grade switch of the first half: 0 -> 4F30B3, 1 -> 4F30D7, 2 -> 4F30FB, anything else -> 4F311A
    static const uint8_t grade_switch[] = {0x80, 0x7D, 0xEC, 0x00, 0x74, 0x0E, 0x80, 0x7D, 0xEC, 0x01, 0x74, 0x2C,
                                           0x80, 0x7D, 0xEC, 0x02, 0x74, 0x4A, 0xEB, 0x67};
    CHECK(exe_is(0x4F309F, grade_switch));
    // event state 0x4F2EC0: old state 0 (jnz 4F2F8E) and new state 1 (jz 4F2F8E) lead to the clear; after it the
    // new state is stored
    static const uint8_t start[] = {0x8B, 0x45, 0xC0, 0x0F, 0xB6, 0x88, 0x20, 0x01, 0x00, 0x00, 0x85, 0xC9, 0x75, 0x4A,
                                    0x0F, 0xB6, 0x55, 0xFB, 0x85, 0xD2, 0x74, 0x42};
    static const uint8_t store[] = {0x8B, 0x55, 0xC0, 0x8A, 0x45, 0xFB, 0x88, 0x82, 0x20, 0x01, 0x00, 0x00};
    CHECK(exe_is(0x4F2F36, start) && exe_is(0x4F2F8E, store));
    // the constructor part 0x4F24FD clears the state and the three flags
    static const uint8_t ctor[] = {0xC6, 0x80, 0x20, 0x01, 0x00, 0x00, 0x00, 0x8B, 0x8D, 0x60, 0xFF, 0xFF, 0xFF,
                                   0xC6, 0x81, 0x21, 0x01, 0x00, 0x00, 0x00, 0x8B, 0x95, 0x60, 0xFF, 0xFF, 0xFF,
                                   0xC6, 0x82, 0x22, 0x01, 0x00, 0x00, 0x00, 0x8B, 0x85, 0x60, 0xFF, 0xFF, 0xFF,
                                   0xC6, 0x80, 0x23, 0x01, 0x00, 0x00, 0x00};
    CHECK(exe_is(0x4F24FD, ctor));
    // the handler asks the judge only for the jackpot column, and the event switch it reads is +120h of the system
    static const uint8_t column[] = {0x0F, 0xB6, 0x45, 0x9B, 0x83, 0xF8, 0x02, 0x75, 0x1C};
    static const uint8_t event_on[] = {0x8A, 0x15, 0x68, 0xC0, 0x96, 0x00};
    CHECK(exe_is(0x6E3687, column) && exe_is(0x6E34E6, event_on));
    CHECK(kBonusEventSystem + kLuckyRainOn == 0x96C068);
    // the item read behind the call: imul edx,edx,0Ch / movzx eax,[ebp-65h] / mov ecx,[edx+eax*4+8FDB78h]
    static const uint8_t item[] = {0x6B, 0xD2, 0x0C, 0x0F, 0xB6, 0x45, 0x9B, 0x8B, 0x8C, 0x82, 0x78, 0xDB, 0x8F, 0x00};
    CHECK(exe_is(0x6E36B3, item));
    uint32_t table[9];
    memcpy(table, kLjItemTable.bytes, sizeof(table));
    CHECK(table[2] == 12717 && table[5] == 12765 && table[8] == 14260 && table[0] == 0 && table[3] == 0 && table[6] == 0);
    CHECK(table[1] == 16812 && table[4] == 16813 && table[7] == 16814);
}
