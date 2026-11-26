// rc627gs area "slot48": the equipment cells 42..47 of the 627 client (feature 20, decision D9; patch list H02, H03,
// G09, the full form of B02 and D04). See wire_slot48.h for how the 580 server holds equipment: parts are rows of
// the car's equipment inventory and keep their cell number down to the database, so equipping a cell 42..47 needs no
// new storage. What this area adds:
//   slot48_stats          car ability recalculation 0x5A80E0 -> 0x6C32B0 -> 0x484670 -> 0x484470 with 48 cells:
//                         the set bonuses see the parts of the cells 42..47 (not 44, as in the 627 client)
//   (no switch, round 15) the option loop of 0x6C32B0 sums the instance options of the cells the 627 client sums
//                         (client 0xCBCFEA): 18, 39, 41 (saber rune sockets), 42, 43, 45, 46, 47 are new; this
//                         is what US_MissionGauge / US_MissionTime / US_Angel / US_PCBang of an emblem etc. need
//   slot48_newchar        PqNewCharacter object 0xD4 -> 0xEC bytes and the handler's starter item loop 42 -> 48;
//                         the reader hook of the area "wire" stores the six ids the 627 client sent
//   slot48_default_equip  CarDefaultEquip table (cache 17) 42 -> 48 cells (H02)
//   slot48_display_car    event XML display cars: <item no="42..47"> kept beside the object and written by the
//                         OcParamCar writer of the area "car"; `no <= 42` fixed to `no < 42` (G09)
// The move check that lets PqMoveInventoryItem put a part into the cells 42..47 is equip_cell_type of the area
// "appearance". Not run live.
#include "../common/log.h"
#include "gs.h"
#include "h_slot48.h"
#include "hook_table_slot48.h"
#include "wire_slot48.h"

