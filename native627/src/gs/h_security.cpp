// rc627gs area "security" (patch list G01, G07, G08, G10..G15, G17, I12; decision D6, recommended variant).
// The rules are in wire_security.h; none of this has a JS prototype and none has been run against a live client.
//
//   quest_dead_flag   G10  PqQuestDead 0x55B1F0: `mov byte [0x96BD4C],1` stores 0. The flag made every later session
//                          end allocate 40 MB that is never freed (0x5527B5..). The PrQuestDead answer is unchanged.
//   gm_gate           G11  PqUserKick 0x599FD0
//                     G12  PcCheatUnlock 0x5B3140, PcCheatRelease 0x5B31C0, PcCheatReleaseUnlockwithCP 0x5B3240,
//                          PcCheatChangeLockedDuration 0x5B3320, PcCheatSendEmail 0x5B33C0
//                     G13  PcMakeGeQuestNpcDialog 0x5A7F60
//                          detoured: without the GM bit (AccountState & 0x20, the test of the PqCheatCode handler)
//                          the request is released and nothing else happens. The 627 client builds all seven only in
//                          its cheat console (ScCheat 0xBE3F6D), so a normal session never sends them.
//   deal_pwd_owner    G15  PcDealPwdChange 0x5B1980 detoured: +20 must be the session's character, else dropped.
//                          Round 8 (PcDealPwdCreate made a row for another character, seen live): the same gate on
//                          the other handlers of the family that use the request's character: PqChkDealPwdforSetting
//                          0x5B0FD0, PcDealPwdCreate 0x5B12A0, PrDealPwdVerify 0x5B13D0, PqDealPwdVerifytoChange
//                          0x5B1640, PqDealPwdRelease 0x5B1BC0, PqDealPwdUnLock 0x5B1E60, PqDealPwdCpQuery 0x5B2020,
//                          PcDealPwdCpSendAuthcode 0x5B22E0, PqDealPwdCpVerifyAuthcode 0x5B2BD0. The 627 client fills
//                          +20 of all of them with the same value (client 0x4A4B4C(dword_118E8D8 + 12)).
//   auction_owner     round 8 sweep: PqCancelAuctionEntry 0x5A2440 (+20 = seller) and PqBuyAuctionEntry 0x59FCD0
//                          (+32 = buyer) detoured: the id must be the session's character, else dropped. The 627 client
//                          sends its own id in both (cancel: the seller of its own listing; buy: client 0x9F7057).
//   cheat_sql         I12  PqCheatCode 0x58E2A0 detoured: command 0x20 of a GM is dropped (no PrCheatCode answer).
//   logout_return     G17  PqStorageAccess 0x59B190 / PqChangeStoragePwd 0x59B400 (no user info) and
//                          PqGetAuditReport 0x5E5300 (wrong key) detoured: the handler's own forced log-out
//                          (same file and line) is made by the DLL and the handler body does not run.
//                          PqUseClassRacePointItem 0x5AEDA0 needs nothing: each of its forced log-outs is followed
//                          by `jmp 0x5AF32A` (the function's end), read from the bytes.
//   bingo_limit       G01  PqUseBingoCardItem: cmp edx,0Ah -> cmp edx,14h (20 cards, the 627 client's limit)
//   decode_guard      G07 / G08  OcParamCar 0x456BB0 / OcParamMovCar 0x4563E0 readers: a run past 126 dwords or a
//                          slot index >= 42 ends the read (same three mid-function detours as rc627ta / rc627ra).
// Not changed on purpose: PqServerRelay 0x5992E0 (G14; the 627 client's P2P code sends it, the sender id is set by
// the server) and the four relays of G16.
#include <cstring>

#include "../common/log.h"
#include "gs.h"
#include "hook_table_core.h"
#include "hook_table_s4.h"
#include "hook_table_security.h"
#include "wire_security.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Handler)(void* conn, void* edx, void* packet);

struct Gate {
    const Site* site;
    const char* packet_name;
    SecRule rule;
    const Site* kick_site;  // the handler's own `push line / push file / mov ecx / call 0x5A8960`, or null
    int kick_push_at;       // offset of the `push line` inside kick_site
    int line;
    Handler original;
    volatile LONG count;
};

