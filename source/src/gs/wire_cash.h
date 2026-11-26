// rc627gs area "cash": the parts of the KR cash shop that need no server (Win32-free, unit tested in
// tests\gs_tests_cash.cpp). Feature 26, patch list I13 / I14, decision D15.
//
// 580 KR flow (static): PqBuyStock 0x60BD10 / PqBuyCar 0x60D820 keep the request of a cash product in the connection
// (smart pointer +0xE94), send PcBuyCashPending{0} and return; the purchase is finished when the center server relays
// the billing server's PqSlaveBuy, whose handler 0x520470 calls connection->0x617670(NWTID, NWSaleID). There is no
// billing server, so the DLL calls 0x617670 itself as soon as the handler has left a request pending. 0x617670 grants
// through the publisher's slot 18 / 21, i.e. the procedures NW_BuyCashItem / NW_BuyCashCar, which take the price from
// the account's cash balance (ray-cash627.sql) in the same transaction as the grant, and sends PrBuyStock / PrBuyCar.
//
// ARBITRARY rules (the 627 server's are not known; arbitrary-rules.csv 26-cash-shop):
//   cash is earned in the game: 500 on the first balance read of a day (RAY_GetCashBalance), level x 100 for every
//   level gained (RAY_AddCash, reason 2); purchase id (NWTID) = "RAY" + 12 decimal digits.
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace gs {

const uintptr_t kCashPendingSlot = 0xE94;   // ClientTcpCommunicator: smart pointer to the pending purchase request
// Replacement of the 9 bytes at kCashCarPriceRead (hook_table_cash.h): mov eax,[ebp-0C00h] / mov ecx,[eax+50h].
// Same lengths as the original pair (mov eax,[ebp-0B4Ch] / mov ecx,[eax+1Ch]); only the two displacements change.
const uint8_t kCashCarPricePatch[9] = {0x8B, 0x85, 0x00, 0xF4, 0xFF, 0xFF, 0x8B, 0x48, 0x50};
const int32_t kCashDailyGrant = 500;        // granted inside RAY_GetCashBalance; here for the log text only
const int32_t kCashPerLevel = 100;
const uint8_t kCashReasonLevelUp = 2;

// "RAY" + 12 decimal digits of `serial` (lowest 12 digits), zero terminated. `out` holds 16 characters.
inline void cash_nwtid(wchar_t* out, uint64_t serial) {
    out[0] = L'R';
    out[1] = L'A';
    out[2] = L'Y';
    for (int i = 14; i >= 3; i--) {
        out[i] = (wchar_t)(L'0' + serial % 10);
        serial /= 10;
    }
    out[15] = 0;
}

// A serial that grows with time and is different for purchases in the same second: seconds since 1970 (9 digits,
// wraps after 31 years) followed by a counter (3 digits).
inline uint64_t cash_serial(uint64_t unix_seconds, uint32_t counter) {
    return (unix_seconds % 1000000000ull) * 1000ull + counter % 1000u;
}

// Cash for the levels old_level + 1 .. new_level (level x 100 each). 0 when nothing was gained; levels above 1000 are
// not believed.
inline int32_t cash_level_reward(uint32_t old_level, uint32_t new_level) {
    if (new_level <= old_level || new_level > 1000) return 0;
    int32_t sum = 0;
    for (uint32_t level = old_level + 1; level <= new_level; level++) sum += (int32_t)level * kCashPerLevel;
    return sum;
}

// yyyymmdd of a local time given as seconds since 1970-01-01 (the day changes at local midnight).
inline int32_t cash_day_key(int64_t local_seconds) {
    int64_t days = local_seconds / 86400;
    if (local_seconds % 86400 < 0) days--;
    // civil-from-days (H. Hinnant)
    days += 719468;
    const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const int64_t doe = days - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    const int64_t day = doy - (153 * mp + 2) / 5 + 1;
    const int64_t month = mp < 10 ? mp + 3 : mp - 9;
    const int64_t year = yoe + era * 400 + (month <= 2 ? 1 : 0);
    return (int32_t)(year * 10000 + month * 100 + day);
}

// ---- after a purchase handler -------------------------------------------------------------------------------------------
enum CashOutcome {
    kCashNothing = 0,   // the handler left nothing pending (game money product, refusal, or it was pending before)
    kCashGranted,       // the completion granted the product
    kCashRefused,       // the completion ran and refused (no cash, product gone, ...); the client got its answer
};

// `Env` supplies the server side:
//   bool pending(void* conn)            connection +0xE94 != 0
//   bool complete(void* conn)           0x617670 with a fresh purchase id; true = granted
//   void drop_pending(void* conn)       0x795050(connection + 0xE94, 0)
//   void refresh(void* conn)            send the balance (PrGetCashBalance)
// `pending_before`: pending(conn) read before the 580 handler ran. A request that was pending before is not ours to
// complete (the handler drops every new request while one is pending).
// After this function nothing is pending on the connection whenever the handler made the request pending, whatever
// the completion did: 0x617670 leaves the request in place on its refusal paths, and a request left there would make
// the 580 handlers ignore every later purchase of the session.
template <class Env>
CashOutcome cash_after_handler(Env& env, void* conn, bool pending_before) {
    if (pending_before || !env.pending(conn)) return kCashNothing;
    const bool granted = env.complete(conn);
    if (env.pending(conn)) env.drop_pending(conn);
    env.refresh(conn);
    return granted ? kCashGranted : kCashRefused;
}

// ---- gifts of cash products -------------------------------------------------------------------------------------------
// 580 KR flow (static): PqGiftStock 0x622FD0 / PqGiftCar 0x623900 -> publisher slot 22 / 23: receiver looked up, the
// request kept in the same smart pointer +0xE94, PcGiftPending sent. The 627 client then asks "gift to <name>?" and, on
// yes, sends PcGiftConfirm for a game money product (the 580 handler 0x624420 gives it: nothing to do here) but opens
// the billing window for a cash product (client 0xC4A440 -> 0xA62D49: WM_COPYDATA to the launcher's window); without
// that window it sends PqGiftCancel, the same packet as for "no". A cash gift was finished by the billing server's
// PqSlaveGift -> connection->0x6253A0(NWTID, NWSaleID, receiver).
// ARBITRARY rule (no billing server; the 627 server's rule is not known): a gift of a cash product is given as soon as
// the server has found the receiver. PcGiftPending is NOT sent for it (the client's question could only end in
// PqGiftCancel), 0x6253A0 runs at once with a purchase id of the DLL and sends PrGiftStock / PrGiftCar; this is the
// sequence the 580 server itself uses for its "special account" branch (no PcGiftPending, reply at once).
const uintptr_t kGiftPendingVtbl = 0x8D9C98;   // PcGiftPending
const uintptr_t kStockManager = 0x964C60;      // item shop products by stock id
const uintptr_t kProductCurrency = 76;         // u8, 1 = game money, 2 = cash
const uintptr_t kProductPrice = 80;            // i32
const uintptr_t kGiftStockId = 20;             // PqGiftStock: u32 stock id
const uintptr_t kGiftStockReceiver = 32;       // PqGiftStock: receiver character id, written by slot 22
const uintptr_t kGiftCarStockId = 24;          // PqGiftCar: u32 stock id of the product (0x624B90 looks this one up)
const uintptr_t kGiftCarReceiver = 36;         // PqGiftCar: receiver character id, written by slot 23

const uintptr_t kGiftStockReplyVtbl = 0x8D9C70;  // PrGiftStock, 0x20 bytes: +20 u32 result, +24 u32 stock id, +28 u8
const size_t kGiftStockReplySize = 0x20;
const uintptr_t kGiftStockName = 24;           // PqGiftStock: receiver name (CStringW, length at data - 12)
const uint32_t kGiftResultCannotSend = 2;      // the result the 580 code uses for "not given" (client: stCanNotSendGift)

// The 580 PqGiftStock handler dereferences the product without a null test once the name is 2 characters or longer
// (0x6230E7). True = the handler must not run for this request (the DLL answers PrGiftStock{2} and releases it).
inline bool gift_stock_would_crash(uint32_t name_length, bool product_found) {
    return name_length >= 2 && !product_found;
}

// State of one run of a gift handler on a connection.
struct GiftCall {
    bool cash = false;        // the product of the request is a cash product
    bool suppressed = false;  // the slot reached its PcGiftPending and the DLL did not send it
};

// The filter at the two PcGiftPending enqueue sites: true = do not send this packet (the caller releases it instead
// of calling the enqueue 0x7625A0, which would have taken over the reference).
inline bool gift_pending_drop(GiftCall& call, const void* packet, uintptr_t pending_vtable) {
    if (!call.cash || !packet || *(const uintptr_t*)packet != pending_vtable) return false;
    call.suppressed = true;
    return true;
}

// After a gift handler. `Env` as for cash_after_handler, with complete(conn) = 0x6253A0 with the receiver stored in
// the pending request. `call.suppressed` is the proof that THIS run of the handler stored the request (the slots
// replace an older pending request without looking at it, so "nothing was pending before" is not required).
template <class Env>
CashOutcome gift_after_handler(Env& env, void* conn, const GiftCall& call) {
    if (!call.suppressed || !env.pending(conn)) return kCashNothing;
    const bool given = env.complete(conn);
    if (env.pending(conn)) env.drop_pending(conn);
    env.refresh(conn);
    return given ? kCashGranted : kCashRefused;
}

}  // namespace gs
}  // namespace rc627
