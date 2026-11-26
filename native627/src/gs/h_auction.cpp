// rc627gs area "auction": auction registration of the 627 KR client (patch list B13, G04, the EXE side of E15;
// feature 15). Prototype: auction627-server.js (live: registration 12 h / 24 h, purchase). Spec: analysis-v2
// 50-diff-580-627\trade-car-auction\packets\PqRegisterAuctionEntry.md, 60-server627-spec\features\15-auction-kr-fee.md.
//
//   auction_register  PqRegisterAuctionEntry vtable slot 1 -> wrapper: the 580 reader 0x4E09D0 (25 bytes), then the
//                     627 u32 SellFee. SellFee must be 4 * Tax; a request that fails this is answered by the
//                     handler's own "result -1" branch (wire_auction.h explains how) and the connection stays.
//   auction_kr_tax    fee function 0x4DF910: the factors 4 (48 h) and 2 (24 h) become 1, so the server expects the
//                     KR fee max(price / 100, 300) for every duration and its Tax check 13442 passes. The duration
//                     check (13437) is untouched.
//
// Difference to the prototype: the JS accepted BOTH fees (it replaced the function's result only when the client's
// Tax was the KR value); here the 580 fee k * max(...) for 24 / 48 h is no longer accepted. 580 clients are not
// supported any more.
// The sale-time deduction of SellFee from the seller's proceeds is SQL (auction settlement), not in this file.
#include <windows.h>

#include "../common/log.h"
#include "gs.h"
#include "hook_table_auction.h"
#include "wire_auction.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);  // thiscall(this, one stack arg) retn 4
volatile long g_register_logged = 0;

int __fastcall hook_register_read(void* packet, void*, void* serializer) {
    AuctionRegister r;
    const int result = auction_register_read((uint8_t*)packet, serializer, &r, [&]() {
        return ((Method1)kAuctionRegisterRead.addr)(packet, nullptr, serializer);
    });
    switch (r.verdict) {
        case codec::AuctionSellFee::Missing:
        case codec::AuctionSellFee::Mismatch:
            // every time: a 627 client never sends this
            log_printf("auction: registration refused (reply -1): SellFee %s%u, expected %u = 4 * Tax %u (price %u, "
                       "%u h)",
                       r.has_sell_fee ? "" : "missing, ", (unsigned)r.sell_fee, (unsigned)(4 * r.tax), (unsigned)r.tax,
                       (unsigned)r.price, (unsigned)r.duration);
            break;
        case codec::AuctionSellFee::NotReached:
            log_printf("auction: registration with price %u, %u h, Tax %u (KR fee %u), SellFee %u left to the "
                       "server's own checks",
                       (unsigned)r.price, (unsigned)r.duration, (unsigned)r.tax,
                       (unsigned)codec::auction_kr_tax(r.price), (unsigned)r.sell_fee);
            break;
        default:
            if (InterlockedIncrement(&g_register_logged) <= 3)
                log_printf("auction: registration read, price %u, %u h, Tax %u, SellFee %u (first 3 logged)",
                           (unsigned)r.price, (unsigned)r.duration, (unsigned)r.tax, (unsigned)r.sell_fee);
            break;
    }
    return result;
}

}  // namespace

// Switches of this area (development only): auction_register, auction_kr_tax.
bool install_auction() {
    bool ok = true;
    if (dev_switch(L"auction_register")) {
        ok = expect(kAuctionRegisterRead) && expect(kAuctionRegisterFactory) && expect(kAuctionPriceLimit) && ok;
        ok = patch_u32("PqRegisterAuctionEntry read slot(0x4E09D0->wrapper)", kAuctionRegisterReadSlot.addr,
                       (uint32_t)kAuctionRegisterRead.addr, (uint32_t)(uintptr_t)hook_register_read) && ok;
    }
    if (dev_switch(L"auction_kr_tax")) {
        static const uint8_t one = 0x01;
        if (expect(kAuctionTaxFactors)) {
            ok = patch_bytes("auction fee factor 48h (4->1)", kAuctionTaxFactors.addr + 3, kAuctionTaxFactors.bytes + 3,
                             &one, 1) && ok;
            ok = patch_bytes("auction fee factor 24h (2->1)", kAuctionTaxFactors.addr + 12,
                             kAuctionTaxFactors.bytes + 12, &one, 1) && ok;
        } else {
            ok = false;
        }
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
