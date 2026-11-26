// rc627gs area "rowowner" (round 10; the handlers left over by the round 8 sweep, native-round8-fixes.md 3.2):
// requests that name a database row by its index only. The rule and the reasons are in wire_rowowner.h; none of this
// has a JS prototype and none has been run against a live client.
//
//   row_owner           PqSetMailState 0x589380, PqGetAttachItem 0x5895A0, PqSetGiftState 0x58DC60, PqDelShortcut
//                       0x59BD20, PqDeleteBingoCard 0x576B00, PqSetCarName 0x59BF60 detoured: the DLL asks the
//                       database for the owner of the row (RAY_RowOwner through the DLL's own connection, area "db")
//                       and releases the request when the row belongs to another character. No answer from the
//                       database (away, time-out, procedure not installed) = the handler runs.
//   row_owner_enforce   off = every gate only logs (would-drop) and the handler runs.
// PqSetCarName is log only whatever the switch says: the item of the request is not consumed by SetCarName (the
// procedure only renames the session's own car), so nobody else's row is changed, and whether the item index of the
// request is RC_GetInventoryItem.InventoryItemIDX has not been seen live.
//
// The server's own callers of the same procedures (the mail reload 0x5723C0, CenterServer's mail return) do not go
// through these handlers and are not touched.
#include <cstring>

#include "../common/log.h"
#include "db.h"
#include "gs.h"
#include "hook_table_core.h"
#include "hook_table_rowowner.h"
#include "hook_table_security.h"
#include "wire_rowowner.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Handler)(void* conn, void* edx, void* packet);

const uint32_t kLookupWaitMs = 800;  // the longest a request is held for the owner (then it runs unchecked)

struct Gate {
    const Site* site;
    RowGateDef def;
    Handler original;
    volatile LONG dropped, unchecked;
};

Gate g_gates[] = {
    {&kRowSetMailStateHandler, {"PqSetMailState", kRowMail, 20, false, true}, nullptr, 0, 0},
    {&kRowGetAttachItemHandler, {"PqGetAttachItem", kRowMail, 20, false, true}, nullptr, 0, 0},
    {&kRowSetGiftStateHandler, {"PqSetGiftState", kRowGift, 20, false, true}, nullptr, 0, 0},
    {&kRowDelShortcutHandler, {"PqDelShortcut", kRowShortcut, 20, false, true}, nullptr, 0, 0},
    {&kRowDeleteBingoCardHandler, {"PqDeleteBingoCard", kRowBingoCard, 20, false, true}, nullptr, 0, 0},
    {&kRowSetCarNameHandler, {"PqSetCarName", kRowInventoryItem, 24, true, false}, nullptr, 0, 0},
};

bool g_enforce = true;  // set in DllMain, read-only afterwards
volatile LONG g_hint_logged = 0;

// RAY_RowOwner(@Kind, @RowIDX, @Owner OUTPUT): 0 = no such row. The game DB is the one of the session's character,
// the one the 580 handler's own procedure runs in.
bool lookup_owner(uint32_t session_character, RowKind kind, int32_t index, int32_t* owner) {
    db::Call c = db::make_call(L"RAY_RowOwner", session_character);
    db::in(c, (int32_t)kind);
    db::in(c, index);
    db::out(c);
    db::Result r;
    if (!db::call(c, r, kLookupWaitMs) || r.ret != 0) return false;
    *owner = r.value[2];
    return true;
}

int run_gate(Gate& g, void* conn, void* packet) {
    const uint32_t character = row_u32(conn, kRowConnCharacter);
    RowOutcome o;
    const int result = row_handle(
        g.def, g_enforce, conn, packet,
        [&](RowKind kind, int32_t index, int32_t* owner) { return lookup_owner(character, kind, index, owner); },
        [](void* p) { ((int(__fastcall*)(void*, void*))kReleasePacket.addr)(p, nullptr); },
        [&]() { return g.original(conn, nullptr, packet); }, &o);
    // `packet` may be gone here: only values read before are logged
    if (o.action == kRowDrop || o.action == kRowWouldDrop) {
        const LONG n = InterlockedIncrement(&g.dropped);
        if (n <= 5 || n % 1000 == 0)
            log_printf("security: %s #%ld %s (network id %u, character %u, row %d of kind %d belongs to character %d)",
                       g.def.packet, n, o.action == kRowDrop ? "dropped" : "would-drop (log only, handler run)",
                       (unsigned)row_u32(conn, kConnNetworkId), (unsigned)character, (int)o.index, (int)g.def.kind,
                       (int)o.owner);
    } else if (o.action == kRowRunUnchecked) {
        const LONG n = InterlockedIncrement(&g.unchecked);
        if (n <= 3 || n % 1000 == 0)
            log_printf("security: %s #%ld not checked, handler run (network id %u, character %u, row %d: %s)",
                       g.def.packet, n, (unsigned)row_u32(conn, kConnNetworkId), (unsigned)character, (int)o.index,
                       o.asked ? "no answer from the database" : "the index of the request cannot be looked up");
        if (o.asked && InterlockedIncrement(&g_hint_logged) == 1)
            log_printf("security: row owner checks need the procedure RAY_RowOwner (install-ownership627.py) and the "
                       "DLL's database connection; until both work these requests run as in the 580 server");
    }
    return result;
}

template <int N>
int __fastcall gate_hook(void* conn, void*, void* packet) {
    return run_gate(g_gates[N], conn, packet);
}
const Handler kGateHooks[] = {gate_hook<0>, gate_hook<1>, gate_hook<2>, gate_hook<3>, gate_hook<4>, gate_hook<5>};
static_assert(sizeof(kGateHooks) / sizeof(kGateHooks[0]) == sizeof(g_gates) / sizeof(g_gates[0]), "one hook per gate");

}  // namespace

// Switches of this area (development only): row_owner, row_owner_enforce.
bool install_rowowner() {
    if (!dev_switch(L"row_owner")) return true;
    g_enforce = dev_switch(L"row_owner_enforce");
    // the facts the rule stands on: the character of a session (+0xAA4) and the release of a request
    bool ok = expect(kConnCharacterGetter) && expect(kReleasePacket);
    if (ok && (*(const uint32_t*)(kConnCharacterGetter.bytes + 5) != kRowConnCharacter || kRowConnCharacter != kConnCharacter)) {
        log_printf("rowowner: the table and wire_rowowner.h disagree about the connection's character field");
        ok = false;
    }
    if (!ok) return false;
    for (size_t i = 0; i < sizeof(g_gates) / sizeof(g_gates[0]); i++)
        ok = detour(*g_gates[i].site, kGateHooks[i], &g_gates[i].original) && ok;
    if (ok)
        log_printf("rowowner: 6 handlers ask RAY_RowOwner before they run (%s; PqSetCarName: log only)",
                   g_enforce ? "another character's row: dropped" : "row_owner_enforce=0: log only");
    return ok;
}

}  // namespace gs
}  // namespace rc627
