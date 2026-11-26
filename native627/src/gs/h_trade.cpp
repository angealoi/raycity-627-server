// rc627gs area "trade": player trade of the 627 KR client (patch list B06..B09, C03, C04, G03a..c; feature 16).
// Prototype: trade627-server.js (never verified live: Frida could not attach at 0x438A93 / 0x4387B5). Spec:
// analysis-v2 50-diff-580-627\trade-car-auction (README, packets\*.md), audit 90-audit\packets-2,
// 60-server627-spec\features\16-trade-hash.md.
//
//   trade_requests  the four request bodies
//                   PqTrade                      vtable slot 1 -> wrapper: 580 reader 0x4472F0, then the 627 u32
//                   PqTradeConfirmState          vtable slot 1 -> wrapper: 580 reader 0x44D110, then u32 openKey
//                   PqTradeMoney                 vtable slot 1 -> the EXE's u32-only reader 0x415330
//                   PqTradeMoveToTradeInventory  reader 0x438350: the trailing wstr read (call at 0x438409) removed
//   trade_nonce     PcTradeMoney 0x438A93, PcTradeInventoryChange 0x4387B5: `call eax` (u32 nonce write) ->
//                   `pop eax / nop`
//   trade_hash      Move 0x598B5C and Money 0x598D1D: `je` -> `jmp` (627 sends no hash for these two; the server's
//                   own comparison would always fail against the empty string the packet now holds)
//                   ConfirmState 0x598DC0: verified with the 627 text "%d|%d|ReiCty!GoGo|%d.%d" and the open key
//                   the server issued (0x598E07 mov -> lea, format call 0x598E36 replaced); a wrong hash still ends
//                   in the server's own 0x70BBE0(character, 101, 0)
//                   PcTradeOpen: vtable slot 2 -> wrapper that stores the open key at +32 before the 580 writer
//
// All of these classes travel only between a client and the GameServer, so nothing here asks which connection it
// is on (580 clients are not supported any more).
//
// The three switches depend on each other for a working trade (requests without trade_hash end in the hacking
// branch, the open key without trade_requests is never checked); they exist to take one piece out while a problem is
// isolated.
#include <windows.h>

#include <cstring>

#include "../common/log.h"
#include "gs.h"
#include "hook_table_trade.h"
#include "wire_trade.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);  // thiscall(this, one stack arg) retn 4

// ---- open key (feature 16) -------------------------------------------------------------------------------------------
// The secret is drawn on first use, i.e. on a server thread when the first trade opens, never in DllMain.
INIT_ONCE g_secret_once = INIT_ONCE_STATIC_INIT;
uint64_t g_secret[2] = {0, 0};
bool g_secret_strong = false;

BOOL CALLBACK draw_secret(PINIT_ONCE, PVOID, PVOID*) {
    // RtlGenRandom (advapi32 "SystemFunction036"), looked up at run time so the DLL gets no new import
    typedef BOOLEAN(WINAPI * GenRandom)(PVOID, ULONG);
    HMODULE advapi = LoadLibraryW(L"advapi32.dll");
    GenRandom gen = advapi ? (GenRandom)GetProcAddress(advapi, "SystemFunction036") : nullptr;
    if (gen && gen(g_secret, sizeof(g_secret))) {
        g_secret_strong = true;
    } else {
        // no system generator: clock, counters and addresses (weaker; logged)
        LARGE_INTEGER counter;
        FILETIME now;
        QueryPerformanceCounter(&counter);
        GetSystemTimeAsFileTime(&now);
        g_secret[0] = (uint64_t)counter.QuadPart ^ ((uint64_t)GetCurrentProcessId() << 32) ^ GetTickCount();
        g_secret[1] = (((uint64_t)now.dwHighDateTime << 32) | now.dwLowDateTime) ^ (uint64_t)(uintptr_t)&counter ^
                      ((uint64_t)GetCurrentThreadId() << 40);
    }
    log_printf("trade: open key secret drawn (%s)", g_secret_strong ? "system random generator"
                                                                     : "WARNING: fallback, clock based");
    return TRUE;
}

