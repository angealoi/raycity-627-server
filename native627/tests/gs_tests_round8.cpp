// Round 8 fixes (specs-20261125\native-round8-fixes.md): the deal password family behind the owner gate (area
// "security") and the use of the legend skills 707 / 708 + the skill class lookup (area "skillparam"). The rules and
// the bytes of the original EXE the patches rely on.
#include "../src/gs/hook_table_security.h"
#include "../src/gs/hook_table_skillparam.h"
#include "../src/gs/wire_security.h"
#include "../src/gs/wire_skillparam.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

RC627_TEST(round8_legend_use_branch) {
    // 707 = the branch of 702, 708 = the branch of 703; every other id is itself
    CHECK(legend_use_branch(707) == 702 && legend_use_branch(708) == 703);
    for (uint32_t id = 0; id < 0x10000; id++)
        if (id != 707 && id != 708) CHECK(legend_use_branch(id) == id);
    CHECK(kSkillUseSwitchBase == 501);
    // what the switch sees: 707 / 708 land on the entries of 702 / 703 (index 201 / 202), inside the 206 entry table
    CHECK(legend_use_branch(707) - kSkillUseSwitchBase == 201 && legend_use_branch(708) - kSkillUseSwitchBase == 202);
}

RC627_TEST(round8_deal_pwd_rule) {
    // the rule the nine added gates share with PcDealPwdChange
    uint8_t conn[0x1200] = {}, packet[64] = {};
    const uint32_t mine = 12579, other = 12585;
    memcpy(conn + kSecCharacter, &mine, 4);
    memcpy(packet + 20, &mine, 4);
    CHECK(sec_decide(kRuleDealPwd, conn, packet) == kSecRun);
    memcpy(packet + 20, &other, 4);  // the request of the live test: 12579's connection names 12585
    CHECK(sec_decide(kRuleDealPwd, conn, packet) == kSecDrop);
}

RC627_TEST(round8_auction_owner_rule) {
    uint8_t conn[0x1200] = {}, packet[64] = {};
    const uint32_t mine = 12579, other = 12585;
    memcpy(conn + kSecCharacter, &mine, 4);
    // cancel: the seller at +20
    memcpy(packet + 20, &mine, 4);
    CHECK(sec_decide(kRuleAuctionCancel, conn, packet) == kSecRun);
    memcpy(packet + 20, &other, 4);
    CHECK(sec_decide(kRuleAuctionCancel, conn, packet) == kSecDrop);
    // buy: the seller at +20 is somebody else, the buyer at +32 must be this session
    CHECK(sec_decide(kRuleAuctionBuy, conn, packet) == kSecDrop);  // +32 still 0
    memcpy(packet + 32, &mine, 4);
    CHECK(sec_decide(kRuleAuctionBuy, conn, packet) == kSecRun);
    memcpy(packet + 32, &other, 4);
    CHECK(sec_decide(kRuleAuctionBuy, conn, packet) == kSecDrop);
    // no character selected
    memset(conn, 0, sizeof(conn));
    memset(packet, 0, sizeof(packet));
    CHECK(sec_decide(kRuleAuctionCancel, conn, packet) == kSecDrop && sec_decide(kRuleAuctionBuy, conn, packet) == kSecDrop);
    CHECK(kAuctionCancelSeller == 20 && kAuctionBuyBuyer == 32);
}

