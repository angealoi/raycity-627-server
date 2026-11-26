// rc627gs area "cash" (stage 4, feature 26, patch list I13 / I14, decision D15): the KR cash shop without a billing
// server. Rules and the reasons are in wire_cash.h; the money side is ray-cash627.sql.
//
//   cash_shop   detours of the PqBuyStock (0x60BD10) and PqBuyCar (0x60D820) handlers: when the 580 handler has left
//               the request pending (KR: PcBuyCashPending sent, waiting for the billing server), the DLL calls the
//               server's own completion 0x617670 at once, with a purchase id it makes ("RAY" + 12 digits). 0x617670
//               runs NW_BuyCashItem / NW_BuyCashCar (cash taken and product granted in one transaction), reloads and
//               sends the inventories and sends PrBuyStock / PrBuyCar. Whatever it answered, nothing stays pending.
//               Then the balance is sent (PrGetCashBalance).
//               vtable slot 28 of ClientTcpCommunicator (0x8EAA14, was "return 0"): the balance of the account from
//               RAY_GetCashBalance, which also grants the daily cash.
//               0x61555C (publisher slot 21): the @Price of NW_BuyCashCar is the product definition's price (+0x50),
//               not the price field of the client's PqBuyCar (found live 2026-11-25: a request with price 0 got the
//               car for 0 cash).
//               Level-up cash: the tick of h_play.h compares the racer's level with the one seen before on this
//               connection and calls RAY_AddCash.
//   cash_gift   detours of the PqGiftStock (0x622FD0) and PqGiftCar (0x623900) handlers and a filter at the two
//               PcGiftPending enqueue calls (0x62381E, 0x624057): a gift of a CASH product is given as soon as the
//               server has found the receiver, with the server's own 0x6253A0 (what the billing server's PqSlaveGift
//               ran): NW_GiftCashItem takes the cash and makes the gift row, PrGiftStock / PrGiftCar go to the
//               client, no PcGiftPending is sent. Game money gifts are untouched: PcGiftPending -> the client's
//               PcGiftConfirm -> 0x624420 (wire_cash.h has the reasons).
// Not covered: the operator command "addcash" (RAY_AddCash with reason 3 exists; nothing calls it), the client
// setting Cash2Free.
// Not run live. Without the SQL of ray-cash627.sql a cash purchase is answered with the server's failure code
// (the NW_ procedures are missing) and the balance reads 0.
#include <map>

#include "../common/log.h"
#include "db.h"
#include "gs.h"
#include "h_play.h"
#include "hook_table_cash.h"
#include "hook_table_core.h"
#include "s4.h"
#include "wire_cash.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* HandlerFn)(void* conn, void* edx, void* packet);
HandlerFn g_buy_stock = nullptr;
HandlerFn g_buy_car = nullptr;

struct Seen {
    uint32_t character = 0;
    uint32_t level = 0;
};
s4::ConnMap<Seen>* g_seen = nullptr;

SRWLOCK g_lock = SRWLOCK_INIT;
std::map<uint32_t, int32_t>* g_balances = nullptr;  // AccountID -> last balance the database reported
volatile long g_counter = 0;
volatile long g_logged = 0;

int64_t local_seconds() {
    FILETIME utc, local;
    GetSystemTimeAsFileTime(&utc);
    if (!FileTimeToLocalFileTime(&utc, &local)) local = utc;
    ULARGE_INTEGER u;
    u.LowPart = local.dwLowDateTime;
    u.HighPart = local.dwHighDateTime;
    return (int64_t)((u.QuadPart - 116444736000000000ULL) / 10000000ULL);
}

uint64_t unix_seconds() {
    FILETIME utc;
    GetSystemTimeAsFileTime(&utc);
    ULARGE_INTEGER u;
    u.LowPart = utc.dwLowDateTime;
    u.HighPart = utc.dwHighDateTime;
    return (u.QuadPart - 116444736000000000ULL) / 10000000ULL;
}

void remember(uint32_t account, int32_t balance) {
    AcquireSRWLockExclusive(&g_lock);
    (*g_balances)[account] = balance;
    ReleaseSRWLockExclusive(&g_lock);
}

