// rc627gs hook table, area "rowowner" (h_rowowner.cpp): handlers of the 580 GameServer whose request names a database
// row by its index only and whose procedure has no owner condition (round 8 sweep, section 3.2 of
// specs-20261125\native-round8-fixes.md; round 10). Every line was read from the bytes of
// backup-original\GameServer\GameServer.exe (capstone); tests\gs_tests_rowowner.cpp (rowowner_exe_bytes) pins them.
// All six: thiscall(ecx = connection, packet) retn 4, referenced exactly once (the `push handler` of their
// registration), displaced prologue `push ebp / mov ebp,esp / sub esp,N`, next instruction `mov [ebp-N],ecx`.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// PqSetMailState: +20 u32 MailIDX, +24 u8 state -> SetMailState(@MailIDX, @MailState) (ret 4 at 0x58959A)
RC627_HOOK(kRowSetMailStateHandler, 0x589380, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x54, 0x01, 0x00, 0x00)
// PqGetAttachItem: +20 u32 MailIDX -> GetAttachmentItem(@MailIDX, @CarInventoryIDX = session) (ret 4 at 0x5898D2)
RC627_HOOK(kRowGetAttachItemHandler, 0x5895A0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x88, 0x01, 0x00, 0x00)
// PqSetGiftState: +20 u32 GiftIDX, +24 u8 state -> SetGiftState(@GiftIDX, @GiftState) (ret 4 at 0x58DE66)
RC627_HOOK(kRowSetGiftStateHandler, 0x58DC60, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x18, 0x01, 0x00, 0x00)
// PqDelShortcut: +20 u32 ShortcutIDX -> 0x53BD90 -> DelShortcut(@ShortcutIDX) (ret 4 at 0x59BDA6)
RC627_HOOK(kRowDelShortcutHandler, 0x59BD20, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x2C)
// PqDeleteBingoCard: +20 u32 card index -> SetBingoCardState(@BingoCardIDX, 0) (ret 4 at 0x576CB0)
RC627_HOOK(kRowDeleteBingoCardHandler, 0x576B00, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x14, 0x01, 0x00, 0x00)
// PqSetCarName: +24 u64 item, +32 u32 container, +36 name -> SetCarName(@CarInventoryItemIDX = +24, @CarIDX = the
// session's car) (ret 4 at 0x59C4C4)
RC627_HOOK(kRowSetCarNameHandler, 0x59BF60, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xD0, 0x02, 0x00, 0x00)

}  // namespace gs
}  // namespace rc627
