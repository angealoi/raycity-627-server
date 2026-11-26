// rc627gs hook table, area "quest" (h_quest.cpp).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// the::DestinationItem body writer, thiscall(ecx=object, serializer) retn 4 (its `ret 4` is at 0x775B5D).
// Displaced: push ebp / mov ebp,esp / sub esp,5Ch.
RC627_HOOK(kDestinationItemWrite, 0x775A30, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x5C)
// its only reference: the::DestinationItem vftable 0x910024 slot 2 (there is no direct call in .text)
RC627_EXPECT(kDestinationItemSlot, 0x91002C, 0x30, 0x5A, 0x77, 0x00)
// the::DestinationItem body reader, thiscall(ecx=object, serializer) retn 4 (its `ret 4` is at 0x775A23).
// Displaced: push ebp / mov ebp,esp / sub esp,60h.
RC627_HOOK(kDestinationItemRead, 0x7758B0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x60)
RC627_EXPECT(kDestinationItemReadEnd, 0x775A20, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// its only reference: vftable slot 1
RC627_EXPECT(kDestinationItemReadSlot, 0x910028, 0xB0, 0x58, 0x77, 0x00)

}  // namespace gs
}  // namespace rc627
