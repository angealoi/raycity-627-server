// rc627gs / rc627aa area "appearance": level limits of the bind-recipe items (kr-appearance-loader.py `enableranges`).
// Header only and Win32-free: rc627aa.dll (built from src\aa\dllmain.cpp alone) includes it too. Unit tested in
// tests\gs_tests_appearance_ranges.cpp.
//
// The restored item database carries (0, -1, 0, -1) as the level limits of the items the KR bind recipes use; the
// 627 definitions (data04, archived) hold real limits. While the item definitions load, each definition is inserted
// into the item map by one call inside the loader (GameServer 0x4D5B1F -> 0x6B5F50, AuctionAgent 0x4725AF ->
// 0x41F580; thiscall(ecx=map, result*, pair*) retn 8, pair = {u32 item id, definition*}). At that call the four s16
// at definition +44..+51 are replaced for the listed items, when the definition is the one the row was made for
// (+12 == item id, u16 +22 == item type). Rows: appearance_ranges.inc (generated, tools\gen_appearance_ranges.py).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace rc627 {

struct ItemLevelRange {
    uint32_t item;
    uint16_t type;
    int16_t limits[4];
};

static const ItemLevelRange kItemLevelRanges[] = {
#include "appearance_ranges.inc"
};
const size_t kItemLevelRangeCount = sizeof(kItemLevelRanges) / sizeof(kItemLevelRanges[0]);

const size_t kItemDefId = 12;      // u32
const size_t kItemDefType = 22;    // u16
const size_t kItemDefLimits = 44;  // s16 x4

// The table is sorted by item id (the generator sorts; the unit test checks).
inline const ItemLevelRange* find_item_level_range(uint32_t item) {
    size_t lo = 0, hi = kItemLevelRangeCount;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (kItemLevelRanges[mid].item < item) lo = mid + 1; else hi = mid;
    }
    return lo < kItemLevelRangeCount && kItemLevelRanges[lo].item == item ? &kItemLevelRanges[lo] : nullptr;
}

// `pair` is the second stack argument of the insert call. Returns the row that was applied, or null (item not
// listed, null definition, or a definition whose id / type differ from the row: left alone, as the prototype did).
inline const ItemLevelRange* apply_item_level_range(const void* pair) {
    uint32_t item;
    uint8_t* definition;
    memcpy(&item, pair, 4);
    memcpy(&definition, (const uint8_t*)pair + 4, sizeof(definition));
    const ItemLevelRange* row = find_item_level_range(item);
    if (!row || !definition) return nullptr;
    uint32_t id;
    uint16_t type;
    memcpy(&id, definition + kItemDefId, 4);
    memcpy(&type, definition + kItemDefType, 2);
    if (id != item || type != row->type) return nullptr;
    memcpy(definition + kItemDefLimits, row->limits, sizeof(row->limits));
    return row;
}

}  // namespace rc627
