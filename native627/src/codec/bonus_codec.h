// rc627 codec: bonus capsule (feature 02, "Yuna's bonus capsule"). Pure C++ (no Win32).
//
// Rules. The 627 server's own rules are not known; the numbers below are the ones the client's rule text states
// (StringBag stBonusCapsuleRule: one point per 20 minutes online, at most 10 per day, reset at 04:00, silver = 1
// point, gold = 5 points) and, where the text says nothing, ARBITRARY values of features\arbitrary-rules.csv.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rc627 {
namespace codec {

const int kBonusIntervalSeconds = 1200;  // rule text: 20 minutes
const int kBonusDailyCap = 10;           // rule text
const int kBonusResetHour = 4;           // rule text: 04:00, server local time
const uint32_t kBonusSilverItem = 19985, kBonusGoldItem = 19984;  // capsule item ids the client sends (cost 1 / 5)
// Reason code handed to the server's money function (SetCharacterMoney @MoneyType). arbitrary-rules.csv proposes
// 161 (unused by 580). The SetCharacterMoney installed in the work database changes the balance for @MoneyType 12
// only (every other type returns the balance unchanged), so 161 would pay nothing there; 12 (the 580 code of the
// extreme mode reward, 0x5A7000) is used until that procedure handles the other types. ARBITRARY.
const uint8_t kBonusMoneyType = 12;

struct BonusState {
    uint8_t points = 0;
    uint8_t earned_today = 0;
    int32_t day_key = 0;  // yyyymmdd of the capsule day (a day starts at 04:00)
};

// `local_seconds`: seconds since 1970-01-01 00:00 of the server's LOCAL clock.
int32_t bonus_day_key(int64_t local_seconds);

// The client's 4-byte time (PcUpdateBonusPoint +24): u16 days since 1900-01-01, then u16 hour*900 + minute*15 +
// second/4 (627 client 0xD5F6B7 / 0xD5F7C9). The quit dialog (0xAEE159) shows
//   intervalSec/60 - (minute now - minute of the stamp)   (wrapped into 0..intervalSec/60)
// as "play N more minutes for a capsule point", so the stamp is the local time at which the running 20-minute
// interval started.
struct BonusStamp {
    uint16_t date, time;
};
BonusStamp bonus_stamp(int64_t local_seconds);

// A new capsule day (rule 4 of the dialog: "the capsule points are reset every day at 04:00"): no points, nothing
// earned. True when the day changed.
bool bonus_roll_day(BonusState& s, int32_t today);
// One interval completed. True when the racer got a point (daily cap not reached).
bool bonus_earn(BonusState& s, int32_t today);
inline uint8_t bonus_active(const BonusState& s) { return s.earned_today < kBonusDailyCap ? 1 : 0; }

// PrBonusCapsule result codes of the client (0x9CB406): 0 ok, 1 error, 2 inventory full, 3 cancelled.
const uint8_t kBonusOk = 0, kBonusError = 1, kBonusInventoryFull = 2;
// Validates a request against the state (rolls the day first): cost 1 with the silver capsule or cost 5 with the gold
// one, and at least `cost` points. Takes nothing.
uint8_t bonus_check(BonusState& s, uint8_t cost, uint32_t capsule_item, int32_t today);
// Takes the points of an accepted request.
void bonus_take(BonusState& s, uint8_t cost);

// ---- rewards ---------------------------------------------------------------------------------------------------------
// The reward pool of a capsule is the output list of its item transform recipe (cache 12 of the client: KR 6616 =
// silver, 6615 = gold): rows {ItemID, Quantity}, ItemID 0 = `Quantity` rain. The server keeps, per output group, the
// rows and the running sum of their weights as u16 (580 GameServer 0x6C1ED0); the lottery handler draws with
// 0x5F7B40:  r = random % last sum;  the first row with r < sum[i].  The same rule is used here.
struct BonusReward {
    uint32_t item;   // 0 = rain
    uint32_t count;  // quantity, or the amount of rain
};
struct BonusRewardTable {
    std::vector<BonusReward> rewards;
    std::vector<uint16_t> below;  // running sums of the weights, one per reward
};
// Appends a row the way the server's loader does (u16 arithmetic).
void bonus_table_add(BonusRewardTable& t, uint32_t item, uint32_t count, uint16_t weight);
// 0x5F7B40: index of the drawn row, -1 for an empty table or a last sum of 0.
int bonus_draw_index(const uint16_t* below, size_t n, uint32_t random);
// False when nothing can be drawn (empty or damaged table, index outside the rows).
bool bonus_draw(const BonusRewardTable& t, uint32_t random, BonusReward& out);

}  // namespace codec
}  // namespace rc627
