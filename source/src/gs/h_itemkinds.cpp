// rc627gs area "itemkinds" (feature 21, patch list H01): the item kinds of the KR 627 item cache that the 580 item
// definition loader 0x4D3E40 drops as "Unhandled item".
//
//   item_kind_dispatch  index table 0x4D5C10 of the loader's switch (byte per kind - 1, value = case):
//                         kind 39          07 -> 00  ItemDefItem   (PlayAlone tickets 20752 / 20766 / 20767 / 20875)
//                         kind 128..130    07 -> 05  ItemDefEquip  (equipment of the cells 45..47)
//                       126 / 127 stay with the area "appearance" (switch item_type_dispatch). With both, every kind
//                       of the KR cache (wire_itemkinds.h kKrItemKinds) is built with the class the KR cache holds.
//
// Why a table patch is enough (read in the 580 code, not run live):
//   - the definition map is filled only by this loader; the cache 04 writer 0x6B6210 / 0x6CB1C0 writes every map
//     entry with its own class, so a loaded definition is in the client cache without further work;
//   - a definition missing from the map is what ends a session at character selection: the inventory loader
//     0x530F80 returns null when 0x483610 finds no definition for an inventory row (ForcedLogOut
//     ClientTcpCommunicator.cpp 2660), and the stock loader 0x6D03C0 reads the definition of a product's item
//     without a null check (0x6D18A2; h_appearance.cpp), so such products had to stay hidden in the database;
//   - no other function of the server has a list of "known" kinds: the other readers of definition +22 test for
//     single kinds of their own feature (specs-20261125\native-item-kinds.md lists them).
// The fields of a ticket that h_playalone.cpp reads (definition +22 = 39, +24 = group) are written by the loader's
// common tail for every class (kItemKindCommon).
#include "../common/log.h"
#include "gs.h"
#include "hook_table_itemkinds.h"
#include "wire_itemkinds.h"

namespace rc627 {
namespace gs {
namespace {

const uintptr_t kItemKindTable = 0x4D5C10;

}  // namespace

// Switch of this area (development only): item_kind_dispatch.
bool install_itemkinds() {
    if (!dev_switch(L"item_kind_dispatch")) return true;
    // the whole dispatch and the two case bodies the new kinds are sent to must be the code that was read
    const Site* const sites[] = {&kItemKindRange,     &kItemKindSwitch,    &kItemKindHigh,     &kItemKindJumpTable,
                                 &kItemKindCaseItem,  &kItemKindItemClass, &kItemKindItemFields, &kItemKindItemIcon,
                                 &kItemKindCaseEquip, &kItemKindEquipCtor, &kItemKindDefault,  &kItemKindRowValue,
                                 &kItemKindCommon,    &kItemKindIndex39,   &kItemKindIndex128};
    bool ok = true;
    for (const Site* s : sites) ok = expect(*s) && ok;
    if (!ok) return false;
    if (kItemKindIndex39.addr != kItemKindTable + 37 || kItemKindIndex128.addr != kItemKindTable + 127) return false;
    for (size_t i = 0; i < kItemKindPatchCount; i++) {
        const ItemKindPatch& p = kItemKindPatches[i];
        ok = patch_bytes(p.to == kKindItem ? "item_kind_dispatch(kind -> ItemDefItem)" : "item_kind_dispatch(kind -> ItemDefEquip)",
                         kItemKindTable + p.kind - 1, &p.from, &p.to, 1) && ok;
    }
    if (!ok) return false;
    // what the loader will do with the kinds of the KR cache now (the area "appearance" may run before or after)
    uint32_t rows = 0;
    const size_t missing = kr_item_kinds_missing((const uint8_t*)kItemKindTable, &rows);
    log_printf("item_kind_dispatch: kinds 39 -> Item, 128..130 -> Equip; %u of the %u kinds of the KR item cache are "
               "still unhandled at this point (%u definitions)%s", (unsigned)missing, (unsigned)kKrItemKindCount,
               (unsigned)rows, missing ? " - 126 / 127 belong to item_type_dispatch" : "");
    return true;
}

}  // namespace gs
}  // namespace rc627