uint32_t open_key_of(uint32_t trade_id) {
    InitOnceExecuteOnce(&g_secret_once, draw_secret, nullptr, nullptr);
    return codec::trade_open_key(g_secret[0], g_secret[1], trade_id);
}

// ---- trade_requests ----------------------------------------------------------------------------------------------------
volatile long g_pqtrade_logged = 0;
volatile long g_confirm_read_logged = 0;

int __fastcall hook_pqtrade_read(void* packet, void*, void* serializer) {
    TradeTail tail;
    const int result = trade_read_with_tail(serializer, &tail, [&]() {
        return ((Method1)kTradePqTradeRead.addr)(packet, nullptr, serializer);
    });
    if (InterlockedIncrement(&g_pqtrade_logged) <= 3)
        log_printf("trade: PqTrade read, action %u; 627 trailing u32 %s (0x%08X) (first 3 logged)",
                   (unsigned)*((const uint8_t*)packet + 24), tail.present ? "discarded" : "ABSENT", (unsigned)tail.value);
    return result;
}

int __fastcall hook_confirm_read(void* packet, void*, void* serializer) {
    TradeTail tail;
    const int result = trade_read_with_tail(serializer, &tail, [&]() {
        return ((Method1)kTradeConfirmRead.addr)(packet, nullptr, serializer);
    });
    // The open key the client echoes is not stored: the handler checks the hash, which the client computed from
    // the same value, against the key the server issued.
    if (InterlockedIncrement(&g_confirm_read_logged) <= 3)
        log_printf("trade: PqTradeConfirmState read, state %u seq %u; 627 open key field %s (%u) (first 3 logged)",
                   (unsigned)*((const uint8_t*)packet + 20), (unsigned)*(const uint32_t*)((const uint8_t*)packet + 24),
                   tail.present ? "read" : "ABSENT", (unsigned)tail.value);
    return result;
}

// ---- trade_hash ----------------------------------------------------------------------------------------------------------
volatile long g_open_logged = 0;
volatile long g_confirm_logged = 0;

int __fastcall hook_trade_open_write(void* packet, void*, void* serializer) {
    const uint32_t key = stamp_trade_open((uint8_t*)packet, open_key_of);
    if (InterlockedIncrement(&g_open_logged) <= 6)
        log_printf("trade: PcTradeOpen trade %u written with open key %u (first 6 logged)",
                   (unsigned)*(const uint32_t*)((const uint8_t*)packet + kTradeOpenTradeId), (unsigned)key);
    return ((Method1)kTradeOpenWrite.addr)(packet, nullptr, serializer);
}

// Stands in for `call 0x7431E0` at 0x598E36: cdecl, six stack arguments, the caller removes them (add esp,18h).
// The last one is the ADDRESS of connection+0xF78 (0x598E07 patched from mov to lea), which is how the connection
// gets here.
typedef int(__cdecl* FormatFn)(void* out, const wchar_t* format, ...);
FormatFn g_format = nullptr;

int __cdecl hook_confirm_format(void* out, const wchar_t* format, uint32_t state, uint32_t seq, uint32_t character,
                                uint8_t* nonce_slot) {
    const uint8_t* conn = nonce_slot - kConnTradeNonce;
    if (format != (const wchar_t*)kTradeConfirmFormat580.addr || !is_client((void*)conn)) {
        // not the call this hook was written for: cannot happen with the checked bytes; fail closed (key 0)
        log_printf("trade: confirm format hook reached with unexpected arguments (format %p, connection %p)",
                   (const void*)format, (const void*)conn);
        return g_format(out, kTradeConfirmFormat, state, seq, character, 0u);
    }
    const TradeConfirm c = trade_confirm_key(nonce_slot, open_key_of);
    if (InterlockedIncrement(&g_confirm_logged) <= 20)
        log_printf("trade: confirm check, character %u trade %u: the client's hash must be MD5 of \"%s\" "
                   "(first 20 logged)",
                   (unsigned)character, (unsigned)c.trade,
                   codec::trade_confirm_plain(state, seq, character, c.key).c_str());
    return g_format(out, kTradeConfirmFormat, state, seq, character, c.key);
}

}  // namespace

