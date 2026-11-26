// rc627 codec: auction registration of the 627 KR client (feature 15, patch list B13 / G04). No Win32.
//
// PqRegisterAuctionEntry body, 627: u32 CarInventoryIDX, u8 cell, u32 ItemID, u32 amount, u32 duration, u32 price,
// u32 Tax, u32 SellFee = 29 bytes. 580 reads the first 25.
//   Tax      registration fee, KR formula of the client (CL627 0x00A0F70F, SellTaxinOpenMarket on):
//            max(price / 100, 300), the same for 12 / 24 / 48 hours
//   SellFee  what the client shows as "on sale": 4 * Tax (CL627 0x00A1168A)
// Rules of this project for SellFee (features\arbitrary-rules.csv rows 15-auction; the original 627 server's rule is
// unknown): the server accepts the registration only when SellFee == 4 * Tax; otherwise the request is refused with
// result -1 and the connection stays.
#pragma once
#include <cstdint>

namespace rc627 {
namespace codec {

const uint32_t kAuctionMaxPrice = 1000000000u;  // 580 handler 0x59F1C0: price > 1e9 -> reply {-1}
const uint32_t kAuctionMinTax = 300;
const int kAuctionLegacyBody = 25;
const int kAuctionKrBody = 29;

inline uint32_t auction_kr_tax(uint32_t price) {
    const uint32_t t = price / 100;
    return t < kAuctionMinTax ? kAuctionMinTax : t;
}
inline uint64_t auction_kr_sell_fee(uint32_t tax) { return 4ull * tax; }
inline bool auction_duration_ok(uint32_t hours) { return hours == 12 || hours == 24 || hours == 48; }

enum class AuctionSellFee {
    Ok,          // the handler's own checks pass as far as the fields tell, and SellFee == 4 * Tax
    NotReached,  // price, duration or Tax is something the 580 handler answers itself (reply -1 / forced log-out):
                 // SellFee is not looked at, exactly as if the check sat behind the handler's Tax check
    Missing,     // the body had no SellFee (25 byte body): refused
    Mismatch,    // SellFee != 4 * Tax: refused
};

// The decision for one request. `has_sell_fee` = the body carried the 627 field.
AuctionSellFee auction_check_sell_fee(uint32_t price, uint32_t duration, uint32_t tax, bool has_sell_fee,
                                      uint32_t sell_fee);

}  // namespace codec
}  // namespace rc627
