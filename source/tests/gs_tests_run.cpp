// Areas "run" and "misc" (stage 3): the RUN packet tails, the PqNotifyMatchFee trailing byte, the filter for classes
// the 627 client does not know, and the bytes of the original EXE the hooks rely on.
#include "../src/gs/hook_table_core.h"
#include "../src/gs/hook_table_misc.h"
#include "../src/gs/hook_table_run.h"
#include "../src/gs/wire_misc.h"
#include "../src/gs/wire_run.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

RC627_TEST(run_tails) {
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    reset();
    append_run_apply_count(&ser, false);  // 627 reader 0x452585: a fifth u32
    CHECK(g_bytes.size() == (size_t)kRunApplyCountKrTail && g_widths.size() == 1 && g_widths[0] == 4);
    for (uint8_t b : g_bytes) CHECK(b == 0);
    reset();
    append_run_apply_count(&ser, true);  // night RUN: kind 3 (the client shows the night name for kinds > 2)
    CHECK(g_bytes.size() == 4 && g_bytes[0] == 3 && g_bytes[1] == 0 && g_bytes[2] == 0 && g_bytes[3] == 0);
    reset();
    append_run_prepare(&ser, false);  // 627 reader 0x451A43: one more u8
    CHECK(g_bytes.size() == (size_t)kRunPrepareKrTail && g_bytes[0] == 0 && g_widths[0] == 1);
    reset();
    append_run_prepare(&ser, true);
    CHECK(g_bytes.size() == 1 && g_bytes[0] == 1);
    reset();
    append_run_result(&ser);  // 627 reader 0x452060: u8 hasReward (0 = no object follows), u8 isCarExp
    CHECK(g_bytes.size() == (size_t)kRunResultKrTail && g_bytes[0] == 0 && g_bytes[1] == 0);
    static const int widths[] = {1, 1};
    CHECK(g_widths.size() == 2 && memcmp(g_widths.data(), widths, sizeof(widths)) == 0);
}

// ---- night RUN -----------------------------------------------------------------------------------------------------
RC627_TEST(run_night_name_and_hours) {
    CHECK(run_name_is_night(L"NightRun1") && run_name_is_night(L"night") && run_name_is_night(L"NIGHT run"));
    CHECK(!run_name_is_night(L"Run survival") && !run_name_is_night(L"") && !run_name_is_night(nullptr));
    CHECK(!run_name_is_night(L"Nigh") && !run_name_is_night(L" Night"));
    NightHours h;
    CHECK(parse_night_hours(L"", &h) && !h.set && !hour_in_night(h, 23));
    CHECK(parse_night_hours(L"22-6", &h) && h.set && h.from == 22 && h.to == 6);
    CHECK(hour_in_night(h, 22) && hour_in_night(h, 0) && hour_in_night(h, 5) && !hour_in_night(h, 6) &&
          !hour_in_night(h, 21));
    CHECK(parse_night_hours(L"1-3", &h) && hour_in_night(h, 1) && hour_in_night(h, 2) && !hour_in_night(h, 3) &&
          !hour_in_night(h, 0));
    CHECK(parse_night_hours(L"0-24", &h) && hour_in_night(h, 0) && hour_in_night(h, 23));
    CHECK(!parse_night_hours(L"22", &h) && !parse_night_hours(L"a-b", &h) && !parse_night_hours(L"25-3", &h) &&
          !parse_night_hours(L"1-2-3", &h) && !parse_night_hours(L"-3", &h) && !parse_night_hours(L"100-3", &h));
}

namespace {
// A fake round with STLport-shaped maps: header {colour, parent = root, left = leftmost, right = rightmost}.
struct FakeNode { uint32_t colour; FakeNode* parent; FakeNode* left; FakeNode* right; uint32_t key; uint32_t v[5]; };
struct FakeRound { uint8_t raw[160]; };
void link(FakeNode* header, FakeNode* nodes, int n) {
    // a right-leaning chain is a valid search tree for ascending keys; a balanced one is built for n == 3
    header->parent = header->left = header->right = nullptr;
    if (n == 0) { header->left = header->right = header; return; }
    if (n == 3) {
        nodes[1].parent = header; nodes[1].left = &nodes[0]; nodes[1].right = &nodes[2];
        nodes[0].parent = nodes[2].parent = &nodes[1];
        nodes[0].left = nodes[0].right = nodes[2].left = nodes[2].right = nullptr;
        header->parent = &nodes[1]; header->left = &nodes[0]; header->right = &nodes[2];
        return;
    }
    for (int i = 0; i < n; i++) {
        nodes[i].left = nullptr;
        nodes[i].right = i + 1 < n ? &nodes[i + 1] : nullptr;
        nodes[i].parent = i ? &nodes[i - 1] : header;
    }
    header->parent = &nodes[0]; header->left = &nodes[0]; header->right = &nodes[n - 1];
}
}  // namespace

