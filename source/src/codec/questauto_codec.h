// rc627 codec: quest auto-completion (feature 03). Pure C++ (no Win32).
//
// ARBITRARY rules (the 627 server's are not known; features\arbitrary-rules.csv 03-quest-autocomplete):
//   one charge item = 5 points (the csv's "item definition value 1..100, else 5" needs the value field of the 580
//   item definition, whose offset is not confirmed: the fixed 5 is used), one auto-completion = 1 point, balance at
//   most 9999, a quest whose objectives are not finished may be auto-completed (that is what the feature is).
#pragma once
#include "login_codec.h"

namespace rc627 {
namespace codec {

const int kQuestAutoChargePerItem = 5;
const int kQuestAutoCost = 1;
const int kQuestAutoMaxBalance = 9999;
// PcQuestAutoCompletePoint kind (u8): the client shows its "points: %d" line for 1 and 2 only (0x5B505B)
const uint8_t kQuestAutoKindSync = 0, kQuestAutoKindCharge = 1, kQuestAutoKindUse = 2;

// QqReward 0x0DCB0327, 627 body: u32 quest, u32 next quest, u32 selection, u32, u32 n, n option bytes, u8 autoComplete.
// Unlike normalize_quest_reward (login_codec.h, which refuses autoComplete = 1) this accepts both values; the
// 580-shaped body is the input without its last byte. Same error texts for malformed bodies.
Result normalize_quest_reward_auto(const uint8_t* in, size_t n);
// The autoComplete byte of a body that normalize_quest_reward_auto accepts; false for anything else.
bool quest_reward_is_auto(const uint8_t* in, size_t n);

// Balance arithmetic of the memory fallback; the same rules as dbo.RAY_AddQuestAutoPoint.
// Returns false (balance unchanged) when the result would be negative.
bool quest_auto_add(int32_t& balance, int32_t delta);

}  // namespace codec
}  // namespace rc627
