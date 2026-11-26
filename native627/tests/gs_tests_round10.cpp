// Round 10 (specs-20261125\native-round10-fixes.md): the definition id of an eat item objective (area "eatitem") and
// the owner gate of the requests that name a row by its index (area "rowowner"). The rules and the bytes of the
// original EXE the patches rely on.
#include "../src/gs/hook_table_core.h"
#include "../src/gs/hook_table_eatitem.h"
#include "../src/gs/hook_table_rowowner.h"
#include "../src/gs/hook_table_security.h"
#include "../src/gs/wire_eatitem.h"
#include "../src/gs/wire_rowowner.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

// ---- eat item: objective -> mission definition ---------------------------------------------------------------------------
RC627_TEST(round10_objective_missions) {
    EatObjectiveMissions table;
    int a = 0, b = 0, c = 0;
    uint32_t id = 77;
    bool noted = true;
    CHECK(!table.find(&a, &id) && id == 77);
    // not noted: the caller's id (the run-time id of MqMakeMission) is what the lookup uses
    CHECK(eat_def_mission(table, &a, 56, &noted) == 56 && !noted);
    CHECK(table.note(&a, 6200) && table.note(&b, 6201));
    CHECK(eat_def_mission(table, &a, 56, &noted) == 6200 && noted);
    CHECK(eat_def_mission(table, &b, 56, nullptr) == 6201);
    CHECK(eat_def_mission(table, &c, 0, &noted) == 0 && !noted);
    // an objective at a reused address: the new mission replaces the old one
    CHECK(table.note(&a, 6202) && eat_def_mission(table, &a, 56, nullptr) == 6202 && table.ids.size() == 2);

    // the definitions of MissionEatItem.txt are keyed by the definition id: with the run-time id (56) the mission's
    // own definition was never found, with the noted id it is
    EatDefs defs;
    std::string error;
    const char text[] = "mission 6200 0 target 120 style 2\nspot 0 1 2 3\n";
    CHECK(parse_eat_defs(text, sizeof(text) - 1, &defs, &error));
    CHECK(defs.find(56, 0) == &defs.defs[0]);
    int d = 0;
    CHECK(table.note(&c, 6200));
    const EatDef* own = defs.find(eat_def_mission(table, &c, 56, nullptr), 0);
    CHECK(own != &defs.defs[0] && own->mission == 6200 && own->target == 120 && own->style == 2 && own->spots.size() == 1);
    CHECK(defs.find(eat_def_mission(table, &c, 56, nullptr), 1) == &defs.defs[0]);  // another objective index: default
    CHECK(defs.find(eat_def_mission(table, &d, 56, nullptr), 0) == &defs.defs[0]);  // not noted: run-time id, default

    // the table is bounded: at kMax a NEW objective empties it first (and says so), a known one does not
    EatObjectiveMissions full;
    std::vector<char> objects(EatObjectiveMissions::kMax + 1);
    bool kept = true;
    for (size_t i = 0; i < EatObjectiveMissions::kMax; i++) kept = full.note(&objects[i], 1) && kept;
    CHECK(kept && full.ids.size() == EatObjectiveMissions::kMax);
    CHECK(full.note(&objects[5], 2) && full.ids.size() == EatObjectiveMissions::kMax);
    CHECK(!full.note(&objects[EatObjectiveMissions::kMax], 3) && full.ids.size() == 1);
    CHECK(eat_def_mission(full, &objects[EatObjectiveMissions::kMax], 9, nullptr) == 3 &&
          eat_def_mission(full, &objects[5], 9, nullptr) == 9);
}

