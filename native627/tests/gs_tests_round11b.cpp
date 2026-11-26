// Round 11b (specs-20261125\native-round11b-fixes.md): the time limit of an eat item mission (area "eatitem"). The
// rules, and the bytes of the original EXE the two new detours and the failure call rely on.
#include "../src/gs/hook_table_core.h"
#include "../src/gs/hook_table_eatitem.h"
#include "../src/gs/wire_eatitem.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

RC627_TEST(round11b_time_rules) {
    // modes of mission +640: 1 by distance, 2 fixed, 3 none, 4 fixed (shown as elapsed / limit)
    CHECK(eat_timed_mode(1) && eat_timed_mode(2) && !eat_timed_mode(3) && eat_timed_mode(4));
    CHECK(!eat_timed_mode(0) && !eat_timed_mode(5) && !eat_timed_mode(255));
    // 300 s, started at tick 1000: up only after the limit + the margin (5 s)
    const uint32_t start = 1000, limit = 300000;
    CHECK(kEatTimeoutMarginMs == 5000);
    CHECK(!eat_time_is_up(2, limit, start, start));
    CHECK(!eat_time_is_up(2, limit, start, start + limit));
    CHECK(!eat_time_is_up(2, limit, start, start + limit + 5000));
    CHECK(eat_time_is_up(2, limit, start, start + limit + 5001));
    CHECK(eat_time_is_up(1, limit, start, start + limit + 5001) && eat_time_is_up(4, limit, start, start + limit + 5001));
    // no limit: mode 3, limit 0, a mission that has not started (the server's two "no time" values)
    CHECK(!eat_time_is_up(3, limit, start, start + 10 * limit));
    CHECK(!eat_time_is_up(2, 0, start, start + 10 * limit));
    CHECK(!eat_time_is_up(2, limit, 0, 10 * limit) && !eat_time_is_up(2, limit, 0xFFFFFFFFu, 10 * limit));
    // the tick wraps: a start just before the wrap
    CHECK(!eat_time_is_up(2, limit, 0xFFFFF000u, 0xFFFFF000u + 1000));
    CHECK(!eat_time_is_up(2, limit, 0xFFFFF000u, 0xFFFFF000u + limit));           // now = a small number after the wrap
    CHECK(eat_time_is_up(2, limit, 0xFFFFF000u, 0xFFFFF000u + limit + 5001));
    // a start "after now" is not a time
    CHECK(!eat_time_is_up(2, limit, 5000000, 1000));
    // the limit a combo extended (McUpdateTime +5000 is added to mission +648)
    CHECK(!eat_time_is_up(2, limit + kEatTimeBonusMs, start, start + limit + 5001));
    CHECK(eat_time_is_up(2, limit + kEatTimeBonusMs, start, start + limit + 10001));
    // a huge limit does not overflow
    CHECK(!eat_time_is_up(2, 0xFFFFFFFFu, start, start + 0x7FFFFFFFu));
    // own margin
    CHECK(eat_time_is_up(2, 1000, start, start + 1001, 0) && !eat_time_is_up(2, 1000, start, start + 1001, 1));
}

RC627_TEST(round11b_fail_rule) {
    // running mission, the sender's team playing (team state 0..3), objectives not all achieved: failed
    for (uint8_t team_state = 0; team_state <= 3; team_state++) CHECK(eat_timeout_fail_rule(4, true, team_state, 0) == kEatFailNow);
    // not running: made (1), accepted (3), ended (5), anything else
    for (uint32_t state : {0u, 1u, 2u, 3u, 5u, 6u, 7u}) CHECK(eat_timeout_fail_rule(state, true, 3, 0) == kEatFailNotRunning);
    // no team (the server's lookup skips failed teams), a team that succeeded (4) or failed (5)
    CHECK(eat_timeout_fail_rule(4, false, 0, 0) == kEatFailNoTeam);
    CHECK(eat_timeout_fail_rule(4, true, 4, 0) == kEatFailTeamEnded && eat_timeout_fail_rule(4, true, 5, 0) == kEatFailTeamEnded);
    // success first: every objective achieved (the client is about to send MqSuccess) -> the time limit fails nothing
    CHECK(eat_timeout_fail_rule(4, true, 3, 1) == kEatFailTeamComplete);
    CHECK(eat_timeout_fail_rule(4, true, 4, 1) == kEatFailTeamEnded);
    for (EatFailRule r : {kEatFailNow, kEatFailNotRunning, kEatFailNoTeam, kEatFailTeamEnded, kEatFailTeamComplete})
        CHECK(eat_fail_rule_text(r) && eat_fail_rule_text(r)[0]);
}

