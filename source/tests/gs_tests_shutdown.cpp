// Stage 4 areas shutdown, checktitle, refund, rune: rules, packet bodies against the fake serializer, and the bytes
// of the original EXE the hooks rely on.
#include "../src/gs/hook_table_refund.h"
#include "../src/gs/hook_table_rune.h"
#include "../src/gs/hook_table_shutdown.h"
#include "../src/gs/wire_checktitle.h"
#include "../src/gs/wire_refund.h"
#include "../src/gs/wire_rune.h"
#include "../src/gs/wire_shutdown.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

namespace {
bool site_is(const Site& s) { return stage3::exe_is((uint32_t)s.addr, s.bytes, s.len); }
bool call_to(const Site& s, const Site& target) {
    int32_t rel;
    memcpy(&rel, s.bytes + 1, 4);
    return s.len == 5 && s.bytes[0] == 0xE8 && (uint32_t)(s.addr + 5 + rel) == (uint32_t)target.addr;
}
uint32_t u32at(const std::vector<uint8_t>& v, size_t at) {
    uint32_t x = 0;
    if (at + 4 <= v.size()) memcpy(&x, &v[at], 4);
    return x;
}
}  // namespace

// ---- shutdown ------------------------------------------------------------------------------------------------------
RC627_TEST(shutdown_policy) {
    CHECK(!shutdown_target(0, 2026));                                    // unknown birth year
    CHECK(shutdown_target(2015, 2026) && shutdown_target(2011, 2026));   // 11, 15
    CHECK(!shutdown_target(2010, 2026) && !shutdown_target(1990, 2026)); // 16, 36
    CHECK(shutdown_phase(0, 0) == kShutdownClosed && shutdown_phase(5, 59) == kShutdownClosed);
    CHECK(shutdown_phase(6, 0) == kShutdownNone && shutdown_phase(23, 49) == kShutdownNone);
    CHECK(shutdown_phase(23, 50) == kShutdownWarn && shutdown_phase(23, 59) == kShutdownWarn);
    CHECK(shutdown_phase(12, 55) == kShutdownNone);
    // one evening of a connected session
    ShutdownState s;
    CHECK(shutdown_step(s, kShutdownNone, 1) == kShutdownDoNothing);
    CHECK(shutdown_step(s, kShutdownWarn, 2) == kShutdownSendNotice);
    CHECK(shutdown_step(s, kShutdownWarn, 3) == kShutdownDoNothing);
    CHECK(shutdown_step(s, kShutdownClosed, 1000) == kShutdownSendClose);
    CHECK(shutdown_step(s, kShutdownClosed, 1000 + kShutdownCloseGraceMs - 1) == kShutdownDoNothing);
    CHECK(shutdown_step(s, kShutdownClosed, 1000 + kShutdownCloseGraceMs) == kShutdownKick);
    CHECK(shutdown_step(s, kShutdownClosed, 1000 + 2 * kShutdownCloseGraceMs) == kShutdownDoNothing);
    CHECK(shutdown_step(s, kShutdownNone, 99999) == kShutdownDoNothing);
    CHECK(shutdown_step(s, kShutdownWarn, 100000) == kShutdownSendNotice);  // the next evening
    // login result filter and the failure code
    CHECK(login_route_filter(13, true) == kRouteShutdownMarker && login_route_filter(13, false) == 13);
    CHECK(login_route_filter(4, true) == 4 && login_route_filter(9, true) == 9);
    CHECK(login_fail_code((uint32_t)kRouteShutdownMarker) == 13 && login_fail_code(3) == 3 && login_fail_code(12) == 12);
}