RC627_TEST(run_night_round) {
    CHECK(offsetof(FakeNode, key) == kNodeKey && offsetof(FakeNode, v) == kNodeValue);
    FakeRound round = {};
    uint8_t players[4][40] = {};
    FakeNode pn[4] = {}, gn[4] = {};
    for (int i = 0; i < 4; i++) {
        pn[i].key = gn[i].key = 100 + 10 * i;
        pn[i].v[0] = (uint32_t)(uintptr_t)players[i];  // node +20 = player object
    }
    players[1][kPlayerOut] = 1;  // 110 is out
    gn[2].v[3] = 1;              // 120 finished (progress node +32 = finish order)
    link((FakeNode*)(round.raw + kRoundPlayers), pn, 4);
    link((FakeNode*)(round.raw + kRoundProgress), gn, 4);
    uint8_t dests[3 * 28] = {};
    const uint32_t limits[3] = {30000, 60000, 90000};
    for (int i = 0; i < 3; i++) memcpy(dests + 28 * i + kDestLimit, &limits[i], 4);
    const uint32_t b = (uint32_t)(uintptr_t)dests, e = b + sizeof(dests);
    memcpy(round.raw + kRoundDestBegin, &b, 4);
    memcpy(round.raw + kRoundDestEnd, &e, 4);
    CHECK(round_dest_count(round.raw) == 3 && round_last_limit_ms(round.raw) == 90000);
    NightPass out[8];
    uint32_t state = 1;
    memcpy(round.raw + kRoundState, &state, 4);
    CHECK(night_round_pending(round.raw, out, 8) == 0);  // not running
    state = 2;
    memcpy(round.raw + kRoundState, &state, 4);
    const int n = night_round_pending(round.raw, out, 8);
    CHECK(n == 2 && out[0].character == 100 && out[1].character == 130 && out[0].player == players[0] &&
          out[1].player == players[3]);
    CHECK(night_round_pending(round.raw, out, 1) == 1);
    // balanced tree of three, one player without a progress entry
    link((FakeNode*)(round.raw + kRoundPlayers), pn, 3);
    link((FakeNode*)(round.raw + kRoundProgress), gn + 1, 3);  // progress has 110, 120, 130: 100 is unknown
    players[1][kPlayerOut] = 0;
    CHECK(night_round_pending(round.raw, out, 8) == 1 && out[0].character == 110);
    int visited = 0;
    uint32_t last = 0;
    bool ordered = true;
    rb_for_each(round.raw + kRoundPlayers, [&](const uint8_t* node) {
        const uint32_t k = run_rd32(node, kNodeKey);
        ordered = ordered && k > last;
        last = k;
        visited++;
        return true;
    });
    CHECK(visited == 3 && ordered);
    link((FakeNode*)(round.raw + kRoundPlayers), pn, 0);
    CHECK(night_round_pending(round.raw, out, 8) == 0);
    // when: 2 s before the last limit; short rounds at half time; never without destinations
    CHECK(!night_round_due(87999, 90000) && night_round_due(88000, 90000) && night_round_due(95000, 90000));
    CHECK(!night_round_due(1499, 3000) && night_round_due(1500, 3000) && !night_round_due(100000, 0));
}

