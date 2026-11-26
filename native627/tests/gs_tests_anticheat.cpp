// Area "anticheat" (round 12): the thunk / jump encoders of src\common\skipsite.h and the bytes of the original EXE
// every skip site relies on (the check's conditional jump in front of the fail block, where it leads, constants).
#include "../src/common/skipsite.h"
#include "../src/gs/hook_table_anticheat.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;
namespace ss = rc627::skipsite;

RC627_TEST(anticheat_thunk_encoding) {
    uint8_t thunk[32];
    memset(thunk, 0xCC, sizeof(thunk));
    ss::build_thunk(thunk, 0x10000000, 7, 0x20000040, 0x676852);
    // pushad / pushfd / push 7 / call / add esp,4 / popfd / popad / jmp
    static const uint8_t head[7] = {0x60, 0x9C, 0x68, 0x07, 0x00, 0x00, 0x00};
    static const uint8_t mid[5] = {0x83, 0xC4, 0x04, 0x9D, 0x61};
    CHECK(memcmp(thunk, head, 7) == 0 && thunk[7] == 0xE8 && memcmp(thunk + 12, mid, 5) == 0 && thunk[17] == 0xE9);
    CHECK(thunk[ss::kThunkSize] == 0xCC && ss::kThunkSize == 22);
    int32_t rel;
    memcpy(&rel, thunk + 8, 4);
    CHECK(0x10000000u + 12 + (uint32_t)rel == 0x20000040u);
    memcpy(&rel, thunk + 18, 4);
    CHECK(0x10000000u + 22 + (uint32_t)rel == 0x676852u);  // a backward jump: rel is negative
    CHECK(rel < 0);
    uint32_t index = 0;
    uintptr_t note = 0, pass = 0;
    CHECK(ss::parse_thunk(thunk, 0x10000000, &index, &note, &pass) && index == 7 && note == 0x20000040 && pass == 0x676852);
    thunk[1] = 0x90;
    CHECK(!ss::parse_thunk(thunk, 0x10000000, &index, &note, &pass));

    uint8_t jump[ss::kMaxPatch + 1];
    memset(jump, 0xCC, sizeof(jump));
    CHECK(ss::build_jump(jump, 7, 0x6766FB, 0x10000000));
    memcpy(&rel, jump + 1, 4);
    CHECK(jump[0] == 0xE9 && 0x6766FBu + 5 + (uint32_t)rel == 0x10000000u && jump[5] == 0x90 && jump[6] == 0x90 && jump[7] == 0xCC);
    CHECK(!ss::build_jump(jump, 4, 0x6766FB, 0x10000000) && !ss::build_jump(jump, ss::kMaxPatch + 1, 0x6766FB, 0x10000000));
    CHECK(ss::build_jump(jump, 5, 0x6E6403, 0x10000000) && ss::build_jump(jump, ss::kMaxPatch, 0x6E6403, 0x10000000));
}

RC627_TEST(anticheat_log_rule) {
    int logged = 0;
    for (uint32_t n = 1; n <= 3000; n++) logged += ss::should_log(n) ? 1 : 0;
    CHECK(logged == 5 + 3);  // 1..5, 1000, 2000, 3000
    CHECK(ss::should_log(1) && ss::should_log(5) && !ss::should_log(6) && !ss::should_log(999) && ss::should_log(1000));
}

namespace {
struct Pair { const Site* fail; const Site* pass; };
const Pair kAll[] = {
    {&kAcMissionDurationFail, &kAcMissionDurationPass}, {&kAcMissionSpeedFail, &kAcMissionSpeedPass},
    {&kAcMissionElapsedFail, &kAcMissionElapsedPass},   {&kAcMissionMileageFail, &kAcMissionMileagePass},
    {&kAcMissionGaugeFail, &kAcMissionGaugePass},       {&kAcArrivePositionFail, &kAcArrivePositionPass},
    {&kAcArriveDelayFail, &kAcArriveAcceptPass},        {&kAcArriveFastFail, &kAcArriveAcceptPass},
    {&kAcArriveMileageFail, &kAcArriveAcceptPass},      {&kAcLuckySpotZeroFail, &kAcLuckySpotPass},
    {&kAcLuckySpotSpeedFail, &kAcLuckySpotPass},        {&kAcMoveFieldSosFail, &kAcMoveFieldSosPass},
    {&kAcMoveFieldClockFail, &kAcMoveFieldClockPass},   {&kAcFieldInfoSosFail, &kAcFieldInfoSosPass},
    {&kAcCarMoveMileageFail, &kAcCarMoveMileagePass},   {&kAcDealSellSpeedFail, &kAcDealSellSpeedPass},
};

// The instruction in front of `site` is a conditional jump (short 7x rel8 or near 0F 8x rel32) to `target`.
bool jcc_before(uint32_t site, uint32_t target) {
    std::vector<uint8_t> b;
    if (rc627_test_exe_bytes(site - 2, 2, b) && b[0] >= 0x70 && b[0] <= 0x7F && site + (int8_t)b[1] == target) return true;
    if (rc627_test_exe_bytes(site - 6, 6, b) && b[0] == 0x0F && b[1] >= 0x80 && b[1] <= 0x8F) {
        int32_t rel;
        memcpy(&rel, b.data() + 2, 4);
        return site + (uint32_t)rel == target;
    }
    return false;
}
float exe_float(uint32_t va) {
    std::vector<uint8_t> b;
    float v = -1;
    if (rc627_test_exe_bytes(va, 4, b)) memcpy(&v, b.data(), 4);
    return v;
}
}  // namespace