RC627_TEST(shutdown_event_body) {
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    ShutdownEventBody b;
    shutdown_event_fill(b, kShutdownKindClose, L"A\uC167z");
    reset();
    shutdown_event_write(b, &ser);
    // 627 reader 0x43F299: str8 (u32 0), wstr (u32 3 + 6 bytes), u8 kind
    static const uint8_t want[] = {0, 0, 0, 0, 3, 0, 0, 0, 'A', 0, 0x67, 0xC1, 'z', 0, 2};
    CHECK(g_bytes.size() == sizeof(want) && memcmp(g_bytes.data(), want, sizeof(want)) == 0);
    static const int widths[] = {4, 4, 6, 1};
    CHECK(g_widths.size() == 4 && memcmp(g_widths.data(), widths, sizeof(widths)) == 0);
    // empty text: no byte block; a long text is cut at the limit
    shutdown_event_fill(b, kShutdownKindNotice, L"");
    reset();
    shutdown_event_write(b, &ser);
    CHECK(g_bytes.size() == 9 && g_bytes[8] == 1 && g_widths.size() == 3);
    std::wstring longer((size_t)kShutdownTextMax + 50, L'x');
    shutdown_event_fill(b, 1, longer.c_str());
    CHECK(b.units == (uint32_t)kShutdownTextMax);
    reset();
    shutdown_event_write(b, &ser);
    CHECK(g_bytes.size() == 4 + 4 + (size_t)kShutdownTextMax * 2 + 1);
    static_assert(kShutdownEventSize == 20 + 8 + (size_t)kShutdownTextMax * 2, "object size");
}

RC627_TEST(shutdown_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, shutdown EXE byte test skipped\n"); return; }
    using namespace stage3;
    // the route call `mov eax,[edx+6Ch] / call eax` (vtable slot 27) directly before the patched instruction
    static const uint8_t route_call[] = {0x8B, 0x42, 0x6C, 0xFF, 0xD0};
    CHECK(exe_is(0x555D94, route_call));
    CHECK(site_is(kLoginRouteResult) && site_is(kLoginRouteResultNext));
    CHECK(kLoginRouteResult.len == 6);  // `call rel32 / nop` replaces exactly one instruction
    CHECK(site_is(kLoginRouteFailArgs) && site_is(kLoginRouteFailCall) && call_to(kLoginRouteFailCall, kLoginFail));
    CHECK(site_is(kLoginFail) && exe_ret(0x556698, 4));
}

// ---- checktitle ----------------------------------------------------------------------------------------------------
RC627_TEST(checktitle_list_and_body) {
    const std::u16string xml = u"<list>\r\n <title>Cheat Engine 7.5</title><title></title>\n<title>A &amp; B &lt;x&gt;</title>"
                               u"<title>unterminated";
    const TitleList list = parse_title_list(xml.data(), xml.size());
    CHECK(list.size() == 2 && list[0] == u"Cheat Engine 7.5" && list[1] == u"A & B <x>");
    CHECK(parse_title_list(u"", 0).empty());
    CHECK(default_titles().size() == 2);
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    reset();
    check_title_write(TitleList{u"ab", u"c"}, &ser);
    // 627 reader 0x416FDE: u32 count, count x (u32 n + 2n bytes)
    static const uint8_t want[] = {2, 0, 0, 0, 2, 0, 0, 0, 'a', 0, 'b', 0, 1, 0, 0, 0, 'c', 0};
    CHECK(g_bytes.size() == sizeof(want) && memcmp(g_bytes.data(), want, sizeof(want)) == 0);
    reset();
    check_title_write(TitleList(), &ser);
    CHECK(g_bytes.size() == 4 && u32at(g_bytes, 0) == 0);
}