int32_t remembered(uint32_t account) {
    AcquireSRWLockShared(&g_lock);
    auto it = g_balances->find(account);
    const int32_t balance = it == g_balances->end() ? 0 : it->second;
    ReleaseSRWLockShared(&g_lock);
    return balance;
}

// Balance of the connection's account; the first read of a local day grants the daily cash. Bounded wait (db.h).
// Without an answer: what the database said last in this process, else 0.
int32_t read_balance(void* conn) {
    const uint32_t account = s4::account_id(conn);
    if (!account) return 0;
    db::Call c = db::make_call(L"RAY_GetCashBalance", s4::character_id(conn));
    db::in(c, (int32_t)account);
    db::in(c, cash_day_key(local_seconds()));
    db::out(c);
    db::out(c);
    db::Result r;
    if (!db::call(c, r)) {
        if (InterlockedIncrement(&g_logged) <= 10)
            log_printf("cash: balance of account %u: the database gave no answer, %d sent (first 10 logged)",
                       (unsigned)account, (int)remembered(account));
        return remembered(account);
    }
    const int32_t balance = r.value[2] < 0 ? 0 : r.value[2];
    remember(account, balance);
    if (r.value[3] > 0)
        log_printf("cash: account %u: daily cash %d granted, balance %d", (unsigned)account, (int)r.value[3],
                   (int)balance);
    return balance;
}

void send_balance(void* conn, int32_t balance) {
    typedef void(__fastcall * SendFn)(void* conn, void* edx, int32_t balance);
    ((SendFn)kCashBalanceSend.addr)(conn, nullptr, balance < 0 ? 0 : balance);
}

// vtable slot 28: thiscall(ecx=connection) -> eax = balance (the PqGetCashBalance handler sends it)
int __fastcall slot_cash_balance(void* conn, void*) { return read_balance(conn); }

// ---- purchases ------------------------------------------------------------------------------------------------------------
struct LiveEnv {
    wchar_t nwtid[16];
    bool pending(void* conn) { return s4::conn_u32(conn, kCashPendingSlot) != 0; }
    bool complete(void* conn) {
        typedef void*(__fastcall * CtorFn)(void* self, void* edx, const wchar_t* text);
        typedef int(__fastcall * DtorFn)(void* self, void* edx);
        typedef char(__fastcall * CompleteFn)(void* conn, void* edx, void* nwtid, int32_t sale_id);
        const uint32_t counter = (uint32_t)InterlockedIncrement(&g_counter);
        cash_nwtid(nwtid, cash_serial(unix_seconds(), counter));
        void* text = nullptr;  // a CStringW is one pointer
        ((CtorFn)kWideStringCtor.addr)(&text, nullptr, nwtid);
        const char granted = ((CompleteFn)kCashComplete.addr)(conn, nullptr, &text, (int32_t)(counter & 0x7FFFFFFF));
        ((DtorFn)kWideStringDtor.addr)(&text, nullptr);
        return granted != 0;
    }
    void drop_pending(void* conn) {
        typedef void*(__fastcall * AssignFn)(void* slot, void* edx, void* object);
        ((AssignFn)kRefAssign.addr)((uint8_t*)conn + kCashPendingSlot, nullptr, nullptr);
    }
    void refresh(void* conn) { send_balance(conn, read_balance(conn)); }
};

int after_handler(void* conn, void* packet, HandlerFn original, const char* what) {
    if (!is_client(conn)) return original(conn, nullptr, packet);
    LiveEnv env;
    env.nwtid[0] = 0;
    const bool before = env.pending(conn);
    const int result = original(conn, nullptr, packet);  // releases the packet: it is not touched below
    const CashOutcome outcome = cash_after_handler(env, conn, before);
    if (outcome != kCashNothing)
        log_printf("cash: %s of character %u (account %u) was left pending: completed as %ls: %s", what,
                   (unsigned)s4::character_id(conn), (unsigned)s4::account_id(conn), env.nwtid,
                   outcome == kCashGranted ? "granted" : "refused by the server (its reply went to the client)");
    return result;
}