namespace rc627 {
namespace gs {
namespace {

// ---- slot48_stats -----------------------------------------------------------------------------------------------------
typedef void(__fastcall* RecalcFn)(void* conn, void* edx, void* inventory);  // 0x5A80E0 thiscall, retn 4
typedef char(__fastcall* CalcFn)(void* manager, void* edx, uint32_t* ids, uint32_t* options, uint16_t* kinds,
                                 void* stats);  // 0x6C32B0 thiscall, retn 10h

RecalcFn g_recalc = nullptr;
// the inventory 0x5A80E0 is working on, for the replaced call inside it
__declspec(thread) const uint8_t* t_recalc_inventory = nullptr;
volatile long g_stats_logged = 0;
volatile long g_gauge_logged = 0;
// session (ClientTcpCommunicator): float sum of opUS_MissionGauge written by 0x561790 (InterlockedExchange at
// this+2520), float skill part written by 0x561B50 (this+2524); 0x561B90 returns their sum
const int kSessionGaugeOptions = 2520, kSessionGaugeSkills = 2524;

void __fastcall hook_recalc(void* conn, void*, void* inventory) {
    struct Scope {
        const uint8_t* previous;
        ~Scope() { t_recalc_inventory = previous; }
    } scope = {t_recalc_inventory};
    t_recalc_inventory = (const uint8_t*)inventory;
    g_recalc(conn, nullptr, inventory);
    // What the sum is for on the server: 0x561790 has just stored the US_MissionGauge total of the option list in
    // the session (+2520, float; +2524 is the skill part, 0x561B50). Logged so a live test can see the value.
    if (inventory && conn && InterlockedIncrement(&g_gauge_logged) <= 8) {
        float options = 0, skills = 0;
        memcpy(&options, (const uint8_t*)conn + kSessionGaugeOptions, 4);
        memcpy(&skills, (const uint8_t*)conn + kSessionGaugeSkills, 4);
        log_printf("slot48: session mission gauge bonus after the recalculation: options %.3f + skills %.3f "
                   "(first 8 logged)", (double)options, (double)skills);
    }
}

// Stands in for `call 0x6C32B0` at 0x5A82DE. 0x6C32B0 and 0x484470 loop over 48 cells from now on, so the 42 wide
// arrays of the caller are copied into 48 wide ones first.
char __fastcall hook_calc(void* manager, void*, uint32_t* ids, uint32_t* options, uint16_t* kinds, void* stats) {
    uint32_t ext_ids[kSlot48Ext];
    uint32_t ext_options[3 * kSlot48Ext];
    const int found = slot48_collect(t_recalc_inventory, ext_ids, ext_options);
    Slot48CalcArgs args;
    slot48_calc_args(ids, options, ext_ids, ext_options, &args);
    uint16_t kinds48[kSlot48Kr] = {};
    const char result = ((CalcFn)kSlot48Calc.addr)(manager, nullptr, args.ids, options ? args.options : nullptr,
                                                   kinds ? kinds48 : nullptr, stats);
    if (kinds) memcpy(kinds, kinds48, 2 * kSlot48Legacy);
    if (found && InterlockedIncrement(&g_stats_logged) <= 3)
        log_printf("slot48: car abilities recalculated with %d part(s) in the cells 42..47 (ids %u %u %u %u %u %u) "
                   "(first 3 logged)",
                   found, (unsigned)ext_ids[0], (unsigned)ext_ids[1], (unsigned)ext_ids[2], (unsigned)ext_ids[3],
                   (unsigned)ext_ids[4], (unsigned)ext_ids[5]);
    return result;
}

bool patch_bound(const char* name, const Site& site) {  // `cmp ..., 2Ah` -> 30h, the immediate is byte 3
    static const uint8_t kr = (uint8_t)kSlot48Kr;
    return patch_bytes(name, site.addr + 3, site.bytes + 3, &kr, 1);
}

// ---- instance options by the 627 client's cell rule (round 15, no switch) ---------------------------------------------
typedef int(__fastcall* GroupFn)(void* manager, void* edx, uint32_t group, void* stats);  // 0x484700 thiscall, retn 8
volatile long g_options_logged = 0;

// One non-zero option value of the cell the loop of 0x6C32B0 is at. The 580 filter (cells below 27 except 18 and
// 20..23) is replaced by slot48_option_groups; the `stats != null` test of the replaced code is kept.
void __cdecl option_cell(void* manager, uint32_t cell, uint32_t option, void* stats) {
    if (!stats) return;
    uint32_t groups[3];
    const int count = slot48_option_groups(cell, option, groups);
    for (int i = 0; i < count; i++) ((GroupFn)kSlot48InstOptGroup.addr)(manager, nullptr, groups[i], stats);
    // only the cells the 580 server left out are worth a line
    if (count && (cell >= 27 || cell == 18) && InterlockedIncrement(&g_options_logged) <= 6)
        log_printf("slot48: options of cell %u summed: value 0x%X -> group(s) %u %u %u (first 6 logged)",
                   (unsigned)cell, (unsigned)option, (unsigned)groups[0], (unsigned)groups[1], (unsigned)groups[2]);
}

// Replaces the first instruction of the filter at 0x6C3393 (kSlot48InstOptFilter); reached with a non-zero option
// value in [ebp-10h]. Continues at the loop's own `jmp short 0x6C336C` (0x6C33C5), where every register is
// reloaded from the frame.
__declspec(naked) void stub_option_cell() {
    __asm {
        push dword ptr [ebp + 0x14]  // stats
        push dword ptr [ebp - 0x10]  // option value
        push dword ptr [ebp - 0x04]  // cell
        push dword ptr [ebp - 0x40]  // this (item manager)
        call option_cell
        add esp, 16
        mov eax, 0x6C33C5
        jmp eax
    }
}

// ---- slot48_newchar ---------------------------------------------------------------------------------------------------
bool g_newchar_enabled = false;

// ---- slot48_display_car -------------------------------------------------------------------------------------------
Slot48CarTable<64> g_display;
__declspec(thread) Slot48Pending t_pending = {};

void __cdecl display_item(const uint8_t* object, uint32_t no, uint32_t id, uint32_t option1, uint32_t option2,
                          uint32_t option3) {
    slot48_pending_item(&t_pending, object, no, id, option1, option2, option3);
}

// Replaces the `jmp 0x4F6D42` of the item loop in 0x4F6270: reached for an <item> whose `no` (eax) is >= 42.
__declspec(naked) void stub_display_item() {
    __asm {
        push dword ptr [ebp - 0x24]  // option3
        push dword ptr [ebp - 0x30]  // option2
        push dword ptr [ebp - 0x2C]  // option1
        push dword ptr [ebp - 0x20]  // id
        push eax                     // no
        push dword ptr [ebp - 0x10]  // object
        call display_item
        add esp, 24
        mov eax, 0x4F6D42            // next item (kSlot48DisplayNext); every register is reloaded there
        jmp eax
    }
}

// Stands in for `call 0x455560` at 0x4F6FA5 (thiscall(ecx=object), no stack argument): the loader is done with the
// object, so what the item loop handed over is filed under it.
typedef int(__fastcall* PackFn)(void* object, void* edx);
int __fastcall hook_display_pack(void* object, void*) {
    const int result = ((PackFn)kSlot48OptionPack.addr)(object, nullptr);
    Slot48CarExt ext = {};
    int ignored = 0;
    if (t_pending.object == (const uint8_t*)object) {
        ext = t_pending.ext;
        ignored = t_pending.ignored;
    }
    memset(&t_pending, 0, sizeof(t_pending));
    g_display.put((const uint8_t*)object, ext);
    if (!slot48_ext_empty(ext))
        log_printf("slot48: display car (car id %u) has parts in the cells 42..47: %u %u %u %u %u %u",
                   (unsigned)*(const uint16_t*)((const uint8_t*)object + 26), (unsigned)ext.ids[0],
                   (unsigned)ext.ids[1], (unsigned)ext.ids[2], (unsigned)ext.ids[3], (unsigned)ext.ids[4],
                   (unsigned)ext.ids[5]);
    if (ignored)
        log_printf("slot48: display car (car id %u): %d <item> with no >= 48 ignored",
                   (unsigned)*(const uint16_t*)((const uint8_t*)object + 26), ignored);
    return result;
}

}  // namespace

bool slot48_newchar_enabled() { return g_newchar_enabled; }
bool slot48_display_ext(const void* object, Slot48CarExt* out) { return g_display.get((const uint8_t*)object, out); }

// Switches of this area (development only): slot48_stats, slot48_newchar, slot48_default_equip, slot48_display_car.
bool install_slot48() {
    bool ok = true;
    if (dev_switch(L"slot48_stats")) {
        // everything is checked before the first byte changes: the three loop bounds and the replaced call only
        // make sense together
        bool sites = expect(kSlot48RecalcFilter) && expect(kSlot48CalcArgs) && expect(kSlot48CalcCall) &&
                     expect(kSlot48Calc) && expect(kSlot48CalcSetCall) && expect(kSlot48SetBonus) &&
                     expect(kSlot48CalcBound) && expect(kSlot48SetBound1) && expect(kSlot48SetBound2);
        if (sites) {
            uintptr_t old_target = 0;
            sites = detour(kSlot48Recalc, (RecalcFn)hook_recalc, &g_recalc) &&
                    call_replace("car ability calculation(48 cells)", kSlot48CalcCall.addr, kSlot48Calc.addr,
                                 (void*)hook_calc, &old_target) &&
                    patch_bound("0x6C32B0 loop(42->48)", kSlot48CalcBound) &&
                    patch_bound("0x484470 collect loop(42->48)", kSlot48SetBound1) &&
                    patch_bound("0x484470 member loop(42->48)", kSlot48SetBound2);
        }
        ok = sites && ok;
    }
    // Instance options (no switch): independent of slot48_stats. Without the 48 cell loop the cells 18, 39 and 41
    // still follow the client's rule.
    {
        bool sites = expect(kSlot48Calc) && expect(kSlot48InstOptLoad) && expect(kSlot48InstOptFilter) &&
                     expect(kSlot48InstOptGroup);
        if (sites) {
            uint8_t jmp_stub[5] = {0xE9};
            const uint32_t rel = (uint32_t)((uintptr_t)stub_option_cell - (kSlot48InstOptFilter.addr + 5));
            memcpy(jmp_stub + 1, &rel, 4);
            sites = patch_bytes("0x6C32B0 option cell filter(-> 627 client rule)", kSlot48InstOptFilter.addr,
                                kSlot48InstOptFilter.bytes, jmp_stub, 5);
            if (sites)
                log_printf("slot48: instance options are summed for the cells of the 627 client: below 27 except "
                           "20..23 (18 included), 39, 42, 43, 45, 46, 47, and 41 (saber: three 10 bit groups per "
                           "rune socket); 27..38, 40, 44 stay out");
        }
        ok = sites && ok;
    }
    // the six ids come from the reader hook of the area "wire" (switch login_wire): without it the new tail of the
    // object would never be written
    if (dev_switch(L"slot48_newchar") && dev_switch(L"login_wire")) {
        bool sites = expect(kSlot48NewCharAlloc) && expect(kSlot48NewCharBound) && expect(kSlot48NewCharRead);
        if (sites) {
            sites = patch_u32("PqNewCharacter factory(0xD4->0xEC bytes)", kSlot48NewCharAlloc.addr + 1,
                              (uint32_t)kNewCharLegacySize, (uint32_t)kNewCharKrSize);
            static const uint8_t kr = (uint8_t)kSlot48Kr;
            sites = sites && patch_bytes("PqNewCharacter starter item loop(42->48)", kSlot48NewCharBound.addr + 9,
                                         kSlot48NewCharBound.bytes + 9, &kr, 1);
            g_newchar_enabled = sites;
        }
        ok = sites && ok;
    }
    if (dev_switch(L"slot48_default_equip")) {
        static const uint8_t kr = (uint8_t)kSlot48Kr;
        ok = expect(kSlot48DefaultEquipCells) &&
             patch_bytes("CarDefaultEquip cells(42->48)", kSlot48DefaultEquipCells.addr + 2,
                         kSlot48DefaultEquipCells.bytes + 2, &kr, 1) && ok;
    }
    if (dev_switch(L"slot48_display_car")) {
        bool sites = expect(kSlot48DisplayItem) && expect(kSlot48DisplayOptions) && expect(kSlot48DisplayOptions2) &&
                     expect(kSlot48DisplayOptions3) && expect(kSlot48DisplayNext) && expect(kSlot48DisplayPackCall) &&
                     expect(kSlot48OptionPack);
        if (sites) {
            // jle -> jl, and the `jmp next item` (E9 rel32 at +9) -> jmp stub
            static const uint8_t jl = 0x7C;
            const uintptr_t jmp_at = kSlot48DisplayItem.addr + 9;
            uint8_t jmp_stub[5] = {0xE9};
            const uint32_t rel = (uint32_t)((uintptr_t)stub_display_item - (jmp_at + 5));
            memcpy(jmp_stub + 1, &rel, 4);
            uintptr_t old_target = 0;
            sites = patch_bytes("display car item no(<= 42 -> < 42)", kSlot48DisplayItem.addr + 7,
                                kSlot48DisplayItem.bytes + 7, &jl, 1) &&
                    patch_bytes("display car item no >= 42(-> stub)", jmp_at, kSlot48DisplayItem.bytes + 9, jmp_stub,
                                5) &&
                    call_replace("display car finished(option list packer)", kSlot48DisplayPackCall.addr,
                                 kSlot48OptionPack.addr, (void*)hook_display_pack, &old_target);
        }
        ok = sites && ok;
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
