// rc627gs area "auction": serializer-level pieces (Win32-free, unit tested in tests\gs_tests_auction.cpp).
//
// PqRegisterAuctionEntry (C->GS 0x644308EB). 580 object, 0x30 bytes from the factory 0x4E0970 (`push 30h`), so there
// is no room for a 627 field:
//   +20 u32 CarInventoryIDX, +24 u8 cell, +28 u32 ItemID, +32 u32 amount, +36 u32 duration, +40 u32 price, +44 u32 Tax
// 627 sends one more u32 after Tax: SellFee = 4 * Tax (see codec\auction_codec.h for the rule).
//
// Where the SellFee rule is enforced: in the body reader, because that is the only place that sees the field, and
// through the handler's own refusal. The 580 handler 0x59F1C0 does, in this order: deal-password gate, build the
// reply PrRegisterAuctionEntry with result -1, `price > 1,000,000,000` -> send that reply and return (connection
// stays), duration check (forced log-out 13437), Tax check (13442), ... So a request whose SellFee is refused gets
// its price field replaced by kAuctionRefusedPrice: the handler then answers {-1} itself, after its gate, and no
// object of the server is built or sent by the DLL. Only requests that would have passed the handler's price,
// duration and Tax checks are judged, so the outcome is the one a check placed right behind the Tax check would
// give (features\15-auction-kr-fee.md 3).
#pragma once
#include <cstring>

#include "../codec/auction_codec.h"
#include "wire.h"

namespace rc627 {
namespace gs {

const size_t kAuctionDuration = 36;
const size_t kAuctionPrice = 40;
const size_t kAuctionTax = 44;
const uint32_t kAuctionRefusedPrice = 0xFFFFFFFFu;  // > kAuctionMaxPrice: the handler's "reply -1" branch

struct AuctionRegister {
    codec::AuctionSellFee verdict = codec::AuctionSellFee::NotReached;
    bool has_sell_fee = false;
    uint32_t price = 0, duration = 0, tax = 0, sell_fee = 0;
};

// `original()` is the 580 body reader on (packet, serializer); its result is returned unchanged. The 627 field is
// read with the stream's own u32 reader only when 4 bytes are left (the fixed width readers do not look at `end`).
template <class Call>
int auction_register_read(uint8_t* packet, void* serializer, AuctionRegister* report, Call original) {
    const int result = original();
    AuctionRegister local;
    AuctionRegister& r = report ? *report : local;
    r = AuctionRegister();
    const uint8_t* stream = (const uint8_t*)reader_of(serializer);
    const uint8_t* cursor = *(const uint8_t* const*)(stream + 4);
    const uint8_t* end = *(const uint8_t* const*)(stream + 8);
    if (cursor <= end && (size_t)(end - cursor) >= 4) {
        get32(reader_of(serializer), &r.sell_fee);
        r.has_sell_fee = true;
    }
    memcpy(&r.duration, packet + kAuctionDuration, 4);
    memcpy(&r.price, packet + kAuctionPrice, 4);
    memcpy(&r.tax, packet + kAuctionTax, 4);
    r.verdict = codec::auction_check_sell_fee(r.price, r.duration, r.tax, r.has_sell_fee, r.sell_fee);
    if (r.verdict == codec::AuctionSellFee::Missing || r.verdict == codec::AuctionSellFee::Mismatch)
        memcpy(packet + kAuctionPrice, &kAuctionRefusedPrice, 4);
    return result;
}

}  // namespace gs
}  // namespace rc627
