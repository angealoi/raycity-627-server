// Area "security" (patch list G01, G07, G08, G10..G15, G17, I12) and the receive side of DestinationItem (area
// "quest"): the rules of wire_security.h, the body of the handler hooks with fake server functions, and the bytes of
// the original EXE the hooks rely on (conventions, the single reference of every handler, the fields the rules read).
#include "../src/gs/hook_table_core.h"
#include "../src/gs/hook_table_quest.h"
#include "../src/gs/hook_table_s4.h"
#include "../src/gs/hook_table_security.h"
#include "../src/gs/wire_quest.h"
#include "../src/gs/wire_security.h"
#include <wchar.h>

#include "gs_tests_stage3.h"

using namespace rc627::gs;

namespace {
bool site_is(const Site& s) { return stage3::exe_is((uint32_t)s.addr, s.bytes, s.len); }

struct FakeConn {
    uint8_t bytes[0x1200];
    FakeConn() { memset(bytes, 0, sizeof(bytes)); }
    void state(int16_t v) { memcpy(bytes + kSecAccountState, &v, 2); }
    void character(uint32_t v) { memcpy(bytes + kSecCharacter, &v, 4); }
    void user_info(uint32_t v) { memcpy(bytes + kSecUserInfo, &v, 4); }
};
struct FakePacket {
    uint8_t bytes[64];
    FakePacket() { memset(bytes, 0, sizeof(bytes)); }
    void u32(int off, uint32_t v) { memcpy(bytes + off, &v, 4); }
    void u16(int off, uint16_t v) { memcpy(bytes + off, &v, 2); }
};

int g_released, g_kicked, g_kick_line, g_ran;
void* g_released_packet;
const wchar_t* g_kick_file;
int __fastcall fake_release(void* packet, void*) { g_released++; g_released_packet = packet; return 0; }
int __fastcall fake_kick(void*, void*, const wchar_t* file, int line) { g_kicked++; g_kick_file = file; g_kick_line = line; return 0; }
const SecFns kFns = {fake_release, fake_kick};
void clear() { g_released = g_kicked = g_kick_line = g_ran = 0; g_released_packet = nullptr; g_kick_file = nullptr; }
int run(SecRule rule, FakeConn& c, FakePacket* p, SecAction* done, const wchar_t* file = L"f", int line = 7) {
    clear();
    return sec_handle(rule, c.bytes, p ? p->bytes : nullptr, kFns, file, line, done, [&]() { g_ran++; return 1234; });
}
}  // namespace

RC627_TEST(security_gm_gate) {
    FakeConn c;
    FakePacket p;
    SecAction done;
    // no GM bit: released once, handler not run, no kick
    for (int16_t state : {(int16_t)0, (int16_t)1, (int16_t)0x1F, (int16_t)0x40, (int16_t)0xFFDF}) {
        c.state(state);
        CHECK(run(kRuleGm, c, &p, &done) == 0 && done == kSecDrop);
        CHECK(g_ran == 0 && g_released == 1 && g_released_packet == p.bytes && g_kicked == 0);
    }
    // GM bit (alone or with others, as the 580 `and ecx,20h` test): the handler runs and does its own release
    for (int16_t state : {(int16_t)0x20, (int16_t)0x21, (int16_t)0xFF, (int16_t)0xFFFF}) {
        c.state(state);
        CHECK(run(kRuleGm, c, &p, &done) == 1234 && done == kSecRun);
        CHECK(g_ran == 1 && g_released == 0 && g_kicked == 0);
    }
    // a null request is the handler's business
    c.state(0);
    CHECK(run(kRuleGm, c, nullptr, &done) == 1234 && g_ran == 1 && g_released == 0);
}

RC627_TEST(security_deal_pwd_owner) {
    FakeConn c;
    FakePacket p;
    SecAction done;
    c.character(11204);
    p.u32(20, 11204);
    CHECK(run(kRuleDealPwd, c, &p, &done) == 1234 && done == kSecRun && g_released == 0);
    p.u32(20, 11205);  // somebody else's character
    CHECK(run(kRuleDealPwd, c, &p, &done) == 0 && done == kSecDrop && g_ran == 0 && g_released == 1 && g_kicked == 0);
    c.state(0x20);     // the GM bit does not widen it
    CHECK(run(kRuleDealPwd, c, &p, &done) == 0 && done == kSecDrop);
    c.character(0);    // no character selected: nothing may be changed, also not "character 0"
    p.u32(20, 0);
    CHECK(run(kRuleDealPwd, c, &p, &done) == 0 && done == kSecDrop);
}

RC627_TEST(security_cheat_sql) {
    FakeConn c;
    FakePacket p;
    SecAction done;
    c.state(0x20);
    for (int command = 0; command <= 0x35; command++) {
        p.u16(20, (uint16_t)command);
        run(kRuleCheatSql, c, &p, &done);
        CHECK(done == (command == 0x20 ? kSecDrop : kSecRun) && g_ran == (command == 0x20 ? 0 : 1));
        CHECK(g_released == (command == 0x20 ? 1 : 0));
    }
    // without the GM bit the 580 handler itself drops everything: it runs, the DLL adds nothing
    c.state(0);
    p.u16(20, 0x20);
    CHECK(run(kRuleCheatSql, c, &p, &done) == 1234 && done == kSecRun && g_released == 0);
}

