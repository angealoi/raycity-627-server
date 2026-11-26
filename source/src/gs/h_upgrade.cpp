// rc627gs area "upgrade" (stage 4, feature 06, patch list E09 / E10): car upgrade change and undo.
//   car_upgrade_change   init ring: classes PqCarUpgradeChange (0x409506E5) and PqUndoCarUpgrade (0x33F50635),
//                        client -> GS, empty bodies, with handlers.
//
// The client says neither which item nor which car (both bodies are empty), so the server decides:
//   car     the connection's current car (object at connection +0xB20; its CarIDX at +12)
//   item    the first item of the current car's inventory (connection +0xAE4) whose definition is the ticket the
//           627 client opens the dialog for: category 1 / value 99 (change), category 18 / value 10 (undo)
// One request, in the order of the 580 upgrade handler 0x5B7CC0 and with its functions:
//   1. the car is loaded from the database (0x52FBF0): definition id, enchant level
//   2. new values (wire_upgrade.h: change = every level rolled again, undo = one level down, middle values);
//      level definitions from 0x6C58B0, car class from 0x6BF980
//   3. SetCarEnchant through the server's own wrapper (constructor 0x5D8160, 0x551300, destructor 0x5D8B10) with
//      @EnchantCharacterMoney = 0
//   4. the values go to the current car in memory (0x53EA80)
//   5. the ticket is deleted (0x55EB60, then 0x5396C0: memory + PcRemoveInvenItem), as the quest auto-completion does
//   6. PcGetCarUpgradeInfo{notifyType 3 (changed) / 2 (undo done), the car loaded again, the definition of the next
//      level}: the two objects the 580 PrCarUpgrade carries. notifyType goes through h_upgrade.h to the writer of
//      the area "car"
// Nothing is answered when a request cannot be served (the client has closed its dialog already and waits for
// nothing): no ticket, car at level 1, a definition missing. The ticket is kept in those cases.
// Rules are arbitrary (wire_upgrade.h). Not run live.
#define _CRT_RAND_S
#include <cstdlib>

#include "../common/log.h"
#include "gs.h"
#include "h_play.h"
#include "h_upgrade.h"
#include "hook_table_core.h"
#include "hook_table_questauto.h"
#include "hook_table_reg.h"
#include "hook_table_upgrade.h"
#include "s4.h"
#include "wire_upgrade.h"

