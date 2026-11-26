// rc627gs area "refund": match entry fee ledger and the three packet bodies (Win32-free, unit tested in
// tests\gs_tests_refund.cpp). Feature 05, patch list E12.
//
// 627 client (static, read in IDA):
//   PcMatchCancelduetoTimeoverandNeedtoRefund 0x50A11048 (GS -> client), reader 0x45CCF4: u32 match id, u32 v.
//       Handler 0x536372: sends PqAskRefundFee{u32 match +12, u32 match id, u32 v} unless a refund is pending.
//   PqAskRefundFee 0x27910554 (client -> GS), writer 0x455EC8: u32, u32, u32 (object +20, +24, +28).
//   PrAskRefundFee 0x279E0555 (GS -> client), reader 0x454A72: u32 amount, u8 ok. Without this reply the client
//       never asks again.
// 580 server: the fee is taken by the PqNotifyMatchFee handler 0x5AE020 with the money function 0x533B80
// (type 142, -fee); nothing gives it back.
// Rules (ARBITRARY: the 627 server's rules are not known; arbitrary-rules.csv 05-match-refund):
//   - a fee is "unused" when no race result for that character reached this GameServer within 15 minutes of the
//     charge; then the cancel packet is sent with v = the fee
//   - the refund is the whole fee, money type 143
//   - at log-out every fee that is still waiting (not used, not refunded) is given back at once
// The ledger lives in memory: a restart of the GameServer loses it (persistent storage would need the DLL's own
// database connection; interface: FeeLedger is the only state).
#pragma once
#include <cstdint>
#include <vector>

#include "wire.h"

namespace rc627 {
namespace gs {

const uint64_t kFeeUnusedAfterMs = 15 * 60000;
const uint64_t kFeeKeepClosedMs = 60 * 60000;  // used / refunded entries are forgotten after this
const int kMoneyTypeMatchFee = 142;            // the 580 charge
const int kMoneyTypeMatchRefund = 143;         // the DLL's refund

enum FeeState { kFeePending = 0, kFeeCancelSent, kFeeUsed, kFeeRefunded };

struct FeeEntry {
    uint32_t character_id, match_id, fee;
    uint64_t charged_ms;
    FeeState state;
};

class FeeLedger {
    std::vector<FeeEntry> entries_;

    FeeEntry* find(uint32_t character_id, uint32_t match_id) {
        for (FeeEntry& e : entries_)
            if (e.character_id == character_id && e.match_id == match_id) return &e;
        return nullptr;
    }

public:
    size_t size() const { return entries_.size(); }

    // the 580 handler took `fee` for this match. A second charge of the same match adds to an open entry.
    void charge(uint32_t character_id, uint32_t match_id, uint32_t fee, uint64_t now_ms) {
        if (fee == 0) return;
        FeeEntry* e = find(character_id, match_id);
        if (e && (e->state == kFeePending || e->state == kFeeCancelSent)) {
            e->fee += fee;
            e->charged_ms = now_ms;
            e->state = kFeePending;
            return;
        }
        if (e) { *e = FeeEntry{character_id, match_id, fee, now_ms, kFeePending}; return; }
        entries_.push_back(FeeEntry{character_id, match_id, fee, now_ms, kFeePending});
    }

    // a race result for the character arrived: the fees that are still pending were used. Returns how many.
    int mark_used(uint32_t character_id, uint64_t now_ms) {
        int n = 0;
        for (FeeEntry& e : entries_)
            if (e.character_id == character_id && e.state == kFeePending) {
                e.state = kFeeUsed;
                e.charged_ms = now_ms;
                n++;
            }
        return n;
    }

    // one pending fee of the character that is older than the limit: becomes "cancel sent". False when none.
    bool next_unused(uint32_t character_id, uint64_t now_ms, FeeEntry* out) {
        for (FeeEntry& e : entries_)
            if (e.character_id == character_id && e.state == kFeePending && now_ms - e.charged_ms >= kFeeUnusedAfterMs) {
                e.state = kFeeCancelSent;
                *out = e;
                return true;
            }
        return false;
    }

    // PqAskRefundFee: the amount to give back (the entry becomes "refunded"), or 0 when there is nothing to refund.
    // A pending entry may be refunded only after its time limit; an entry whose cancel was sent, at once.
    uint32_t ask_refund(uint32_t character_id, uint32_t match_id, uint64_t now_ms) {
        FeeEntry* e = find(character_id, match_id);
        if (!e) return 0;
        const bool due = e->state == kFeeCancelSent ||
                         (e->state == kFeePending && now_ms - e->charged_ms >= kFeeUnusedAfterMs);
        if (!due) return 0;
        e->state = kFeeRefunded;
        e->charged_ms = now_ms;
        return e->fee;
    }
    // the money function failed after ask_refund: the fee is owed again
    void refund_failed(uint32_t character_id, uint32_t match_id) {
        FeeEntry* e = find(character_id, match_id);
        if (e && e->state == kFeeRefunded) e->state = kFeeCancelSent;
    }

    // log-out: the sum of every fee still waiting; all entries of the character are removed.
    uint32_t take_all(uint32_t character_id) {
        uint32_t sum = 0;
        std::vector<FeeEntry> rest;
        for (const FeeEntry& e : entries_) {
            if (e.character_id != character_id) { rest.push_back(e); continue; }
            if (e.state == kFeePending || e.state == kFeeCancelSent) sum += e.fee;
        }
        entries_.swap(rest);
        return sum;
    }

    void prune(uint64_t now_ms) {
        std::vector<FeeEntry> rest;
        for (const FeeEntry& e : entries_)
            if (!((e.state == kFeeUsed || e.state == kFeeRefunded) && now_ms - e.charged_ms >= kFeeKeepClosedMs))
                rest.push_back(e);
        entries_.swap(rest);
    }
};

// race results that reach the GameServer through the Center relay handler 0x51CFB0 (packet +16 = opcode,
// +20 = character id): PcNotifyRaceResult, PcNotifyMatchRaceResult, PcNotifyMatchGroupResult
inline bool is_race_result_opcode(uint32_t opcode) {
    return opcode == 0x42100726 || opcode == 0x6ABD0913 || opcode == 0x757E09A5;
}

// ---- bodies (object offsets from +20) -------------------------------------------------------------------------------
const size_t kMatchCancelSize = 28, kAskRefundSize = 32, kAskRefundReplySize = 28;

inline int match_cancel_write(const uint8_t* packet, void* serializer) {
    void* w = writer_of(serializer);
    put32(w, *(const uint32_t*)(packet + 20));         // match id
    return put32(w, *(const uint32_t*)(packet + 24));  // v: the fee to be refunded
}
inline int ask_refund_read(uint8_t* packet, void* serializer) {
    void* r = reader_of(serializer);
    get32(r, (uint32_t*)(packet + 20));  // match object +12 (meaning unknown)
    get32(r, (uint32_t*)(packet + 24));  // match id
    get32(r, (uint32_t*)(packet + 28));  // v of the cancel packet (0 when the client asks on its own)
    return 0;
}
inline int ask_refund_reply_write(const uint8_t* packet, void* serializer) {
    void* w = writer_of(serializer);
    put32(w, *(const uint32_t*)(packet + 20));  // amount
    return put8(w, packet[24]);                 // ok
}

}  // namespace gs
}  // namespace rc627