Gate g_gates[] = {
    {&kUserKickHandler, "PqUserKick", kRuleGm, nullptr, 0, 0, nullptr, 0},
    {&kCheatUnlockHandler, "PcCheatUnlock", kRuleGm, nullptr, 0, 0, nullptr, 0},
    {&kCheatReleaseHandler, "PcCheatRelease", kRuleGm, nullptr, 0, 0, nullptr, 0},
    {&kCheatReleaseCpHandler, "PcCheatReleaseUnlockwithCP", kRuleGm, nullptr, 0, 0, nullptr, 0},
    {&kCheatLockedDurationHandler, "PcCheatChangeLockedDuration", kRuleGm, nullptr, 0, 0, nullptr, 0},
    {&kCheatSendEmailHandler, "PcCheatSendEmail", kRuleGm, nullptr, 0, 0, nullptr, 0},
    {&kMakeNpcDialogHandler, "PcMakeGeQuestNpcDialog", kRuleGm, nullptr, 0, 0, nullptr, 0},
    {&kDealPwdChangeHandler, "PcDealPwdChange", kRuleDealPwd, nullptr, 0, 0, nullptr, 0},
    {&kCheatCodeHandler, "PqCheatCode", kRuleCheatSql, nullptr, 0, 0, nullptr, 0},
    {&kStorageAccessHandler, "PqStorageAccess", kRuleNeedUserInfo, &kStorageAccessKick, 2, kLineStorageAccess, nullptr, 0},
    {&kChangeStoragePwdHandler, "PqChangeStoragePwd", kRuleNeedUserInfo, &kChangeStoragePwdKick, 2, kLineChangeStoragePwd, nullptr, 0},
    {&kAuditReportHandler, "PqGetAuditReport", kRuleAuditKey, &kAuditReportKick, 2, kLineAuditReport, nullptr, 0},
    {&kDealPwdChkSettingHandler, "PqChkDealPwdforSetting", kRuleDealPwd, nullptr, 0, 0, nullptr, 0},
    {&kDealPwdCreateHandler, "PcDealPwdCreate", kRuleDealPwd, nullptr, 0, 0, nullptr, 0},
    {&kDealPwdVerifyHandler, "PrDealPwdVerify", kRuleDealPwd, nullptr, 0, 0, nullptr, 0},
    {&kDealPwdVerifyToChangeHandler, "PqDealPwdVerifytoChange", kRuleDealPwd, nullptr, 0, 0, nullptr, 0},
    {&kDealPwdReleaseHandler, "PqDealPwdRelease", kRuleDealPwd, nullptr, 0, 0, nullptr, 0},
    {&kDealPwdUnLockHandler, "PqDealPwdUnLock", kRuleDealPwd, nullptr, 0, 0, nullptr, 0},
    {&kDealPwdCpQueryHandler, "PqDealPwdCpQuery", kRuleDealPwd, nullptr, 0, 0, nullptr, 0},
    {&kDealPwdCpSendAuthcodeHandler, "PcDealPwdCpSendAuthcode", kRuleDealPwd, nullptr, 0, 0, nullptr, 0},
    {&kDealPwdCpVerifyAuthcodeHandler, "PqDealPwdCpVerifyAuthcode", kRuleDealPwd, nullptr, 0, 0, nullptr, 0},
    {&kAuctionCancelHandler, "PqCancelAuctionEntry", kRuleAuctionCancel, nullptr, 0, 0, nullptr, 0},
    {&kAuctionBuyHandler, "PqBuyAuctionEntry", kRuleAuctionBuy, nullptr, 0, 0, nullptr, 0},
};
enum {
    kGateUserKick = 0, kGateFirstGm = 0, kGateLastGm = 6, kGateDealPwd = 7, kGateCheatCode = 8, kGateFirstKick = 9,
    kGateLastKick = 11, kGateFirstDealPwdFamily = 12, kGateLastDealPwdFamily = 20, kGateFirstAuction = 21,
    kGateLastAuction = 22
};

// `push imm32 (line) / push imm32 (file)` of the handler's own forced log-out
const wchar_t* kick_file(const Gate& g) {
    return g.kick_site ? (const wchar_t*)(uintptr_t) * (const uint32_t*)(g.kick_site->bytes + g.kick_push_at + 6) : nullptr;
}

int run_gate(Gate& g, void* conn, void* packet) {
    const SecFns fns = {(int(__fastcall*)(void*, void*))kReleasePacket.addr,
                        (int(__fastcall*)(void*, void*, const wchar_t*, int))kForcedLogOut.addr};
    // read before the handler (or the release) lets go of the request
    const uint32_t first = packet ? sec_u32(packet, 20) : 0;
    const uint32_t buyer = packet && g.rule == kRuleAuctionBuy ? sec_u32(packet, kAuctionBuyBuyer) : 0;
    SecAction done = kSecRun;
    const int result = sec_handle(g.rule, conn, packet, fns, kick_file(g), g.line, &done,
                                  [&]() { return g.original(conn, nullptr, packet); });
    if (done != kSecRun) {
        const LONG n = InterlockedIncrement(&g.count);
        if (n <= 5 || n % 1000 == 0)
            log_printf("security: %s #%ld %s (network id %u, character %u, account state 0x%04X, request id = 0x%08X)",
                       g.packet_name, n, done == kSecKick ? "forced log-out, handler not run" : "dropped",
                       (unsigned)sec_u32(conn, kConnNetworkId), (unsigned)sec_u32(conn, kSecCharacter),
                       (unsigned)*(const uint16_t*)((const uint8_t*)conn + kSecAccountState),
                       (unsigned)(g.rule == kRuleAuctionBuy ? buyer : first));
    }
    return result;
}

