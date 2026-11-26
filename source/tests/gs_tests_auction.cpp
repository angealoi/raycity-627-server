// Area "auction": the KR registration fee, the SellFee rule on PqRegisterAuctionEntry, and the original EXE's fee
// function 0x4DF910 run as real machine code (copied out of the file), unpatched and with the two patched bytes.
#include <windows.h>

#include "../src/gs/hook_table_auction.h"
#include "../src/gs/wire_auction.h"
#include "gs_test.h"

using namespace rc627::gs;
namespace codec = rc627::codec;
using codec::AuctionSellFee;

namespace {

// the::RawBufferSSP as the readers use it (see gs_tests_trade.cpp)
struct AuctionReader { void** vt; uint8_t* cursor; uint8_t* end; };
void* __fastcall ard8(AuctionReader* r, void*, void* d) { memcpy(d, r->cursor, 1); r->cursor += 1; return d; }
void* __fastcall ard32(AuctionReader* r, void*, void* d) { memcpy(d, r->cursor, 4); r->cursor += 4; return d; }
void* g_auction_rvt[5] = {nullptr, nullptr, (void*)ard8, nullptr, (void*)ard32};

// What the 580 reader 0x4E09D0 does: u32 +20, u8 +24, u32 +28, +32, +36, +40, +44 through the stream's vtable.
int legacy_register_read(uint8_t* packet, void* serializer) {
    typedef void*(__fastcall * Rd)(void*, void*, void*);
    void* rd = *(void**)((uint8_t*)serializer + 16);
    void** vt = *(void***)rd;
    ((Rd)vt[4])(rd, nullptr, packet + 20);
    ((Rd)vt[2])(rd, nullptr, packet + 24);
    for (int off = 28; off <= 44; off += 4) ((Rd)vt[4])(rd, nullptr, packet + off);
    return 25;
}

std::vector<uint8_t> register_body(uint32_t price, uint32_t duration, uint32_t tax, bool with_fee, uint32_t fee) {
    std::vector<uint8_t> v;
    u32le(v, 31);         // CarInventoryIDX
    v.push_back(5);       // cell
    u32le(v, 18514);      // ItemID
    u32le(v, 1);          // amount
    u32le(v, duration);
    u32le(v, price);
    u32le(v, tax);
    if (with_fee) u32le(v, fee);
    return v;
}

struct ReadResult { AuctionRegister rep; uint32_t price_after; size_t consumed; int result; };
ReadResult run_read(std::vector<uint8_t> body) {
    const size_t length = body.size();
    body.resize(length + 16, 0xEE);  // bytes behind the body: must not be consumed when the field is missing
    uint8_t packet[0x30];
    memset(packet, 0xEE, sizeof(packet));
    AuctionReader rd = {g_auction_rvt, body.data(), body.data() + length};
    FakeSerializer ser = {{}, &rd};
    ReadResult out;
    out.result = auction_register_read(packet, &ser, &out.rep, [&]() { return legacy_register_read(packet, &ser); });
    memcpy(&out.price_after, packet + 40, 4);
    out.consumed = (size_t)(rd.cursor - body.data());
    return out;
}

bool exe_is(uint32_t va, const uint8_t* want, size_t n) {
    std::vector<uint8_t> b;
    return rc627_test_exe_bytes(va, n, b) && memcmp(b.data(), want, n) == 0;
}
#define EXE_IS(va, ...)                                    \
    do {                                                   \
        static const uint8_t want_[] = {__VA_ARGS__};      \
        CHECK(exe_is(va, want_, sizeof(want_)));           \
    } while (0)

// stands in for the EXE's __aulldiv (0x7333F0): four stack arguments, the callee removes them, result in edx:eax
uint64_t __stdcall test_aulldiv(uint64_t a, uint64_t b) { return a / b; }

}  // namespace

