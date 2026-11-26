// rc627gs hook table, area "appearance" (h_appearance.cpp): KR appearance item types 126 / 127 loaded and placed as
// equipment. Prototype: kr-appearance-loader.py (rpc enable / enableslots).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// Item definition loader's switch index table 0x4D5C10 (index = item type - 1, value = case number), entries for the
// types 125, 126, 127: case 5 is the equipment loader, case 7 the default. The two bytes at +125 / +126
// (0x4D5C8D, 0x4D5C8E) are changed 07 07 -> 05 05. The entry of type 128 (0x4D5C8F) and the rest of the dispatch
// belong to the area "itemkinds" (hook_table_itemkinds.h), so the two areas can install in either order.
RC627_EXPECT(kItemTypeDispatch, 0x4D5C8C, 0x05, 0x07, 0x07)
// equipment cell -> item type, cdecl(u8 cell) returns u16: `movzx eax,byte [ebp+8] / mov ax,[eax*2+0x8DE240]`, no
// bounds check. Displaced: push ebp / mov ebp,esp / movzx eax,byte ptr [ebp+8]. Only caller: 0x47FD22 in 0x47FC90
// ("may this definition go into this cell"), which the PqMoveInventoryItem check 0x535D70 calls.
RC627_HOOK(kEquipCellType, 0x47F990, 0x55, 0x8B, 0xEC, 0x0F, 0xB6, 0x45, 0x08)
// end of the 42 entry u16 table 0x8DE240 that the function indexes: entry 41 = 125, followed by the string L"saver"
RC627_EXPECT(kEquipCellTableEnd, 0x8DE292, 0x7D, 0x00, 0x73, 0x00, 0x61, 0x00, 0x76, 0x00, 0x65, 0x00, 0x72, 0x00)

}  // namespace gs
}  // namespace rc627
