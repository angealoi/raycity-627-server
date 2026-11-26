// rc627gs hook table, area "bonus" (h_bonus.cpp): nothing is hooked; the server function the capsule reward calls
// and the instructions that fix where the server keeps the capsule's recipe.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// [GS.money] UserInfo::updateMoney, thiscall(ecx = connection + 0xAE0, u8 MoneyType, int delta, connection, u8 flushOnly)
// retn 10h (0x533E46), result in al. Runs SetCharacterMoney and sends PcUpdateMoney to the connection.
// (The same address is kMoneyChange of the area "refund"; an id of its own keeps the two areas independent.)
RC627_EXPECT(kBonusMoney, 0x533B80, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xDC, 0x01, 0x00, 0x00)
// its epilogue: mov esp,ebp / pop ebp / retn 10h
RC627_EXPECT(kBonusMoneyRet, 0x533E43, 0x8B, 0xE5, 0x5D, 0xC2, 0x10, 0x00)

// ---- where the capsule's reward pool is read (wire_bonus.h bonus_recipe_find): nothing is called or patched, these
// instructions fix the layout of the item manager's recipe map ----------------------------------------------------------
// the 580 lottery handler 0x5F7C50 before its recipe search: mov ecx, 9649A8h (the item manager is that object)
RC627_EXPECT(kBonusRecipeManager, 0x5F8074, 0xB9, 0xA8, 0x49, 0x96, 0x00)
// recipe search 0x4842C0 (thiscall, retn 14h): mov edx,[ecx+80h] = first node (header +8); add edx,78h = the header
RC627_EXPECT(kBonusRecipeMapFirst, 0x4842D9, 0x8B, 0x91, 0x80, 0x00, 0x00, 0x00)
RC627_EXPECT(kBonusRecipeMapHeader, 0x4842FD, 0x83, 0xC2, 0x78)
// add ecx,14h: the recipe is at node +20;  mov eax,[edx+8]: its input list begins at +8;
// mov ecx,[edx+ecx*8] / cmp ecx,[esi+eax*8]: inputs are 8-byte {item, count} and the items must be equal
RC627_EXPECT(kBonusRecipeNodeValue, 0x484334, 0x83, 0xC1, 0x14)
RC627_EXPECT(kBonusRecipeInputList, 0x4843B2, 0x8B, 0x42, 0x08)
RC627_EXPECT(kBonusRecipeInputItem, 0x4843C4, 0x8B, 0x0C, 0xCA, 0x3B, 0x0C, 0xC6)
// the lottery handler's draw loop: mov eax,[edx+20h] = the recipe's group list (+32); imul ecx,1Ch = 28-byte groups;
// add edx,0Ch = the group's running weight sums (+12), handed to the draw 0x5F7B40
RC627_EXPECT(kBonusRecipeGroupList, 0x5F8280, 0x8B, 0x42, 0x20)
RC627_EXPECT(kBonusRecipeGroupSize, 0x5F828F, 0x6B, 0xC9, 0x1C)
RC627_EXPECT(kBonusRecipeGroupSums, 0x5F82A4, 0x83, 0xC2, 0x0C)
// the loader 0x6C1ED0 inserts into the same map: add ecx,78h before the insert 0x6C7880
RC627_EXPECT(kBonusRecipeLoaderMap, 0x6C234A, 0x83, 0xC1, 0x78)
// a caller of [GS.invReload] 0x55E950 (kInventoryReload of hook_table_playalone.h), in the lottery handler:
// mov ecx,[eax+14h] / push ecx (inventory idx) / lea edx,[out] / push edx / mov ecx,[connection] / call
RC627_EXPECT(kBonusReloadCaller, 0x5FABEB, 0x8B, 0x48, 0x14, 0x51, 0x8D, 0x95, 0xAC, 0xFC, 0xFF, 0xFF, 0x52, 0x8B, 0x8D, 0x2C, 0xF3, 0xFF, 0xFF, 0xE8, 0x4F, 0x3D, 0xF6, 0xFF)

}  // namespace gs
}  // namespace rc627