RC627_TEST(auction_kr_tax_rule) {
    CHECK(codec::auction_kr_tax(0) == 300 && codec::auction_kr_tax(29999) == 300 && codec::auction_kr_tax(30000) == 300);
    CHECK(codec::auction_kr_tax(30100) == 301 && codec::auction_kr_tax(10000) == 300);
    CHECK(codec::auction_kr_tax(1000000000u) == 10000000u && codec::auction_kr_tax(0xFFFFFFFFu) == 42949672u);
    CHECK(codec::auction_kr_sell_fee(300) == 1200 && codec::auction_kr_sell_fee(0x7FFFFFFFu) == 0x1FFFFFFFCull);
    CHECK(codec::auction_duration_ok(12) && codec::auction_duration_ok(24) && codec::auction_duration_ok(48));
    CHECK(!codec::auction_duration_ok(0) && !codec::auction_duration_ok(36) && !codec::auction_duration_ok(72));
    // verdicts
    CHECK(codec::auction_check_sell_fee(10000, 24, 300, true, 1200) == AuctionSellFee::Ok);
    CHECK(codec::auction_check_sell_fee(10000, 24, 300, true, 1199) == AuctionSellFee::Mismatch);
    CHECK(codec::auction_check_sell_fee(10000, 24, 300, true, 0) == AuctionSellFee::Mismatch);
    CHECK(codec::auction_check_sell_fee(10000, 24, 300, false, 0) == AuctionSellFee::Missing);
    // what the handler answers itself: SellFee is not judged
    CHECK(codec::auction_check_sell_fee(10000, 24, 600, true, 2400) == AuctionSellFee::NotReached);   // 580 fee
    CHECK(codec::auction_check_sell_fee(10000, 36, 300, true, 7) == AuctionSellFee::NotReached);      // duration
    CHECK(codec::auction_check_sell_fee(1000000001u, 24, 10000000u, true, 7) == AuctionSellFee::NotReached);
    CHECK(codec::auction_check_sell_fee(1000000000u, 48, 10000000u, true, 40000000u) == AuctionSellFee::Ok);
}

RC627_TEST(auction_register_read_rule) {
    // 627 body, 29 bytes, the client's values for 24 h / price 10,000
    ReadResult r = run_read(register_body(10000, 24, 300, true, 1200));
    CHECK(r.result == 25 && r.consumed == (size_t)codec::kAuctionKrBody);
    CHECK(r.rep.verdict == AuctionSellFee::Ok && r.rep.has_sell_fee && r.rep.sell_fee == 1200 && r.rep.tax == 300 &&
          r.rep.price == 10000 && r.rep.duration == 24 && r.price_after == 10000);
    // 12 h and 48 h: the same fee
    CHECK(run_read(register_body(10000, 12, 300, true, 1200)).rep.verdict == AuctionSellFee::Ok);
    CHECK(run_read(register_body(250000, 48, 2500, true, 10000)).rep.verdict == AuctionSellFee::Ok);
    // wrong SellFee: refused through the handler's price limit, whole body consumed (no length mismatch)
    r = run_read(register_body(10000, 24, 300, true, 300));
    CHECK(r.rep.verdict == AuctionSellFee::Mismatch && r.price_after == kAuctionRefusedPrice &&
          r.consumed == (size_t)codec::kAuctionKrBody && r.rep.price == 10000);
    static_assert(kAuctionRefusedPrice > codec::kAuctionMaxPrice, "must take the handler's price limit branch");
    // 580 shaped body (25 bytes): nothing read behind it, refused
    r = run_read(register_body(10000, 24, 300, false, 0));
    CHECK(r.rep.verdict == AuctionSellFee::Missing && !r.rep.has_sell_fee && r.price_after == kAuctionRefusedPrice &&
          r.consumed == (size_t)codec::kAuctionLegacyBody);
    // Tax that the handler rejects itself (580 fee for 24 h): the request is passed on untouched, SellFee consumed
    r = run_read(register_body(10000, 24, 600, true, 2400));
    CHECK(r.rep.verdict == AuctionSellFee::NotReached && r.price_after == 10000 &&
          r.consumed == (size_t)codec::kAuctionKrBody);
    // bad duration, price above the limit: untouched as well
    r = run_read(register_body(10000, 36, 300, true, 99));
    CHECK(r.rep.verdict == AuctionSellFee::NotReached && r.price_after == 10000);
    r = run_read(register_body(2000000000u, 24, 20000000u, true, 99));
    CHECK(r.rep.verdict == AuctionSellFee::NotReached && r.price_after == 2000000000u);
    // null report pointer
    {
        std::vector<uint8_t> body = register_body(10000, 24, 300, true, 5);
        uint8_t packet[0x30] = {};
        AuctionReader rd = {g_auction_rvt, body.data(), body.data() + body.size()};
        FakeSerializer ser = {{}, &rd};
        auction_register_read(packet, &ser, nullptr, [&]() { return legacy_register_read(packet, &ser); });
        uint32_t price;
        memcpy(&price, packet + 40, 4);
        CHECK(price == kAuctionRefusedPrice && rd.cursor == rd.end);
    }
}