RC627_TEST(round10_mission_init_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, round 10 mission EXE byte test skipped\n"); return; }
    using namespace stage3;
    for (const Site* s : {&kMissionInit, &kMissionInitDefId, &kMissionInitRuntimeId, &kMissionInitBuildObjective})
        CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));
    // thiscall(mission, run-time id, definition): `mov [ebp-80h],ecx` right behind the prologue, `ret 8` at the end
    static const uint8_t keep_this[] = {0x89, 0x4D, 0x80};
    CHECK(exe_is(0x668C49, keep_this) && exe_ret(0x668F59, 8));
    // its two callers push two arguments and load ecx: 0x66823D (push eax / push ecx / mov ecx,[ebp-0F4h] / call) ...
    static const uint8_t caller1[] = {0x50, 0x8B, 0x4D, 0x08, 0x51, 0x8B, 0x8D, 0x0C, 0xFF, 0xFF, 0xFF, 0xE8, 0xFE, 0x09, 0x00, 0x00};
    CHECK(exe_is(0x668232, caller1) && 0x66823D + 5 + 0x9FE == 0x668C40);
    std::vector<uint8_t> call2;  // ... and 0x6E0726
    CHECK(rc627_test_exe_bytes(0x6E0726, 5, call2) && call2[0] == 0xE8);
    if (call2.size() == 5) {
        int32_t rel;
        memcpy(&rel, &call2[1], 4);
        CHECK(0x6E0726 + 5 + rel == 0x668C40);
    }
    // the objectives are built inside it: 0x668DFD call 0x6684A0 (cdecl, add esp,8), whose MiObjectiveDeal case calls
    // the init slot (0x6688F1 call eax), and that slot (0x68D530) calls the base initialiser 0x68BA80 (0x68D53E)
    static const uint8_t build[] = {0xE8, 0x9E, 0xF6, 0xFF, 0xFF, 0x83, 0xC4, 0x08};
    static const uint8_t slot_call[] = {0xFF, 0xD0};
    static const uint8_t base_call[] = {0xE8, 0x3D, 0xE5, 0xFF, 0xFF};
    CHECK(exe_is(0x668DFD, build) && 0x668DFD + 5 - 0x962 == 0x6684A0);
    CHECK(exe_is(0x6688F1, slot_call) && exe_is(0x68D53E, base_call) && 0x68D53E + 5 - 0x1AC3 == 0x68BA80);
    CHECK(exe_slot(0x8F9914, 0x68D530));
    // the extra (handicap) objective of 0x668220 is built after the initialiser returned: 0x6683AE call 0x6684A0
    static const uint8_t extra[] = {0xE8, 0xED, 0x00, 0x00, 0x00};
    CHECK(exe_is(0x6683AE, extra) && 0x6683AE > 0x66823D);
}

// ---- row owner gate ------------------------------------------------------------------------------------------------------
namespace {

struct RowRun {
    int lookups = 0, releases = 0, originals = 0;
    RowKind kind = (RowKind)0;
    int32_t index = -1;
    bool answer = true;   // the lookup works
    int32_t owner = 0;
};

int row_run(const RowGateDef& def, bool enforce_all, const uint8_t* conn, uint8_t* packet, RowRun& r, RowOutcome* out) {
    return row_handle(
        def, enforce_all, conn, packet,
        [&](RowKind kind, int32_t index, int32_t* owner) {
            r.lookups++;
            r.kind = kind;
            r.index = index;
            *owner = r.owner;
            return r.answer;
        },
        [&](void* p) { if (p == packet) r.releases++; },
        [&]() { r.originals++; return 0x777; }, out);
}

}  // namespace

