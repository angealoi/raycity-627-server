// rc627gs hook table, area "appearance", level limits of the bind-recipe items (h_appearance.cpp, switch
// item_level_ranges). Prototype: kr-appearance-loader.py rpc enableranges (loader 0x4D3E40, insert 0x6B5F50, return
// address 0x4D5B24).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// inside the item definition loader 0x4D3E40: lea edx,[ebp-2ECh] / push edx (pair) / lea eax,[ebp-2F4h] / push eax
// (result) / mov ecx,[ebp+10h] (map) / call 0x6B5F50; the call returns to 0x4D5B24
RC627_EXPECT(kItemDefInsertCall, 0x4D5B1F, 0xE8, 0x2C, 0x04, 0x1E, 0x00)
// the map insert, thiscall(ecx=map, result*, pair*) retn 8 (`ret 8` at 0x6B61FF)
RC627_EXPECT(kItemDefInsert, 0x6B5F50, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xB4, 0x00, 0x00, 0x00)

}  // namespace gs
}  // namespace rc627
