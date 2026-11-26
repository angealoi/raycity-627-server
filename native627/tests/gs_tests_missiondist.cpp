// Area "missiondist" (round 12): the rule for the mileage a mission success needs, the bytes of the replacement
// block, and the bytes of the original EXE around it.
#include "../src/gs/hook_table_missiondist.h"
#include "../src/gs/wire_missiondist.h"
#include <cwchar>
#include <limits>

#include "gs_tests_stage3.h"

using namespace rc627::gs;

static bool near_to(double a, double b) { return a - b < 1e-6 && b - a < 1e-6; }

RC627_TEST(missiondist_rule) {
    // the 580 rule
    CHECK(near_to(required_mileage_580(0.0f), 300.0) && near_to(required_mileage_580(400.0f), 300.0));
    CHECK(near_to(required_mileage_580(1000.0f), (double)1000.0f * 0.7));
    // no accept distance: a mission with a destination / eat item objective keeps the 580 rule
    CHECK(near_to(required_mileage(0.0f, 0.0f, true), 300.0));
    CHECK(near_to(required_mileage(1000.0f, 0.0f, true), 700.0));
    // ... and one without such an objective needs nothing (mission 1: kinds 6 and 14)
    CHECK(required_mileage(0.0f, 0.0f, false) == 0.0);
    CHECK(near_to(required_mileage(1000.0f, 0.0f, false), 700.0));  // an expected distance is still honoured
    // accept distance d > 0: min(300, 0.7 d), never below 0.7 x expected
    CHECK(near_to(required_mileage(0.0f, 100.0f, true), (double)100.0f * 0.7));
    CHECK(near_to(required_mileage(0.0f, 100.0f, false), (double)100.0f * 0.7));
    CHECK(near_to(required_mileage(0.0f, 394.4f, true), (double)394.4f * 0.7));   // mission 243: 276 m, not 300
    CHECK(near_to(required_mileage(0.0f, 460.6f, true), 300.0));                  // mission 6000
    CHECK(near_to(required_mileage(0.0f, 2107.4f, true), 300.0));                 // mission 6200 (route length)
    CHECK(near_to(required_mileage(1000.0f, 100.0f, true), 700.0));
    CHECK(near_to(required_mileage(1000.0f, 5000.0f, true), 700.0));
    // never above the 580 rule, never negative, and not-a-number / negative inputs count as "none"
    const float values[] = {0.0f, 1.0f, 50.0f, 299.0f, 300.0f, 428.6f, 1000.0f, 99999.0f};
    for (float e : values)
        for (float d : values)
            for (int move = 0; move < 2; move++) {
                const double need = required_mileage(e, d, move != 0);
                CHECK(need >= 0.0 && need <= required_mileage_580(e) + 1e-9);
                CHECK(need + 1e-9 >= (double)e * 0.7);
            }
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(required_mileage(nan, 0.0f, false) == 0.0 && required_mileage(-10.0f, 0.0f, false) == 0.0);
    CHECK(near_to(required_mileage(nan, nan, true), 300.0) && near_to(required_mileage(0.0f, -1.0f, true), 300.0));
    CHECK(is_move_objective_kind(1) && is_move_objective_kind(30) && !is_move_objective_kind(6) &&
          !is_move_objective_kind(14) && !is_move_objective_kind(0));
}

RC627_TEST(missiondist_block) {
    uint8_t block[kNeedBlockLen + 1];
    memset(block, 0xCC, sizeof(block));
    CHECK(build_need_block(block, 0x676DEC, 0x10001000, 0x676E31));
    static const uint8_t head[] = {0x8B, 0x8D, 0x48, 0xFD, 0xFF, 0xFF, 0x51, 0xE8};  // mov ecx,[ebp-2B8h] / push ecx / call
    static const uint8_t tail[] = {0x83, 0xC4, 0x04, 0xDD, 0x9D, 0x28, 0xFD, 0xFF, 0xFF, 0xEB};
    CHECK(memcmp(block, head, sizeof(head)) == 0 && memcmp(block + 12, tail, sizeof(tail)) == 0);
    int32_t rel;
    memcpy(&rel, block + 8, 4);
    CHECK(0x676DECu + 12 + (uint32_t)rel == 0x10001000u);
    CHECK(0x676DECu + 23 + block[22] == 0x676E31u);  // jmp short to the resume address
    for (unsigned i = 23; i < kNeedBlockLen; i++) CHECK(block[i] == 0x90);
    CHECK(block[kNeedBlockLen] == 0xCC);
    CHECK(!build_need_block(block, 0x676DEC, 0x10001000, 0x676E30));
    CHECK(kMissionNeedBlock.len == kNeedBlockLen && kMissionNeedBlock.addr + kNeedBlockLen == kMissionNeedResume.addr);
}

RC627_TEST(missiondist_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, missiondist EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kMissionNeedBlock, &kMissionNeedResume, &kMissionNeedFactor, &kMissionNeedFloor,
                           &kPositionHackFormatPush};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));
    // the constants the rule repeats
    double factor, floor_value;
    memcpy(&factor, kMissionNeedFactor.bytes, 8);
    memcpy(&floor_value, kMissionNeedFloor.bytes, 8);
    CHECK(factor == kMileageFactor && floor_value == kMileageFloor);
    // in front of the block: mission kind 4 / 10 leave to 677074 (no mileage test); the block starts right after
    static const uint8_t kind10[] = {0x83, 0xFA, 0x0A, 0x0F, 0x84, 0x88, 0x02, 0x00, 0x00};  // cmp edx,0Ah / je 677074
    CHECK(exe_is(0x676DE3, kind10));
    // behind it: the driven mileage is compared with [ebp-2D8h], "enough" leaves to 677074
    static const uint8_t compare[] = {0xDC, 0x9D, 0x28, 0xFD, 0xFF, 0xFF, 0xDF, 0xE0, 0xF6, 0xC4, 0x05, 0x0F, 0x8A, 0xCD, 0x01, 0x00, 0x00};
    CHECK(exe_is(0x676E96, compare));
    // team mileage 0x669040: thiscall(mission, one argument) retn 4, 64 bit result
    static const uint8_t mileage_call[] = {0x6A, 0x00, 0x8B, 0x8D, 0x48, 0xFD, 0xFF, 0xFF, 0xE8};
    CHECK(exe_is(0x676F61, mileage_call));  // the log's second call of it: push 0 / mov ecx,mission / call
    // the log call: push format / push 200000h / push 8EAA5Ch / mov ecx,[ebp-234h] / push ecx / call 749690 /
    // add esp,30h: 12 dwords = logger, channel, level, format, ID string, 2 x 64 bit, mission id, isParty, isOwner
    static const uint8_t log_tail[] = {0x68, 0x00, 0x00, 0x20, 0x00, 0x68, 0x5C, 0xAA, 0x8E, 0x00};
    static const uint8_t log_pop[] = {0x83, 0xC4, 0x30};
    CHECK(exe_is(0x676F87, log_tail) && exe_is(0x676F9D, log_pop));
    // the server's text, with %d where the 64 bit values are
    std::vector<uint8_t> text;
    const wchar_t want[] = L"position hack suspect!! - ID:%s - Dest Mileage:%d, Start Mileage:%d - Mission id: %d, isParty: %d, isOwner: %d";
    CHECK(rc627_test_exe_bytes(0x8FA318, sizeof(want), text) && memcmp(text.data(), want, sizeof(want)) == 0);
    // the DLL's text differs from it only in the two formats
    const wchar_t mine[] = RC627_POSITION_HACK_FORMAT;
    CHECK(wcslen(mine) == wcslen(want) + 6);
}
