// rc627gs area "security": the decisions of h_security.cpp without the server (tests\gs_tests_security.cpp).
// Win32-free. Connection and packet objects come in as plain pointers; the server's functions as pointers.
//
// Rules (decision D6 of analysis-v2\60-server627-spec\decisions.md, recommended variant; the user has not ruled on
// D6, so these are the DLL's rules, not the original server's):
//   GM gate         a handler the 627 client only reaches from its cheat console (ScCheat 0xBE3F6D) runs only for an
//                   account with the GM bit, the same test the 580 PqCheatCode handler makes (AccountState & 0x20,
//                   connection +0xA64). Everyone else: the request is released, no answer.
//   deal password   PcDealPwdChange and the other deal password requests that name a character (+20; the list is in
//                   hook_table_security.h): it must be the session's own (+0xAA4), else the request is dropped.
//   auction owner   PqCancelAuctionEntry names the seller (+20) and PqBuyAuctionEntry the buyer (+32); the 580 handlers
//                   hand both to the procedures as @CharacterID / @BuyCharacterID. They must be the session's own
//                   character (round 8 sweep of handlers that trust an id of the request).
//   cheat SQL       PqCheatCode command 0x20 (the three `update CharacterState ...` texts sent through
//                   sp_executesql) is dropped even for a GM.
//   kick, then stop a handler that asks for the forced log-out and then goes on with the same request stops instead.
#pragma once
#include <cstdint>

namespace rc627 {
namespace gs {

const uintptr_t kSecAccountState = 0xA64;  // i16, connection
const uintptr_t kSecCharacter = 0xAA4;     // u32, connection (0x550CF0)
const uintptr_t kSecUserInfo = 0xAE0;      // holder, first dword = user info or null (0x5511E0)
const int16_t kSecGmBit = 0x20;
const uint16_t kCheatCommandSql = 0x20;
const uint32_t kAuditKeyXor = 0xA194DC68, kAuditKeyValue = 0x0DA35B98;  // key 0xAC3787F0
const int kLineStorageAccess = 12648, kLineChangeStoragePwd = 12667, kLineAuditReport = 164;
const uint32_t kBingoCards627 = 20;  // the 627 client's limit (580: 10)

inline uint32_t sec_u32(const void* object, uintptr_t offset) { return *(const uint32_t*)((const uint8_t*)object + offset); }
inline bool sec_is_gm(const void* conn) {
    return (*(const int16_t*)((const uint8_t*)conn + kSecAccountState) & kSecGmBit) != 0;
}
// deal password requests: the character of the request (+20) is the one this session plays
inline bool sec_deal_pwd_owner(const void* conn, const void* packet) {
    const uint32_t mine = sec_u32(conn, kSecCharacter);
    return mine != 0 && sec_u32(packet, 20) == mine;
}
// the character id at `offset` of the request is the one this session plays
inline bool sec_request_is_mine(const void* conn, const void* packet, uintptr_t offset) {
    const uint32_t mine = sec_u32(conn, kSecCharacter);
    return mine != 0 && sec_u32(packet, offset) == mine;
}
const uintptr_t kAuctionCancelSeller = 20;  // PqCancelAuctionEntry: u32 seller, u32 auction
const uintptr_t kAuctionBuyBuyer = 32;      // PqBuyAuctionEntry: ... u32 auction +28, u32 buyer +32, u32 car inventory +36
inline bool sec_cheat_is_sql(const void* packet) { return *(const uint16_t*)((const uint8_t*)packet + 20) == kCheatCommandSql; }
inline bool sec_audit_key_ok(const void* packet) { return (sec_u32(packet, 20) ^ kAuditKeyXor) == kAuditKeyValue; }
inline bool sec_has_user_info(const void* conn) { return sec_u32(conn, kSecUserInfo) != 0; }

// ---- what a hook does with a request ---------------------------------------------------------------------------------
enum SecAction {
    kSecRun = 0,   // the 580 handler runs
    kSecDrop,      // the request is released, nothing else
    kSecKick,      // forced log-out with the handler's own file / line, then the request is released
};
enum SecRule { kRuleGm = 0, kRuleDealPwd, kRuleCheatSql, kRuleNeedUserInfo, kRuleAuditKey, kRuleAuctionCancel, kRuleAuctionBuy };

inline SecAction sec_decide(SecRule rule, const void* conn, const void* packet) {
    switch (rule) {
        case kRuleGm: return sec_is_gm(conn) ? kSecRun : kSecDrop;
        case kRuleDealPwd: return sec_deal_pwd_owner(conn, packet) ? kSecRun : kSecDrop;
        case kRuleCheatSql: return sec_is_gm(conn) && sec_cheat_is_sql(packet) ? kSecDrop : kSecRun;
        case kRuleNeedUserInfo: return sec_has_user_info(conn) ? kSecRun : kSecKick;
        case kRuleAuditKey: return sec_audit_key_ok(packet) ? kSecRun : kSecKick;
        case kRuleAuctionCancel: return sec_request_is_mine(conn, packet, kAuctionCancelSeller) ? kSecRun : kSecDrop;
        case kRuleAuctionBuy: return sec_request_is_mine(conn, packet, kAuctionBuyBuyer) ? kSecRun : kSecDrop;
    }
    return kSecRun;
}

struct SecFns {
    int(__fastcall* release)(void* packet, void* edx);                                   // 0x401CE0
    int(__fastcall* kick)(void* conn, void* edx, const wchar_t* file, int line);          // 0x5A8960
};

// The body of every handler hook. `original()` runs the 580 handler (which releases the request itself).
// A null request goes to the handler untouched (it tests for null where it matters).
template <class Call>
int sec_handle(SecRule rule, void* conn, void* packet, const SecFns& fns, const wchar_t* file, int line,
               SecAction* done, Call original) {
    const SecAction action = packet ? sec_decide(rule, conn, packet) : kSecRun;
    if (done) *done = action;
    if (action == kSecRun) return original();
    if (action == kSecKick) fns.kick(conn, nullptr, file, line);
    fns.release(packet, nullptr);
    return 0;
}

}  // namespace gs
}  // namespace rc627