RC627_TEST(run_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, run EXE byte test skipped\n"); return; }
    using namespace stage3;
    struct Fn { const Site* site; uint32_t ret_va; uint32_t slot; };
    static const Fn fns[] = {
        {&kRunApplyCountWrite, 0x45C768, 0x8DC66C},
        {&kRunPrepareWrite, 0x45BCA5, 0x8DC458},
        {&kRunResultWrite, 0x45C224, 0x8DC59C},
    };
    for (const Fn& f : fns) {
        CHECK(exe_is((uint32_t)f.site->addr, f.site->bytes, f.site->len));
        CHECK(exe_ret(f.ret_va, 4));
        CHECK(exe_slot(f.slot, (uint32_t)f.site->addr) && exe_dword_count((uint32_t)f.site->addr) == 1);
    }
    // PcRUNApplyCount reader 0x45C640 (Center -> GS copy) is left as it is: slot 1 of the same vtable
    CHECK(exe_slot(0x8DC668, 0x45C640));
    // night RUN: the sites and the conventions of the functions the DLL calls or replaces
    const Site* night[] = {&kRunManagerFrame, &kRunEventNameCall, &kXmlChildText, &kRunRoundTimeouts, &kRunRoundDestPass,
                           &kRunRoundClock};
    for (const Site* s : night) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));
    CHECK(exe_ret(0x7367FF, 8));   // XML child text: (out, name)
    CHECK(exe_ret(0x4CF6DA, 0));   // round time limits: no stack argument
    CHECK(exe_ret(0x4CFC55, 16));  // destination pass: (character, state, destination, key)
    static const uint8_t timeouts_call[] = {0xE8, 0x9B, 0x06, 0x00, 0x00};  // the one caller, in the round update
    CHECK(exe_is(0x4CEDD0, timeouts_call));
    // the two pushes before the replaced <EventName> call: lea edx,[ebp-310h] / push edx / lea eax,[ebp-314h] / push eax
    static const uint8_t pushes[] = {0x8D, 0x95, 0xF0, 0xFC, 0xFF, 0xFF, 0x52, 0x8D, 0x85, 0xEC, 0xFC, 0xFF, 0xFF, 0x50};
    CHECK(exe_is(0x6ED944, pushes));
    // the name the call looks up is "EventName": push offset 0x8E64D8
    static const uint8_t push_name[] = {0x68, 0xD8, 0x64, 0x8E, 0x00};
    CHECK(exe_is(0x6ED92B, push_name));
    std::vector<uint8_t> text;
    CHECK(rc627_test_exe_bytes(0x8E64D8, 20, text) && memcmp(text.data(), L"EventName", 20) == 0);
    // the round state test of the time-limit check: cmp dword [eax+20h], 2
    static const uint8_t state2[] = {0x83, 0x78, 0x20, 0x02};
    CHECK(exe_is(0x4CF485, state2));
    // RUN manager ([ebp-0A6Ch]) +480 = run id, stored at PcRUNApplyCount +20:
    //   6ECD02 mov edx,[ebp-0A6Ch] / 6ECD08 mov eax,[edx+1E0h] / 6ECD0E mov [ecx+14h],eax
    static const uint8_t run_id[] = {0x8B, 0x95, 0x94, 0xF5, 0xFF, 0xFF, 0x8B, 0x82, 0xE0, 0x01, 0x00, 0x00,
                                     0x89, 0x41, 0x14};
    CHECK(exe_is(0x6ECD02, run_id));
}

// ---- PqNotifyMatchFee --------------------------------------------------------------------------------------------------
RC627_TEST(misc_match_fee_tail) {
    std::vector<uint8_t> body = seq(40, 1);  // stands for the 580 body
    body.push_back(1);                       // the 627 trailing u8
    stage3::Reader rd = {stage3::reader_vtable(), body.data(), body.data() + body.size()};
    FakeSerializer ser = {{}, &rd};
    uint8_t flag = 0xFF;
    uint8_t sink[40];
    const int r = match_fee_read(&ser, &flag, [&]() { get_bytes(&rd, sink, 40); return 1234; });
    CHECK(r == 1234 && flag == 1 && rd.cursor == rd.end);
    stage3::Reader rd2 = {stage3::reader_vtable(), body.data(), body.data() + body.size()};
    FakeSerializer ser2 = {{}, &rd2};
    match_fee_read(&ser2, nullptr, [&]() { get_bytes(&rd2, sink, 40); return 0; });
    CHECK(rd2.cursor == rd2.end);
}

// ---- class filter ------------------------------------------------------------------------------------------------------
namespace {
int g_pushed = 0, g_released = 0;
void* g_push_conn = nullptr;
void* g_push_packet = nullptr;
char __fastcall fake_push(void* conn, void*, void* packet) {
    g_pushed++;
    g_push_conn = conn;
    g_push_packet = packet;
    return 1;
}
int __fastcall fake_release(void* packet, void*) {
    g_released++;
    --*(long*)((uint8_t*)packet + 4);
    return 0;
}
}  // namespace

