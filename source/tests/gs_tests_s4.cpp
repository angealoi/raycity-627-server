// Stage 4 areas s4, hacksuspect, resultcodes, upgrade: rules and the bytes of the original EXE the hooks rely on.
#include "../src/gs/hook_table_hacksuspect.h"
#include "../src/gs/hook_table_reg.h"
#include "../src/gs/hook_table_resultcodes.h"
#include "../src/gs/hook_table_s4.h"
#include "../src/gs/hook_table_time.h"
#include "../src/gs/wire_hacksuspect.h"
#include "../src/gs/wire_reg.h"
#include "../src/gs/wire_resultcodes.h"
#include "../src/gs/wire_upgrade.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

namespace {
bool site_is(const Site& s) { return stage3::exe_is((uint32_t)s.addr, s.bytes, s.len); }
// `call rel32` at the site goes to `target`
bool call_to(const Site& s, const Site& target) {
    int32_t rel;
    memcpy(&rel, s.bytes + 1, 4);
    return s.len == 5 && s.bytes[0] == 0xE8 && (uint32_t)(s.addr + 5 + rel) == (uint32_t)target.addr;
}
}  // namespace

// ---- s4 ------------------------------------------------------------------------------------------------------------
RC627_TEST(s4_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, s4 EXE byte test skipped\n"); return; }
    using namespace stage3;
    // the timer function is slot 5 of the client communicator vtable 0x8EA9A4 and takes one stack argument
    CHECK(site_is(kConnTimerSlot) && exe_slot(0x8EA9A4 + 5 * 4, (uint32_t)kConnTimer.addr));
    CHECK(exe_rtti_name(0x8EA9A4) == "ClientTcpCommunicator");
    CHECK(exe_ret(0x5676DC, 4));
    // forced log-out: two stack arguments
    CHECK(site_is(kForcedLogOut) && exe_ret(0x5A8EC9, 8));
    // the::Packet: base read / write do nothing (0x733EC0 / 0x733ED0 are empty thiscall(1) functions)
    static const uint8_t empty1[] = {0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00};
    CHECK(exe_is(0x733EC0, empty1) && exe_is(0x733ED0, empty1));
    CHECK(site_is(kPacketVtbl));
    // opcodes of the classes the stage 4 areas register
    CHECK(class_opcode("PcShutdownEvent") == 0x2F410611 && class_opcode("PcShutdownClose") == 0x2F280605);
    CHECK(class_opcode("PqCheckTitle") == 0x1D2104A1);
    CHECK(class_opcode("PcMatchCancelduetoTimeoverandNeedtoRefund") == 0x50A11048);
    CHECK(class_opcode("PqAskRefundFee") == 0x27910554 && class_opcode("PrAskRefundFee") == 0x279E0555);
    CHECK(class_opcode("PqCarUpgradeChange") == 0x409506E5 && class_opcode("PqUndoCarUpgrade") == 0x33F50635);
    // the longest name still fits a type descriptor
    TypeDescriptor td;
    CHECK(make_type_descriptor(td, nullptr, "PcMatchCancelduetoTimeoverandNeedtoRefund"));
}

// ---- hacksuspect ---------------------------------------------------------------------------------------------------
RC627_TEST(hacksuspect_rule) {
    HackState s;
    CHECK(hack_decide(99, s, 1000) == kHackNative);
    CHECK(hack_decide(2, s, 1000) == kHackKick && hack_decide(3, s, 1000) == kHackKick);
    for (uint32_t type : {1u, 4u, 6u, 7u, 0u, 8u, 1234u}) CHECK(hack_decide(type, s, 1000) == kHackRecord);
    CHECK(hack_count(s, 1) == 1 && hack_count(s, 2) == 1 && hack_count(s, 1234) == 2 && hack_count(s, 5) == 0);
    for (int i = 0; i < 100; i++) CHECK(hack_decide(6, s, 1000 + i) == kHackRecord);  // never ends the session
    // type 5: the third report inside 10 minutes
    HackState a;
    CHECK(hack_decide(5, a, 1000) == kHackRecord);
    CHECK(hack_decide(5, a, 1000 + 60000) == kHackRecord);
    CHECK(hack_decide(5, a, 1000 + 120000) == kHackKick);
    // spread over more than the window: no kick
    HackState b;
    CHECK(hack_decide(5, b, 1000) == kHackRecord);
    CHECK(hack_decide(5, b, 1000 + kHackStrikeWindowMs - 1) == kHackRecord);
    CHECK(hack_decide(5, b, 1000 + kHackStrikeWindowMs + 1) == kHackRecord);  // the first one fell out
    CHECK(hack_decide(5, b, 1000 + kHackStrikeWindowMs + 2) == kHackKick);
    CHECK(hack_count(b, 5) == 4);
}

