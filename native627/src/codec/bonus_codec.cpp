// rc627 codec: bonus capsule. See bonus_codec.h.
#include "bonus_codec.h"

namespace rc627 {
namespace codec {
namespace {

int64_t floor_div(int64_t a, int64_t b) {
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return q;
}

// days since 1970-01-01 -> civil date (proleptic Gregorian)
void civil_from_days(int64_t z, int& y, int& m, int& d) {
    z += 719468;
    const int64_t era = floor_div(z, 146097);
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    d = (int)(doy - (153 * mp + 2) / 5 + 1);
    m = (int)(mp < 10 ? mp + 3 : mp - 9);
    y = (int)(yoe + era * 400 + (m <= 2 ? 1 : 0));
}

const int64_t kDays1900To1970 = 25567;

}  // namespace

int32_t bonus_day_key(int64_t local_seconds) {
    int y, m, d;
    civil_from_days(floor_div(local_seconds - (int64_t)kBonusResetHour * 3600, 86400), y, m, d);
    return y * 10000 + m * 100 + d;
}

BonusStamp bonus_stamp(int64_t local_seconds) {
    int64_t days = floor_div(local_seconds, 86400);
    int64_t second = local_seconds - days * 86400;
    days += kDays1900To1970;
    if (days < 0) days = 0;
    if (days > 65535) days = 65535;  // 2079-06-06, where the client clamps too
    BonusStamp s;
    s.date = (uint16_t)days;
    s.time = (uint16_t)((second / 3600) * 900 + ((second % 3600) / 60) * 15 + (second % 60) / 4);
    return s;
}

bool bonus_roll_day(BonusState& s, int32_t today) {
    if (s.day_key == today) return false;
    s.day_key = today;
    s.earned_today = 0;
    s.points = 0;
    return true;
}

bool bonus_earn(BonusState& s, int32_t today) {
    bonus_roll_day(s, today);
    if (s.earned_today >= kBonusDailyCap) return false;
    s.earned_today++;
    if (s.points < 255) s.points++;
    return true;
}

uint8_t bonus_check(BonusState& s, uint8_t cost, uint32_t capsule_item, int32_t today) {
    bonus_roll_day(s, today);
    const bool silver = cost == 1 && capsule_item == kBonusSilverItem;
    const bool gold = cost == 5 && capsule_item == kBonusGoldItem;
    return ((silver || gold) && s.points >= cost) ? kBonusOk : kBonusError;
}

void bonus_take(BonusState& s, uint8_t cost) { s.points = (uint8_t)(s.points >= cost ? s.points - cost : 0); }

void bonus_table_add(BonusRewardTable& t, uint32_t item, uint32_t count, uint16_t weight) {
    t.rewards.push_back(BonusReward{item, count});
    t.below.push_back((uint16_t)((t.below.empty() ? 0 : t.below.back()) + weight));
}

int bonus_draw_index(const uint16_t* below, size_t n, uint32_t random) {
    if (n == 0 || below[n - 1] == 0) return -1;
    const uint32_t r = random % below[n - 1];
    for (size_t i = 0; i < n; i++)
        if (r < below[i]) return (int)i;
    return -1;
}

bool bonus_draw(const BonusRewardTable& t, uint32_t random, BonusReward& out) {
    if (t.rewards.empty() || t.rewards.size() != t.below.size()) return false;
    const int i = bonus_draw_index(t.below.data(), t.below.size(), random);
    if (i < 0 || (size_t)i >= t.rewards.size()) return false;
    out = t.rewards[(size_t)i];
    return true;
}

}  // namespace codec
}  // namespace rc627
