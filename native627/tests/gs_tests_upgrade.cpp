// Area "upgrade": what a change / undo request decides (src\gs\wire_upgrade.h: plan, scaling, the two server
// structures) and the bytes of the original EXE h_upgrade.cpp relies on. The roll / middle arithmetic itself is also
// tested in gs_tests_s4.cpp (upgrade_arithmetic).
#include <cmath>

#include "../src/gs/hook_table_questauto.h"
#include "../src/gs/hook_table_upgrade.h"
#include "../src/gs/wire_upgrade.h"
#include "gs_tests_ray.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

namespace {
// definition of level N: every pair is (N * 100, N * 100 + 9)
bool level_def(int level, UpgradeLevelDef* def) {
    if (level < 2 || level > 15) return false;
    for (int i = 0; i < kUpgradeStats; i++) def->stat[i] = UpgradeRange{(uint16_t)(level * 100), (uint16_t)(level * 100 + 9)};
    return true;
}
bool close_to(float a, double b) { return std::fabs((double)a - b) < 1e-4; }
}  // namespace

RC627_TEST(upgrade_items) {
    // 627 client item use 0x7F5525: category 1 with value 99 opens the change dialog, category 18 with value 10 the undo
    CHECK(upgrade_item_matches(false, 1, 99) && !upgrade_item_matches(false, 1, 10) && !upgrade_item_matches(false, 18, 99));
    CHECK(upgrade_item_matches(true, 18, 10) && !upgrade_item_matches(true, 18, 99) && !upgrade_item_matches(true, 1, 10));
    CHECK(!upgrade_item_matches(false, 39, 1) && !upgrade_item_matches(true, 0, 0));
}

RC627_TEST(upgrade_plan_change) {
    UpgradePlan plan;
    // level 1: nothing was ever added
    CHECK(upgrade_plan(false, 1, 1, level_def, []() { return 0u; }, &plan) == kUpgradeNothingToDo);
    CHECK(upgrade_plan(false, 0, 1, level_def, []() { return 0u; }, &plan) == kUpgradeNothingToDo);
    // level 4 = the steps of the levels 2, 3, 4; random 0 -> every minimum: 200 + 300 + 400
    CHECK(upgrade_plan(false, 4, 1, level_def, []() { return 0u; }, &plan) == kUpgradePlanned);
    CHECK(plan.new_level == 4 && plan.values.level == 4);
    CHECK(plan.values.red_rpm == 900 && plan.values.max_rpm == 900 && plan.values.torque == 900);
    CHECK(close_to(plan.values.bt_over_rpm, 90.0) && close_to(plan.values.bt_power, 90.0));
    CHECK(close_to(plan.values.st_power, 0.9) && close_to(plan.values.tire_mu, 0.9) && close_to(plan.values.special, 0.9));
    // random 9 -> every maximum: + 27
    CHECK(upgrade_plan(false, 4, 3, level_def, []() { return 9u; }, &plan) == kUpgradePlanned);
    CHECK(plan.values.red_rpm == 927 && close_to(plan.values.bt_over_rpm, 92.7) && close_to(plan.values.tire_mu, 0.927));
    CHECK(close_to(plan.values.special, 927.0));  // class 3: not scaled
    // the level never changes and the values stay inside min..max of the steps
    uint32_t seed = 12345;
    for (int round = 0; round < 50; round++) {
        CHECK(upgrade_plan(false, 6, 6, level_def, [&]() { seed = seed * 1103515245u + 12345u; return seed >> 8; }, &plan) ==
              kUpgradePlanned);
        const int low = 200 + 300 + 400 + 500 + 600, high = low + 5 * 9;
        CHECK(plan.new_level == 6 && plan.values.red_rpm >= low && plan.values.red_rpm <= high &&
              plan.values.special >= low / 100.0f - 1e-3f && plan.values.special <= high / 100.0f + 1e-3f);
    }
    // a missing definition refuses the whole request
    CHECK(upgrade_plan(false, 16, 1, level_def, []() { return 0u; }, &plan) == kUpgradeNoDefinition);
    // unknown car class: special is left at 0
    CHECK(upgrade_plan(false, 2, 255, level_def, []() { return 0u; }, &plan) == kUpgradePlanned && plan.values.special == 0.0f);
}

