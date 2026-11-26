// rc627gs hook table, area "rune" (h_rune.cpp): PqRemoveRuneItem (627 only), received as the server's own
// PqRemoveJewelItem object and processed by its handler with a socket rule for runes.
// Conventions were read from the original bytes: see tests\gs_tests_rune.cpp (rune_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// PqRemoveJewelItem factory, cdecl(): operator new(0x30), the::Object constructor, vftable 0x8DB13C
RC627_EXPECT(kRemoveJewelFactory, 0x44A000, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x6A, 0x30)
// PqRemoveJewelItem handler, thiscall(ecx=connection, packet) retn 4
RC627_EXPECT(kRemoveJewelHandler, 0x5F0D30, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xFC, 0x07, 0x00, 0x00)
// where the server itself registers that handler in the client main group: push 0x5F0D30 / push 0x950EE0 (type_info
// of PqRemoveJewelItem) / mov ecx,0x96C9CC / call. Checked so that handler, class and group are known to belong
// together in this build.
RC627_EXPECT(kRemoveJewelHandlerReg, 0x54E38C, 0x68, 0x30, 0x0D, 0x5F, 0x00, 0x68, 0xE0, 0x0E, 0x95, 0x00, 0xB9, 0xCC, 0xC9, 0x96, 0x00, 0xE8)

// in the handler, the socket check: push out / push socket / push item / push 0x9649A8 (item table) /
// call 0x486550 / add esp,10h (cdecl, four arguments). 0x5F125F is the only call of 0x486550.
RC627_EXPECT(kSocketCheckArgs, 0x5F1259, 0x51, 0x68, 0xA8, 0x49, 0x96, 0x00)
RC627_EXPECT(kSocketCheckCall, 0x5F125F, 0xE8, 0xEC, 0x52, 0xE9, 0xFF)
RC627_EXPECT(kSocketCheckCleanup, 0x5F1264, 0x83, 0xC4, 0x10, 0x0F, 0xB6, 0xD0)
// jewel socket check, cdecl(item table, item record*, u16 socket, u32 out[3]) returns al (plain ret at 0x486873)
RC627_EXPECT(kSocketCheck, 0x486550, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x84, 0x00, 0x00, 0x00)
// [GS.itemDef] item definition by id, thiscall(ecx=item table 0x9649A8, definition** out, u32 item id) retn 8
// (0x4836F2); *out gets a counted reference (or null) that the caller releases with 0x401CE0
RC627_EXPECT(kItemDefFind, 0x483610, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x50, 0x89, 0x4D, 0xB4)

}  // namespace gs
}  // namespace rc627