template <int N>
int __fastcall gate_hook(void* conn, void*, void* packet) {
    return run_gate(g_gates[N], conn, packet);
}
const Handler kGateHooks[] = {gate_hook<0>, gate_hook<1>, gate_hook<2>, gate_hook<3>, gate_hook<4>, gate_hook<5>,
                              gate_hook<6>, gate_hook<7>, gate_hook<8>, gate_hook<9>, gate_hook<10>, gate_hook<11>,
                              gate_hook<12>, gate_hook<13>, gate_hook<14>, gate_hook<15>, gate_hook<16>, gate_hook<17>,
                              gate_hook<18>, gate_hook<19>, gate_hook<20>, gate_hook<21>, gate_hook<22>};
static_assert(sizeof(kGateHooks) / sizeof(kGateHooks[0]) == sizeof(g_gates) / sizeof(g_gates[0]), "one hook per gate");

bool install_gates(int first, int last) {
    bool ok = true;
    for (int i = first; i <= last; i++) {
        Gate& g = g_gates[i];
        if (g.kick_site) {
            // the line the DLL passes is the line the handler pushes, and the call goes to the forced log-out
            const uint8_t* b = g.kick_site->bytes + g.kick_push_at;
            int32_t rel;
            memcpy(&rel, g.kick_site->bytes + g.kick_site->len - 4, 4);
            if (b[0] != 0x68 || *(const int32_t*)(b + 1) != g.line || b[5] != 0x68 ||
                g.kick_site->bytes[g.kick_site->len - 5] != 0xE8 ||
                g.kick_site->addr + g.kick_site->len + rel != kForcedLogOut.addr) {
                log_printf("security: %s does not list `push %d / push file / call 0x%08X`", g.kick_site->name, g.line,
                           (unsigned)kForcedLogOut.addr);
                ok = false;
                continue;
            }
            if (!expect(*g.kick_site)) {
                ok = false;
                continue;
            }
        }
        ok = detour(*g.site, kGateHooks[i], &g.original) && ok;
    }
    return ok;
}

// ---- G07 / G08 -------------------------------------------------------------------------------------------------------
const uint32_t kMovCarSlots = 42;  // OcParamMovCar: slots at +76 .. +244
const uint32_t kCarRunRoom = 126;  // OcParamCar: dwords at +200 .. +704

void* g_movcar_continue = nullptr;
void* g_movcar_exit = nullptr;
void* g_car_zero_continue = nullptr;
void* g_car_value_continue = nullptr;
void* g_car_exit = nullptr;
volatile LONG g_refused = 0;

void __cdecl guard_hit(uint32_t which, uint32_t index) {
    const LONG n = InterlockedIncrement(&g_refused);
    if (n <= 5 || n % 1000 == 0)
        log_printf("decode_guard: #%ld %s index %u refused (limit %u)", n, which ? "OcParamCar run" : "OcParamMovCar slot",
                   (unsigned)index, (unsigned)(which ? kCarRunRoom : kMovCarSlots));
}

// Entered by a jmp from the middle of the reader: its frame (ebp) is live, eax/ecx/edx hold nothing the code after
// either target still needs (both targets reload them), and nothing is pending on the stack.
__declspec(naked) void hook_movcar_index() {
    __asm {
        cmp byte ptr [ebp - 2], 42
        jae refuse
        jmp dword ptr [g_movcar_continue]
    refuse:
        movzx eax, byte ptr [ebp - 2]
        push eax
        push 0
        call guard_hit
        add esp, 8
        jmp dword ptr [g_movcar_exit]
    }
}

__declspec(naked) void hook_car_run_zero() {
    __asm {
        cmp dword ptr [ebp - 4], 126
        jae refuse
        jmp dword ptr [g_car_zero_continue]
    refuse:
        push dword ptr [ebp - 4]
        push 1
        call guard_hit
        add esp, 8
        jmp dword ptr [g_car_exit]
    }
}

__declspec(naked) void hook_car_run_value() {
    __asm {
        cmp dword ptr [ebp - 4], 126
        jae refuse
        jmp dword ptr [g_car_value_continue]
    refuse:
        push dword ptr [ebp - 4]
        push 1
        call guard_hit
        add esp, 8
        jmp dword ptr [g_car_exit]
    }
}