RC627_TEST(security_kick_then_stop) {
    FakeConn c;
    FakePacket p;
    SecAction done;
    // storage handlers: no user info -> the forced log-out with the handler's own file / line, request released,
    // handler not run (580: the handler went on and read user info +24 through the null pointer)
    CHECK(run(kRuleNeedUserInfo, c, &p, &done, L"file", kLineStorageAccess) == 0 && done == kSecKick);
    CHECK(g_kicked == 1 && g_kick_line == 12648 && g_kick_file && wcscmp(g_kick_file, L"file") == 0);
    CHECK(g_ran == 0 && g_released == 1);
    c.user_info(0x12345678);
    CHECK(run(kRuleNeedUserInfo, c, &p, &done) == 1234 && done == kSecRun && g_kicked == 0 && g_released == 0);
    // audit report: the key 0xAC3787F0
    p.u32(20, 0xAC3787F0);
    CHECK(sec_audit_key_ok(p.bytes));
    CHECK(run(kRuleAuditKey, c, &p, &done) == 1234 && done == kSecRun && g_kicked == 0);
    for (uint32_t key : {0u, 0xAC3787F1u, 0x0DA35B98u, 0xA194DC68u}) {
        p.u32(20, key);
        CHECK(run(kRuleAuditKey, c, &p, &done, L"audit", kLineAuditReport) == 0 && done == kSecKick);
        CHECK(g_kicked == 1 && g_kick_line == 164 && g_ran == 0 && g_released == 1);
    }
}

// ---- DestinationItem received from a client (area "quest") ------------------------------------------------------------
namespace {
struct TailReader {
    void** vt;
    const uint8_t* cursor;
    const uint8_t* end;
};
int g_tail_reads;
void* __fastcall tail_rd16(TailReader* r, void*, void* dst) { memcpy(dst, r->cursor, 2); r->cursor += 2; g_tail_reads++; return r; }
char __fastcall tail_can(TailReader* r, void*, int n) { return r->cursor <= r->end && r->end - r->cursor >= n; }
void* g_tail_vt[7] = {0, 0, 0, (void*)tail_rd16, 0, 0, (void*)tail_can};
}  // namespace

RC627_TEST(destination_item_read_tail) {
    const uint8_t body[4] = {0x34, 0x12, 0xAA, 0xBB};
    TailReader r = {g_tail_vt, body, body + 4};
    struct { void* pad[4]; void* reader; } ser = {{}, &r};
    g_tail_reads = 0;
    // client connection, the class itself: exactly one u16 read
    CHECK(read_destination_item_tail(&ser, true, kDestinationItemVtbl) && r.cursor == body + 2 && g_tail_reads == 1);
    // other connections and other classes: untouched
    CHECK(!read_destination_item_tail(&ser, false, kDestinationItemVtbl) && r.cursor == body + 2);
    CHECK(!read_destination_item_tail(&ser, true, kDestinationItemVtbl + 0x40) && r.cursor == body + 2);
    // fewer than 2 bytes left (a 580-shaped body): nothing read
    r.cursor = body + 3;
    CHECK(!read_destination_item_tail(&ser, true, kDestinationItemVtbl) && r.cursor == body + 3);
    r.cursor = body + 4;
    CHECK(!read_destination_item_tail(&ser, true, kDestinationItemVtbl) && r.cursor == body + 4 && g_tail_reads == 1);
    CHECK(kDestinationItemKrTail == 2);
}

