// rc627gs area "upgrade": the arithmetic of "change" and "undo" of a car upgrade and the layouts of the two server
// structures the handler fills (Win32-free, unit tested in tests\gs_tests_upgrade.cpp and gs_tests_s4.cpp).
// Feature 06, patch list E09 / E10.
//
// 580 upgrade (PqCarUpgrade handler 0x5B7CC0, static): a car starts at enchant level 1 with all eight values 0
// (BuyCar inserts that row). A request for level N is accepted when the car is at N - 1; the definition of level N
// (0x6C58B0(car definition id, N)) holds eight (min, max) u16 pairs at +20, +24, ... +48 and a success adds
//   min + rng % (max - min + 1)
// of each pair to the eight values of the car, after a scale:
//   pair 0 red RPM (x1), 1 max RPM (x1), 2 torque (x1), 3 boost over RPM (/10), 4 boost power (/10),
//   5 start power (/1000), 6 tire mu (/1000), 7 special (by car class 0x6BF980: 1, 2, 5 -> /1000; 3, 4, 7, 8, 9 -> x1;
//   6 -> /100; any other class -> not changed)
// (names = the SetCarEnchant parameters the handler copies each value to). So a car at level L holds the sum of the
// steps of the levels 2..L: L - 1 "steps", step i being the definition of level i + 1.
// Rules (ARBITRARY: the rules of the 627 server are not known; arbitrary-rules.csv 06-car-upgrade):
//   change  keeps the level; every step is rolled again with the formula above
//   undo    level L -> L - 1; the values become the sum of the MIDDLE (min + max) / 2 of the remaining steps,
//           because the server keeps no record of what each level added
// A car at level 1 has nothing to change or undo.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace rc627 {
namespace gs {

const int kUpgradeStats = 8;
struct UpgradeRange {
    uint16_t min, max;
};
struct UpgradeLevelDef {
    UpgradeRange stat[kUpgradeStats];
};
// raw (unscaled) sums, in the units of the level definitions
struct UpgradeTotals {
    uint32_t stat[kUpgradeStats];
};

inline uint32_t upgrade_roll(UpgradeRange r, uint32_t random) {
    return r.max >= r.min ? r.min + random % ((uint32_t)r.max - r.min + 1) : r.min;
}
inline uint32_t upgrade_middle(UpgradeRange r) { return r.max >= r.min ? ((uint32_t)r.min + r.max) / 2 : r.min; }

// `level_def(step, &def)` gives the definition of step 1..levels (false = missing: the whole result is refused);
// `random()` is a random number per value. The handler passes levels = car level - 1 and maps step i to the
// definition of level i + 1.
template <class LevelDef, class Random>
bool upgrade_change_totals(int levels, LevelDef level_def, Random random, UpgradeTotals* out) {
    UpgradeTotals t = {};
    for (int level = 1; level <= levels; level++) {
        UpgradeLevelDef def;
        if (!level_def(level, &def)) return false;
        for (int i = 0; i < kUpgradeStats; i++) t.stat[i] += upgrade_roll(def.stat[i], random());
    }
    *out = t;
    return true;
}

// totals after undoing level `levels` (so for the levels 1..levels-1). False when levels < 1 or a definition is
// missing.
template <class LevelDef>
bool upgrade_undo_totals(int levels, LevelDef level_def, UpgradeTotals* out) {
    if (levels < 1) return false;
    UpgradeTotals t = {};
    for (int level = 1; level < levels; level++) {
        UpgradeLevelDef def;
        if (!level_def(level, &def)) return false;
        for (int i = 0; i < kUpgradeStats; i++) t.stat[i] += upgrade_middle(def.stat[i]);
    }
    *out = t;
    return true;
}

// PcGetCarUpgradeInfo notifyType of the 627 client (handler 0x5B196B)
const uint8_t kUpgradeNotifyUndoDone = 2;  // dialog stUndoCarUpgradeDone
const uint8_t kUpgradeNotifyChanged = 3;   // inventory window refresh

// ---- the items (627 client item use 0x7F5525, static): definition +22 = u16 category, +24 = value ---------------------
const uint16_t kUpgradeChangeCategory = 1, kUpgradeChangeValue = 99;   // "change" ticket
const uint16_t kUpgradeUndoCategory = 18, kUpgradeUndoValue = 10;      // "undo" ticket (used in the garage)
inline bool upgrade_item_matches(bool undo, uint16_t category, uint16_t value) {
    return undo ? category == kUpgradeUndoCategory && value == kUpgradeUndoValue
                : category == kUpgradeChangeCategory && value == kUpgradeChangeValue;
}

// ---- the server's "enchant values" structure (constructor 0x4B1B50, applied to the current car by 0x53EA80) -----------
#pragma pack(push, 1)
struct UpgradeValues {
    uint8_t level;        // +0   (0x4B1B50 sets 1)
    uint8_t unused;       // +1
    uint16_t red_rpm;     // +2   pair 0
    uint16_t max_rpm;     // +4   pair 1
    uint16_t torque;      // +6   pair 2
    float bt_over_rpm;    // +8   pair 3 / 10
    float bt_power;       // +12  pair 4 / 10
    float st_power;       // +16  pair 5 / 1000
    float tire_mu;        // +20  pair 6 / 1000
    float special;        // +24  pair 7, scaled by car class
};
#pragma pack(pop)
static_assert(sizeof(UpgradeValues) == 28, "the server's structure is 28 bytes");

inline uint16_t upgrade_u16(uint32_t v) { return (uint16_t)(v > 0xFFFF ? 0xFFFF : v); }

// The car's values for raw totals, scaled as the 580 handler scales each step.
inline UpgradeValues upgrade_values(const UpgradeTotals& t, uint8_t car_class, uint8_t level) {
    UpgradeValues v = {};
    v.level = level;
    v.red_rpm = upgrade_u16(t.stat[0]);
    v.max_rpm = upgrade_u16(t.stat[1]);
    v.torque = upgrade_u16(t.stat[2]);
    v.bt_over_rpm = (float)((double)t.stat[3] / 10.0);
    v.bt_power = (float)((double)t.stat[4] / 10.0);
    v.st_power = (float)((double)t.stat[5] / 1000.0);
    v.tire_mu = (float)((double)t.stat[6] / 1000.0);
    switch (car_class) {
        case 1:
        case 2:
        case 5:
            v.special = (float)((double)t.stat[7] / 1000.0);
            break;
        case 3:
        case 4:
        case 7:
        case 8:
        case 9:
            v.special = (float)t.stat[7];
            break;
        case 6:
            v.special = (float)((double)t.stat[7] / 100.0);
            break;
        default:
            v.special = 0.0f;
            break;
    }
    return v;
}

// The values a car object holds (loaded by 0x52FBF0), read back in the mapping 0x53EA80 writes them with:
// +116 level, +118 red RPM, +120 max RPM, +122 u16 = (int)boost over RPM, +124 boost power, +128 start power,
// +132 tire mu, +136 float = torque, +140 special. Only used for the "Old*" parameters of SetCarEnchant (a log).
const size_t kCarIdx = 12, kCarDefinition = 16, kCarEnchantLevel = 116;
inline UpgradeValues upgrade_values_of_car(const uint8_t* car) {
    UpgradeValues v = {};
    uint16_t over;
    float torque;
    v.level = car[kCarEnchantLevel];
    memcpy(&v.red_rpm, car + 118, 2);
    memcpy(&v.max_rpm, car + 120, 2);
    memcpy(&over, car + 122, 2);
    memcpy(&v.bt_power, car + 124, 4);
    memcpy(&v.st_power, car + 128, 4);
    memcpy(&v.tire_mu, car + 132, 4);
    memcpy(&torque, car + 136, 4);
    memcpy(&v.special, car + 140, 4);
    v.bt_over_rpm = (float)over;
    v.torque = torque > 0.0f && torque < 65536.0f ? (uint16_t)torque : 0;
    return v;
}

// ---- the server's SetCarEnchant wrapper (constructor 0x5D8160, executed by 0x551300, destructor 0x5D8B10) -------------
// Parameter n (0 based, after the return value) keeps its value at wrapper + 0x70 + 0x28 * n. Read from the fill code of
// 0x5B7CC0 (wrapper at [ebp-440h]): n 0 CharacterID i32, 1 CharacterLevel u8, 2 CarID u16, 3 CarIDX i32,
// 4 EnchantCharacterMoney i32, 5 CarEnchantLevel u8, 6 RedRPM u16, 7 MaxRPM u16, 8 BtOverRPM f32, 9 BtPower f32,
// 10 TireMu f32, 11 Special f32, 12 StPower f32, 13 Torque u16, 14 Old level u8, 15 / 16 Old RedRPM / MaxRPM u16,
// 17..21 five Old f32, 22 Old Torque u16, 23 Result (output). The wrapper ends before +0x414 (the next local of the
// handler); the DLL gives it kSetEnchantWrapperBytes.
const size_t kSetEnchantWrapperBytes = 0x800;
const int kSetEnchantParams = 24;
inline size_t set_enchant_offset(int n) { return 0x70 + 0x28 * (size_t)n; }

struct SetEnchantArgs {
    int32_t character;
    uint8_t racer_level;
    uint16_t car_definition;
    int32_t car_idx;
    int32_t money;  // what the procedure takes from the racer: 0 here
    UpgradeValues now, old;
};

// Writes the inputs into a constructed wrapper.
inline void set_enchant_fill(uint8_t* wrapper, const SetEnchantArgs& a) {
    auto put = [&](int n, const void* value, size_t size) { memcpy(wrapper + set_enchant_offset(n), value, size); };
    put(0, &a.character, 4);
    put(1, &a.racer_level, 1);
    put(2, &a.car_definition, 2);
    put(3, &a.car_idx, 4);
    put(4, &a.money, 4);
    put(5, &a.now.level, 1);
    put(6, &a.now.red_rpm, 2);
    put(7, &a.now.max_rpm, 2);
    put(8, &a.now.bt_over_rpm, 4);
    put(9, &a.now.bt_power, 4);
    put(10, &a.now.tire_mu, 4);
    put(11, &a.now.special, 4);
    put(12, &a.now.st_power, 4);
    put(13, &a.now.torque, 2);
    put(14, &a.old.level, 1);
    put(15, &a.old.red_rpm, 2);
    put(16, &a.old.max_rpm, 2);
    put(17, &a.old.bt_over_rpm, 4);
    put(18, &a.old.bt_power, 4);
    put(19, &a.old.tire_mu, 4);
    put(20, &a.old.special, 4);
    put(21, &a.old.st_power, 4);
    put(22, &a.old.torque, 2);
}

// A level definition object (0x6C58B0): eight (min, max) u16 pairs from +20.
inline UpgradeLevelDef upgrade_level_def_of(const uint8_t* definition) {
    UpgradeLevelDef d;
    for (int i = 0; i < kUpgradeStats; i++) {
        memcpy(&d.stat[i].min, definition + 20 + 4 * i, 2);
        memcpy(&d.stat[i].max, definition + 22 + 4 * i, 2);
    }
    return d;
}

// ---- what one request does (the decisions; the server calls are in h_upgrade.cpp) --------------------------------------
enum UpgradePlanResult { kUpgradePlanned = 0, kUpgradeNothingToDo, kUpgradeNoDefinition };
struct UpgradePlan {
    uint8_t new_level;
    UpgradeValues values;
};
// `car_level`: the enchant level of the car (1 = never upgraded). `level_def(level, &def)`: the definition of
// level 2..car_level. `random()`: a random number per value (not used by undo).
template <class LevelDef, class Random>
UpgradePlanResult upgrade_plan(bool undo, int car_level, uint8_t car_class, LevelDef level_def, Random random,
                               UpgradePlan* out) {
    if (car_level < 2 || car_level > 255) return kUpgradeNothingToDo;
    const int steps = car_level - 1;
    auto step_def = [&](int step, UpgradeLevelDef* def) { return level_def(step + 1, def); };
    UpgradeTotals totals;
    const bool ok = undo ? upgrade_undo_totals(steps, step_def, &totals)
                         : upgrade_change_totals(steps, step_def, random, &totals);
    if (!ok) return kUpgradeNoDefinition;
    out->new_level = (uint8_t)(undo ? car_level - 1 : car_level);
    out->values = upgrade_values(totals, car_class, out->new_level);
    return kUpgradePlanned;
}

}  // namespace gs
}  // namespace rc627