// Switches of this area (development only): trade_requests, trade_nonce, trade_hash.
bool install_trade() {
    bool ok = true;
    if (dev_switch(L"trade_requests")) {
        ok = expect(kTradePqTradeRead) && expect(kTradeConfirmRead) && expect(kTradeU32Read) && ok;
        ok = patch_u32("PqTrade read slot(0x4472F0->wrapper)", kTradePqTradeReadSlot.addr,
                       (uint32_t)kTradePqTradeRead.addr, (uint32_t)(uintptr_t)hook_pqtrade_read) && ok;
        ok = patch_u32("PqTradeConfirmState read slot(0x44D110->wrapper)", kTradeConfirmReadSlot.addr,
                       (uint32_t)kTradeConfirmRead.addr, (uint32_t)(uintptr_t)hook_confirm_read) && ok;
        ok = expect(kTradeMoneyReadSlot) && ok;
        ok = patch_u32("PqTradeMoney read slot(0x4143D0->0x415330)", kTradeMoneyReadSlot.addr, 0x4143D0,
                       (uint32_t)kTradeU32Read.addr) && ok;
        static const uint8_t no_hash_read[5] = {0x8B, 0xC2, 0x90, 0x90, 0x90};  // mov eax,edx / nop x3
        ok = expect(kTradeMoveHashRead) && ok;
        ok = patch_bytes("PqTradeMoveToTradeInventory hash read removed", kTradeMoveHashRead.addr,
                         kTradeMoveHashRead.bytes, no_hash_read, sizeof(no_hash_read)) && ok;
    }
    if (dev_switch(L"trade_nonce")) {
        static const uint8_t drop_argument[2] = {0x58, 0x90};  // pop eax / nop
        ok = expect(kTradeMoneyNonceWrite) && expect(kTradeInventoryNonceWrite) && ok;
        ok = patch_bytes("PcTradeMoney nonce write removed", kTradeMoneyNonceWrite.addr, kTradeMoneyNonceWrite.bytes,
                         drop_argument, sizeof(drop_argument)) && ok;
        ok = patch_bytes("PcTradeInventoryChange nonce write removed", kTradeInventoryNonceWrite.addr,
                         kTradeInventoryNonceWrite.bytes, drop_argument, sizeof(drop_argument)) && ok;
    }
    if (dev_switch(L"trade_hash")) {
        static const uint8_t jmp_short = 0xEB;
        ok = expect(kTradeMoveHashBranch) && expect(kTradeMoneyHashBranch) && ok;
        ok = patch_bytes("PqTradeMoveToTradeInventory hash check off (627 sends none)", kTradeMoveHashBranch.addr + 6,
                         kTradeMoveHashBranch.bytes + 6, &jmp_short, 1) && ok;
        ok = patch_bytes("PqTradeMoney hash check off (627 sends none)", kTradeMoneyHashBranch.addr + 6,
                         kTradeMoneyHashBranch.bytes + 6, &jmp_short, 1) && ok;
        // ConfirmState: all checks first, then the two patches that only make sense together
        if (expect(kTradeConfirmNonceLoad) && expect(kTradeConfirmFormatCall) && expect(kTradeFormat) &&
            expect(kTradeConfirmFormat580) && expect(kTradeOpenWrite) && expect(kTradeOpenWriteSlot)) {
            static const uint8_t lea = 0x8D;
            uintptr_t old_target = 0;
            ok = patch_bytes("PqTradeConfirmState: pass &connection[990] (mov->lea)", kTradeConfirmNonceLoad.addr + 3,
                             kTradeConfirmNonceLoad.bytes + 3, &lea, 1) && ok;
            ok = call_replace("PqTradeConfirmState hash text(0x7431E0->627 text + open key)",
                              kTradeConfirmFormatCall.addr, kTradeFormat.addr, (void*)hook_confirm_format,
                              &old_target) && ok;
            g_format = (FormatFn)kTradeFormat.addr;
            ok = patch_u32("PcTradeOpen write slot(0x4380E0->wrapper)", kTradeOpenWriteSlot.addr,
                           (uint32_t)kTradeOpenWrite.addr, (uint32_t)(uintptr_t)hook_trade_open_write) && ok;
        } else {
            ok = false;
        }
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
