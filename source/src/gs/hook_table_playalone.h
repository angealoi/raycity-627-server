// rc627gs hook table, area "playalone" (h_playalone.cpp): nothing is hooked; the server functions the PlayAlone
// settlement calls. Conventions read from the original bytes (tests\gs_tests_playalone.cpp playalone_exe_bytes).
// The item functions (find / definition / delete / remove) are the sites of hook_table_questauto.h and the money
// function is kBonusMoney of hook_table_bonus.h; h_playalone.cpp includes those tables read-only.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// [GS.exp] racer experience (level-up handling included), thiscall(ecx=connection+0xAE0, int amount, connection,
// u8 0, u8 0) retn 10h -> al. Callers: 0x566050, 0x5687C0, ... all with (amount, connection, 0, 0); the cheat passes 1
// as the last argument.
RC627_EXPECT(kRacerExp, 0x532B70, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xA0, 0x02, 0x00, 0x00)
RC627_EXPECT(kRacerExpRet, 0x5333E2, 0x8B, 0xE5, 0x5D, 0xC2, 0x10, 0x00)
// [GS.carexp] car experience, thiscall(ecx=connection+0xAE0, int amount, connection, u8 0) retn 0Ch -> al
RC627_EXPECT(kCarExp, 0x534E20, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x24, 0x04, 0x00, 0x00)
RC627_EXPECT(kCarExpRet, 0x535679, 0x8B, 0xE5, 0x5D, 0xC2, 0x0C, 0x00)
// [GS.invReload] reload one inventory from the database (GetInventoryItem) and send PcUpdateInventory,
// thiscall(ecx=connection, inventory** out, u32 inventory idx) retn 8; *out holds a reference (or is null)
RC627_EXPECT(kInventoryReload, 0x55E950, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x78, 0x89, 0x4D, 0x88)
RC627_EXPECT(kInventoryReloadRet, 0x55EB4F, 0x8B, 0xE5, 0x5D, 0xC2, 0x08, 0x00)

}  // namespace gs
}  // namespace rc627
