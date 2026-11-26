// rc627gs area "trade": serializer-level pieces (Win32-free, unit tested in tests\gs_tests_trade.cpp).
//
// What 627 changed in the player trade (analysis-v2 50-diff-580-627\trade-car-auction, audit 90-audit\packets-2):
//   C->GS PqTrade                      u32, u8, u32            + u32 (never set by the client)          B06
//   C->GS PqTradeConfirmState          u8, u32, wstr hash      + u32 openKey, new hash text             B07 / G03c
//   C->GS PqTradeMoney                 u32                     (580 also read a wstr hash)              B08 / G03b
//   C->GS PqTradeMoveToTradeInventory  u32, u8, u32, vec, u8   (580 also read a wstr hash)              B09 / G03a
//   GS->C PcTradeMoney                 u32 x4                  (580 also wrote a u32 nonce)             C03
//   GS->C PcTradeInventoryChange       ... u32                 (580 also wrote a u32 nonce)             C04
//   GS->C PcTradeOpen                  u32 id, u32, wstr, u32 openKey: same layout, 580 always sent 0   feature 16
#pragma once
#include <cstring>

#include "../codec/trade_codec.h"
#include "wire.h"

namespace rc627 {
namespace gs {

// PcTradeOpen object (0x24 bytes, built in 0x709FE0)
const size_t kTradeOpenTradeId = 20;
const size_t kTradeOpenKey = 32;
// ClientTcpCommunicator
const size_t kConnTradeId = 0xE98;     // u32 [934]: id of the open trade, 0 = none (0x709FE0, 0x70B560)
const size_t kConnTradeNonce = 0xF78;  // u32 [990]: the 580 trade nonce (rand() in the Move / Money handlers)

// The text the 627 client hashes for PqTradeConfirmState (CL627 0x00BB21B2). The 580 text at 0x8F2B88 is the same
// without ".%d".
const wchar_t kTradeConfirmFormat[] = L"%d|%d|ReiCty!GoGo|%d.%d";

// ---- 627-only trailing u32 of a request ----------------------------------------------------------------------------
struct TradeTail {
    bool present = false;  // false: the body ended where the 580 reader stopped (nothing read)
    uint32_t value = 0;
};

// Reads one u32 with the stream's own reader when at least 4 bytes are left. The stream's fixed width readers do not
// look at `end`, so the test is made here: a body without the field is left exactly as the 580 reader left it.
inline bool take_tail_u32(void* serializer, uint32_t* out) {
    const uint8_t* stream = (const uint8_t*)reader_of(serializer);
    const uint8_t* cursor = *(const uint8_t* const*)(stream + 4);
    const uint8_t* end = *(const uint8_t* const*)(stream + 8);
    if (cursor > end || (size_t)(end - cursor) < 4) return false;
    get32(reader_of(serializer), out);
    return true;
}

// `original()` is the 580 body reader on (packet, serializer); its result is returned unchanged.
template <class Call>
int trade_read_with_tail(void* serializer, TradeTail* tail, Call original) {
    const int result = original();
    TradeTail local;
    TradeTail& t = tail ? *tail : local;
    t.present = take_tail_u32(serializer, &t.value);
    return result;
}

// ---- open key --------------------------------------------------------------------------------------------------------
// PcTradeOpen: the key goes into the object right before the 580 writer serialises it (the writer reads +32 after
// the name), so both packets of a trade (same id at +20) carry the same value.
inline uint32_t stamp_trade_open(uint8_t* packet, uint32_t (*key_of)(uint32_t trade_id)) {
    uint32_t trade;
    memcpy(&trade, packet + kTradeOpenTradeId, 4);
    const uint32_t key = key_of(trade);
    memcpy(packet + kTradeOpenKey, &key, 4);
    return key;
}

// PqTradeConfirmState check: what the handler 0x598DC0 must compare the client's hash with. `nonce_slot` is the
// address of the connection's +0xF78 (the handler passes it instead of the nonce's value, see h_trade.cpp).
struct TradeConfirm {
    uint32_t trade = 0;  // the connection's open trade (0 = none: key 0, which no client was ever given)
    uint32_t key = 0;
};
inline TradeConfirm trade_confirm_key(const uint8_t* nonce_slot, uint32_t (*key_of)(uint32_t trade_id)) {
    TradeConfirm c;
    memcpy(&c.trade, nonce_slot - kConnTradeNonce + kConnTradeId, 4);
    c.key = c.trade ? key_of(c.trade) : 0;
    return c;
}

}  // namespace gs
}  // namespace rc627
