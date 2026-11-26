// rc627gs area "refund" (stage 4, feature 05, patch list E12): match entry fee refund.
//   match_refund   init ring: classes PcMatchCancelduetoTimeoverandNeedtoRefund (0x50A11048, GS -> client),
//                  PqAskRefundFee (0x27910554, client -> GS, with handler), PrAskRefundFee (0x279E0555, GS -> client).
//                  charge: the PqNotifyMatchFee handler 0x5AE020 is detoured only to remember the match id of the
//                  request on the thread; its money call (0x5AE454 -> 0x533B80, type 142) goes through a wrapper
//                  that records a successful charge in the ledger.
//                  use: the Center relay handler 0x51CFB0 is detoured: a race result for a character marks its
//                  pending fees as used.
//                  tick: a fee that is still pending after 15 minutes -> cancel packet {match id, fee}.
//                  PqAskRefundFee: the fee is given back with the server's money function (type 143) and
//                  PrAskRefundFee{fee, 1} is sent; nothing to refund -> PrAskRefundFee{0, 0}.
//                  session end: waiting fees of the character are given back before the server's own session end.
// Money only moves through the EXE's money function, so the session's money, PcUpdateMoney and SetCharacterMoney
// stay consistent. The ledger is in memory (wire_refund.h). Rules are arbitrary. No JS prototype.
#include "../common/log.h"
#include "gs.h"
#include "hook_table_refund.h"
#include "s4.h"
#include "wire_refund.h"

