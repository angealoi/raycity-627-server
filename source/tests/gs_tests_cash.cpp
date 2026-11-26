// Area "cash": purchase id, level-up cash, the day key, what happens after a purchase handler (src\gs\wire_cash.h),
// and the bytes of the original EXE the hooks and calls of h_cash.cpp rely on.
#include <string>

#include "../src/gs/hook_table_cash.h"
#include "../src/gs/wire_cash.h"
#include "gs_tests_ray.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

RC627_TEST(cash_purchase_id) {
    wchar_t id[16];
    cash_nwtid(id, 0);
    CHECK(std::wstring(id) == L"RAY000000000000");
    cash_nwtid(id, 123456789012ull);
    CHECK(std::wstring(id) == L"RAY123456789012");
    cash_nwtid(id, 9999999999999ull);  // only the lowest 12 digits
    CHECK(std::wstring(id) == L"RAY999999999999" && id[15] == 0);
    // 2026-11-25 00:00:00 UTC = 1795564800
    CHECK(cash_serial(1795564800ull, 7) == 795564800007ull);
    CHECK(cash_serial(1795564800ull, 1007) == 795564800007ull && cash_serial(1795564801ull, 7) == 795564801007ull);
    cash_nwtid(id, cash_serial(1795564800ull, 42));
    CHECK(std::wstring(id) == L"RAY795564800042");
}

RC627_TEST(cash_rules) {
    CHECK(cash_level_reward(1, 2) == 200 && cash_level_reward(9, 10) == 1000);
    CHECK(cash_level_reward(3, 6) == 400 + 500 + 600);
    CHECK(cash_level_reward(5, 5) == 0 && cash_level_reward(6, 5) == 0 && cash_level_reward(0, 0) == 0);
    CHECK(cash_level_reward(0, 1) == 100 && cash_level_reward(1, 5000) == 0);
    const int64_t day = 86400, midnight = 20782 * day;  // 2026-11-25 local
    CHECK(cash_day_key(midnight) == 20261125 && cash_day_key(midnight + day - 1) == 20261125);
    CHECK(cash_day_key(midnight - 1) == 20261124 && cash_day_key(midnight + day) == 20261126);
    CHECK(cash_day_key(0) == 19700101 && cash_day_key(11016 * day) == 20000229 && cash_day_key(11017 * day) == 20000301);
}

namespace {
struct FakeEnv {
    bool is_pending = false;
    bool grant = true;
    bool completion_drops = true;  // 0x617670 drops the request on its grant path, not on its refusal paths
    int completes = 0, drops = 0, refreshes = 0;
    bool pending(void*) { return is_pending; }
    bool complete(void*) {
        completes++;
        if (completion_drops) is_pending = false;
        return grant;
    }
    void drop_pending(void*) {
        drops++;
        is_pending = false;
    }
    void refresh(void*) { refreshes++; }
};
}  // namespace

RC627_TEST(cash_after_handler_outcomes) {
    int conn = 0;
    {   // game money product / refusal: the handler left nothing pending
        FakeEnv env;
        CHECK(cash_after_handler(env, &conn, false) == kCashNothing && env.completes == 0 && env.refreshes == 0);
    }
    {   // a request was pending before the handler ran: the handler dropped the new one, nothing to do
        FakeEnv env;
        env.is_pending = true;
        CHECK(cash_after_handler(env, &conn, true) == kCashNothing && env.completes == 0 && env.drops == 0);
    }
    {   // granted: the completion dropped the request itself
        FakeEnv env;
        env.is_pending = true;
        CHECK(cash_after_handler(env, &conn, false) == kCashGranted);
        CHECK(env.completes == 1 && env.drops == 0 && env.refreshes == 1 && !env.is_pending);
    }
    {   // refused on a path of 0x617670 that leaves the request in place: the DLL drops it
        FakeEnv env;
        env.is_pending = true;
        env.grant = false;
        env.completion_drops = false;
        CHECK(cash_after_handler(env, &conn, false) == kCashRefused);
        CHECK(env.completes == 1 && env.drops == 1 && env.refreshes == 1 && !env.is_pending);
    }
    {   // refused by the procedure (no cash): the completion dropped the request
        FakeEnv env;
        env.is_pending = true;
        env.grant = false;
        CHECK(cash_after_handler(env, &conn, false) == kCashRefused && env.drops == 0 && !env.is_pending);
    }
}

