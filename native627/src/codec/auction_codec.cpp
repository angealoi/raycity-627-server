#include "auction_codec.h"

namespace rc627 {
namespace codec {

AuctionSellFee auction_check_sell_fee(uint32_t price, uint32_t duration, uint32_t tax, bool has_sell_fee,
                                      uint32_t sell_fee) {
    // order of the 580 handler 0x59F1C0: price > 1e9 (reply -1), duration (13437), Tax (13442)
    if (price > kAuctionMaxPrice || !auction_duration_ok(duration) || tax != auction_kr_tax(price))
        return AuctionSellFee::NotReached;
    if (!has_sell_fee) return AuctionSellFee::Missing;
    return (uint64_t)sell_fee == auction_kr_sell_fee(tax) ? AuctionSellFee::Ok : AuctionSellFee::Mismatch;
}

}  // namespace codec
}  // namespace rc627
