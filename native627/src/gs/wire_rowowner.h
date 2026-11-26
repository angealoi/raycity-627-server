// rc627gs area "rowowner": the decisions of h_rowowner.cpp without the server (tests\gs_tests_rowowner.cpp).
// Win32-free. Connection and packet objects come in as plain pointers; the server's functions and the owner lookup
// as callables.
//
// The problem (round 8 sweep, native-round8-fixes.md 3.2): six requests name a database row by its index only, the
// 580 handler passes the index on and the procedure has no owner condition (its signature has no character), so a
// session can change or read the rows of another character:
//     PqSetMailState      +20 MailIDX       SetMailState        mark read / delete
//     PqGetAttachItem     +20 MailIDX       GetAttachmentItem   read the attachment
//     PqSetGiftState      +20 GiftIDX       SetGiftState        seen / hide
//     PqDelShortcut       +20 ShortcutIDX   DelShortcut         delete
//     PqDeleteBingoCard   +20 card index    SetBingoCardState   delete
//     PqSetCarName        +24 item (u64)    SetCarName          (the item is only named, the car is the session's)
//
// The rule (the DLL's, not the original server's): before the 580 handler runs, the DLL asks the database who owns
// the row (procedure RAY_RowOwner, install-ownership627.py) and
//     owner = the session's character   -> the handler runs
//     no such row                       -> the handler runs (the procedure then changes nothing, as before)
//     owner = somebody else             -> the request is released, no answer ("dropped")
//     the lookup did not work           -> the handler runs (database away, procedure not installed, time-out):
//                                          a request of a normal player is never lost to a failed lookup
// The owner comes from the same tables the lists of the client come from (GetMailList, GetGift, GetShortcut,
// GetBingoCardList: all `WHERE CharacterID = @CharacterID`), so a row a client was shown, or was told about by a
// notice, is always its own, and a row that was just created is found too (the lookup reads the table itself, not a
// set the DLL collected). A gate whose rule is not sure yet is "log only": the handler runs and the log line says
// would-drop.
#pragma once
#include <cstdint>
#include <cstring>

namespace rc627 {
namespace gs {

// @Kind of RAY_RowOwner
enum RowKind : int32_t {
    kRowMail = 1,           // RC627_Mail.MailIDX
    kRowGift = 2,           // RC627_StockGift.GiftIDX
    kRowShortcut = 3,       // RC_Shortcut.Id
    kRowBingoCard = 4,      // RC627_PlayerBingoCard.BingoCardIDX (else BingoCardList)
    kRowInventoryItem = 5,  // RC_GetInventoryItem.InventoryItemIDX
};

const uintptr_t kRowConnCharacter = 0xAA4;  // u32, connection (0x550CF0; hook_table_security.h kConnCharacterGetter)

struct RowGateDef {
    const char* packet;
    RowKind kind;
    uintptr_t index_at;  // offset of the row index in the request
    bool wide;           // the index is a u64 (only an index that fits 31 bits can be looked up)
    bool enforce;        // false = log only (would-drop)
};

enum RowVerdict {
    kRowMine = 0,   // the row belongs to the session's character
    kRowNoRow,      // no such row (or a row without an owner)
    kRowOther,      // the row belongs to another character
    kRowUnknown,    // the lookup did not work, or the index cannot be looked up
};
enum RowAction {
    kRowRun = 0,        // the 580 handler runs
    kRowRunUnchecked,   // the 580 handler runs because the owner could not be established
    kRowWouldDrop,      // somebody else's row, gate in log-only mode: the 580 handler runs
    kRowDrop,           // somebody else's row: the request is released, nothing else
};

inline uint32_t row_u32(const void* object, uintptr_t offset) {
    uint32_t v;
    memcpy(&v, (const uint8_t*)object + offset, 4);
    return v;
}

// The index of the request as RAY_RowOwner takes it. False when it cannot be passed (a u64 beyond 31 bits, or a
// u32 with the top bit: no row has such an index, the handler is left to deal with it).
inline bool row_index(const RowGateDef& def, const void* packet, int32_t* index) {
    const uint32_t low = row_u32(packet, def.index_at);
    if (def.wide && row_u32(packet, def.index_at + 4) != 0) return false;
    if (low > 0x7FFFFFFFu) return false;
    *index = (int32_t)low;
    return true;
}

// `owner`: what the lookup returned (0 = no such row; an id below zero is nobody's session).
inline RowVerdict row_verdict(bool looked_up, int32_t owner, uint32_t session_character) {
    if (!looked_up) return kRowUnknown;
    if (owner == 0) return kRowNoRow;
    if (session_character != 0 && (uint32_t)owner == session_character) return kRowMine;
    return kRowOther;
}

inline RowAction row_action(RowVerdict verdict, bool enforce) {
    switch (verdict) {
        case kRowMine:
        case kRowNoRow: return kRowRun;
        case kRowUnknown: return kRowRunUnchecked;
        case kRowOther: return enforce ? kRowDrop : kRowWouldDrop;
    }
    return kRowRunUnchecked;
}

struct RowOutcome {
    RowAction action = kRowRun;
    RowVerdict verdict = kRowNoRow;
    int32_t index = 0;
    int32_t owner = 0;
    bool asked = false;  // the lookup was called
};

// The body of every handler hook.
//   lookup(kind, index, &owner) -> bool   the database's answer (false: no answer)
//   release(packet)                       the server's 0x401CE0
//   original()                            the 580 handler (it releases the request itself)
// A null request and index 0 go to the handler without a lookup (index 0 names no row).
template <class Lookup, class Release, class Original>
int row_handle(const RowGateDef& def, bool enforce_all, const void* conn, void* packet, Lookup lookup, Release release,
               Original original, RowOutcome* out) {
    RowOutcome o;
    if (packet) {
        if (!row_index(def, packet, &o.index)) {
            o.verdict = kRowUnknown;
        } else if (o.index != 0) {
            o.asked = true;
            const bool looked_up = lookup(def.kind, o.index, &o.owner);
            o.verdict = row_verdict(looked_up, o.owner, row_u32(conn, kRowConnCharacter));
        }
        o.action = row_action(o.verdict, def.enforce && enforce_all);
    }
    if (out) *out = o;
    if (o.action != kRowDrop) return original();
    release(packet);
    return 0;
}

}  // namespace gs
}  // namespace rc627