// ---- refund --------------------------------------------------------------------------------------------------------
RC627_TEST(refund_ledger) {
    FeeLedger l;
    const uint64_t t0 = 1000000;
    l.charge(7, 100, 500, t0);
    l.charge(7, 101, 300, t0);
    l.charge(8, 100, 900, t0);
    l.charge(9, 5, 0, t0);  // nothing was taken
    CHECK(l.size() == 3);
    FeeEntry e;
    CHECK(!l.next_unused(7, t0 + kFeeUnusedAfterMs - 1, &e));
    CHECK(l.ask_refund(7, 100, t0 + 1000) == 0);    // too early, no cancel sent
    CHECK(l.ask_refund(7, 999, t0 + 1000) == 0);    // unknown match
    CHECK(l.mark_used(8, t0 + 2000) == 1);          // character 8 raced
    CHECK(!l.next_unused(8, t0 + kFeeUnusedAfterMs + 1, &e));
    CHECK(l.ask_refund(8, 100, t0 + kFeeUnusedAfterMs + 1) == 0);
    // after the limit: one cancel per call, each entry once
    CHECK(l.next_unused(7, t0 + kFeeUnusedAfterMs, &e) && e.match_id == 100 && e.fee == 500);
    CHECK(l.next_unused(7, t0 + kFeeUnusedAfterMs, &e) && e.match_id == 101 && e.fee == 300);
    CHECK(!l.next_unused(7, t0 + kFeeUnusedAfterMs, &e));
    CHECK(l.mark_used(7, t0 + kFeeUnusedAfterMs + 5) == 0);  // a late result does not take the refund away
    CHECK(l.ask_refund(7, 100, t0 + kFeeUnusedAfterMs + 10) == 500);
    CHECK(l.ask_refund(7, 100, t0 + kFeeUnusedAfterMs + 20) == 0);  // only once
    l.refund_failed(7, 100);                                         // the money function failed: owed again
    CHECK(l.ask_refund(7, 100, t0 + kFeeUnusedAfterMs + 30) == 500);
    // log-out: what is still waiting (match 101), and the character's entries are gone
    CHECK(l.take_all(7) == 300 && l.take_all(7) == 0 && l.size() == 1);
    // a pending entry that the client asks about after the limit without a cancel packet
    l.charge(5, 1, 40, t0);
    l.charge(5, 1, 60, t0 + 10);  // charged again: one entry
    CHECK(l.ask_refund(5, 1, t0 + 10 + kFeeUnusedAfterMs) == 100);
    // closed entries are forgotten after a while
    l.prune(t0 + 10 + kFeeUnusedAfterMs + kFeeKeepClosedMs);
    CHECK(l.size() == 0);
    CHECK(is_race_result_opcode(0x42100726) && is_race_result_opcode(0x6ABD0913) && is_race_result_opcode(0x757E09A5));
    CHECK(!is_race_result_opcode(0x49FD077A));  // PcNotifyMoneyChange comes through the same handler
}

RC627_TEST(refund_bodies) {
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    uint8_t cancel[kMatchCancelSize] = {};
    const uint32_t match = 0x11223344, fee = 5000;
    memcpy(cancel + 20, &match, 4);
    memcpy(cancel + 24, &fee, 4);
    reset();
    match_cancel_write(cancel, &ser);  // 627 reader 0x45CCF4: u32, u32
    CHECK(g_bytes.size() == 8 && u32at(g_bytes, 0) == match && u32at(g_bytes, 4) == fee);
    uint8_t reply[kAskRefundReplySize] = {};
    memcpy(reply + 20, &fee, 4);
    reply[24] = 1;
    reset();
    ask_refund_reply_write(reply, &ser);  // 627 reader 0x454A72: u32, u8
    CHECK(g_bytes.size() == 5 && u32at(g_bytes, 0) == fee && g_bytes[4] == 1);
    static const int widths[] = {4, 1};
    CHECK(g_widths.size() == 2 && memcmp(g_widths.data(), widths, sizeof(widths)) == 0);
    // PqAskRefundFee: 627 writer 0x455EC8 sends object +20, +24, +28
    std::vector<uint8_t> body;
    u32le(body, 1);
    u32le(body, match);
    u32le(body, fee);
    stage3::Reader rd = {stage3::reader_vtable(), body.data(), body.data() + body.size()};
    FakeSerializer rser = {{}, &rd};
    uint8_t ask[kAskRefundSize] = {};
    ask_refund_read(ask, &rser);
    uint32_t got[3];
    memcpy(got, ask + 20, 12);
    CHECK(rd.cursor == rd.end && got[0] == 1 && got[1] == match && got[2] == fee);
}