namespace rc627 {
namespace gs {
namespace {

const uint32_t kOpCarUpgradeChange = 0x409506E5;
const uint32_t kOpUndoCarUpgrade = 0x33F50635;
const uintptr_t kConnInventory = 0xAE4;     // u32: index of the current car's inventory
const uintptr_t kConnCurrentCar = 0xB20;    // car object of the current car (holder +0x40, what 0x53EA80 writes to)
const uintptr_t kItemManager = 0x9649A8;    // also `this` of the car class and level definition lookups
const size_t kRecordItemId = 24;
const size_t kDefinitionCategory = 22, kDefinitionValue = 24;
const size_t kCarUpgradeInfoSize = 0x1C;    // PcGetCarUpgradeInfo: the::Packet + two smart pointers (0x41E730)

DerivedClass* g_change_class = nullptr;
DerivedClass* g_undo_class = nullptr;

void* __cdecl change_factory() { return s4::new_packet(g_change_class, 20); }
void* __cdecl undo_factory() { return s4::new_packet(g_undo_class, 20); }

// A reference the server handed out; released when the scope ends.
struct Ref {
    void* object = nullptr;
    ~Ref() {
        if (object) reg::release(object);
    }
    void* take() {
        void* o = object;
        object = nullptr;
        return o;
    }
};

uint32_t random32() {
    unsigned int v = 0;
    if (rand_s(&v) != 0) v = (unsigned int)GetTickCount() * 2654435761u;
    return v;
}

void load_car(void* conn, uint32_t character, uint32_t car_idx, Ref& out) {
    typedef void*(__fastcall * Fn)(void* self, void* edx, void** out, uint32_t character, uint32_t car_idx);
    ((Fn)kCarLoad.addr)((uint8_t*)conn + s4::kConnUserInfo, nullptr, &out.object, character, car_idx);
}

void level_definition(uint16_t car_definition, uint16_t level, Ref& out) {
    typedef void*(__fastcall * Fn)(void* self, void* edx, void** out, uint32_t car_definition, uint32_t level);
    ((Fn)kUpgradeLevelDef.addr)((void*)kItemManager, nullptr, &out.object, car_definition, level);
}

// The first ticket in the current car's inventory. False when there is none.
bool find_ticket(void* conn, uint32_t character, bool undo, uint32_t* index_low, uint32_t* index_high, uint32_t* item_id) {
    typedef void*(__fastcall * GetFn)(void* self, void* edx, void** out, uint32_t character, uint32_t inventory);
    typedef void*(__fastcall * DefFn)(void* self, void* edx, void** out, uint32_t item);
    Ref inventory;
    ((GetFn)kInventoryGet.addr)((uint8_t*)conn + s4::kConnUserInfo, nullptr, &inventory.object, character,
                                s4::conn_u32(conn, kConnInventory));
    if (!inventory.object) return false;
    const uint8_t* begin = *(const uint8_t* const*)((const uint8_t*)inventory.object + 24);
    const uint8_t* end = *(const uint8_t* const*)((const uint8_t*)inventory.object + 28);
    if (!begin || end < begin || (size_t)(end - begin) > 64 * 4096) return false;
    for (const uint8_t* record = begin; record + 64 <= end; record += 64) {
        const uint32_t id = *(const uint32_t*)(record + kRecordItemId);
        if (!id) continue;
        Ref definition;
        ((DefFn)kItemDefinition.addr)((void*)kItemManager, nullptr, &definition.object, id);
        if (!definition.object) continue;
        const uint16_t category = *(const uint16_t*)((const uint8_t*)definition.object + kDefinitionCategory);
        const uint16_t value = *(const uint16_t*)((const uint8_t*)definition.object + kDefinitionValue);
        if (!upgrade_item_matches(undo, category, value)) continue;
        *index_low = *(const uint32_t*)record;
        *index_high = *(const uint32_t*)(record + 4);
        *item_id = id;
        return true;
    }
    return false;
}

bool set_car_enchant(void* conn, const SetEnchantArgs& args) {
    typedef void*(__fastcall * CtorFn)(void* self, void* edx);
    typedef int(__fastcall * DtorFn)(void* self, void* edx);
    typedef char(__fastcall * ExecFn)(void* conn, void* edx, void* wrapper);
    // the wrapper is a server object that lives on the stack in the 580 handler; 16 byte alignment is more than it needs
    __declspec(align(16)) uint8_t wrapper[kSetEnchantWrapperBytes];
    memset(wrapper, 0, sizeof(wrapper));
    ((CtorFn)kSetEnchantCtor.addr)(wrapper, nullptr);
    set_enchant_fill(wrapper, args);
    const char ok = ((ExecFn)kGameDbExecute.addr)(conn, nullptr, wrapper);
    ((DtorFn)kSetEnchantDtor.addr)(wrapper, nullptr);
    return ok != 0;
}

bool delete_item(void* conn, uint32_t index_low, uint32_t index_high) {
    typedef char(__fastcall * DeleteFn)(void* conn, void* edx, uint32_t low, uint32_t high, uint32_t user_action);
    typedef char(__fastcall * RemoveFn)(void* self, void* edx, void* conn, uint32_t inventory, uint32_t low, uint32_t high);
    if (!((DeleteFn)kItemDelete.addr)(conn, nullptr, index_low, index_high, 2)) return false;
    ((RemoveFn)kInventoryRemove.addr)((uint8_t*)conn + s4::kConnUserInfo, nullptr, conn, s4::conn_u32(conn, kConnInventory),
                                      index_low, index_high);
    return true;
}

void serve(void* conn, bool undo) {
    const char* what = undo ? "PqUndoCarUpgrade" : "PqCarUpgradeChange";
    const uint32_t character = selected_character(conn);
    const uint8_t* current = (const uint8_t*)(uintptr_t)s4::conn_u32(conn, kConnCurrentCar);
    if (!character || !s4::user_info(conn) || !current) {
        log_printf("upgrade: %s: no selected character or no current car, nothing done", what);
        return;
    }
    const uint32_t car_idx = *(const uint32_t*)(current + kCarIdx);
    uint32_t item_low = 0, item_high = 0, item_id = 0;
    if (!find_ticket(conn, character, undo, &item_low, &item_high, &item_id)) {
        log_printf("upgrade: %s from character %u: no ticket (category %u, value %u) in the current car's inventory, "
                   "nothing done", what, (unsigned)character,
                   (unsigned)(undo ? kUpgradeUndoCategory : kUpgradeChangeCategory),
                   (unsigned)(undo ? kUpgradeUndoValue : kUpgradeChangeValue));
        return;
    }
    Ref car;
    load_car(conn, character, car_idx, car);
    if (!car.object) {
        log_printf("upgrade: %s from character %u: car %u could not be loaded, nothing done", what, (unsigned)character,
                   (unsigned)car_idx);
        return;
    }
    const uint8_t* loaded = (const uint8_t*)car.object;
    const uint16_t car_definition = *(const uint16_t*)(loaded + kCarDefinition);
    const int level = loaded[kCarEnchantLevel];
    typedef char(__fastcall * ClassFn)(void* self, void* edx, uint32_t car_definition);
    const uint8_t car_class = (uint8_t)((ClassFn)kCarClass.addr)((void*)kItemManager, nullptr, car_definition);

    UpgradePlan plan;
    const UpgradePlanResult planned = upgrade_plan(
        undo, level > 15 ? 0 : level, car_class,
        [&](int def_level, UpgradeLevelDef* def) {
            Ref definition;
            level_definition(car_definition, (uint16_t)def_level, definition);
            if (!definition.object) return false;
            *def = upgrade_level_def_of((const uint8_t*)definition.object);
            return true;
        },
        random32, &plan);
    if (planned != kUpgradePlanned) {
        log_printf("upgrade: %s from character %u, car %u (definition %u, class %u, level %d): %s, nothing done, the "
                   "ticket is kept", what, (unsigned)character, (unsigned)car_idx, (unsigned)car_definition,
                   (unsigned)car_class, level,
                   planned == kUpgradeNothingToDo ? "the car has no upgrade" : "an upgrade level definition is missing");
        return;
    }

    SetEnchantArgs args = {};
    args.character = (int32_t)character;
    args.racer_level = (uint8_t)character_level(conn);
    args.car_definition = car_definition;
    args.car_idx = (int32_t)car_idx;
    args.money = 0;
    args.now = plan.values;
    args.old = upgrade_values_of_car(loaded);
    if (!set_car_enchant(conn, args)) {
        log_printf("upgrade: %s from character %u, car %u: SetCarEnchant failed, nothing changed, the ticket is kept",
                   what, (unsigned)character, (unsigned)car_idx);
        return;
    }
    typedef void*(__fastcall * ApplyFn)(void* self, void* edx, const void* values);
    ((ApplyFn)kEnchantApply.addr)((uint8_t*)conn + s4::kConnUserInfo, nullptr, &plan.values);
    const bool deleted = delete_item(conn, item_low, item_high);

    // the reply: the car as the database has it now, and the definition of the next level (what PrCarUpgrade carries)
    Ref car_now, next_level;
    load_car(conn, character, car_idx, car_now);
    level_definition(car_definition, (uint16_t)(plan.new_level + 1), next_level);
    bool sent = false;
    if (car_now.object && next_level.object) {
        void* packet = reg::new_packet(kCarUpgradeInfoSize, (void**)kCarUpgradeInfoVtbl.addr);
        if (packet) {
            // the packet takes over both references (its destructor 0x407510 releases them)
            *(void**)((uint8_t*)packet + 20) = car_now.take();
            *(void**)((uint8_t*)packet + 24) = next_level.take();
            car_upgrade_info_notify(packet, undo ? kUpgradeNotifyUndoDone : kUpgradeNotifyChanged);
            reg::send(conn, packet);
            sent = true;
        }
    }
    log_printf("upgrade: %s from character %u, car %u (definition %u, class %u): level %d -> %u, red %u max %u torque %u "
               "over %.1f power %.1f start %.3f mu %.3f special %.3f; ticket %u %s; PcGetCarUpgradeInfo %s",
               what, (unsigned)character, (unsigned)car_idx, (unsigned)car_definition, (unsigned)car_class, level,
               (unsigned)plan.new_level, (unsigned)plan.values.red_rpm, (unsigned)plan.values.max_rpm,
               (unsigned)plan.values.torque, plan.values.bt_over_rpm, plan.values.bt_power, plan.values.st_power,
               plan.values.tire_mu, plan.values.special, (unsigned)item_id,
               deleted ? "deleted" : "NOT deleted (the server refused)", sent ? "sent" : "NOT sent (car or definition missing)");
}

// thiscall(ecx=connection, packet) retn 4; each owns one reference of its packet
int __fastcall change_handler(void* conn, void*, void* packet) {
    if (packet) reg::release(packet);
    serve(conn, false);
    return 0;
}
int __fastcall undo_handler(void* conn, void*, void* packet) {
    if (packet) reg::release(packet);
    serve(conn, true);
    return 0;
}

bool init_upgrade() {
    g_change_class = s4::make_class("PqCarUpgradeChange", nullptr, nullptr);
    g_undo_class = s4::make_class("PqUndoCarUpgrade", nullptr, nullptr);
    return s4::register_class(g_change_class, "PqCarUpgradeChange", (void*)change_factory, kOpCarUpgradeChange,
                              (void*)change_handler) &&
           s4::register_class(g_undo_class, "PqUndoCarUpgrade", (void*)undo_factory, kOpUndoCarUpgrade,
                              (void*)undo_handler);
}

}  // namespace

// Switch of this area (development only): car_upgrade_change. The notifyType of the reply needs the switch
// car_upgrade_info of the area "car" (without it the 580 writer sends the packet without the 627 byte).
bool install_upgrade() {
    if (!dev_switch(L"car_upgrade_change")) return true;
    if (!dev_switch(L"car_upgrade_info"))
        log_printf("upgrade: car_upgrade_info is off: PcGetCarUpgradeInfo is sent in the 580 layout");
    reg::at_init("car_upgrade_change", init_upgrade);
    return expect(kPacketVtbl) && expect(kReleasePacket) && expect(kCarLoad) && expect(kCarLoadRet) && expect(kCarClass) &&
           expect(kCarClassRet) && expect(kCarClassCall) && expect(kUpgradeLevelDef) && expect(kUpgradeLevelDefRet) &&
           expect(kUpgradeLevelDefCall) && expect(kSetEnchantCtor) && expect(kSetEnchantCtorRet) &&
           expect(kSetEnchantDtor) && expect(kSetEnchantDtorRet) && expect(kSetEnchantCtorCall) &&
           expect(kGameDbExecute) && expect(kGameDbExecuteRet) && expect(kEnchantApply) && expect(kEnchantApplyRet) &&
           expect(kEnchantApplyCall) && expect(kInventoryGet) && expect(kInventoryGetRet) && expect(kCarUpgradeInfoVtbl) &&
           expect(kItemDefinition) && expect(kItemDefinitionRet) && expect(kItemDelete) && expect(kItemDeleteRet) &&
           expect(kInventoryRemove) && expect(kInventoryRemoveRet);
}

}  // namespace gs
}  // namespace rc627