RC627_TEST(hacksuspect_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, hacksuspect EXE byte test skipped\n"); return; }
    using namespace stage3;
    CHECK(site_is(kHackSuspectHandler) && exe_ret(0x582D43, 4));
    CHECK(exe_dword_count((uint32_t)kHackSuspectHandler.addr) == 1);  // registered once, no other reference
    // cmp [packet+14h],63h / jne 0x582D09
    static const uint8_t type_check[] = {0x83, 0x78, 0x14, 0x63, 0x0F, 0x85, 0x96, 0x03, 0x00, 0x00};
    CHECK(exe_is(0x582969, type_check));
    // push 22D8h (8920) / push file / mov ecx,[ebp-158h] / call 0x5A8960: thiscall with two stack arguments
    static const uint8_t kick_args[] = {0x68, 0xD8, 0x22, 0x00, 0x00, 0x68, 0xA8, 0xAD, 0x8E, 0x00,
                                        0x8B, 0x8D, 0xA8, 0xFE, 0xFF, 0xFF};
    CHECK(exe_is(0x582D09, kick_args) && site_is(kHackSuspectKickCall) && call_to(kHackSuspectKickCall, kForcedLogOut));
}

// ---- resultcodes ---------------------------------------------------------------------------------------------------
RC627_TEST(resultcodes_rules) {
    CHECK(coupon_result(8, 1) == 8);
    for (int sp = -1; sp < 8; sp++) CHECK(coupon_result(sp, (uint8_t)(sp + 20)) == (uint8_t)(sp + 20));
    CHECK(coupon_result(9, 1) == 1);
    uint8_t reply[80];
    memset(reply, 0xEE, sizeof(reply));
    reply[kPrUserLoginSuccess] = 1;
    login_reply_character_list_failed(reply);
    uint32_t code;
    memcpy(&code, reply + kPrUserLoginCode, 4);
    CHECK(reply[kPrUserLoginSuccess] == 0 && code == 14 && reply[21] == 0xEE && reply[28] == 0xEE);
}

RC627_TEST(resultcodes_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, resultcodes EXE byte test skipped\n"); return; }
    using namespace stage3;
    // coupon mapper: cdecl, one argument read at [ebp+8], plain ret; default answer 1, 4 -> 5
    CHECK(site_is(kCouponResultMap) && exe_ret(0x59DAB3, 0));
    static const uint8_t four_to_five[] = {0xB0, 0x05, 0xEB, 0x02, 0xB0, 0x01};
    CHECK(exe_is(0x59DAAA, four_to_five));
    // character list: thiscall(conn, list) retn 4, list = PrUserLogin + 3Ch
    CHECK(site_is(kCharListArgs) && site_is(kCharListCall) && call_to(kCharListCall, kCharListLoad));
    CHECK(site_is(kCharListLoad) && exe_ret(0x567972, 4));
    static_assert(kPrUserLoginList == 0x3C, "list offset");
    // the execution inside the loader: thiscall(wrapper, 2 stack arguments) retn 8
    CHECK(site_is(kCharListExecCall) && call_to(kCharListExecCall, kDbExec) && site_is(kDbExec));
    static const uint8_t ret8[] = {0xC2, 0x08, 0x00};
    CHECK(exe_is(0x764BE1, ret8));
    // PrUserLogin failure sender 0x5565E0 writes +20 (u8) = 0 and +24 (u32) = code: `mov byte [eax+14h],0`
    // (any of eax / ecx / edx as the base register)
    std::vector<uint8_t> body;
    CHECK(rc627_test_exe_bytes(0x5565E0, 0xB8, body));
    bool found = false;
    for (size_t i = 0; i + 4 <= body.size(); i++)
        found = found || (body[i] == 0xC6 && (body[i + 1] & 0xFC) == 0x40 && body[i + 2] == 0x14 && body[i + 3] == 0x00);
    CHECK(found);
}

// ---- upgrade (arithmetic only) -----------------------------------------------------------------------------------
RC627_TEST(upgrade_arithmetic) {
    const UpgradeRange r = {10, 14};
    CHECK(upgrade_roll(r, 0) == 10 && upgrade_roll(r, 4) == 14 && upgrade_roll(r, 5) == 10 && upgrade_middle(r) == 12);
    const UpgradeRange same = {7, 7}, bad = {9, 3};
    CHECK(upgrade_roll(same, 12345) == 7 && upgrade_roll(bad, 12345) == 9 && upgrade_middle(bad) == 9);
    auto level_def = [](int level, UpgradeLevelDef* def) {
        if (level > 3) return false;
        for (int i = 0; i < kUpgradeStats; i++) def->stat[i] = UpgradeRange{(uint16_t)(level * 10), (uint16_t)(level * 10 + 4)};
        return true;
    };
    UpgradeTotals t;
    uint32_t next = 0;
    CHECK(upgrade_change_totals(3, level_def, [&]() { return next++; }, &t));
    // every value stays inside the sum of the ranges of the three levels
    for (int i = 0; i < kUpgradeStats; i++) CHECK(t.stat[i] >= 60 && t.stat[i] <= 72);
    CHECK(!upgrade_change_totals(4, level_def, [&]() { return 0u; }, &t));
    CHECK(upgrade_undo_totals(3, level_def, &t) && t.stat[0] == 12 + 22 && t.stat[7] == 34);
    CHECK(upgrade_undo_totals(1, level_def, &t) && t.stat[0] == 0);
    CHECK(!upgrade_undo_totals(0, level_def, &t) && !upgrade_undo_totals(5, level_def, &t));
}