RC627_TEST(upgrade_plan_undo) {
    UpgradePlan plan;
    CHECK(upgrade_plan(true, 1, 1, level_def, []() { return 0u; }, &plan) == kUpgradeNothingToDo);
    // level 2 -> 1: nothing remains
    CHECK(upgrade_plan(true, 2, 1, level_def, []() { return 7u; }, &plan) == kUpgradePlanned);
    CHECK(plan.new_level == 1 && plan.values.level == 1 && plan.values.red_rpm == 0 && plan.values.special == 0.0f);
    // level 4 -> 3: the middles of the levels 2 and 3: 204 + 304 (the random number is not used)
    CHECK(upgrade_plan(true, 4, 5, level_def, []() { return 9u; }, &plan) == kUpgradePlanned);
    CHECK(plan.new_level == 3 && plan.values.red_rpm == 508 && plan.values.torque == 508 && close_to(plan.values.bt_power, 50.8) &&
          close_to(plan.values.st_power, 0.508) && close_to(plan.values.special, 0.508));
    UpgradePlan again;
    CHECK(upgrade_plan(true, 4, 5, level_def, []() { return 1u; }, &again) == kUpgradePlanned &&
          memcmp(&again, &plan, sizeof(plan)) == 0);
}

RC627_TEST(upgrade_server_structures) {
    // enchant values: the layout 0x53EA80 reads
    CHECK(offsetof(UpgradeValues, red_rpm) == 2 && offsetof(UpgradeValues, max_rpm) == 4 && offsetof(UpgradeValues, torque) == 6 &&
          offsetof(UpgradeValues, bt_over_rpm) == 8 && offsetof(UpgradeValues, bt_power) == 12 &&
          offsetof(UpgradeValues, st_power) == 16 && offsetof(UpgradeValues, tire_mu) == 20 &&
          offsetof(UpgradeValues, special) == 24);
    // SetCarEnchant wrapper: 24 parameters, the last one (Result) still inside the 0x414 bytes of the 580 handler's local
    CHECK(set_enchant_offset(0) == 0x70 && set_enchant_offset(5) == 0x138 && set_enchant_offset(13) == 0x278 &&
          set_enchant_offset(22) == 0x3E0 && set_enchant_offset(kSetEnchantParams - 1) + 4 <= 0x414);
    uint8_t wrapper[kSetEnchantWrapperBytes];
    memset(wrapper, 0xCC, sizeof(wrapper));
    SetEnchantArgs a = {};
    a.character = 12579;
    a.racer_level = 33;
    a.car_definition = 205;
    a.car_idx = 9001;
    a.money = 0;
    a.now = UpgradeValues{4, 0, 900, 901, 902, 90.5f, 91.5f, 0.75f, 0.25f, 3.5f};
    a.old = UpgradeValues{5, 0, 11, 12, 13, 1.5f, 2.5f, 3.5f, 4.5f, 5.5f};
    set_enchant_fill(wrapper, a);
    auto i32 = [&](int n) { int32_t v; memcpy(&v, wrapper + set_enchant_offset(n), 4); return v; };
    auto u16 = [&](int n) { uint16_t v; memcpy(&v, wrapper + set_enchant_offset(n), 2); return v; };
    auto f32 = [&](int n) { float v; memcpy(&v, wrapper + set_enchant_offset(n), 4); return v; };
    CHECK(i32(0) == 12579 && wrapper[set_enchant_offset(1)] == 33 && u16(2) == 205 && i32(3) == 9001 && i32(4) == 0);
    CHECK(wrapper[set_enchant_offset(5)] == 4 && u16(6) == 900 && u16(7) == 901 && f32(8) == 90.5f && f32(9) == 91.5f);
    CHECK(f32(10) == 0.25f /* tire mu */ && f32(11) == 3.5f /* special */ && f32(12) == 0.75f /* start power */ && u16(13) == 902);
    CHECK(wrapper[set_enchant_offset(14)] == 5 && u16(15) == 11 && u16(16) == 12 && f32(17) == 1.5f && f32(18) == 2.5f &&
          f32(19) == 4.5f && f32(20) == 5.5f && f32(21) == 3.5f && u16(22) == 13);
    // nothing else is written: the output parameter and the bytes between the values are untouched
    CHECK(wrapper[set_enchant_offset(23)] == 0xCC && wrapper[set_enchant_offset(1) + 1] == 0xCC && wrapper[0x6F] == 0xCC);

    // a car object read back the way 0x53EA80 writes it
    uint8_t car[0x98] = {};
    car[116] = 7;
    const uint16_t red = 100, max = 200, over = 30;
    const float power = 1.5f, start = 0.5f, mu = 0.25f, torque = 44.0f, special = 9.0f;
    memcpy(car + 118, &red, 2);
    memcpy(car + 120, &max, 2);
    memcpy(car + 122, &over, 2);
    memcpy(car + 124, &power, 4);
    memcpy(car + 128, &start, 4);
    memcpy(car + 132, &mu, 4);
    memcpy(car + 136, &torque, 4);
    memcpy(car + 140, &special, 4);
    const UpgradeValues v = upgrade_values_of_car(car);
    CHECK(v.level == 7 && v.red_rpm == 100 && v.max_rpm == 200 && v.bt_over_rpm == 30.0f && v.bt_power == 1.5f &&
          v.st_power == 0.5f && v.tire_mu == 0.25f && v.torque == 44 && v.special == 9.0f);

    // a level definition object: pairs from +20
    uint8_t definition[0x34] = {};
    for (int i = 0; i < 8; i++) {
        const uint16_t lo = (uint16_t)(10 * i + 1), hi = (uint16_t)(10 * i + 5);
        memcpy(definition + 20 + 4 * i, &lo, 2);
        memcpy(definition + 22 + 4 * i, &hi, 2);
    }
    const UpgradeLevelDef d = upgrade_level_def_of(definition);
    CHECK(d.stat[0].min == 1 && d.stat[0].max == 5 && d.stat[7].min == 71 && d.stat[7].max == 75);
}