namespace rc627 {
namespace gs {
namespace {

const uint32_t kOpMatchCancel = 0x50A11048;
const uint32_t kOpAskRefund = 0x27910554;
const uint32_t kOpAskRefundReply = 0x279E0555;

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);
typedef int(__fastcall* MoneyFn)(void* holder, void* edx, int type, int delta, void* conn, int flush_only);

DerivedClass* g_cancel_class = nullptr;
DerivedClass* g_ask_class = nullptr;
DerivedClass* g_reply_class = nullptr;

SRWLOCK g_lock = SRWLOCK_INIT;  // the Center link thread and the client worker threads share the ledger
FeeLedger* g_ledger = nullptr;
struct Guard {
    Guard() { AcquireSRWLockExclusive(&g_lock); }
    ~Guard() { ReleaseSRWLockExclusive(&g_lock); }
};

bool give_money(void* conn, uint32_t amount, bool notify_client) {
    if (!s4::user_info(conn)) return false;
    const int done = ((MoneyFn)kMoneyChange.addr)((uint8_t*)conn + s4::kConnUserInfo, nullptr, kMoneyTypeMatchRefund,
                                                   (int)amount, notify_client ? conn : nullptr, 0);
    return (done & 0xFF) != 0;
}

// ---- classes -----------------------------------------------------------------------------------------------------
int __fastcall cancel_write(void* p, void*, void* ser) { return match_cancel_write((const uint8_t*)p, ser); }
int __fastcall ask_read(void* p, void*, void* ser) { return ask_refund_read((uint8_t*)p, ser); }
int __fastcall reply_write(void* p, void*, void* ser) { return ask_refund_reply_write((const uint8_t*)p, ser); }
void* __cdecl cancel_factory() { return s4::new_packet(g_cancel_class, kMatchCancelSize); }
void* __cdecl ask_factory() { return s4::new_packet(g_ask_class, kAskRefundSize); }
void* __cdecl reply_factory() { return s4::new_packet(g_reply_class, kAskRefundReplySize); }

void send_reply(void* conn, uint32_t amount, bool ok) {
    uint8_t* p = (uint8_t*)reply_factory();
    if (!p) return;
    *(uint32_t*)(p + 20) = amount;
    p[24] = ok ? 1 : 0;
    reg::send(conn, p);
}

// PqAskRefundFee: thiscall(ecx=connection, packet) retn 4; releases the packet
int __fastcall ask_handler(void* conn, void*, void* packet) {
    const uint32_t match = *(const uint32_t*)((const uint8_t*)packet + 24);
    const uint32_t character = s4::character_id(conn);
    reg::release(packet);
    uint32_t fee = 0;
    if (s4::in_game(conn)) {
        Guard g;
        fee = g_ledger->ask_refund(character, match, s4::now_ms());
    }
    if (fee == 0) {
        send_reply(conn, 0, false);  // no text on the client; it only clears its "asked" flag
        log_printf("refund: PqAskRefundFee character %u match %u: nothing to refund", (unsigned)character, (unsigned)match);
        return 0;
    }
    const bool paid = give_money(conn, fee, true);
    if (!paid) {
        Guard g;
        g_ledger->refund_failed(character, match);
    }
    send_reply(conn, fee, paid);
    log_printf("refund: character %u match %u fee %u %s", (unsigned)character, (unsigned)match, (unsigned)fee,
               paid ? "given back (money type 143)" : "NOT given back: the money function failed, still owed");
    return 0;
}

bool init_refund() {
    g_cancel_class = s4::make_class("PcMatchCancelduetoTimeoverandNeedtoRefund", nullptr, cancel_write);
    g_ask_class = s4::make_class("PqAskRefundFee", ask_read, nullptr);
    g_reply_class = s4::make_class("PrAskRefundFee", nullptr, reply_write);
    return s4::register_class(g_cancel_class, "PcMatchCancelduetoTimeoverandNeedtoRefund", (void*)cancel_factory,
                              kOpMatchCancel, nullptr) &&
           s4::register_class(g_ask_class, "PqAskRefundFee", (void*)ask_factory, kOpAskRefund, (void*)ask_handler) &&
           s4::register_class(g_reply_class, "PrAskRefundFee", (void*)reply_factory, kOpAskRefundReply, nullptr);
}

// ---- charge ----------------------------------------------------------------------------------------------------------
Method1 g_fee_handler = nullptr;
__declspec(thread) uint32_t t_match = 0;
__declspec(thread) bool t_in_fee_handler = false;

int __fastcall hook_fee_handler(void* conn, void*, void* packet) {
    const uint32_t previous = t_match;
    const bool was_inside = t_in_fee_handler;
    t_match = packet ? *(const uint32_t*)((const uint8_t*)packet + 20) : 0;
    t_in_fee_handler = packet != nullptr;
    const int result = g_fee_handler(conn, nullptr, packet);
    t_match = previous;
    t_in_fee_handler = was_inside;
    return result;
}

// Replaces `call 0x533B80` at 0x5AE454.
int __fastcall hook_fee_charge(void* holder, void*, int type, int delta, void* conn, int flush_only) {
    const int done = ((MoneyFn)kMoneyChange.addr)(holder, nullptr, type, delta, conn, flush_only);
    if ((done & 0xFF) != 0 && t_in_fee_handler && conn && delta < 0) {
        const uint32_t character = s4::character_id(conn);
        {
            Guard g;
            g_ledger->charge(character, t_match, (uint32_t)-delta, s4::now_ms());
        }
        log_printf("refund: fee %u of match %u charged to character %u, recorded", (unsigned)-delta, (unsigned)t_match,
                   (unsigned)character);
    }
    return done;
}

// ---- use ---------------------------------------------------------------------------------------------------------------
Method1 g_relay = nullptr;

int __fastcall hook_relay(void* link, void*, void* packet) {
    if (packet && is_race_result_opcode(*(const uint32_t*)((const uint8_t*)packet + 16))) {
        const uint32_t character = *(const uint32_t*)((const uint8_t*)packet + 20);
        int used;
        {
            Guard g;
            used = g_ledger->mark_used(character, s4::now_ms());
        }
        if (used) log_printf("refund: race result for character %u: %d fee(s) used", (unsigned)character, used);
    }
    return g_relay(link, nullptr, packet);
}

// ---- time limit and session end -------------------------------------------------------------------------------------
void on_tick(void* conn, uint64_t now) {
    if (!s4::in_game(conn)) return;
    const uint32_t character = s4::character_id(conn);
    FeeEntry e;
    {
        Guard g;
        if (g_ledger->size() == 0) return;
        g_ledger->prune(now);
        if (!g_ledger->next_unused(character, now, &e)) return;
    }
    uint8_t* p = (uint8_t*)cancel_factory();
    if (!p) return;
    *(uint32_t*)(p + 20) = e.match_id;
    *(uint32_t*)(p + 24) = e.fee;
    reg::send(conn, p);
    log_printf("refund: match %u of character %u not used after %u s: cancel packet sent (fee %u)", (unsigned)e.match_id,
               (unsigned)character, (unsigned)(kFeeUnusedAfterMs / 1000), (unsigned)e.fee);
}

// Runs before the server's own session end (and again before the destructor: then the ledger has nothing left).
void on_session_end(void* conn) {
    if (!g_ledger || !is_client(conn)) return;
    const uint32_t character = s4::character_id(conn);
    if (character == 0) return;
    uint32_t sum;
    {
        Guard g;
        if (g_ledger->size() == 0) return;
        sum = g_ledger->take_all(character);
    }
    if (sum == 0) return;
    // no PcUpdateMoney: the connection is going away
    const bool paid = give_money(conn, sum, false);
    log_printf("refund: session end of character %u: waiting fee(s) %u %s", (unsigned)character, (unsigned)sum,
               paid ? "given back" : "LOST: the money function failed or no character data is loaded");
}

}  // namespace

// Switch of this area (development only): match_refund.
bool install_refund() {
    if (!dev_switch(L"match_refund")) return true;
    g_ledger = new FeeLedger();
    at_session_end(on_session_end);
    s4::at_tick(on_tick);
    reg::at_init("match_refund", init_refund);
    bool ok = expect(kMatchFeeChargeArgs) && expect(kMoneyChange);
    ok = detour(kMatchFeeHandler, (Method1)hook_fee_handler, &g_fee_handler) && ok;
    ok = call_replace("match_fee_charge(0x5AE454)", kMatchFeeChargeCall.addr, kMoneyChange.addr, (void*)hook_fee_charge,
                      nullptr) &&
         ok;
    ok = detour(kCharacterRelay, (Method1)hook_relay, &g_relay) && ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