RC627_TEST(round8_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, round 8 EXE byte test skipped\n"); return; }
    using namespace stage3;
    // ---- deal password handlers: prologue, `ret 4` at the function's end, one reference (their registration)
    static const struct { const Site* site; uint32_t ret; } handlers[] = {
        {&kDealPwdChkSettingHandler, 0x5B129C},     {&kDealPwdCreateHandler, 0x5B13C7},
        {&kDealPwdVerifyHandler, 0x5B1631},         {&kDealPwdVerifyToChangeHandler, 0x5B196F},
        {&kDealPwdReleaseHandler, 0x5B1E52},        {&kDealPwdUnLockHandler, 0x5B2014},
        {&kDealPwdCpQueryHandler, 0x5B22D1},        {&kDealPwdCpSendAuthcodeHandler, 0x5B2BC7},
        {&kDealPwdCpVerifyAuthcodeHandler, 0x5B2EC8}, {&kAuctionCancelHandler, 0x5A2684},
    };
    for (const auto& h : handlers) {
        CHECK(exe_is((uint32_t)h.site->addr, h.site->bytes, h.site->len));
        CHECK(exe_ret(h.ret, 4));
        CHECK(exe_dword_count((uint32_t)h.site->addr) == 1);
        // right behind the prologue (with an optional `push esi`) the handler stores ecx = the connection
        std::vector<uint8_t> b;
        CHECK(rc627_test_exe_bytes((uint32_t)(h.site->addr + h.site->len), 2, b) &&
              (b[0] == 0x89 || (b[0] == 0x56 && b[1] == 0x89)));
    }
    // PqBuyAuctionEntry: 8 displaced bytes, then `call __chkstk` (not displaced); ret 4; one reference
    static const uint8_t buy_chkstk[] = {0xE8, 0xE3, 0x36, 0x19, 0x00};
    CHECK(exe_is((uint32_t)kAuctionBuyHandler.addr, kAuctionBuyHandler.bytes, kAuctionBuyHandler.len));
    CHECK(exe_is(0x59FCD8, buy_chkstk) && 0x59FCD8 + 5 + 0x1936E3 == 0x7333C0);
    static const uint8_t ret4[] = {0xC2, 0x04, 0x00};
    CHECK(exe_is(0x5A2439, ret4) && exe_dword_count((uint32_t)kAuctionBuyHandler.addr) == 1);
    // PcDealPwdCreate reads the character of the request: mov edx,[ecx+14h] ... push edx ... call 0x5B3DF0
    static const uint8_t create_cid[] = {0x8B, 0x51, 0x14};
    std::vector<uint8_t> body;
    CHECK(rc627_test_exe_bytes(0x5B12A0, 0x12A, body));
    bool reads_plus20 = false;
    for (size_t i = 0; i + 3 <= body.size(); i++)
        if (memcmp(body.data() + i, create_cid, 3) == 0 || (body[i] == 0x8B && (body[i + 1] & 0xC7) == 0x40 && body[i + 2] == 0x14))
            reads_plus20 = true;
    CHECK(reads_plus20);

    // ---- PqUseSkill: the instruction that is replaced, the bound, the tables
    CHECK(exe_is((uint32_t)kSkillUseSwitchSub.addr, kSkillUseSwitchSub.bytes, kSkillUseSwitchSub.len));
    CHECK(exe_is((uint32_t)kSkillUseSwitchBound.addr, kSkillUseSwitchBound.bytes, kSkillUseSwitchBound.len));
    CHECK(exe_is((uint32_t)kSkillUseSwitchIndexTail.addr, kSkillUseSwitchIndexTail.bytes, kSkillUseSwitchIndexTail.len));
    // in front of it: mov ecx,[ebp-30Ch] (ecx = the skill id); behind the bound: mov edx,[ebp-30Ch] / movzx eax,
    // byte [edx+656470h] / jmp [eax*4+656460h]
    static const uint8_t load[] = {0x8B, 0x8D, 0xF4, 0xFC, 0xFF, 0xFF};
    static const uint8_t dispatch[] = {0x8B, 0x95, 0xF4, 0xFC, 0xFF, 0xFF, 0x0F, 0xB6, 0x82, 0x70, 0x64, 0x65, 0x00,
                                       0xFF, 0x24, 0x85, 0x60, 0x64, 0x65, 0x00};
    CHECK(exe_is(0x655E1E, load) && exe_is(0x655E40, dispatch));
    // jump table: 0 = 501..510 / 705, 1 = 701 / 706, 2 = 702..704, 3 = default (PrUseSkill result 1)
    CHECK(exe_slot(0x656460, 0x655E54) && exe_slot(0x656464, 0x655E58) && exe_slot(0x656468, 0x65618C) &&
          exe_slot(0x65646C, 0x656361));
    std::vector<uint8_t> index;
    CHECK(rc627_test_exe_bytes(0x656470, 206, index));
    if (index.size() == 206) {
        bool ok = true;
        for (int id = 501; id <= 706; id++) {
            const int want = id <= 510 || id == 705 ? 0 : id == 701 || id == 706 ? 1 : id >= 702 && id <= 704 ? 2 : 3;
            ok = ok && index[id - 501] == want;
        }
        CHECK(ok);
        // the entries the aliases use
        CHECK(index[legend_use_branch(707) - 501] == 2 && index[legend_use_branch(708) - 501] == 2);
    }
    CHECK(exe_ret(0x65645A, 4));  // the handler itself: thiscall, one argument

    // ---- skill class lookup: entry, the int 3 of the "unknown id" tail, plain `ret` (cdecl), its two callers
    CHECK(exe_is((uint32_t)kSkillClassEntry.addr, kSkillClassEntry.bytes, kSkillClassEntry.len));
    CHECK(exe_is((uint32_t)kSkillClassUnknown.addr, kSkillClassUnknown.bytes, kSkillClassUnknown.len));
    CHECK(kSkillClassUnknown.bytes[9] == 0xCC && kSkillClassUnknown.addr + 9 == 0x4A9124);
    CHECK(kSkillClassUnknown.addr + kSkillClassUnknown.len == 0x4A912B);  // the function ends with this tail
    static const uint8_t call_unuse[] = {0xE8, 0x1B, 0x29, 0xE5, 0xFF, 0x83, 0xC4, 0x04};  // call 0x4A8EF0 / add esp,4
    CHECK(exe_is(0x6565D0, call_unuse) && 0x6565D0 + 5 + (int32_t)0xFFE5291B == 0x4A8EF0);
    std::vector<uint8_t> b;
    int32_t rel = 0;
    CHECK(rc627_test_exe_bytes(0x657B0C, 8, b) && b[0] == 0xE8 && b[5] == 0x83 && b[6] == 0xC4 && b[7] == 0x04);
    if (b.size() == 8) memcpy(&rel, b.data() + 1, 4);
    CHECK(0x657B0C + 5 + rel == 0x4A8EF0);
}