RC627_TEST(cash_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, cash EXE byte test skipped\n"); return; }
    using namespace stage3;
    // the two handlers: one stack argument each
    CHECK(ray_site_in_exe(kBuyStockHandler) && ray_site_in_exe(kBuyStockHandlerRet) && exe_ret(0x60D81A, 4));
    CHECK(ray_site_in_exe(kBuyCarHandler) && ray_site_in_exe(kBuyCarHandlerRet) && exe_ret(0x6106E8, 4));
    // both handlers start by looking at the pending request (+0xE94) and drop the new request when there is one
    CHECK(ray_site_in_exe(kBuyStockPendingTest) && ray_site_in_exe(kBuyCarPendingTest));
    // after the 8 displaced bytes of the PqBuyCar handler comes `call __chkstk` (not displaced: relative)
    static const uint8_t call_e8[] = {0xE8};
    CHECK(exe_is(0x60D828, call_e8));
    // the completion: two stack arguments, pending request at +0xE94, dropped with 0x795050 after the grant
    CHECK(ray_site_in_exe(kCashComplete) && ray_site_in_exe(kCashCompleteRet) && exe_ret(0x618146, 8));
    CHECK(ray_site_in_exe(kCashPendingTest) && ray_site_in_exe(kCashPendingReset));
    {
        std::vector<uint8_t> b;
        int32_t rel = 0;
        CHECK(rc627_test_exe_bytes(0x617EC1 + 1, 4, b));
        memcpy(&rel, b.data(), 4);
        CHECK(0x617EC1 + 5 + rel == (int32_t)kRefAssign.addr);
        // the PqSlaveBuy handler 0x520470 is the function's caller: E8 rel32 to 0x617670 somewhere in it
        CHECK(rc627_test_exe_bytes(0x520470, 0x1B0, b));
        int calls = 0;
        for (size_t i = 0; i + 5 <= b.size(); i++) {
            if (b[i] != 0xE8) continue;
            memcpy(&rel, &b[i + 1], 4);
            if (0x520470 + (int32_t)i + 5 + rel == (int32_t)kCashComplete.addr) calls++;
        }
        CHECK(calls == 1);
    }
    CHECK(ray_site_in_exe(kRefAssign) && ray_site_in_exe(kRefAssignRet) && exe_ret(0x7950B1, 4));
    CHECK(ray_site_in_exe(kWideStringCtor) && ray_site_in_exe(kWideStringCtorRet) && exe_ret(0x462EA1, 4));
    CHECK(ray_site_in_exe(kWideStringDtor) && ray_site_in_exe(kWideStringDtorRet) && exe_ret(0x41DA5E, 0));
    // balance: slot 28 of the client communicator vtable, no stack argument, "return 0" today
    CHECK(ray_site_in_exe(kCashBalanceSlot) && exe_slot(0x8EA9A4 + 28 * 4, (uint32_t)kCashBalanceZero.addr));
    CHECK(exe_rtti_name(0x8EA9A4) == "ClientTcpCommunicator");
    CHECK(ray_site_in_exe(kCashBalanceZero) && ray_site_in_exe(kCashBalanceCall));
    CHECK(ray_site_in_exe(kCashBalanceSend) && ray_site_in_exe(kCashBalanceSendRet) && exe_ret(0x608E3D, 4));
    // NW_BuyCashCar @Price: read from the request (+0x1C) in the original, stored into wrapper argument 6
    // (buffer [ebp-0B48h] + 0x70 + 6 * 0x28 = [ebp-9E8h]); the patch keeps the lengths and the store
    CHECK(ray_site_in_exe(kCashCarPriceRead) && ray_site_in_exe(kCashCarPriceStore));
    CHECK(kCashCarPriceRead.addr + kCashCarPriceRead.len == kCashCarPriceStore.addr);
    CHECK(sizeof(kCashCarPricePatch) == kCashCarPriceRead.len);
    static_assert(-0xB48 + 0x70 + 6 * 0x28 == -0x9E8, "wrapper argument 6");
    for (size_t i = 0; i < sizeof(kCashCarPricePatch); i++)  // only the two displacements differ (-0xB4C -> -0xC00: low byte; +0x1C -> +0x50)
        CHECK((kCashCarPricePatch[i] == kCashCarPriceRead.bytes[i]) == !(i == 2 || i == 8));
    // the product definition the patch reads is the local the function tested before (same displacement -0xC00)
    CHECK(ray_site_in_exe(kCashCarProductTest));
    CHECK(memcmp(kCashCarProductTest.bytes + 2, kCashCarPricePatch + 2, 4) == 0);
    // and +0x50 is where the game money branch of the handler takes the price from
    CHECK(ray_site_in_exe(kBuyCarMoneyPrice) && kBuyCarMoneyPrice.bytes[8] == kCashCarPricePatch[8]);
}

