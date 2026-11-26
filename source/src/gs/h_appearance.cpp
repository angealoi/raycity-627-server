// rc627gs area "appearance": what kr-appearance-loader.py did to GameServer through Frida.
//   item_type_dispatch  item definition loader: types 126 / 127 take the equipment branch (2 byte table patch).
//                       Without it a database that holds such items makes the server crash while it starts
//                       (0x6D18A2, null definition): live result verify-20261125\native-stage1-live.md 1c.
//   equip_cell_type     equipment cell -> item type lookup 0x47F990 replaced: cells 42 / 43 are the types 126 / 127,
//                       and (with the item kinds 128..130 of the area "itemkinds") cells 44..47 the types 102, 128,
//                       129, 130 of the 627 client's cell table. This only lets the PqMoveInventoryItem check
//                       0x535D70 -> 0x47FC90 accept such a move; the server's 42 entry car arrays ignore cells
//                       >= 42 (0x5A80E0 `cell < 2Ah`), which is the 48-slot feature (20), not done here.
//   item_level_ranges   level limits of the bind-recipe items (rpc enableranges): the loader's map insert call
//                       0x4D5B1F is replaced; the rows are generated from the Python catalog modules into
//                       appearance_ranges.inc (tools\gen_appearance_ranges.py), see wire_appearance_ranges.h.
//                       rc627aa.dll does the same for AuctionAgent (src\aa\dllmain.cpp).
#include "../common/log.h"
#include "gs.h"
#include "hook_table_appearance.h"
#include "hook_table_appearance_ranges.h"
#include "wire_appearance.h"
#include "wire_appearance_ranges.h"

namespace rc627 {
namespace gs {
namespace {

const uintptr_t kEquipCellTable = 0x8DE240;

typedef uint16_t(__cdecl* CellTypeFn)(uint8_t cell);
CellTypeFn g_cell_type = nullptr;  // trampoline, not called: the function is replaced

uint16_t __cdecl hook_cell_type(uint8_t cell) { return equip_cell_type(cell, (const uint8_t*)kEquipCellTable); }

// Stands in for `call 0x6B5F50` at 0x4D5B1F (item definition loader, start-up thread): thiscall(ecx=map, result*,
// pair*) retn 8. The limits are written before the definition enters the map, then the original insert runs.
typedef void*(__fastcall* InsertFn)(void* map, void* edx, void* result, const void* pair);
long g_ranges_applied = 0;

void* __fastcall hook_item_def_insert(void* map, void*, void* result, const void* pair) {
    if (const ItemLevelRange* row = apply_item_level_range(pair)) {
        ++g_ranges_applied;
        log_printf("item_level_ranges: item %u (type %u) limits %d,%d,%d,%d applied (%ld of %u)", (unsigned)row->item,
                   (unsigned)row->type, row->limits[0], row->limits[1], row->limits[2], row->limits[3],
                   g_ranges_applied, (unsigned)kItemLevelRangeCount);
    }
    return ((InsertFn)kItemDefInsert.addr)(map, nullptr, result, pair);
}

}  // namespace

// Switches of this area (development only): item_type_dispatch, equip_cell_type, item_level_ranges.
bool install_appearance() {
    bool ok = true;
    if (dev_switch(L"item_type_dispatch")) {
        static const uint8_t equipment[2] = {0x05, 0x05};
        ok = expect(kItemTypeDispatch) && ok;
        ok = patch_bytes("item_type_dispatch(126,127->equipment)", kItemTypeDispatch.addr + 1, kItemTypeDispatch.bytes + 1,
                         equipment, 2) && ok;
    }
    if (dev_switch(L"equip_cell_type")) {
        ok = expect(kEquipCellTableEnd) && ok;
        ok = detour(kEquipCellType, (CellTypeFn)hook_cell_type, &g_cell_type) && ok;
    }
    if (dev_switch(L"item_level_ranges")) {
        uintptr_t old_target = 0;
        ok = expect(kItemDefInsert) && expect(kItemDefInsertCall) &&
             call_replace("item definition insert(level limits of the bind-recipe items)", kItemDefInsertCall.addr,
                          kItemDefInsert.addr, (void*)hook_item_def_insert, &old_target) && ok;
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