RC627_TEST(auction_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, auction EXE byte test skipped\n"); return; }
    // vtable 0x8E1F8C: [1] read 0x4E09D0, [2] write 0x4E0AA0
    EXE_IS(0x8E1F8C, 0x20, 0x49, 0x43, 0x00, 0xD0, 0x09, 0x4E, 0x00, 0xA0, 0x0A, 0x4E, 0x00);
    // reader's last read (u32 into +2Ch) and its end: thiscall, ret 4
    EXE_IS(0x4E0A7F, 0x8B, 0x4D, 0xFC, 0x83, 0xC1, 0x2C, 0x51);
    EXE_IS(0x4E0A94, 0x8B, 0x42, 0x10, 0xFF, 0xD0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00);
    // the handler's caller side of the fee function: push duration(+24h) / push price(+28h) / call 0x4DF910 /
    // add esp,8 / cmp [packet+2Ch],eax / je (equal: go on)
    EXE_IS(0x59F3A0, 0x8B, 0x85, 0xC0, 0xFD, 0xFF, 0xFF, 0x8B, 0x48, 0x24, 0x51, 0x8B, 0x95, 0xC0, 0xFD, 0xFF, 0xFF, 0x8B,
           0x42, 0x28, 0x50, 0xE8, 0x57, 0x05, 0xF4, 0xFF, 0x83, 0xC4, 0x08, 0x8B, 0x8D, 0xC0, 0xFD, 0xFF, 0xFF, 0x39,
           0x41, 0x2C, 0x74, 0x54, 0x68, 0x82, 0x34, 0x00, 0x00);
    static_assert(0x59F3B4 + 5 + (int32_t)0xFFF40557 == 0x4DF910, "fee call target");
    // the price limit branch sends the reply built with result -1 and returns (jbe = price within the limit)
    CHECK(exe_is((uint32_t)kAuctionPriceLimit.addr, kAuctionPriceLimit.bytes, kAuctionPriceLimit.len));
    // duration check 0x4DF8E0: 12 / 24 / 48
    EXE_IS(0x4DF8EA, 0x83, 0x7D, 0xFC, 0x0C, 0x74, 0x0E, 0x83, 0x7D, 0xFC, 0x18, 0x74, 0x08, 0x83, 0x7D, 0xFC, 0x30, 0x74, 0x02);
    CHECK(kAuctionTaxFactors.addr + 3 == 0x4DF93A && kAuctionTaxFactors.addr + 12 == 0x4DF943);

    // ---- 0x4DF910 as machine code: 0x77 bytes, one relative call (to __aulldiv at 0x7333F0) at +0x4E
    std::vector<uint8_t> fn;
    CHECK(rc627_test_exe_bytes(0x4DF910, 0x77, fn));
    if (fn.size() != 0x77) return;
    CHECK(fn[0x4E] == 0xE8 && fn[0x76] == 0xC3);  // call rel32 ... plain ret (cdecl)
    int32_t rel;
    memcpy(&rel, fn.data() + 0x4F, 4);
    CHECK(0x4DF95E + 5 + rel == 0x7333F0);
    // __aulldiv removes its 16 bytes of arguments itself: ret 10h
    {
        std::vector<uint8_t> div;
        CHECK(rc627_test_exe_bytes(0x7333F0, 0x80, div));
        bool ret16 = false;
        for (size_t i = 0; i + 2 < div.size(); i++)
            if (div[i] == 0xC2 && div[i + 1] == 0x10 && div[i + 2] == 0x00) ret16 = true;
        CHECK(ret16);
    }
    uint8_t* mem = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    CHECK(mem != nullptr);
    if (!mem) return;
    typedef uint32_t(__cdecl * FeeFn)(uint32_t price, uint32_t duration);
    auto load = [&](bool patched) {
        memcpy(mem, fn.data(), fn.size());
        const int32_t to_div = (int32_t)((uintptr_t)test_aulldiv - (uintptr_t)(mem + 0x4E + 5));
        memcpy(mem + 0x4F, &to_div, 4);
        if (patched) {  // exactly what h_auction.cpp writes
            mem[kAuctionTaxFactors.addr + 3 - 0x4DF910] = 1;
            mem[kAuctionTaxFactors.addr + 12 - 0x4DF910] = 1;
        }
        FlushInstructionCache(GetCurrentProcess(), mem, fn.size());
        return (FeeFn)mem;
    };
    static const uint32_t prices[] = {0, 1, 100, 29999, 30000, 30099, 30100, 10000, 123456, 999999999u, 1000000000u, 0xFFFFFFFFu};
    // unpatched: the 580 fee max(k * price / 100, 300 * k), k = 1 / 2 / 4
    FeeFn fee = load(false);
    CHECK(fee(10000, 12) == 300 && fee(10000, 24) == 600 && fee(10000, 48) == 1200);
    CHECK(fee(100000, 12) == 1000 && fee(100000, 24) == 2000 && fee(100000, 48) == 4000);
    // patched: the KR fee for every duration, equal to the codec's rule (and so to the SellFee rule's Tax)
    fee = load(true);
    for (uint32_t price : prices)
        for (uint32_t hours : {12u, 24u, 48u}) CHECK(fee(price, hours) == codec::auction_kr_tax(price));
    CHECK(fee(10000, 24) == 300 && fee(10000, 48) == 300 && fee(250000, 48) == 2500);
    VirtualFree(mem, 0, MEM_RELEASE);
}