RC627_TEST(round10_row_owner_rule) {
    const uint32_t mine = 12579, other = 12585;
    // verdicts
    CHECK(row_verdict(true, (int32_t)mine, mine) == kRowMine);
    CHECK(row_verdict(true, (int32_t)other, mine) == kRowOther);
    CHECK(row_verdict(true, 0, mine) == kRowNoRow);
    CHECK(row_verdict(false, (int32_t)mine, mine) == kRowUnknown && row_verdict(false, 0, mine) == kRowUnknown);
    CHECK(row_verdict(true, (int32_t)other, 0) == kRowOther);  // no character selected: an owned row is not its own
    CHECK(row_verdict(true, -5, mine) == kRowOther);
    // actions: only "somebody else's" under an enforcing gate drops
    CHECK(row_action(kRowMine, true) == kRowRun && row_action(kRowNoRow, true) == kRowRun);
    CHECK(row_action(kRowUnknown, true) == kRowRunUnchecked && row_action(kRowUnknown, false) == kRowRunUnchecked);
    CHECK(row_action(kRowOther, true) == kRowDrop && row_action(kRowOther, false) == kRowWouldDrop);

    uint8_t conn[0x1200] = {}, packet[64] = {};
    memcpy(conn + kRowConnCharacter, &mine, 4);
    const RowGateDef mail = {"PqSetMailState", kRowMail, 20, false, true};
    const uint32_t idx = 74;
    memcpy(packet + 20, &idx, 4);
    RowOutcome o;

    RowRun own;  // the row is the session's: the handler runs, nothing is released by the DLL
    own.owner = (int32_t)mine;
    CHECK(row_run(mail, true, conn, packet, own, &o) == 0x777);
    CHECK(own.lookups == 1 && own.kind == kRowMail && own.index == 74 && own.originals == 1 && own.releases == 0);
    CHECK(o.action == kRowRun && o.verdict == kRowMine && o.asked && o.index == 74 && o.owner == (int32_t)mine);

    RowRun theirs;  // another character's row: released once, the handler does not run
    theirs.owner = (int32_t)other;
    CHECK(row_run(mail, true, conn, packet, theirs, &o) == 0);
    CHECK(theirs.lookups == 1 && theirs.originals == 0 && theirs.releases == 1);
    CHECK(o.action == kRowDrop && o.verdict == kRowOther && o.owner == (int32_t)other);

    RowRun theirs_soft;  // row_owner_enforce=0: logged, the handler runs
    theirs_soft.owner = (int32_t)other;
    CHECK(row_run(mail, false, conn, packet, theirs_soft, &o) == 0x777);
    CHECK(theirs_soft.originals == 1 && theirs_soft.releases == 0 && o.action == kRowWouldDrop);

    RowRun none;  // no such row: the handler runs (its procedure changes nothing)
    CHECK(row_run(mail, true, conn, packet, none, &o) == 0x777);
    CHECK(none.lookups == 1 && none.originals == 1 && none.releases == 0 && o.action == kRowRun && o.verdict == kRowNoRow);

    RowRun away;  // the database gave no answer: never a reason to lose a request
    away.answer = false;
    away.owner = (int32_t)other;  // whatever was left in the output
    CHECK(row_run(mail, true, conn, packet, away, &o) == 0x777);
    CHECK(away.lookups == 1 && away.originals == 1 && away.releases == 0);
    CHECK(o.action == kRowRunUnchecked && o.verdict == kRowUnknown && o.asked);

    RowRun zero;  // index 0 names no row: no lookup
    memset(packet + 20, 0, 4);
    CHECK(row_run(mail, true, conn, packet, zero, &o) == 0x777 && zero.lookups == 0 && zero.originals == 1 && !o.asked);
    RowRun null_packet;  // a null request goes to the handler untouched
    CHECK(row_run(mail, true, conn, nullptr, null_packet, &o) == 0x777 && null_packet.lookups == 0 &&
          null_packet.originals == 1 && null_packet.releases == 0);
    RowRun top_bit;  // an index no row can have is not passed to the procedure as a negative number
    const uint32_t big = 0x80000001u;
    memcpy(packet + 20, &big, 4);
    CHECK(row_run(mail, true, conn, packet, top_bit, &o) == 0x777 && top_bit.lookups == 0 && o.action == kRowRunUnchecked &&
          !o.asked);

    // PqSetCarName: u64 at +24, log only
    const RowGateDef car = {"PqSetCarName", kRowInventoryItem, 24, true, false};
    memset(packet, 0, sizeof(packet));
    const uint64_t item = 1273064;
    memcpy(packet + 24, &item, 8);
    RowRun car_theirs;
    car_theirs.owner = (int32_t)other;
    CHECK(row_run(car, true, conn, packet, car_theirs, &o) == 0x777);  // never dropped, whatever the switch says
    CHECK(car_theirs.kind == kRowInventoryItem && car_theirs.index == 1273064 && car_theirs.originals == 1 &&
          car_theirs.releases == 0 && o.action == kRowWouldDrop);
    const uint64_t wide = 0x100000000ull + 5;
    memcpy(packet + 24, &wide, 8);
    RowRun car_wide;
    CHECK(row_run(car, true, conn, packet, car_wide, &o) == 0x777 && car_wide.lookups == 0 && o.action == kRowRunUnchecked);

    // the session's character is read where the server keeps it
    CHECK(kRowConnCharacter == 0xAA4);
}