RC627_TEST(round11b_route_length) {
    EatDef d;
    CHECK(eat_route_length(d) == 0.0f);
    EatSpot s = {};
    d.spots.push_back(s);
    CHECK(eat_route_length(d) == 0.0f);  // one spot: no way between spots
    s.x = 3; s.y = 4; s.z = 1000;        // 3-4-5; the height does not count
    d.spots.push_back(s);
    CHECK(eat_route_length(d) == 5.0f);
    s.x = 3; s.y = -8; s.z = -50;
    d.spots.push_back(s);
    CHECK(eat_route_length(d) == 17.0f);
    // the built-in routes (eatitem_builtin.inc): 48 spots about 40 m apart, a few longer steps at junctions
    EatDefs defs;
    const float r6200 = eat_route_length(*defs.find(6200, 0));
    const float r6201 = eat_route_length(*defs.find(6201, 0));
    const float r6202 = eat_route_length(*defs.find(6202, 0));
    CHECK(r6200 > 2107.0f && r6200 < 2108.0f);
    CHECK(r6201 > 2004.5f && r6201 < 2005.5f);  // round 11c: the bombs stand 0.80 m beside the lane (2004.95 m)
    CHECK(r6202 > 1963.0f && r6202 < 1964.0f);
    // every other mission: the default definition = the route of 6200
    CHECK(eat_route_length(*defs.find(241, 0)) == r6200 && eat_route_length(*defs.find(6200, 1)) == r6200);
    // a block of MissionEatItem.txt replaces the route, and with it the distance
    std::string error;
    const char text[] = "mission 6200 0\nspot 0 0 0 5\nspot 0 100 0 5\nspot 1 100 50 5\n";
    CHECK(parse_eat_defs(text, sizeof(text) - 1, &defs, &error));
    CHECK(eat_route_length(*defs.find(6200, 0)) == 150.0f && eat_route_length(*defs.find(6201, 0)) == r6201);
    // what the 580 reward code makes of it instead of the distance it invents for 0 (limit 300 s x 30 m/s = 9000 m)
    CHECK(r6200 < 9000.0f * 0.25f);
}