RC627_TEST(misc_queue_filter) {
    const uintptr_t blocked[] = {0x8D56C0, 0x8D5378};
    const QueuePushFns fns = {fake_push, fake_release};
    struct Packet { uintptr_t vtable; long refs; } p = {0x8D5378, 2}, q = {0x8D9DA8, 2};
    int conn = 0;
    bool was_blocked = true;
    // a class that is not listed: pushed, whatever the connection
    g_pushed = g_released = 0;
    CHECK(queue_push_filtered(&conn, &q, true, blocked, 2, fns, &was_blocked) == 1 && !was_blocked);
    CHECK(g_pushed == 1 && g_released == 0 && g_push_conn == &conn && g_push_packet == &q && q.refs == 2);
    // a listed class to another server: pushed
    CHECK(queue_push_filtered(&conn, &p, false, blocked, 2, fns, &was_blocked) == 1 && !was_blocked);
    CHECK(g_pushed == 2 && g_released == 0);
    // a listed class to a client: not pushed, the reference the push would have taken over is released, result 0
    CHECK(queue_push_filtered(&conn, &p, true, blocked, 2, fns, &was_blocked) == 0 && was_blocked);
    CHECK(g_pushed == 2 && g_released == 1 && p.refs == 1);
    CHECK(queue_push_filtered(&conn, &p, true, blocked, 2, fns, nullptr) == 0 && p.refs == 0);
}

RC627_TEST(misc_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, misc EXE byte test skipped\n"); return; }
    using namespace stage3;
    // PqNotifyMatchFee::read
    CHECK(exe_is((uint32_t)kMatchFeeRead.addr, kMatchFeeRead.bytes, kMatchFeeRead.len) && exe_ret(0x40B46A, 4));
    CHECK(exe_slot(0x8D5900, 0x40B3A0) && exe_dword_count(0x40B3A0) == 1);
    // the queue push: one caller (0x762609 inside the enqueue), thiscall with one stack argument (ret 4)
    CHECK(exe_is((uint32_t)kQueuePushCall.addr, kQueuePushCall.bytes, kQueuePushCall.len));
    CHECK(exe_is((uint32_t)kQueuePush.addr, kQueuePush.bytes, kQueuePush.len) && exe_ret(0x762E9F, 4));
    // around the call: `mov ecx,[ebp-1Ch]` (connection) before it, `mov [ebp-1Dh],al` (result) after it
    static const uint8_t before[] = {0x8B, 0x4D, 0xE4};
    static const uint8_t after[] = {0x88, 0x45, 0xE3};
    CHECK(exe_is(0x762606, before) && exe_is(0x76260E, after));
    // a zero result skips to the release of the argument of the enqueue at 0x762681 (je +68h at 0x762617)
    static const uint8_t skip[] = {0x74, 0x68};
    static const uint8_t release_argument[] = {0x83, 0x7D, 0x08, 0x00};
    CHECK(exe_is(0x762617, skip) && exe_is(0x762681, release_argument));
    // the enqueue itself starts where hook_table_core.h says (the filter sits inside it)
    CHECK(exe_is((uint32_t)kEnqueue.addr, kEnqueue.bytes, kEnqueue.len));
    // the twelve class vtables: slot 2 as listed
    static const Site* classes[] = {
        &kVtPcNotifyAddGuildMember, &kVtPcNotifyGuildExp, &kVtPcNotifyGuildFuelChange, &kVtPcNotifyGuildGPChange,
        &kVtPcNotifyGuildHistoryChange, &kVtPcNotifyGuildMemberLevelUp, &kVtPcNotifyZoneMasterChange,
        &kVtPcNotifyZoneTournamentScheduleChange, &kVtPcAntiAddictConfig, &kVtPcApplyGlobalGameEvent, &kVtPcSlaveMsg,
        &kVtPqUseItemForGuild};
    for (const Site* s : classes) {
        CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));
        // the id is "kVt" + the RTTI name of the class whose vtable starts 8 bytes before the slot
        CHECK(std::string(s->name) == "kVt" + exe_rtti_name((uint32_t)s->addr - 8));
    }
}