RC627_TEST(refund_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, refund EXE byte test skipped\n"); return; }
    using namespace stage3;
    CHECK(site_is(kMatchFeeHandler) && exe_ret(0x5AE5CA, 4) && exe_dword_count((uint32_t)kMatchFeeHandler.addr) == 1);
    // the charge: four pushes (0, conn, -fee, 142), ecx = conn + 0xAE0, callee pops 0x10
    CHECK(site_is(kMatchFeeChargeArgs) && site_is(kMatchFeeChargeCall) && call_to(kMatchFeeChargeCall, kMoneyChange));
    static const uint8_t holder[] = {0x8B, 0x8D, 0xA8, 0xFE, 0xFF, 0xFF, 0x81, 0xC1, 0xE0, 0x0A, 0x00, 0x00};
    CHECK(exe_is(0x5AE448, holder));
    CHECK(site_is(kMoneyChange) && exe_ret(0x533E46, 0x10));
    // the result is used as al: movzx edx,al / test edx,edx
    static const uint8_t result_use[] = {0x0F, 0xB6, 0xD0, 0x85, 0xD2};
    CHECK(exe_is(0x5AE459, result_use));
    CHECK(site_is(kCharacterRelay) && exe_ret(0x51D09F, 4));
    static_assert(kMoneyTypeMatchFee == 0x8E, "money type of the charge");
}

// ---- rune ------------------------------------------------------------------------------------------------------------
RC627_TEST(rune_rule) {
    const uint32_t rune_a = (5u << 20) | (3u << 10) | 7u, rune_b = 1u << 20;
    const uint32_t options[3] = {rune_a, kRuneSocketEmpty, rune_b};
    uint32_t out[3];
    CHECK(rune_remove(125, options, 0, out) && out[0] == 1 && out[1] == 1 && out[2] == rune_b);
    CHECK(rune_remove(125, options, 2, out) && out[0] == rune_a && out[2] == 1);
    CHECK(!rune_remove(125, options, 1, out));  // empty socket
    CHECK(out[0] == rune_a && out[1] == 1 && out[2] == rune_b);  // refused: the options are returned unchanged
    CHECK(!rune_remove(125, options, 3, out) && !rune_remove(125, options, 5, out) && !rune_remove(125, options, 0xFFFF, out));
    CHECK(!rune_remove(104, options, 0, out) && !rune_remove(0, options, 0, out));  // not a rune item
    const uint32_t jewels[3] = {0x015C015B, 0, 0};  // jewel sockets are not runes: bits 20..29 of 0x015C015B = 0x15
    CHECK(rune_socket_holds_rune(jewels[0]));       // which is why the item kind is checked first
    CHECK(!rune_socket_holds_rune(0) && !rune_socket_holds_rune(1) && !rune_socket_holds_rune(0xFFFFF));
}

RC627_TEST(rune_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, rune EXE byte test skipped\n"); return; }
    using namespace stage3;
    CHECK(site_is(kRemoveJewelFactory) && site_is(kRemoveJewelHandler) && site_is(kRemoveJewelHandlerReg));
    CHECK(exe_ret(0x5F19A9, 4));
    // the socket check: cdecl with four arguments (the caller removes 0x10), result in al
    CHECK(site_is(kSocketCheckArgs) && site_is(kSocketCheckCall) && site_is(kSocketCheckCleanup));
    CHECK(call_to(kSocketCheckCall, kSocketCheck) && site_is(kSocketCheck) && exe_ret(0x486873, 0));
    // inside it: push item id / push &out / mov ecx,[ebp+8] / call 0x483610, a thiscall that pops 8
    static const uint8_t def_call[] = {0x8B, 0x45, 0x0C, 0x8B, 0x48, 0x18, 0x51, 0x8D, 0x55, 0xFC, 0x52, 0x8B, 0x4D, 0x08, 0xE8};
    CHECK(exe_is(0x486566, def_call));
    CHECK(site_is(kItemDefFind) && exe_ret(0x4836F2, 8));
    static_assert(kItemRecordId == 0x18, "item id offset");
    // 0x486F90: the kinds the jewel check accepts start with 104 (cmp ..., 68h) and do not include 125
    std::vector<uint8_t> body;
    CHECK(rc627_test_exe_bytes(0x486F90, 0x80, body));
    bool has_104 = false, has_125 = false;
    for (size_t i = 0; i + 1 < body.size(); i++) {
        has_104 = has_104 || (body[i] == 0x83 && i + 2 < body.size() && body[i + 2] == 0x68);
        has_125 = has_125 || (body[i] == 0x83 && i + 2 < body.size() && body[i + 2] == 0x7D);
    }
    CHECK(has_104 && !has_125);
}