// ---- gifts of cash products (switch cash_gift) ----------------------------------------------------------------------
RC627_TEST(cash_gift_pending_filter) {
    uintptr_t pending_packet[2] = {kGiftPendingVtbl, 0}, other_packet[2] = {0x8D5160, 0};
    {   // game money product: PcGiftPending goes out, the client confirms with PcGiftConfirm
        GiftCall call;
        CHECK(!gift_pending_drop(call, pending_packet, kGiftPendingVtbl) && !call.suppressed);
    }
    {   // cash product: PcGiftPending is dropped and the run is marked; any other class is never dropped
        GiftCall call;
        call.cash = true;
        CHECK(!gift_pending_drop(call, other_packet, kGiftPendingVtbl) && !call.suppressed);
        CHECK(!gift_pending_drop(call, nullptr, kGiftPendingVtbl) && !call.suppressed);
        CHECK(gift_pending_drop(call, pending_packet, kGiftPendingVtbl) && call.suppressed);
    }
}

RC627_TEST(cash_gift_unknown_stock_guard) {
    // name shorter than 2: the handler answers PrGiftStock{1} before it looks the product up
    CHECK(!gift_stock_would_crash(0, false) && !gift_stock_would_crash(1, false));
    // name ok, product missing: the handler would read [null + 50h]
    CHECK(gift_stock_would_crash(2, false) && gift_stock_would_crash(12, false));
    CHECK(!gift_stock_would_crash(2, true) && !gift_stock_would_crash(12, true));
}

RC627_TEST(cash_gift_after_handler_outcomes) {
    int conn = 0;
    {   // refusal before the slot stored anything (name not found, gift not allowed): nothing to do
        FakeEnv env;
        GiftCall call;
        call.cash = true;
        CHECK(gift_after_handler(env, &conn, call) == kCashNothing && env.completes == 0 && env.refreshes == 0);
    }
    {   // game money gift left pending for the client's PcGiftConfirm: not touched
        FakeEnv env;
        env.is_pending = true;
        GiftCall call;
        CHECK(gift_after_handler(env, &conn, call) == kCashNothing && env.completes == 0 && env.is_pending);
    }
    {   // cash gift: completed, the completion dropped the request
        FakeEnv env;
        env.is_pending = true;
        GiftCall call;
        call.cash = call.suppressed = true;
        CHECK(gift_after_handler(env, &conn, call) == kCashGranted);
        CHECK(env.completes == 1 && env.drops == 0 && env.refreshes == 1 && !env.is_pending);
    }
    {   // refused on a path of 0x6253A0 that keeps the request (errors 6..10): the DLL drops it
        FakeEnv env;
        env.is_pending = true;
        env.grant = false;
        env.completion_drops = false;
        GiftCall call;
        call.cash = call.suppressed = true;
        CHECK(gift_after_handler(env, &conn, call) == kCashRefused);
        CHECK(env.completes == 1 && env.drops == 1 && env.refreshes == 1 && !env.is_pending);
    }
}

static uint32_t lookup_len() { return 10; }  // mov ecx,imm32 / call rel32