RC627_TEST(round11b_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, round 11b EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kMcTimeoutHandler, &kMcTimeoutStateTest, &kMcTimeoutFlag, &kMissionFail, &kMissionFailCall,
                           &kCStringCopy, &kEmptyCStringInit, &kTeamSlotRead, &kTeamStateFailed, &kTeamStateSuccess,
                           &kTeamCompleteFlag, &kMissionStartTick, &kClockNow, &kAcceptTime, &kAcceptDistance,
                           &kAcceptTimeMode, &kAcceptTimeLimit, &kMissionTeamOf, &kReleasePacket};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));

    // ---- McTimeout handler 0x677230: thiscall with two stack arguments; the trampoline resumes at `push esi`
    CHECK(exe_ret(0x6773F8, 8));
    static const uint8_t timeout_next[] = {0x56, 0x89, 0x4D, 0xB4};                       // push esi / mov [ebp-4Ch],ecx
    static const uint8_t timeout_lock[] = {0x05, 0xC8, 0x02, 0x00, 0x00};                 // add eax,2C8h (mission +712)
    static const uint8_t timeout_enter[] = {0xE8, 0x33, 0x70, 0x0C, 0x00};                // call 0x73E280
    CHECK(exe_is(0x677236, timeout_next) && exe_is(0x67723D, timeout_lock) && exe_is(0x677248, timeout_enter));
    // it releases the request on both ways out (`call 0x401CE0` at 0x677270 and 0x6773EF) and never calls 0x66C630
    static const uint8_t release1[] = {0xE8, 0x6B, 0xAA, 0xD8, 0xFF}, release2[] = {0xE8, 0xEC, 0xA8, 0xD8, 0xFF};
    CHECK(exe_is(0x677270, release1) && exe_is(0x6773EF, release2));
    std::vector<uint8_t> body;
    CHECK(rc627_test_exe_bytes(0x677230, 0x6773FB - 0x677230, body));
    int fail_calls = 0;
    for (size_t i = 0; i + 5 <= body.size(); i++) {
        int32_t rel;
        memcpy(&rel, body.data() + i + 1, 4);
        if (body[i] == 0xE8 && 0x677230 + (uint32_t)i + 5 + (uint32_t)rel == 0x66C630) fail_calls++;
    }
    CHECK(fail_calls == 0);
    // the lock functions are plain EnterCriticalSection / LeaveCriticalSection on ecx
    static const uint8_t lock_fn[] = {0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0x45, 0xFC, 0x50, 0xFF, 0x15};
    CHECK(exe_is(0x73E280, lock_fn) && exe_is(0x73E2C0, lock_fn));

    // ---- failure 0x66C630: four stack arguments (retn 10h); ended missions (state 5) are left alone; the string
    //      argument is the fourth ([ebp+14h]) and the callee destroys it
    CHECK(exe_ret(0x66C780, 16));
    static const uint8_t fail_ended[] = {0x83, 0xB8, 0x64, 0x02, 0x00, 0x00, 0x05, 0x75, 0x0D, 0x8D, 0x4D, 0x14, 0xE8, 0xD3, 0x13, 0xDB, 0xFF};
    CHECK(exe_is(0x66C63C, fail_ended));
    // the team is failed by 0x66C260(connection, u8, u32, string), which looks the team up itself
    static const uint8_t fail_team[] = {0x8B, 0x4D, 0x10, 0x51, 0x8A, 0x55, 0x0C, 0x52, 0x8B, 0x45, 0x08, 0x50, 0x8B, 0x4D, 0xCC, 0xE8, 0x96, 0xFB, 0xFF, 0xFF};
    CHECK(exe_is(0x66C6B6, fail_team) && exe_ret(0x66C31C, 16));
    // a team counts as playing while its state is <= 3; none left -> mission state 5
    static const uint8_t fail_alive[] = {0x83, 0xF8, 0x03, 0x7F, 0x09};
    static const uint8_t fail_end[] = {0x6A, 0x00, 0x6A, 0x05, 0x8B, 0x4D, 0xCC, 0xE8, 0x8B, 0xCA, 0xFF, 0xFF};
    CHECK(exe_is(0x66C729, fail_alive) && exe_is(0x66C749, fail_end));
    // the team lookup 0x67A8F0 skips teams of state 5
    static const uint8_t lookup_skip[] = {0x0F, 0xB6, 0x55, 0xF3, 0x83, 0xFA, 0x05, 0x0F, 0x84};
    CHECK(exe_is(0x67A955, lookup_skip));
    // string copy: one stack argument; the callers of the model pass the address of the global
    CHECK(exe_ret(0x41BA24, 4));
    // the string is default-constructed (0x41BEC0) and destroyed at exit (0x8D0E20 -> 0x41DA20)
    static const uint8_t empty_dtor[] = {0xB9, 0xFC, 0x22, 0x96, 0x00, 0xE8, 0xF2, 0xCB, 0xB4, 0xFF};
    CHECK(exe_is(0x8D0E24, empty_dtor));
    // every caller of 0x66C630 in the McEvent handler passes (connection, 0, 0, copy of 0x9622FC): the first two
    static const uint8_t model2[] = {0x68, 0xFC, 0x22, 0x96, 0x00};
    static const uint8_t model2_call[] = {0x6A, 0x00, 0x6A, 0x00, 0x8B, 0x4D, 0x08, 0x51, 0x8B, 0x8D, 0x94, 0xFE, 0xFF, 0xFF, 0xE8, 0xCA, 0x6C, 0xFF, 0xFF};
    CHECK(exe_is(0x675943, model2) && exe_is(0x675953, model2_call));

    // ---- start tick and elapsed time: MqSuccess computes "now - mission +644" (0x6766A0..0x6766B8)
    static const uint8_t elapsed[] = {0x81, 0xC2, 0x84, 0x02, 0x00, 0x00, 0x51, 0x8B, 0xCC, 0x52, 0xE8, 0x7B, 0xE8, 0x0C, 0x00,
                                      0x8D, 0x4D, 0xFC, 0xE8, 0xD3, 0xEB, 0x0C, 0x00};
    CHECK(exe_is(0x6766A6, elapsed));
    // the tick is stored right before the mission goes to state 4 (push 0 / push 4 / call 0x6691E0)
    static const uint8_t start_state[] = {0x6A, 0x00, 0x6A, 0x04, 0x8B, 0x4D, 0xF4, 0xE8, 0xED, 0xE2, 0xFF, 0xFF};
    CHECK(exe_is(0x66AEE7, start_state));
    // the clock never gives 0 or -1 (the two "no time" values)
    static const uint8_t clock_fix[] = {0x83, 0x7D, 0xFC, 0xFF, 0x75, 0x09};
    CHECK(exe_is(0x744F5D, clock_fix));

    // ---- accept time 0x66CA70: no stack argument, plain ret, al; two callers
    CHECK(exe_ret(0x66CFE2, 0));
    static const uint8_t accept_next[] = {0x89, 0x8D, 0x48, 0xFF, 0xFF, 0xFF};            // mov [ebp-0B8h],ecx
    static const uint8_t accept_call1[] = {0xE8, 0xD8, 0x7F, 0xFF, 0xFF}, accept_call2[] = {0xE8, 0x4D, 0x47, 0xFF, 0xFF};
    CHECK(exe_is(0x66CA79, accept_next) && exe_is(0x674A93, accept_call1) && exe_is(0x67831E, accept_call2));
    // the four modes (jump table 0x66CFE4): 1 by distance, 2 fixed (reads +648, keeps the distance), 3, 4
    CHECK(exe_slot(0x66CFE4, 0x66CCAD) && exe_slot(0x66CFE8, 0x66CD25) && exe_slot(0x66CFEC, 0x66CD59) &&
          exe_slot(0x66CFF0, 0x66CD78));
    static const uint8_t mode2[] = {0x8B, 0x85, 0x48, 0xFF, 0xFF, 0xFF, 0x8B, 0x88, 0x88, 0x02, 0x00, 0x00, 0x89, 0x4D, 0xE0};
    CHECK(exe_is(0x66CD25, mode2));
    // the detour's displaced bytes end before the first use of ecx; the two detours do not touch their neighbours
    CHECK(kMcTimeoutHandler.len == 6 && kAcceptTime.len == 9);
}