int __fastcall hook_buy_stock(void* conn, void*, void* packet) { return after_handler(conn, packet, g_buy_stock, "PqBuyStock"); }
int __fastcall hook_buy_car(void* conn, void*, void* packet) { return after_handler(conn, packet, g_buy_car, "PqBuyCar"); }

// ---- gifts of cash products ---------------------------------------------------------------------------------------------
HandlerFn g_gift_stock = nullptr;
HandlerFn g_gift_car = nullptr;
s4::ConnMap<GiftCall>* g_gift = nullptr;  // the gift handler running on a connection (same thread as the slot's enqueue)

// Currency of the item shop product `stock_id`: true = cash. False when there is no such product (*found = false).
bool product_is_cash(uint32_t stock_id, int32_t* price, bool* found) {
    typedef void*(__fastcall * FindFn)(void* manager, void* edx, void** out, uint32_t stock_id);
    typedef int(__fastcall * ReleaseFn)(void* object, void* edx);
    void* product = nullptr;
    ((FindFn)kStockFind.addr)((void*)kStockManager, nullptr, &product, stock_id);
    *found = product != nullptr;
    if (!product) return false;
    const bool cash = *((const uint8_t*)product + kProductCurrency) == 2;
    *price = *(const int32_t*)((const uint8_t*)product + kProductPrice);
    ((ReleaseFn)kReleasePacket.addr)(product, nullptr);
    return cash;
}

// replaces `call 0x7625A0` at the PcGiftPending site of slot 22 / 23: thiscall(ecx=connection, packet) retn 4
int __fastcall hook_gift_pending_enqueue(void* conn, void*, void* packet) {
    typedef int(__fastcall * EnqueueFn)(void* conn, void* edx, void* packet);
    typedef int(__fastcall * ReleaseFn)(void* object, void* edx);
    const bool drop = is_client(conn) &&
                      g_gift->with(conn, [&](GiftCall& call) { return gift_pending_drop(call, packet, kGiftPendingVtbl); });
    if (!drop) return ((EnqueueFn)kEnqueue.addr)(conn, nullptr, packet);
    ((ReleaseFn)kReleasePacket.addr)(packet, nullptr);  // the reference the caller took for the enqueue
    return 0;  // the two call sites do not use the result
}

struct GiftEnv : LiveEnv {
    uintptr_t receiver_field = 0;
    uint32_t receiver = 0;
    bool complete(void* conn) {
        typedef void*(__fastcall * CtorFn)(void* self, void* edx, const wchar_t* text);
        typedef int(__fastcall * DtorFn)(void* self, void* edx);
        typedef char(__fastcall * CompleteFn)(void* conn, void* edx, void* nwtid, int32_t sale_id, uint32_t receiver);
        const uint8_t* request = (const uint8_t*)(uintptr_t)s4::conn_u32(conn, kCashPendingSlot);
        receiver = *(const uint32_t*)(request + receiver_field);
        const uint32_t counter = (uint32_t)InterlockedIncrement(&g_counter);
        cash_nwtid(nwtid, cash_serial(unix_seconds(), counter));
        void* text = nullptr;  // a CStringW is one pointer
        ((CtorFn)kWideStringCtor.addr)(&text, nullptr, nwtid);
        const char given =
            ((CompleteFn)kGiftComplete.addr)(conn, nullptr, &text, (int32_t)(counter & 0x7FFFFFFF), receiver);
        ((DtorFn)kWideStringDtor.addr)(&text, nullptr);
        return given != 0;
    }
};

volatile long g_gift_unknown_logged = 0;

