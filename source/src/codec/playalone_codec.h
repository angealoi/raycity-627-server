// PlayAlone ("crash time", feature 01): definitions, rules and the hit authentication. Pure C++ (no Win32), unit tested
// in tests\gs_tests_playalone.cpp.
//
// Facts of the 627 client (static, analysis-v2 50-diff-580-627\run-playalone):
//   groups     mov.jmd::playalone_mov.xml, group 1..4 = the value (+24) of the ticket items 20752 / 20766 / 20767 / 20875
//              (item category 39). The request carries the client's copy of the group; the server uses its own.
//   hit auth   PqHitPlayAloneBoss carries md5hex("ghswkshfrldlswmdzhem|" + decimal token), 32 lower case characters
//              (0xD3452C / 0x5A9324); the token comes from PrPlayAloneStart / the previous PrHitPlayAloneBoss.
//   end        the client never reports the end of the time: the server sends PcPlayAloneFinish.
// Everything else is ARBITRARY (the 627 server's rules are not known; arbitrary-rules.csv 01-playalone):
//   rain per hit   hitRain * k, k uniform in -2..10; the bonus of the group is added when the hit count reaches a bonus
//                  step (bonus = flag2 = 1); the running total stays inside 0..maxRain
//   end            30 hits or more: total * (100 + plusRainPercentage) / 100, at most maxRain
//   experience     racer hit * 100 * group, car hit * 50 * group
//   reward items   < 10 hits none, 10..19 [19985], 20..29 [19985, 19985], 30.. [19984, 19985, 19985] (capsules)
//   time           the group's time + 3000 ms; hits closer than 500 ms to the previous one are ignored
//   token          31 bit random, never 0
//   entry fee      none (the ticket); the racer must hold 500,000 rain like the client checks
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace codec {

struct PlayAloneBonus {
    uint16_t hit;
    uint32_t rain;
};
const int kPlayAloneBonusSteps = 6;
struct PlayAloneGroup {
    uint16_t id;
    uint32_t mov_id, time_ms, plus_rain_percentage, hit_rain, max_rain;
    PlayAloneBonus bonus[kPlayAloneBonusSteps];
};
// Group 1..4, or null.
const PlayAloneGroup* playalone_group(uint32_t id);

const uint16_t kPlayAloneItemCategory = 39;   // item definition +22
const uint32_t kPlayAloneMinMoney = 500000;
const uint32_t kPlayAloneGraceMs = 3000;
const uint32_t kPlayAloneMinHitGapMs = 500;
const int kPlayAloneRollValues = 13;          // k = roll - 2 for roll 0..12
const uint32_t kPlayAloneSilverCapsule = 19985, kPlayAloneGoldCapsule = 19984;
const int kPlayAloneMaxItems = 3;
// Reason code of the rain payment. arbitrary-rules.csv says 160; the SetCharacterMoney of the working database
// changes the balance for @MoneyType = 12 only (as of 2026-11-25), so 12 is used, like the bonus capsule does.
const uint8_t kPlayAloneMoneyType = 12;

enum PlayAloneState : uint8_t { kPlayAloneIdle = 0, kPlayAloneRunning = 1, kPlayAloneResult = 2 };

struct PlayAloneRun {
    uint8_t state = kPlayAloneIdle;
    uint16_t group = 0;
    uint32_t token = 0;
    uint16_t hit = 0;
    uint32_t total_rain = 0;
    uint64_t deadline = 0;   // monotonic ms
    uint64_t last_hit = 0;   // monotonic ms, 0 = none yet
    uint32_t reward_session = 0;
    uint32_t items[kPlayAloneMaxItems] = {};  // reward candidates not taken yet (0 = taken)
    int item_count = 0;
};

inline uint32_t playalone_token(uint32_t random) {
    const uint32_t t = random & 0x7FFFFFFF;
    return t ? t : 1;
}

struct PlayAloneHit {
    int32_t delta;
    uint16_t hit;
    uint32_t total;
    uint8_t bonus, flag2;
};
// One accepted hit: updates run.hit / run.total_rain. `roll` is any random number.
PlayAloneHit playalone_hit(PlayAloneRun& run, const PlayAloneGroup& group, uint32_t roll);

struct PlayAloneResult {
    uint32_t rain, user_exp, car_exp;
    uint32_t items[kPlayAloneMaxItems];
    int item_count;
};
PlayAloneResult playalone_finish(const PlayAloneRun& run, const PlayAloneGroup& group);

// ---- hit authentication ---------------------------------------------------------------------------------------------
void md5(const uint8_t* data, size_t size, uint8_t out[16]);
// md5hex("ghswkshfrldlswmdzhem|<token as %d>") as 32 UTF-16 code units, zero terminated (`out` holds 33).
void playalone_auth(uint32_t token, uint16_t* out);
// `text` (n code units, as received) equals the authentication string of `token`.
bool playalone_auth_matches(uint32_t token, const uint16_t* text, uint32_t n);

}  // namespace codec
}  // namespace rc627