RC627_TEST(upgrade_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, upgrade EXE byte test skipped\n"); return; }
    using namespace stage3;
    CHECK(ray_site_in_exe(kCarLoad) && ray_site_in_exe(kCarLoadRet) && exe_ret(0x5305B6, 0x0C));
    CHECK(ray_site_in_exe(kCarClass) && ray_site_in_exe(kCarClassRet) && exe_ret(0x6BFA0B, 4) && ray_site_in_exe(kCarClassCall));
    CHECK(ray_site_in_exe(kUpgradeLevelDef) && ray_site_in_exe(kUpgradeLevelDefRet) && exe_ret(0x6C5B61, 0x0C) &&
          ray_site_in_exe(kUpgradeLevelDefCall));
    CHECK(ray_site_in_exe(kSetEnchantCtor) && ray_site_in_exe(kSetEnchantCtorRet) && exe_ret(0x5D8594, 0));
    CHECK(ray_site_in_exe(kSetEnchantDtor) && ray_site_in_exe(kSetEnchantDtorRet) && exe_ret(0x5D8F3D, 0));
    CHECK(ray_site_in_exe(kSetEnchantCtorCall));
    CHECK(ray_site_in_exe(kGameDbExecute) && ray_site_in_exe(kGameDbExecuteRet) && exe_ret(0x551320, 4));
    CHECK(ray_site_in_exe(kEnchantApply) && ray_site_in_exe(kEnchantApplyRet) && exe_ret(0x53EB7C, 4) &&
          ray_site_in_exe(kEnchantApplyCall));
    CHECK(ray_site_in_exe(kInventoryGet) && ray_site_in_exe(kInventoryGetRet) && exe_ret(0x531D83, 0x0C));
    CHECK(ray_site_in_exe(kCarUpgradeInfoVtbl) && exe_rtti_name(0x8D7458) == "PcGetCarUpgradeInfo");
    CHECK(ray_site_in_exe(kItemDelete) && ray_site_in_exe(kInventoryRemove) && ray_site_in_exe(kItemDefinition));

    // The 580 handler copies the enchant values structure ([ebp-2Ch]) into the SetCarEnchant wrapper ([ebp-440h]):
    // 0x5B924A .. 0x5B9298. Expected bytes are built from the offsets of wire_upgrade.h, so a wrong offset there fails here.
    struct Move { bool is_float; uint8_t load_modrm, store_modrm; size_t from; int param; };
    static const Move moves[] = {
        {false, 0x55, 0x95, offsetof(UpgradeValues, red_rpm), 6},      // mov dx,[ebp-2Ah] / mov [ebp-2E0h],dx
        {false, 0x45, 0x85, offsetof(UpgradeValues, max_rpm), 7},      // mov ax / mov [ebp-2B8h],ax
        {true, 0, 0, offsetof(UpgradeValues, bt_over_rpm), 8},         // fld [ebp-24h] / fstp [ebp-290h]
        {true, 0, 0, offsetof(UpgradeValues, bt_power), 9},
        {true, 0, 0, offsetof(UpgradeValues, st_power), 12},
        {true, 0, 0, offsetof(UpgradeValues, tire_mu), 10},
        {false, 0x4D, 0x8D, offsetof(UpgradeValues, torque), 13},      // mov cx / mov [ebp-1C8h],cx
        {true, 0, 0, offsetof(UpgradeValues, special), 11},
    };
    std::vector<uint8_t> want;
    for (const Move& m : moves) {
        const uint8_t from = (uint8_t)(0x100 - (0x2C - m.from));
        const int32_t to = -(int32_t)(0x440 - set_enchant_offset(m.param));
        if (m.is_float) {
            want.insert(want.end(), {0xD9, 0x45, from, 0xD9, 0x9D});
        } else {
            want.insert(want.end(), {0x66, 0x8B, m.load_modrm, from, 0x66, 0x89, m.store_modrm});
        }
        for (int i = 0; i < 4; i++) want.push_back((uint8_t)((uint32_t)to >> (8 * i)));
    }
    CHECK(want.size() == 0x5B9298 - 0x5B924A && exe_is(0x5B924A, want.data(), want.size()));
    // CharacterID -> parameter 0, CarIDX -> parameter 3, new level -> parameter 5
    static const uint8_t p0[] = {0x89, 0x95, 0x30, 0xFC, 0xFF, 0xFF}, p3[] = {0x89, 0x85, 0xA8, 0xFC, 0xFF, 0xFF},
                         p5[] = {0x88, 0x95, 0xF8, 0xFC, 0xFF, 0xFF};
    CHECK(exe_is(0x5B8CD7, p0) && exe_is(0x5B8D54, p3) && exe_is(0x5B8D86, p5));
    CHECK(-(int32_t)(0x440 - set_enchant_offset(0)) == (int32_t)0xFFFFFC30 && -(int32_t)(0x440 - set_enchant_offset(3)) == (int32_t)0xFFFFFCA8 &&
          -(int32_t)(0x440 - set_enchant_offset(5)) == (int32_t)0xFFFFFCF8);
    // 0x53EA80 writes to the car object at holder +0x40 (mov ecx,[eax+40h]): level byte +74h, torque as float +88h
    static const uint8_t current[] = {0x8B, 0x48, 0x40}, level[] = {0x88, 0x4A, 0x74}, torque[] = {0xD9, 0x98, 0x88, 0x00, 0x00, 0x00};
    CHECK(exe_is(0x53EA8C, current) && exe_is(0x53EA9A, level) && exe_is(0x53EB5B, torque));
    // the 580 handler compares the loaded car's level (+74h) + 1 with the requested level
    static const uint8_t level_read[] = {0x0F, 0xB6, 0x51, 0x74, 0x83, 0xC2, 0x01};
    CHECK(exe_is(0x5B7D95, level_read));
}
