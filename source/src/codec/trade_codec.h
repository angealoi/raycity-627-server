// rc627 codec: player trade (feature 16, patch list G03c). No Win32.
//
// 627 keeps one tamper check in the trade, on PqTradeConfirmState: the client sends
//     MD5hex( "%d|%d|ReiCty!GoGo|%d.%d"  <-  state, changeSeq, characterId, openKey )
// where openKey is the u32 the server put into PcTradeOpen +32 when the trade opened. The 580 server always sends 0
// there. Rule of this project (analysis-v2 60-server627-spec features\arbitrary-rules.csv, rows 16-trade; the rule of
// the original 627 server is unknown): every trade gets its own unpredictable key in 1..0x7FFFFFFF (positive, so the
// client's signed "%d" and the server's agree without thinking about the sign).
//
// How the key is made: a keyed mix of the trade id with a 128 bit secret drawn once per server process. The 580
// trade manager numbers trades with a counter that only goes up (0x709FE0: `*out = manager[12]++`), so one id is one
// trade for the life of the process and the key needs no table, no lock and no clean-up: both PcTradeOpen packets of
// a trade and the later check compute the same value from the id.
#pragma once
#include <cstdint>
#include <string>

namespace rc627 {
namespace codec {

const uint32_t kTradeOpenKeyMax = 0x7FFFFFFFu;

// 1..0x7FFFFFFF. Deterministic in (k0, k1, trade_id).
uint32_t trade_open_key(uint64_t k0, uint64_t k1, uint32_t trade_id);

// The text whose MD5 (lower case hex) the 627 client sends in PqTradeConfirmState, for logs and tests. The server
// itself builds it with its own formatter (0x7431E0) and hashes it with its own MD5 (0x5B44C0).
std::string trade_confirm_plain(uint32_t state, uint32_t change_seq, uint32_t character_id, uint32_t open_key);

}  // namespace codec
}  // namespace rc627
