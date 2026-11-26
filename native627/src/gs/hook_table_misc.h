// rc627gs hook table, area "misc" (h_misc.cpp): PqNotifyMatchFee and the classes the 627 client does not know.
// Conventions were read from the original bytes: see tests\gs_tests_run.cpp (misc_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// PqNotifyMatchFee::read (vtable 0x8D58FC slot 1, its only reference), thiscall(ecx=packet, serializer) retn 4
// (ret 4 at 0x40B46A). Displaced: push ebp / mov ebp,esp / sub esp,8
RC627_HOOK(kMatchFeeRead, 0x40B3A0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08)

// ---- send queue of a connection ----------------------------------------------------------------------------------
// The one call of the queue push inside the enqueue 0x7625A0 (hook_table_core.h kEnqueue): call 0x762DF0. Replaced
// by the class filter of h_misc.cpp.
RC627_EXPECT(kQueuePushCall, 0x762609, 0xE8, 0xE2, 0x07, 0x00, 0x00)
// queue push, thiscall(ecx=connection, packet) retn 4 (ret 4 at 0x762E9F), returns al = "start the sender"; it stores
// its own reference and releases the one passed in. 0x762609 is its only caller.
RC627_EXPECT(kQueuePush, 0x762DF0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x48, 0x89, 0x4D, 0xB8)

// ---- classes that are not in the registry of the 627 client (patch list F02) ----------------------------------------
// Slot 2 (body writer) of each class vtable; the class is recognised by its vtable address = site address - 8.
// Checked only: a build with another vtable layout is refused. Class names are the RTTI names of the vtables.
RC627_EXPECT(kVtPcNotifyAddGuildMember, 0x8D56C8, 0xD0, 0x22, 0x4E, 0x00)
RC627_EXPECT(kVtPcNotifyGuildExp, 0x8D56F4, 0x10, 0x3C, 0x4E, 0x00)
RC627_EXPECT(kVtPcNotifyGuildFuelChange, 0x8D584C, 0xA0, 0xF1, 0x45, 0x00)
RC627_EXPECT(kVtPcNotifyGuildGPChange, 0x8D55BC, 0xD0, 0x22, 0x4E, 0x00)
RC627_EXPECT(kVtPcNotifyGuildHistoryChange, 0x8D5880, 0xD0, 0x92, 0x40, 0x00)
RC627_EXPECT(kVtPcNotifyGuildMemberLevelUp, 0x8D566C, 0x20, 0x95, 0x40, 0x00)
RC627_EXPECT(kVtPcNotifyZoneMasterChange, 0x8D57DC, 0x80, 0xF2, 0x40, 0x00)
RC627_EXPECT(kVtPcNotifyZoneTournamentScheduleChange, 0x8D581C, 0xD0, 0x22, 0x4E, 0x00)
RC627_EXPECT(kVtPcAntiAddictConfig, 0x8D50E4, 0xD0, 0x22, 0x4E, 0x00)
RC627_EXPECT(kVtPcApplyGlobalGameEvent, 0x8D5380, 0x00, 0x7E, 0x40, 0x00)
RC627_EXPECT(kVtPcSlaveMsg, 0x8D51E8, 0x70, 0x73, 0x40, 0x00)
RC627_EXPECT(kVtPqUseItemForGuild, 0x8D5720, 0x20, 0x9D, 0x40, 0x00)

}  // namespace gs
}  // namespace rc627