bool mid_detour(const Site& site, void (*hook)(), void** trampoline) {
    return rc627::detour_install(site.name, site.addr, site.bytes, site.len, (void*)hook, trampoline);
}

bool install_decode_guard() {
    bool ok = expect(kMovCarRead);
    ok = expect(kMovCarSlotAddress) && ok;
    ok = expect(kMovCarExit) && ok;
    ok = expect(kCarRead) && ok;
    ok = expect(kCarRunZeroStore) && ok;
    ok = expect(kCarRunValueStore) && ok;
    ok = expect(kCarRunExit) && ok;
    if (!ok) return false;
    g_movcar_exit = (void*)kMovCarExit.addr;
    g_car_exit = (void*)kCarRunExit.addr;
    ok = mid_detour(kMovCarIndex, hook_movcar_index, &g_movcar_continue) && ok;
    ok = mid_detour(kCarRunZero, hook_car_run_zero, &g_car_zero_continue) && ok;
    ok = mid_detour(kCarRunValue, hook_car_run_value, &g_car_value_continue) && ok;
    return ok;
}

}  // namespace

// Switches of this area (development only): quest_dead_flag, gm_gate, deal_pwd_owner, auction_owner, cheat_sql, logout_return,
// bingo_limit, decode_guard.
bool install_security() {
    // the facts the rules stand on: the GM test of the 580 PqCheatCode handler, the character id and user info getters
    bool ok = expect(kCheatCodeGmTest) && expect(kConnCharacterGetter) && expect(kUserInfoHolder) && expect(kReleasePacket) &&
              expect(kForcedLogOut);
    if (*(const uint32_t*)(kCheatCodeGmTest.bytes + 3) != kSecAccountState || kCheatCodeGmTest.bytes[9] != kSecGmBit ||
        *(const uint32_t*)(kConnCharacterGetter.bytes + 5) != kSecCharacter || kSecCharacter != kConnCharacter ||
        *(const uint32_t*)(kUserInfoHolder.bytes + 4) != kSecUserInfo) {
        log_printf("security: the table and wire_security.h disagree about the connection fields");
        ok = false;
    }
    if (!ok) return false;

    if (dev_switch(L"quest_dead_flag")) {
        uint8_t off[sizeof(kQuestDeadFlagWrite_bytes)];
        memcpy(off, kQuestDeadFlagWrite.bytes, sizeof(off));
        off[sizeof(off) - 1] = 0;
        // the flag has exactly this writer and the reader in the session end
        ok = expect(kQuestDeadFlagRead) && expect(kQuestDeadLeakSize) &&
             memcmp(kQuestDeadFlagWrite.bytes + 4, kQuestDeadFlagRead.bytes + 1, 4) == 0 &&
             patch_bytes("quest_dead_flag(0x55B221 stores 0)", kQuestDeadFlagWrite.addr, kQuestDeadFlagWrite.bytes, off,
                         sizeof(off)) &&
             ok;
    }
    if (dev_switch(L"gm_gate")) ok = install_gates(kGateFirstGm, kGateLastGm) && ok;
    if (dev_switch(L"deal_pwd_owner")) {
        ok = install_gates(kGateDealPwd, kGateDealPwd) && ok;
        ok = install_gates(kGateFirstDealPwdFamily, kGateLastDealPwdFamily) && ok;
    }
    if (dev_switch(L"auction_owner")) ok = install_gates(kGateFirstAuction, kGateLastAuction) && ok;
    if (dev_switch(L"cheat_sql")) ok = install_gates(kGateCheatCode, kGateCheatCode) && ok;
    if (dev_switch(L"logout_return")) {
        ok = expect(kAuditReportKey) && ok;
        if (*(const uint32_t*)(kAuditReportKey.bytes + 5) != kAuditKeyXor ||
            *(const uint32_t*)(kAuditReportKey.bytes + 13) != kAuditKeyValue) {
            log_printf("security: the audit key of the table is not the key of wire_security.h");
            ok = false;
        }
        ok = install_gates(kGateFirstKick, kGateLastKick) && ok;
    }
    if (dev_switch(L"bingo_limit")) {
        const uint8_t limit[3] = {kBingoCardLimit.bytes[0], kBingoCardLimit.bytes[1], (uint8_t)kBingoCards627};
        ok = patch_bytes("bingo_limit(0x574C13 cmp edx,20)", kBingoCardLimit.addr, kBingoCardLimit.bytes, limit, 3) && ok;
    }
    if (dev_switch(L"decode_guard")) ok = install_decode_guard() && ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
