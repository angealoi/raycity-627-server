// Unit tests of rc627ra 0.2.0's features, no server process (called from ra_tests.cpp):
//   1. rules (src\codec\race_rules.*): experience, match reward slots and the choice book, checkpoint leader, team rank
//   2. packet bodies (src\ra\packets.h) through a fake archive == the codec's byte layout == the client's layout
//   3. room memory (src\ra\room.h) on fake rooms: experience fill, leader, member slot, team rank
//   4. class identity: the opcodes of the added classes with the registrar's hash rule (pinned against two classes
//      the 580 RaceAgent registers itself), the RTTI records of a derived class
//   5. with the original RaceAgent.exe: the bytes that fix every calling convention the hooks and server calls of
//      reg.cpp / h_result.cpp / h_match.cpp / h_room.cpp / h_ops.cpp rely on (function ends `ret N`, the callers'
//      pushes, the code the result fix imitates)
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "../src/codec/race_rules.h"
#include "../src/gs/wire_reg.h"
#include "../src/ra/packets.h"
#include "../src/ra/room.h"

using namespace rc627::ra;
namespace race = rc627::codec::race;
typedef std::vector<uint8_t> Bytes;

static int g_fail = 0, g_checks = 0;
#define CHECK(cond)                                                                   \
    do {                                                                              \
        g_checks++;                                                                   \
        if (!(cond)) { g_fail++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

// ---- fake archive (writer slots 7..9, reader slot 2) ----------------------------------------------------------------
static Bytes g_out;
static const uint8_t* g_in = nullptr;
static size_t g_in_left = 0;
static int __fastcall w8(void*, void*, uint32_t v) { g_out.push_back((uint8_t)v); return 8; }
static int __fastcall w16(void*, void*, uint32_t v) { g_out.push_back((uint8_t)v); g_out.push_back((uint8_t)(v >> 8)); return 16; }
static int __fastcall w32(void*, void*, uint32_t v) { for (int i = 0; i < 4; i++) g_out.push_back((uint8_t)(v >> (8 * i))); return 32; }
static int __fastcall r8(void*, void*, void* out) {
    if (!g_in_left) return 0;
    *(uint8_t*)out = *g_in++;
    g_in_left--;
    return 1;
}
static void* g_vt[12] = {0, 0, (void*)r8, 0, 0, 0, 0, (void*)w8, (void*)w16, (void*)w32, 0, 0};
struct FakeStream { void** vt; };
struct FakeArchive { void* pad[4]; void* stream; };
static FakeStream g_stream = {g_vt};
static FakeArchive g_archive = {{}, &g_stream};

static uint32_t g_sequence[8];
static int g_sequence_at = 0;
static uint32_t next_random(void*) { return g_sequence[g_sequence_at++ % 8]; }

// ---- 1. rules --------------------------------------------------------------------------------------------------------
static void test_rules() {
    // experience: (time RP + rank RP) x 3 / x 2, nothing when not finished, no wrap-around
    race::RaceExp e = race::race_exp(120, 34, true);
    CHECK(e.character == 462 && e.car == 308);
    e = race::race_exp(120, 34, false);
    CHECK(e.character == 0 && e.car == 0);
    e = race::race_exp(0, 0, true);
    CHECK(e.character == 0 && e.car == 0);
    e = race::race_exp(0xFFFFFFFFu, 0xFFFFFFFFu, true);
    CHECK(e.character == 0xFFFFFFFFu && e.car == 0xFFFFFFFFu);
    static_assert(race::kNoChoiceResultDelayMs > 2000, "the client reads the victory packet 2000 ms after it arrived");

    // match slots: kind i+1, multiplier from {10, 15, 20, 30} by random % 4
    const uint32_t seq[8] = {0, 1, 2, 3, 7, 4, 0xFFFFFFFFu, 5};
    memcpy(g_sequence, seq, sizeof(seq));
    g_sequence_at = 0;
    const race::MatchChoice a = race::make_match_choice(next_random, nullptr);
    CHECK(a.slot[0].kind == 1 && a.slot[0].mult10 == 10 && a.slot[0].zero == 0);
    CHECK(a.slot[1].kind == 2 && a.slot[1].mult10 == 15);
    CHECK(a.slot[2].kind == 3 && a.slot[2].mult10 == 20);
    CHECK(a.slot[3].kind == 4 && a.slot[3].mult10 == 30);
    const race::MatchChoice b = race::make_match_choice(next_random, nullptr);
    CHECK(b.slot[0].mult10 == 30 && b.slot[1].mult10 == 10 && b.slot[2].mult10 == 30 && b.slot[3].mult10 == 15);

    uint32_t rain = 1000, exp = 200, car = 30;
    race::apply_match_slot(a.slot[1], rain, exp, car);  // exp x1.5
    CHECK(rain == 1000 && exp == 300 && car == 30);
    race::apply_match_slot(a.slot[2], rain, exp, car);  // car exp x2
    CHECK(rain == 1000 && exp == 300 && car == 60);
    race::apply_match_slot(a.slot[3], rain, exp, car);  // rain and exp x3
    CHECK(rain == 3000 && exp == 900 && car == 60);
    race::apply_match_slot(a.slot[0], rain, exp, car);  // rain x1
    CHECK(rain == 3000 && exp == 900 && car == 60);
    race::MatchSlot odd = {9, 30, 0};  // unknown kind: nothing
    race::apply_match_slot(odd, rain, exp, car);
    CHECK(rain == 3000 && exp == 900 && car == 60);
    race::MatchSlot zero = {1, 0, 0};  // zero multiplier never erases a reward
    race::apply_match_slot(zero, rain, exp, car);
    CHECK(rain == 3000);
    uint32_t big = 0xF0000000u, x = 0, y = 0;
    race::MatchSlot triple = {1, 30, 0};
    race::apply_match_slot(triple, big, x, y);
    CHECK(big == 0xFFFFFFFFu);

    // the 21-byte body: u32 character, u8 rank, u32 rain, 4 x {kind, mult10, 0}
    const Bytes body = race::encode_choose_match_reward(0x11223344, 2, 0x55667788, a);
    const uint8_t want[21] = {0x44, 0x33, 0x22, 0x11, 2, 0x88, 0x77, 0x66, 0x55, 1, 10, 0, 2, 15, 0, 3, 20, 0, 4, 30, 0};
    CHECK(body.size() == 21 && !memcmp(body.data(), want, 21));

    // the book
    race::MatchChoiceBook book;
    int room1 = 0, room2 = 0;
    CHECK(!book.has(&room1));
    CHECK(!book.choose(&room1, 7, 0).accepted);
    CHECK(!book.take(&room1, 7, nullptr, nullptr));
    book.begin(&room1);
    book.offer(&room1, 7, a);
    book.offer(&room1, 8, b);
    book.offer(&room1, 7, b);  // a second offer to the same character is ignored
    book.begin(&room2);
    book.offer(&room2, 7, b);
    CHECK(book.rooms() == 2 && book.has(&room1));
    race::MatchChoiceBook::Chosen c = book.choose(&room1, 9, 1);  // not offered
    CHECK(!c.accepted && !c.all_chosen);
    c = book.choose(&room1, 7, 4);  // no such slot
    CHECK(!c.accepted && !c.all_chosen);
    c = book.choose(&room1, 7, 2);
    CHECK(c.accepted && !c.all_chosen);
    c = book.choose(&room1, 7, 3);  // already chosen
    CHECK(!c.accepted && !c.all_chosen);
    race::MatchSlot slot;
    uint8_t index = 99;
    CHECK(book.take(&room1, 7, &slot, &index) && index == 2 && slot.kind == 3 && slot.mult10 == 20);
    CHECK(!book.take(&room1, 7, &slot, &index));  // once
    CHECK(book.has(&room1));
    CHECK(book.take(&room1, 8, &slot, &index) && index == 0 && slot.kind == 1 && slot.mult10 == 30);  // default slot 0
    CHECK(!book.has(&room1) && book.rooms() == 1);  // every reward taken: forgotten
    c = book.choose(&room2, 7, 0);
    CHECK(c.accepted && c.all_chosen);
    book.begin(&room2);  // a new race in the same room object
    CHECK(!book.choose(&room2, 7, 0).accepted);
    book.forget(&room2);
    CHECK(book.rooms() == 0);

    // checkpoint leader
    race::Progress others[3] = {{0, 3, false}, {1, 1, false}, {2, 9, true}};
    CHECK(!race::first_through_checkpoint(1, 1, others, 3));  // someone is already there
    CHECK(race::first_through_checkpoint(1, 2, others, 3));   // the retired racer ahead does not count
    CHECK(!race::first_through_checkpoint(0, 9, others, 3));  // a racer on a later lap is ahead
    CHECK(race::first_through_checkpoint(0, 1, nullptr, 0));

    // team rank: the first of n racers brings n points
    const uint32_t teams[5] = {1, 0, 0, 1, 99};
    race::TeamRank rank = race::pve_team_rank(teams, 5);
    CHECK(rank.count == 2 && rank.team[0] == 0 && rank.score[0] == 7 && rank.team[1] == 1 && rank.score[1] == 7);
    const uint32_t teams2[3] = {1, 0, 0};
    rank = race::pve_team_rank(teams2, 3);
    CHECK(rank.count == 2 && rank.team[0] == 0 && rank.score[0] == 3 && rank.team[1] == 1 && rank.score[1] == 3);  // tie: lower team first
    const uint32_t teams3[4] = {0, 1, 1, 1};
    rank = race::pve_team_rank(teams3, 4);
    CHECK(rank.count == 2 && rank.team[0] == 1 && rank.score[0] == 6 && rank.team[1] == 0 && rank.score[1] == 4);
    rank = race::pve_team_rank(nullptr, 0);
    CHECK(rank.count == 0);
}

// ---- 2. packet bodies -------------------------------------------------------------------------------------------------
static void test_packets() {
    const uint32_t seq[8] = {3, 2, 1, 0, 0, 0, 0, 0};
    memcpy(g_sequence, seq, sizeof(seq));
    g_sequence_at = 0;
    const race::MatchChoice choice = race::make_match_choice(next_random, nullptr);

    uint8_t offer[pkt::kChooseMatchRewardSize];
    memset(offer, 0xEE, sizeof(offer));
    pkt::fill_choose_match_reward(offer, 12585, 3, 4321, choice);
    g_out.clear();
    pkt::write_choose_match_reward(offer, nullptr, &g_archive);
    CHECK(g_out == race::encode_choose_match_reward(12585, 3, 4321, choice));
    CHECK(g_out.size() == 21);

    uint8_t request[pkt::kChooseMatchRewardRequestSize];
    memset(request, 0xEE, sizeof(request));
    const uint8_t wire[1] = {2};
    g_in = wire;
    g_in_left = 1;
    pkt::read_choose_match_reward_request(request, nullptr, &g_archive);
    CHECK(request[20] == 2 && g_in_left == 0 && request[19] == 0xEE && request[21] == 0xEE);
    g_out.clear();
    pkt::write_choose_match_reward_request(request, nullptr, &g_archive);
    CHECK(g_out.size() == 1 && g_out[0] == 2);

    uint8_t sp[pkt::kRoomIncreaseSpSize] = {};
    pkt::field<uint32_t>(sp, 20) = race::kCheckpointLeaderSp;
    g_out.clear();
    pkt::write_room_increase_sp(sp, nullptr, &g_archive);
    CHECK(g_out == race::encode_room_increase_sp(10));

    uint8_t team[pkt::kPveTeamRankSize] = {};
    race::TeamRank rank = {};
    rank.count = 2;
    rank.team[0] = 1; rank.score[0] = 9;
    rank.team[1] = 0; rank.score[1] = 6;
    pkt::field<uint32_t>(team, 20) = 0xAABBCCDD;
    pkt::field<race::TeamRank>(team, 24) = rank;
    g_out.clear();
    pkt::write_pve_team_rank(team, nullptr, &g_archive);
    CHECK(g_out == race::encode_pve_team_rank(0xAABBCCDD, rank));
    CHECK(g_out.size() == 4 + 4 + 8 + 4 + 8);
    pkt::field<race::TeamRank>(team, 24).count = 1000;  // a corrupt count never reads past the object
    g_out.clear();
    pkt::write_pve_team_rank(team, nullptr, &g_archive);
    CHECK(g_out.size() == 4 + 4 + 32 + 4 + 32);

    static uint8_t object[pkt::kRmObjectSize];
    const uint8_t blob[5] = {1, 2, 3, 4, 5};
    pkt::field<uint32_t>(object, 20) = 0;
    pkt::field<uint32_t>(object, 24) = 100;
    pkt::field<uint32_t>(object, 28) = 5;
    memcpy(object + 32, blob, 5);
    g_out.clear();
    pkt::write_room_object(object, nullptr, &g_archive);
    CHECK(g_out == race::encode_room_object(0, 100, blob, 5));
    pkt::field<uint32_t>(object, 28) = 0x7FFFFFFF;
    g_out.clear();
    pkt::write_room_object(object, nullptr, &g_archive);
    CHECK(g_out.size() == 12 + (size_t)pkt::kRmBlobMax);
}

// ---- 3. room memory ---------------------------------------------------------------------------------------------------
static void test_room() {
    static uint8_t room[800];
    static uint8_t entries[3 * kEntrySize];
    static uint8_t members[3 * kMemberSize];
    memset(room, 0, sizeof(room));
    memset(entries, 0, sizeof(entries));
    memset(members, 0, sizeof(members));
    at<uint8_t*>(room, kRoomEntries) = entries;
    at<uint8_t*>(room, kRoomEntries + 4) = entries + sizeof(entries);
    at<uint8_t*>(room, kRoomMembers + 4) = members;
    at<uint8_t*>(room, kRoomMembers + 8) = members + sizeof(members);
    CHECK(entry_count(room) == 3);
    CHECK(!is_match_room(room));
    room[kRoomMatchFlag] = 1;
    CHECK(is_match_room(room));

    // racer 0: finished first; racer 1: did not finish; racer 2: retired with a rank left over
    uint8_t* e0 = entry_at(room, 0); uint8_t* e1 = entry_at(room, 1); uint8_t* e2 = entry_at(room, 2);
    at<uint32_t>(e0, 4) = 101; at<uint16_t>(e0, 16) = 1; at<uint32_t>(e0, 60) = 50; at<uint32_t>(e0, 64) = 34;
    at<uint32_t>(e1, 4) = 102; at<uint16_t>(e1, 16) = kRankNotFinished; at<uint32_t>(e1, 60) = 20; at<uint32_t>(e1, 64) = 0;
    at<uint32_t>(e2, 4) = 103; at<uint16_t>(e2, 16) = 2; at<uint8_t>(e2, 32) = kEntryRetired; at<uint32_t>(e2, 60) = 9;
    for (uint8_t* e : {e0, e1, e2}) { at<uint32_t>(e, 68) = 0xDEAD; at<uint32_t>(e, 72) = 0xBEEF; at<uint32_t>(e, 56) = 77; }
    CHECK(fill_race_exp(room) == 1);
    CHECK(at<uint32_t>(e0, 68) == 252 && at<uint32_t>(e0, 72) == 168);
    CHECK(at<uint32_t>(e1, 68) == 0 && at<uint32_t>(e1, 72) == 0);
    CHECK(at<uint32_t>(e2, 68) == 0 && at<uint32_t>(e2, 72) == 0);
    CHECK(at<uint32_t>(e0, 56) == 77 && at<uint32_t>(e0, 60) == 50 && at<uint32_t>(e0, 64) == 34);  // nothing else moves

    // checkpoint leader: 101 at lap 0 cp 2, 102 at lap 0 cp 1, 103 retired at lap 3
    at<uint8_t>(e0, 24) = 0; at<uint32_t>(e0, 28) = 2;
    at<uint8_t>(e1, 24) = 0; at<uint32_t>(e1, 28) = 1;
    at<uint8_t>(e2, 24) = 3; at<uint32_t>(e2, 28) = 5;
    CHECK(is_checkpoint_leader(room, 101, 0, 3));   // nobody at (0,3) yet
    CHECK(!is_checkpoint_leader(room, 102, 0, 2));  // 101 is already at (0,2)
    CHECK(is_checkpoint_leader(room, 102, 1, 1));
    CHECK(!is_checkpoint_leader(room, 999, 5, 5));  // not a racer of this room

    // goal-in diagnostics: what 0x4458B0 answers for the goal (lap = last lap + 1) from the racer's entry
    CHECK(finished_count(room) == 1);  // 101 only: 102 has no rank, 103 retired
    const RacerProgress p101 = racer_progress(room, 101), p103 = racer_progress(room, 103);
    CHECK(p101.present && p101.lap == 0 && p101.checkpoint == 2 && p103.present && p103.lap == 3 && p103.checkpoint == 5);
    CHECK(!racer_progress(room, 999).present);
    CHECK(goal_lap_rule_passes(p103, 4) && !goal_lap_rule_passes(p103, 5));  // last lap 3: fine; last lap 4: refused
    CHECK(goal_lap_rule_passes(p101, 1) && !goal_lap_rule_passes(p101, 2));  // a one-lap track; a two-lap race at lap 0
    CHECK(!goal_lap_rule_passes(racer_progress(room, 999), 1));              // no entry: refused whatever the lap
    {   // the live case of 2026-11-25: laps request 4 (goal lap 5), checkpoints of laps 0..3 only
        RacerProgress live = {true, 3, 5};
        CHECK(!goal_lap_rule_passes(live, 5));
        live.lap = 4;
        live.checkpoint = 0;  // one checkpoint of lap 4 (the lap line) is enough
        CHECK(goal_lap_rule_passes(live, 5));
    }

    // members: slot 0 = 101, slot 1 = 102, slot 2 = 103 -> teams 0, 1, 0
    for (int i = 0; i < 3; i++) { members[i * kMemberSize] = (uint8_t)i; at<uint32_t>(members + i * kMemberSize, 4) = 101u + (uint32_t)i; }
    CHECK(member_slot(room, 101) == 0 && member_slot(room, 103) == 2 && member_slot(room, 555) == -1);
    const uint32_t order[4] = {102, 555, 101, 103};  // 555 is not a member: its position still counts
    const race::TeamRank rank = team_rank_of(room, order, 4);
    CHECK(rank.count == 2 && rank.team[0] == 1 && rank.score[0] == 4 && rank.team[1] == 0 && rank.score[1] == 3);

    // an empty room
    static uint8_t empty[800];
    CHECK(entry_count(empty) == 0 && fill_race_exp(empty) == 0 && member_slot(empty, 1) == -1);
    CHECK(!is_checkpoint_leader(empty, 1, 0, 1));
}

// ---- 4. class identity ------------------------------------------------------------------------------------------------
static void test_classes() {
    // the registrar's rule (Adler-32, start 0) reproduces two opcodes the 580 RaceAgent itself registers
    // (analysis-v2 10-server580\RaceAgent\handlers.csv) ...
    CHECK(rc627::gs::class_opcode("PqRaceChooseReward") == 0x40DB0702);
    CHECK(rc627::gs::class_opcode("PqRaceCheckPoint") == 0x327F0624);
    CHECK(rc627::gs::class_opcode("PqCheatCode") == 0x18480421);
    // ... and the opcodes the 627 client uses for the classes the DLL adds
    CHECK(rc627::gs::class_opcode("PcRaceChooseMatchReward") == pkt::kChooseMatchRewardOpcode);
    CHECK(rc627::gs::class_opcode("PqRaceChooseMatchReward") == pkt::kChooseMatchRewardRequestOpcode);
    CHECK(rc627::gs::class_opcode("PcRoomIncreaseSp") == pkt::kRoomIncreaseSpOpcode);
    CHECK(rc627::gs::class_opcode("PcPveTeamRank") == pkt::kPveTeamRankOpcode);
    CHECK(rc627::gs::class_opcode("PcGameRoomAddRmObject") == pkt::kAddRmObjectOpcode);
    CHECK(rc627::gs::class_opcode("PcGameRoomMessageRmObject") == pkt::kMessageRmObjectOpcode);

    // a class derived from a model with MSVC single-inheritance RTTI: own descriptor, the model's bases behind it
    struct {
        const void* type_info_vftable;
        void* undecorated;
        char name[24];
    } model_type = {(const void*)0x1234, nullptr, ".?AUPacket@the@@"};
    const void* model_bases[2] = {(const void*)0xB0, (const void*)0xB1};
    struct { uint32_t signature, attributes, count; const void* bases; } model_hierarchy = {0, 0, 2, model_bases};
    struct { uint32_t signature, offset, cd; const void* type; const void* hierarchy; } model_locator = {
        0, 0, 0, &model_type, &model_hierarchy};
    const void* model_vftable[6] = {&model_locator, (void*)0x10, (void*)0x11, (void*)0x12, (void*)0x13, (void*)0x14};
    static rc627::gs::DerivedClass cls;
    CHECK(rc627::gs::derive_class(cls, &model_vftable[1], 5, "PcRoomIncreaseSp"));
    CHECK(!strcmp(cls.type.name, ".?AUPcRoomIncreaseSp@@") && cls.type.type_info_vftable == (const void*)0x1234);
    CHECK(cls.vftable()[-1] == &cls.locator && cls.locator.type == &cls.type);
    CHECK(cls.vftable()[0] == (void*)0x10 && cls.vftable()[4] == (void*)0x14);
    CHECK(cls.hierarchy.base_count == 3 && cls.bases[0] == &cls.self_base && cls.bases[1] == (const void*)0xB0);
}

// ---- 5. the original RaceAgent.exe -------------------------------------------------------------------------------------
static Bytes g_exe;
static bool exe_bytes(uint32_t va, size_t n, const uint8_t** out) {
    if (g_exe.size() < 0x400) return false;
    uint32_t pe, base;
    uint16_t sections, optional;
    memcpy(&pe, &g_exe[0x3C], 4);
    memcpy(&sections, &g_exe[pe + 6], 2);
    memcpy(&optional, &g_exe[pe + 20], 2);
    memcpy(&base, &g_exe[pe + 24 + 28], 4);
    for (uint32_t i = 0; i < sections; i++) {
        const uint8_t* h = &g_exe[pe + 24 + optional + 40 * (size_t)i];
        uint32_t rva, rsize, raw;
        memcpy(&rva, h + 12, 4); memcpy(&rsize, h + 16, 4); memcpy(&raw, h + 20, 4);
        const uint32_t r = va - base;
        if (r < rva || r - rva + n > rsize) continue;
        if ((size_t)raw + (r - rva) + n > g_exe.size()) return false;
        *out = &g_exe[raw + (r - rva)];
        return true;
    }
    return false;
}
static bool exe_is(uint32_t va, std::initializer_list<uint8_t> want) {
    const uint8_t* p;
    return exe_bytes(va, want.size(), &p) && !memcmp(p, want.begin(), want.size());
}
// target of the `call rel32` at va, or 0
static uint32_t exe_call(uint32_t va) {
    const uint8_t* p;
    if (!exe_bytes(va, 5, &p) || p[0] != 0xE8) return 0;
    int32_t rel;
    memcpy(&rel, p + 1, 4);
    return va + 5 + (uint32_t)rel;
}

static void test_exe(const char* path) {
    std::ifstream f(path, std::ios::binary);
    g_exe.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    CHECK(g_exe.size() > 0x400);
    if (g_exe.size() <= 0x400) return;

    // ---- function ends: number of stack arguments the callee pops ----
    CHECK(exe_is(0x54D962, {0xC2, 0x10, 0x00}));  // registrar 0x54D550: 4 arguments
    CHECK(exe_is(0x452288, {0xC2, 0x0C, 0x00}));  // room handler registration 0x452170: 3
    CHECK(exe_is(0x44338A, {0xC2, 0x08, 0x00}));  // PqRaceChooseReward handler 0x4431E0: (session, packet)
    CHECK(exe_is(0x46A1E0, {0xC2, 0x08, 0x00}));  // send to member 0x46A0F0: (character, packet)
    CHECK(exe_is(0x4633AC, {0xC2, 0x04, 0x00}));  // room broadcast 0x4632D0: (packet)
    CHECK(exe_is(0x693682, {0xC2, 0x0C, 0x00}));  // timer set 0x693640: (id, ms, flag)
    CHECK(exe_is(0x6936AC, {0xC2, 0x04, 0x00}));  // timer kill 0x693690: (id)
    CHECK(exe_is(0x449DC9, {0xC2, 0x04, 0x00}));  // reward base 0x449580: (winner*)
    CHECK(exe_is(0x44608E, {0xC2, 0x10, 0x00}));  // checkpoint validation 0x4458B0: 4
    CHECK(exe_is(0x443DDC, {0xC2, 0x08, 0x00}));  // finalize member 0x4438A0: (index, card)
    CHECK(exe_is(0x5C3A7A, {0xC2, 0x04, 0x00}));  // smart pointer assignment 0x5C3A20: (source*)
    CHECK(exe_is(0x62A581, {0xC2, 0x04, 0x00}));  // raw assignment 0x62A520: (object)
    CHECK(exe_is(0x44CC51, {0xC2, 0x04, 0x00}));  // result copy 0x44CC00: (source)
    CHECK(exe_is(0x420F3C, {0xC2, 0x04, 0x00}));  // PqCheatCode handler 0x41B4A0: (packet)
    CHECK(exe_is(0x443F06, {0x5D, 0xC3}));        // finalize all 0x443DE0: no argument
    CHECK(exe_is(0x43CFF7, {0x5D, 0xC3}));        // GameRace table initialisation 0x43CB40: no argument
    CHECK(exe_is(0x44CD07, {0x5D, 0xC3}));        // RaceResultPacket constructor 0x44CCC0: no argument
    CHECK(exe_is(0x4010F2, {0x5D, 0xC3}));        // release 0x4010A0: no argument
    CHECK(exe_is(0x54F4AB, {0x5D, 0xC3}));        // the::Object constructor 0x54F470: no argument

    // ---- the callers' side ----
    // 0x443DE0 calling 0x4438A0: push 0 / mov al,[ebp-1] / push eax / mov ecx,[ebp-0x18] / call
    CHECK(exe_is(0x443E47, {0x6A, 0x00, 0x8A, 0x45, 0xFF, 0x50, 0x8B, 0x4D, 0xE8, 0xE8}));
    CHECK(exe_call(0x443E50) == 0x4438A0 && exe_call(0x443EB6) == 0x4438A0 && exe_call(0x4432BD) == 0x4438A0);
    // timer 6204 handler: mov ecx, room / call 0x443DE0; timer 6205: call 0x443F10
    CHECK(exe_is(0x447E31, {0x8B, 0x8D, 0x40, 0xFF, 0xFF, 0xFF, 0xE8}));
    CHECK(exe_call(0x447E37) == 0x443DE0 && exe_call(0x447E47) == 0x443F10);
    // 0x443DE0's tail: room+470 != 0 -> timer 6205 3000 ms, else 0x443F10 at once
    CHECK(exe_is(0x443EE5, {0x6A, 0x01, 0x68, 0xB8, 0x0B, 0x00, 0x00, 0x68, 0x3D, 0x18, 0x00, 0x00}));
    CHECK(exe_call(0x443EF4) == 0x693640 && exe_call(0x443EFE) == 0x443F10);
    // endRaceGame, room+470 == 0: lea edx,[ebp-0x34] / push edx / mov ecx,room / add ecx,0x190 / call 0x5C3A20 /
    //                             mov ecx,room / call 0x443DE0
    CHECK(exe_is(0x442C4D, {0x8D, 0x55, 0xCC, 0x52, 0x8B, 0x8D, 0xB0, 0xFA, 0xFF, 0xFF, 0x81, 0xC1, 0x90, 0x01, 0x00, 0x00}));
    CHECK(exe_call(0x442C5D) == 0x5C3A20 && exe_call(0x442C68) == 0x443DE0);
    // endRaceGame, room+470 != 0 (the code the fix imitates): push 0x78 / call operator new / ... / constructor /
    // vftable 0x7920F0 / 0x62A520 on room+0x190 / 0x44CC00 with both packets +0x14 / 0x443390 / timer 6204 8000
    CHECK(exe_is(0x442C7F, {0x6A, 0x78, 0xE8}));
    CHECK(exe_call(0x442C81) == 0x54BC48 && exe_call(0x442C9E) == 0x44CCC0 && exe_call(0x442CDA) == 0x62A520);
    CHECK(exe_is(0x442CCE, {0x8B, 0x8D, 0xB0, 0xFA, 0xFF, 0xFF, 0x81, 0xC1, 0x90, 0x01, 0x00, 0x00}));
    CHECK(exe_is(0x442D00, {0x83, 0xC1, 0x14, 0x51}) && exe_is(0x442D0A, {0x83, 0xC1, 0x14}));
    CHECK(exe_call(0x442D0D) == 0x44CC00 && exe_call(0x442D18) == 0x443390 && exe_call(0x442D2F) == 0x693640);
    // the first broadcast packet's class and the stored one's: both use the RaceResultPacket body writers
    const uint8_t *victory, *result;
    CHECK(exe_bytes(kVictoryInfoVtbl, 12, &victory) && exe_bytes(kRaceResultVtbl, 12, &result) &&
          !memcmp(victory, result, 12));
    // reward base call: lea edx,[ebp-0x28] / push edx / mov ecx,room / call 0x449580
    CHECK(exe_is(0x442AA3, {0x8D, 0x55, 0xD8, 0x52, 0x8B, 0x8D, 0xB0, 0xFA, 0xFF, 0xFF}));
    CHECK(exe_call(0x442AAD) == 0x449580);
    // PqRaceCheckPoint handler: push 0 / push [packet+0x18] / push byte [packet+0x14] / push [session+0x928] / call
    CHECK(exe_is(0x446206, {0x8B, 0x4D, 0x08, 0x8B, 0x91, 0x28, 0x09, 0x00, 0x00}));  // character = [session+2344]
    CHECK(exe_is(0x446212, {0x6A, 0x00, 0x8B, 0x45, 0xF4, 0x8B, 0x48, 0x18, 0x51, 0x8B, 0x55, 0xF4, 0x8A, 0x42, 0x14, 0x50}));
    CHECK(exe_call(0x44622C) == 0x4458B0);
    CHECK(exe_is(0x446231, {0x0F, 0xB6, 0xD0, 0x85, 0xD2, 0x0F, 0x85}));  // al != 0 -> the accepted path
    // PqRaceGoalIn handler: checkpoint 0 / lap = byte [room+0x1B1] + 1 / previous = -1 / push &previous, checkpoint,
    // lap, character / call 0x4458B0; a refusal only logs (jne over the log block), the handler goes on
    CHECK(exe_is(0x446CC0, {0xC7, 0x45, 0xE8, 0x00, 0x00, 0x00, 0x00}));
    CHECK(exe_is(0x446CCD, {0x0F, 0xB6, 0x82, 0xB1, 0x01, 0x00, 0x00, 0x83, 0xC0, 0x01, 0x88, 0x45, 0xEF}));
    CHECK(exe_is(0x446CDA, {0xC7, 0x45, 0xF8, 0xFF, 0xFF, 0xFF, 0xFF}));
    CHECK(exe_is(0x446CF0, {0x8D, 0x45, 0xF8, 0x50, 0x8B, 0x4D, 0xE8, 0x51, 0x8A, 0x55, 0xEF, 0x52}));
    CHECK(exe_call(0x446D09) == 0x4458B0);
    CHECK(exe_is(0x446D0E, {0x0F, 0xB6, 0xC8, 0x85, 0xC9, 0x75, 0x72}));
    // 0x4458B0: the lap rule `lap <= entry lap + 1` (a refusal returns 0 without putting the entry back), and with a
    // "previous" pointer the old checkpoint is handed out right after it
    CHECK(exe_is(0x445A52, {0x0F, 0xB6, 0x55, 0x0C, 0x0F, 0xB6, 0x45, 0xA8, 0x83, 0xC0, 0x01, 0x3B, 0xD0, 0x7E, 0x29}));
    CHECK(exe_is(0x445A8A, {0x83, 0x7D, 0x14, 0x00, 0x74, 0x08, 0x8B, 0x55, 0x14, 0x8B, 0x45, 0xAC, 0x89, 0x02}));
    // the lap request handler 0x440DB0 and the track start 0x441BA0 are the two writers of room+433 besides the resets
    CHECK(exe_is(0x440E4B, {0x88, 0x8A, 0xB1, 0x01, 0x00, 0x00}) && exe_is(0x441E9B, {0x88, 0x8A, 0xB1, 0x01, 0x00, 0x00}));
    // H05: the equipment cache 0x4A9170 skips an item whose slot is >= 42 (cmp ecx, 0x2A / jl store / jmp next)
    CHECK(exe_is(0x4A9238, {0x83, 0xF9, 0x2A, 0x7C, 0x02, 0xEB, 0xAC}));
    // OcParamMovCar reader: the end of a record (where a dropped 627-only record continues)
    CHECK(exe_is(0x4F19EA, {0x8D, 0x4D, 0xFF, 0x51, 0x8B, 0x55, 0x08}));
    // GamePve:sendRank: mov ecx,[ebp-4] / call 0x4632D0
    CHECK(exe_is(0x45FD30, {0x8B, 0x4D, 0xFC}) && exe_call(0x45FD33) == 0x4632D0);
    // RaceSystem initialisation: the three room tables, then the "initialised" flag
    CHECK(exe_call(0x472C2B) == 0x4621F0 && exe_call(0x472C30) == 0x439330 && exe_call(0x472C35) == 0x43CB40);
    // 0x43CB40 registering PqRaceChooseReward: handler, adjustment 0, type descriptor, table in ecx, call 0x452170
    CHECK(exe_is(0x43CF70, {0xC7, 0x85, 0x28, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00}));
    CHECK(exe_call(0x43CF90) == 0x452170);
    // a class registration stub: push 0 / push factory / push type / push name / mov ecx,registrar / call
    CHECK(exe_is(0x783513, {0x6A, 0x00, 0x68}) && exe_call(0x783529) == 0x54D550);
    // the::Packet's deleting destructor (vftable slot 0) frees with the EXE's operator delete thunk
    CHECK(exe_is(0x4CF138, {0x8B, 0x4D, 0x08, 0x83, 0xE1, 0x01}) && exe_call(0x4CF144) == 0x54BC42);
    // release 0x4010A0: InterlockedDecrement through the import slot 0x78D048, destroys through vftable slot 0 with 1
    CHECK(exe_is(0x4010BA, {0xFF, 0x15, 0x48, 0xD0, 0x78, 0x00}) && exe_is(0x4010D6, {0x6A, 0x01}));
    // the member container is room+0x6C: 0x443F10 sending to one member, 0x4632D0 broadcasting
    CHECK(exe_is(0x4443F0, {0x50, 0x8B, 0x8D, 0xEC, 0xFE, 0xFF, 0xFF, 0x83, 0xC1, 0x6C}) && exe_call(0x4443FA) == 0x46A0F0);
    CHECK(exe_is(0x463345, {0x83, 0xC1, 0x6C}) && exe_call(0x463348) == 0x46A1F0);
    // the::Packet's RTTI, which the classes the DLL adds are derived from: vftable[-1] -> locator {0, 0, 0, type,
    // hierarchy}, hierarchy {0, attributes 0, 4 bases, array} = single inheritance, as derive_class requires
    CHECK(exe_is(0x790670, {0x54, 0xD9, 0x7B, 0x00}));
    CHECK(exe_is(0x7BD954, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xB8, 0x87, 0x7D, 0x00, 0x30, 0xD9, 0x7B, 0x00}));
    CHECK(exe_is(0x7BD930, {0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0x40, 0xD9, 0x7B, 0x00}));
    CHECK(exe_is(0x7D87C0, {'.', '?', 'A', 'U', 'P', 'a', 'c', 'k', 'e', 't', '@', 't', 'h', 'e', '@', '@', 0}));
    // PqCheatCode handler's end: lea ecx,[ebp+8] / call 0x6BB3C0 (releases the packet argument)
    CHECK(exe_is(0x420F30, {0x8D, 0x4D, 0x08, 0xE8}));
    printf("ra_tests: feature conventions pinned against %s\n", path);
}

int ra_feature_tests(const char* exe_path, int* checks) {
    test_rules();
    test_packets();
    test_room();
    test_classes();
    if (exe_path) test_exe(exe_path);
    *checks = g_checks;
    return g_fail;
}