int gift_handler(void* conn, void* packet, HandlerFn original, const char* what, uintptr_t stock_field,
                 uintptr_t receiver_field) {
    if (!is_client(conn) || !packet) return original(conn, nullptr, packet);
    const uint32_t stock = *(const uint32_t*)((const uint8_t*)packet + stock_field);
    int32_t price = 0;
    bool found = false;
    const bool cash = product_is_cash(stock, &price, &found);
    if (original == g_gift_stock) {
        // the 580 handler would read the price through a null pointer (hook_table_cash.h kGiftStockUnchecked)
        const uint8_t* name = *(const uint8_t* const*)((const uint8_t*)packet + kGiftStockName);
        const uint32_t name_length = name ? *(const uint32_t*)(name - 12) : 0;
        if (gift_stock_would_crash(name_length, found)) {
            if (void* reply = reg::new_packet(kGiftStockReplySize, (void**)kGiftStockReplyVtbl)) {
                *(uint32_t*)((uint8_t*)reply + 20) = kGiftResultCannotSend;
                reg::send(conn, reply);
            }
            reg::release(packet);  // what the handler does with its request on every path
            if (InterlockedIncrement(&g_gift_unknown_logged) <= 10)
                log_printf("cash: PqGiftStock of character %u: no product with stock id %u; answered PrGiftStock{%u}, "
                           "the 580 handler (which reads that product without a null test) not run (first 10 logged)",
                           (unsigned)s4::character_id(conn), (unsigned)stock, (unsigned)kGiftResultCannotSend);
            return 0;
        }
    }
    g_gift->with(conn, [&](GiftCall& call) {
        call.cash = cash;
        call.suppressed = false;
        return 0;
    });
    const int result = original(conn, nullptr, packet);  // releases the packet: it is not touched below
    const GiftCall call = g_gift->with(conn, [](GiftCall& c) { return c; });
    g_gift->erase(conn);
    GiftEnv env;
    env.nwtid[0] = 0;
    env.receiver_field = receiver_field;
    const CashOutcome outcome = gift_after_handler(env, conn, call);
    if (outcome != kCashNothing)
        log_printf("cash: %s of character %u (account %u): stock %u is a cash product (price %d), no billing server: "
                   "PcGiftPending not sent, completed as %ls for receiver %u: %s",
                   what, (unsigned)s4::character_id(conn), (unsigned)s4::account_id(conn), (unsigned)stock, (int)price,
                   env.nwtid, (unsigned)env.receiver,
                   outcome == kCashGranted ? "given" : "refused by the server (its reply went to the client)");
    return result;
}

int __fastcall hook_gift_stock(void* conn, void*, void* packet) {
    return gift_handler(conn, packet, g_gift_stock, "PqGiftStock", kGiftStockId, kGiftStockReceiver);
}
int __fastcall hook_gift_car(void* conn, void*, void* packet) {
    return gift_handler(conn, packet, g_gift_car, "PqGiftCar", kGiftCarStockId, kGiftCarReceiver);
}

// ---- level-up cash ----------------------------------------------------------------------------------------------------------
void cash_enter(void* conn, uint32_t character) {
    const uint32_t level = character_level(conn);
    g_seen->with(conn, [&](Seen& s) {
        s.character = character;
        s.level = level;
        return 0;
    });
}

void cash_tick(void* conn, uint32_t character, uint64_t) {
    const uint32_t level = character_level(conn);
    const int32_t reward = g_seen->with(conn, [&](Seen& s) {
        if (s.character != character) {  // entry not seen for this racer: start from the current level
            s.character = character;
            s.level = level;
            return 0;
        }
        const int32_t r = cash_level_reward(s.level, level);
        if (level > s.level) s.level = level;
        return r;
    });
    if (reward <= 0) return;
    const uint32_t account = s4::account_id(conn);
    db::Call c = db::make_call(L"RAY_AddCash", character);
    db::in(c, (int32_t)account);
    db::in(c, reward);
    db::in(c, kCashReasonLevelUp);
    db::in(c, (int32_t)character);
    db::out(c);
    db::Result r;
    if (db::call(c, r)) {
        remember(account, r.value[4]);
        send_balance(conn, r.value[4]);
        log_printf("cash: character %u reached level %u: %d cash, balance of account %u is %d", (unsigned)character,
                   (unsigned)level, (int)reward, (unsigned)account, (int)r.value[4]);
    } else {
        db::post(c);  // kept and sent when the database is back
        log_printf("cash: character %u reached level %u: %d cash queued (the database gave no answer)",
                   (unsigned)character, (unsigned)level, (int)reward);
    }
}