RC627_TEST(round10_row_owner_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, round 10 row owner EXE byte test skipped\n"); return; }
    using namespace stage3;
    static const struct { const Site* site; uint32_t ret; uint8_t index_at; } handlers[] = {
        {&kRowSetMailStateHandler, 0x58959A, 0x14}, {&kRowGetAttachItemHandler, 0x5898D2, 0x14},
        {&kRowSetGiftStateHandler, 0x58DE66, 0x14}, {&kRowDelShortcutHandler, 0x59BDA6, 0x14},
        {&kRowDeleteBingoCardHandler, 0x576CB0, 0x14}, {&kRowSetCarNameHandler, 0x59C4C4, 0x18},
    };
    for (const auto& h : handlers) {
        // prologue, `ret 4` at the function's end (thiscall, one argument), one reference (the registration)
        CHECK(exe_is((uint32_t)h.site->addr, h.site->bytes, h.site->len));
        CHECK(exe_ret(h.ret, 4));
        CHECK(exe_dword_count((uint32_t)h.site->addr) == 1);
        // right behind the prologue: `mov [ebp-N],ecx` (the connection), then `mov eax,[ebp+8]` (the request)
        std::vector<uint8_t> b;
        CHECK(rc627_test_exe_bytes((uint32_t)(h.site->addr + h.site->len), 9, b) && b[0] == 0x89);
        const size_t skip = b.size() == 9 && b[1] == 0x4D ? 3 : 6;  // disp8 or disp32 form
        static const uint8_t request[] = {0x8B, 0x45, 0x08};
        CHECK(exe_is((uint32_t)(h.site->addr + h.site->len + skip), request));
        // the body reads the row index from the request: a `mov r32,[r32+14h]` (or +18h for the u64 of PqSetCarName)
        std::vector<uint8_t> body;
        CHECK(rc627_test_exe_bytes((uint32_t)h.site->addr, h.ret - (uint32_t)h.site->addr, body));
        bool reads = false;
        for (size_t i = 0; i + 3 <= body.size(); i++)
            if (body[i] == 0x8B && (body[i + 1] & 0xC0) == 0x40 && (body[i + 1] & 7) != 4 && (body[i + 1] & 7) != 5 &&
                body[i + 2] == h.index_at)
                reads = true;
        CHECK(reads);
    }
    // the two facts of the rule: the session's character (mov eax,[eax+0AA4h]) and the request release 0x401CE0
    CHECK(exe_is((uint32_t)kConnCharacterGetter.addr, kConnCharacterGetter.bytes, kConnCharacterGetter.len));
    CHECK(exe_is((uint32_t)kReleasePacket.addr, kReleasePacket.bytes, kReleasePacket.len));
    uint32_t field;
    memcpy(&field, kConnCharacterGetter.bytes + 5, 4);
    CHECK(field == kRowConnCharacter);
}