RC627_TEST(anticheat_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, anticheat EXE byte test skipped\n"); return; }
    using namespace stage3;
    for (const Pair& p : kAll) {
        CHECK(exe_is((uint32_t)p.fail->addr, p.fail->bytes, p.fail->len));
        CHECK(exe_is((uint32_t)p.pass->addr, p.pass->bytes, p.pass->len));
        CHECK(p.fail->len >= 5 && p.fail->len <= ss::kMaxPatch);
        // the patched bytes of a fail block never reach its pass address
        CHECK(p.pass->addr >= p.fail->addr + p.fail->len || p.pass->addr < p.fail->addr);
    }
    // the fail block is the fall-through of the check's last conditional jump, and that jump goes to the pass site
    const Pair direct[] = {kAll[0], kAll[1], kAll[2], kAll[3], kAll[4], kAll[5], kAll[8], kAll[10], kAll[11], kAll[12],
                           kAll[13], kAll[15]};
    for (const Pair& p : direct) CHECK(jcc_before((uint32_t)p.fail->addr, (uint32_t)p.pass->addr));
    // arrival "delay is zero": cmp [ebp-80h],0 / jne 677994 (the speed test); its fall-through is the fail block
    static const uint8_t delay[] = {0x83, 0x7D, 0x80, 0x00, 0x0F, 0x85, 0x36, 0x01, 0x00, 0x00};
    CHECK(exe_is(0x677854, delay));
    // every test of the "more than 500 m" part leaves to 677D08 when it does not apply
    CHECK(jcc_before(0x677854, 0x677D08));   // jp: not farther than 500 m
    static const uint8_t max_delay[] = {0x81, 0x7D, 0x80, 0x00, 0x2D, 0x31, 0x01, 0x0F, 0x83, 0x67, 0x03, 0x00, 0x00};
    CHECK(exe_is(0x677994, max_delay));      // cmp [ebp-80h],20000000 / jae 677D08
    // arrival "too fast": jp 677B1C (the mileage test) in front of the fail block
    CHECK(jcc_before(0x6779E0, 0x677B1C));
    // arrival "invalid mileage": ja 677D08 / jb 677BC1 / cmp / ja 677D08 / 677BC1
    static const uint8_t mileage_low[] = {0x72, 0x0F};
    CHECK(exe_is(0x677BB0, mileage_low) && jcc_before(0x677BB0, 0x677D08));
    // lucky spot "no time": sub ecx,[ebp-30h] / mov [ebp-58h],ecx / jne 6E3437 (the speed test)
    CHECK(jcc_before(0x6E33F6, 0x6E3437));
    CHECK(jcc_before(0x6E3399, 0x6E34A7) && jcc_before(0x6E33EB, 0x6E34A7));  // no previous spot / within 30 m
    // PcPlayCarMove: the pass site is the fall-through of `cmp dword [ecx+18h],3DBh / jae 566523`
    static const uint8_t limit[] = {0x81, 0x79, 0x18, 0xDB, 0x03, 0x00, 0x00, 0x0F, 0x83, 0xF8, 0x03, 0x00, 0x00};
    CHECK(exe_is(0x56611E, limit) && jcc_before(0x56612B, 0x566523));
    static const uint8_t mil_call[] = {0x8B, 0x8D, 0xF8, 0xFE, 0xFF, 0xFF, 0xE8, 0xAB, 0xE7, 0x03, 0x00};  // call 5A4CE0
    CHECK(exe_is(0x56652A, mil_call));
    // the calls the skipped blocks would make
    static const uint8_t close_call[] = {0xE8};
    CHECK(exe_is(0x6767F2, close_call) && exe_is(0x6769FE, close_call) && exe_is(0x676BB0, close_call));
    static const uint8_t sos_arm[] = {0xE8, 0xD6, 0xD8, 0x01, 0x00};  // 565475 call 582D50
    CHECK(exe_is(0x565475, sos_arm));
    // constants of the checks (floats): 500 m, 100 m, 125 m/s, 2.0 gauge, 50 m, 120 m/s, 30 m, 0.5 m/ms, 0.1 m/ms
    CHECK(exe_float(0x8FA618) == 500.0f && exe_float(0x8E839C) == 100.0f && exe_float(0x8FA5A4) == 125.0f);
    CHECK(exe_float(0x8DBEA8) == 2.0f && exe_float(0x8FA968) == 50.0f && exe_float(0x8FA8AC) == 120.0f);
    CHECK(exe_float(0x8EB7C4) == 30.0f && exe_float(0x8E6924) == 0.5f && exe_float(0x8F3D88) == 0.1f);
    // function ends (the frames the blocks sit in are ebp based)
    CHECK(exe_ret(0x6771A4, 8));    // MqSuccess handler
    CHECK(exe_ret(0x6799A1, 16));   // gauge check
    CHECK(exe_ret(0x677D8F, 12));   // destination arrival
    CHECK(exe_ret(0x6E4262, 8));    // GoqEatLuckySpot
    CHECK(exe_ret(0x565AFE, 4));    // PqMoveField
    CHECK(exe_ret(0x566552, 4));    // PcPlayCarMove
    CHECK(exe_ret(0x5A9025, 16));   // deal speed test
}