void cash_forget(void* conn) {
    if (g_seen) g_seen->erase(conn);
    if (g_gift) g_gift->erase(conn);
}

// Gifts of cash products. Uses the purchase id / balance helpers above, so it is installed with cash_shop only.
bool install_cash_gift() {
    g_gift = new s4::ConnMap<GiftCall>();
    bool ok = expect(kGiftStockHandlerRet) && expect(kGiftCarHandlerRet) && expect(kGiftStockPendingClass) &&
              expect(kGiftCarPendingClass) && expect(kGiftComplete) && expect(kGiftCompleteRet) &&
              expect(kGiftCompletePendingTest) && expect(kGiftCompleteCall) && expect(kStockFind) &&
              expect(kStockFindRet) && expect(kGiftStockFindCall) && expect(kGiftCarFindCall) && expect(kEnqueue) &&
              expect(kReleasePacket) && expect(kGiftStockUnchecked) && expect(kGiftStockNameTest) &&
              expect(kGiftStockReplyClass);
    if (!ok) return false;
    ok = call_replace("gift_stock_pending_filter(0x62381E)", kGiftStockPendingCall.addr, kEnqueue.addr,
                      (void*)hook_gift_pending_enqueue, nullptr) &&
         ok;
    ok = call_replace("gift_car_pending_filter(0x624057)", kGiftCarPendingCall.addr, kEnqueue.addr,
                      (void*)hook_gift_pending_enqueue, nullptr) &&
         ok;
    ok = detour(kGiftStockHandler, (HandlerFn)hook_gift_stock, &g_gift_stock) && ok;
    ok = detour(kGiftCarHandler, (HandlerFn)hook_gift_car, &g_gift_car) && ok;
    return ok;
}

}  // namespace

// Switches of this area (development only): cash_shop, cash_gift (needs cash_shop). The level-up cash needs the area
// "play" (switch play_event) for the entry / tick ring.
bool install_cash() {
    if (!dev_switch(L"cash_shop")) return true;
    g_seen = new s4::ConnMap<Seen>();
    g_balances = new std::map<uint32_t, int32_t>();
    bool ok = expect(kBuyStockHandlerRet) && expect(kBuyCarHandlerRet) && expect(kBuyStockPendingTest) &&
              expect(kBuyCarPendingTest) && expect(kCashComplete) &&
              expect(kCashCompleteRet) && expect(kCashPendingTest) && expect(kCashPendingReset) && expect(kRefAssign) &&
              expect(kRefAssignRet) && expect(kWideStringCtor) && expect(kWideStringCtorRet) && expect(kWideStringDtor) &&
              expect(kWideStringDtorRet) && expect(kCashBalanceZero) && expect(kCashBalanceCall) &&
              expect(kCashBalanceSend) && expect(kCashBalanceSendRet) && expect(kCashCarPriceStore) &&
              expect(kCashCarProductTest) && expect(kBuyCarMoneyPrice);
    if (!ok) return false;
    // NW_BuyCashCar @Price: the product definition's price instead of the number the client sent (wire_cash.h)
    ok = patch_bytes("cash_car_price(request+0x1C -> product+0x50)", kCashCarPriceRead.addr, kCashCarPriceRead.bytes,
                     kCashCarPricePatch, sizeof(kCashCarPricePatch)) &&
         ok;
    ok = detour(kBuyStockHandler, (HandlerFn)hook_buy_stock, &g_buy_stock) && ok;
    ok = detour(kBuyCarHandler, (HandlerFn)hook_buy_car, &g_buy_car) && ok;
    ok = patch_u32("cash_balance_slot28(0x608D50->DLL)", kCashBalanceSlot.addr, (uint32_t)kCashBalanceZero.addr,
                   (uint32_t)(uintptr_t)slot_cash_balance) &&
         ok;
    if (dev_switch(L"cash_gift")) ok = install_cash_gift() && ok;
    at_session_end(cash_forget);
    at_character_enter(cash_enter);
    at_character_tick(cash_tick);
    return ok;
}

}  // namespace gs
}  // namespace rc627