RC627_TEST(cash_gift_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, cash gift EXE byte test skipped\n"); return; }
    using namespace stage3;
    // the two handlers: one stack argument each; the displaced prologues end before `mov [ebp-..], ecx`
    CHECK(ray_site_in_exe(kGiftStockHandler) && ray_site_in_exe(kGiftStockHandlerRet) && exe_ret(0x62323E, 4));
    CHECK(ray_site_in_exe(kGiftCarHandler) && ray_site_in_exe(kGiftCarHandlerRet) && exe_ret(0x623A4F, 4));
    // slots 22 / 23 of the client communicator are the KR gift functions that hold the two PcGiftPending sites
    CHECK(exe_slot(0x8EA9A4 + 22 * 4, 0x623250) && exe_slot(0x8EA9A4 + 23 * 4, 0x623A60));
    CHECK(exe_slot(0x8EA9A4 + 24 * 4, 0x624FF0));  // slot 24: NW_GiftCashItem
    CHECK(exe_rtti_name((uint32_t)kGiftPendingVtbl) == "PcGiftPending");
    CHECK(ray_site_in_exe(kGiftStockPendingClass) && ray_site_in_exe(kGiftCarPendingClass));
    {   // both replaced calls go to the enqueue, which is thiscall with one stack argument and releases it
        const Site* calls[] = {&kGiftStockPendingCall, &kGiftCarPendingCall};
        for (const Site* c : calls) {
            int32_t rel = 0;
            CHECK(ray_site_in_exe(*c));
            memcpy(&rel, c->bytes + 1, 4);
            CHECK((uint32_t)(c->addr + 5 + rel) == 0x7625A0);
            // the instruction before the call: mov ecx,[ebp-228h] / [ebp-23Ch] (the connection)
            static const uint8_t mov_ecx[] = {0x8B, 0x8D};
            CHECK(exe_is((uint32_t)c->addr - 6, mov_ecx));
        }
        CHECK(exe_ret(0x762698, 4));
        static const uint8_t release_arg[] = {0x8B, 0x4D, 0xE8, 0xE8, 0x4B, 0xF6, 0xC9, 0xFF};  // mov ecx,[arg copy] / call 0x401CE0
        CHECK(exe_is(0x76268D, release_arg) && 0x762690 + 5 + (int32_t)0xFFC9F64B == 0x401CE0);
    }
    // the completion: three stack arguments (NWTID*, sale id, receiver), the same pending slot as purchases
    CHECK(ray_site_in_exe(kGiftComplete) && ray_site_in_exe(kGiftCompleteRet) && exe_ret(0x625D7F, 0xC));
    CHECK(ray_site_in_exe(kGiftCompletePendingTest) && ray_site_in_exe(kGiftCompleteCall));
    CHECK(memcmp(kGiftCompletePendingTest.bytes + 2, kCashPendingTest.bytes + 2, 4) == 0);
    {
        int32_t rel = 0;
        memcpy(&rel, kGiftCompleteCall.bytes + 11, 4);
        CHECK((uint32_t)(kGiftCompleteCall.addr + 15 + rel) == kGiftComplete.addr);
        // the three pushes of the caller 0x520620 before it: push ecx / ... push eax / ... push ecx
        static const uint8_t push1[] = {0x8B, 0x48, 0x2C, 0x51}, push2[] = {0x8B, 0x42, 0x2C, 0x50};
        CHECK(exe_is(0x520721, push1) && exe_is(0x520728, push2));
    }
    // the product lookup: two stack arguments, manager 0x964C60 in ecx, used by both gift functions
    CHECK(ray_site_in_exe(kStockFind) && ray_site_in_exe(kStockFindRet) && exe_ret(0x4A9FA2, 8));
    CHECK(ray_site_in_exe(kGiftStockFindCall) && ray_site_in_exe(kGiftCarFindCall));
    uint32_t manager = 0;
    memcpy(&manager, kGiftStockFindCall.bytes + 1, 4);
    CHECK(manager == kStockManager && memcmp(kGiftCarFindCall.bytes, kGiftStockFindCall.bytes, 5) == 0);
    {   // stock id fields: 0x6247B0 reads request +14h, 0x624B90 request +18h, just before the lookup
        static const uint8_t stock20[] = {0x8B, 0x51, 0x14, 0x52}, stock24[] = {0x8B, 0x51, 0x18, 0x52};
        CHECK(exe_is(0x6247C8, stock20) && exe_is(0x624BA8, stock24));
        CHECK(kGiftStockId == 0x14 && kGiftCarStockId == 0x18);
    }
    {   // the unchecked product of the PqGiftStock handler: lookup at 0x6230DD, `cmp dword [eax+50h],0` right after
        // it with nothing in between, behind the name length test; the reply class PrGiftStock
        CHECK(ray_site_in_exe(kGiftStockUnchecked) && ray_site_in_exe(kGiftStockNameTest) && ray_site_in_exe(kGiftStockReplyClass));
        static const uint8_t lookup[] = {0xB9, 0x60, 0x4C, 0x96, 0x00, 0xE8, 0xD9, 0x6D, 0xE8, 0xFF};
        CHECK(exe_is(0x6230DD, lookup) && 0x6230DD + lookup_len() == kGiftStockUnchecked.addr);
        CHECK(exe_rtti_name((uint32_t)kGiftStockReplyVtbl) == "PrGiftStock" && kGiftStockName == 0x18);
        static const uint8_t jae[] = {0x0F, 0x83, 0xD7, 0x00, 0x00, 0x00};  // name length >= 2 -> 0x6230D2 (the lookup)
        CHECK(exe_is(0x622FF5, jae) && 0x622FF5 + 6 + 0xD7 == 0x6230D2);
    }
    {   // receiver fields: slot 22 stores it at request +20h (0x623838), slot 23 at +24h (0x624071), after the
        // PcGiftPending enqueue; currency: both gift functions test product +4Ch against 2
        static const uint8_t store32[] = {0x89, 0x42, 0x20}, store36[] = {0x89, 0x51, 0x24};
        CHECK(exe_is(0x623838, store32) && exe_is(0x624071, store36));
        CHECK(kGiftStockReceiver == 0x20 && kGiftCarReceiver == 0x24 && kProductCurrency == 0x4C);
        CHECK(0x623838 > kGiftStockPendingCall.addr && 0x624071 > kGiftCarPendingCall.addr);
        static const uint8_t cur_a[] = {0x0F, 0xB6, 0x48, 0x4C, 0x83, 0xF9, 0x02}, cur_b[] = {0x0F, 0xB6, 0x42, 0x4C, 0x83, 0xF8, 0x02};
        CHECK(exe_is(0x62497B, cur_a) && exe_is(0x624C04, cur_b));
    }
}