// ---- the original EXE --------------------------------------------------------------------------------------------------
RC627_TEST(security_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, security EXE byte test skipped\n"); return; }
    using namespace stage3;
    // every detoured handler: prologue, `ret 4` (thiscall, one stack argument), exactly one reference in the file
    // (the `push handler` of its registration)
    static const struct { const Site* site; uint32_t ret; } handlers[] = {
        {&kUserKickHandler, 0x59A3E7},       {&kCheatUnlockHandler, 0x5B31B1},        {&kCheatReleaseHandler, 0x5B3233},
        {&kCheatReleaseCpHandler, 0x5B3313}, {&kCheatLockedDurationHandler, 0x5B33AF}, {&kCheatSendEmailHandler, 0x5B3633},
        {&kMakeNpcDialogHandler, 0x5A7FB3},  {&kDealPwdChangeHandler, 0x5B1BB3},      {&kStorageAccessHandler, 0x59B3FA},
        {&kChangeStoragePwdHandler, 0x59B881}, {&kAuditReportHandler, 0x5E54DD},
    };
    for (const auto& h : handlers) {
        CHECK(site_is(*h.site));
        CHECK(exe_ret(h.ret, 4));
        CHECK(exe_dword_count((uint32_t)h.site->addr) == 1);
    }
    // PqCheatCode: its end is `pop edi / pop esi / pop ebx / mov esp,ebp / pop ebp / ret 4`; the 8 displaced bytes stop
    // in front of `call __chkstk` (E8), which the trampoline must not contain
    static const uint8_t cheat_end[] = {0x5F, 0x5E, 0x5B, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00};
    static const uint8_t chkstk[] = {0xE8, 0x13, 0x51, 0x1A, 0x00};
    CHECK(site_is(kCheatCodeHandler) && exe_is(0x598051, cheat_end) && exe_is(0x58E2A8, chkstk));
    CHECK(exe_dword_count((uint32_t)kCheatCodeHandler.addr) == 1);
    // the GM test the gate copies, and what the 580 handler does without the bit: release (call 0x401CE0), leave
    CHECK(site_is(kCheatCodeGmTest));
    static const uint8_t no_gm[] = {0x83, 0x7D, 0x08, 0x00, 0x74, 0x14, 0x8B, 0x55, 0x08};
    static const uint8_t no_gm_release[] = {0xE8, 0xF4, 0x39, 0xE7, 0xFF, 0xE9, 0x60, 0x9D, 0x00, 0x00};
    CHECK(exe_is(0x58E2D2, no_gm) && exe_is(0x58E2E7, no_gm_release));
    CHECK(0x58E2E7 + 5 + (int32_t)0xFFE739F4 == (int32_t)kReleasePacket.addr && 0x58E2EC + 5 + 0x9D60 == 0x598051);
    CHECK(site_is(kReleasePacket) && site_is(kForcedLogOut) && exe_ret(0x5A8EC9, 8));
    // fields: character id getter, user info holder
    CHECK(site_is(kConnCharacterGetter) && site_is(kUserInfoHolder));
    // G10: the flag's writer and its only reader; 0x96BD4C occurs exactly twice in the file
    CHECK(site_is(kQuestDeadFlagWrite) && site_is(kQuestDeadFlagRead) && site_is(kQuestDeadLeakSize));
    CHECK(exe_dword_count(0x96BD4C) == 2);
    // G17: the three kick sequences, and the file names they push
    CHECK(site_is(kStorageAccessKick) && site_is(kChangeStoragePwdKick) && site_is(kAuditReportKick) && site_is(kAuditReportKey));
    std::vector<uint8_t> b;
    static const wchar_t ctc[] = L"ClientTcpCommunicator.cpp", audit[] = L"CTC_Audit.Cpp";
    CHECK(rc627_test_exe_bytes(0x8EADA8, 200, b) && wcsstr((const wchar_t*)b.data(), ctc) != nullptr);
    CHECK(rc627_test_exe_bytes(0x8F4B08, 160, b) && wcsstr((const wchar_t*)b.data(), audit) != nullptr);
    // PqUseClassRacePointItem needs no patch: each forced log-out (15774, 15775, 15776, 15781) is followed by a
    // jump to the function's end 0x5AF32A
    static const struct { uint32_t push_line; uint32_t jmp; } race_point[] = {
        {0x5AEEAE, 0x5AEEF7}, {0x5AEF0B, 0x5AEF54}, {0x5AEF64, 0x5AEFAD}, {0x5AEFE0, 0x5AF043}};
    for (const auto& s : race_point) {
        CHECK(rc627_test_exe_bytes(s.push_line, 1, b) && b[0] == 0x68);
        int32_t rel = 0;
        CHECK(rc627_test_exe_bytes(s.jmp, 5, b) && b[0] == 0xE9);
        memcpy(&rel, b.data() + 1, 4);
        CHECK(s.jmp + 5 + rel == 0x5AF32A);
    }
    CHECK(exe_ret(0x5AF32D, 4));
    // G01
    CHECK(site_is(kBingoCardLimit));
    // G07 / G08: both readers end with ret 4; the detoured loads and what follows them
    CHECK(site_is(kMovCarRead) && site_is(kMovCarIndex) && site_is(kMovCarSlotAddress) && site_is(kMovCarExit));
    CHECK(site_is(kCarRead) && site_is(kCarRunZero) && site_is(kCarRunZeroStore) && site_is(kCarRunValue) &&
          site_is(kCarRunValueStore) && site_is(kCarRunExit));
    CHECK(exe_ret(0x4565B9, 4) && exe_ret(0x456F24, 4));
    // DestinationItem reader: slot 1 of the vftable, ret 4, one reference
    CHECK(site_is(kDestinationItemRead) && site_is(kDestinationItemReadEnd) && site_is(kDestinationItemReadSlot));
    CHECK(exe_ret(0x775A23, 4) && exe_dword_count((uint32_t)kDestinationItemRead.addr) == 1);
    CHECK(exe_rtti_name((uint32_t)kDestinationItemVtbl).find("DestinationItem") != std::string::npos);
    // the stream class: vtable 0x9060D0 slot 3 = u16 reader 0x743FA0, slot 6 = can read 0x744040 (ret 4, result al)
    CHECK(exe_slot(0x9060D0 + 12, 0x743FA0) && exe_slot(0x9060D0 + 24, 0x744040) && exe_ret(0x74407E, 4));
}
