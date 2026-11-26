// rc627gs hook table, area "trade" (h_trade.cpp): player trade of the 627 client. Nothing here is a 5 byte detour:
// vtable slots (data), byte patches inside dedicated functions, one replaced call.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// ---- request readers: vtable slot 1 (+4) of the packet class = thiscall(ecx=packet, serializer) retn 4 ------------
// PqTrade vftable 0x8D978C slot 1 -> 0x4472F0 (u32 +20, u8 +24, u32 +28; shared with PcDealPwdLocked and
// PqConfirmUseItemMic, so the slot is changed, not the function). Its `ret 4` is at 0x447354.
RC627_EXPECT(kTradePqTradeReadSlot, 0x8D9790, 0xF0, 0x72, 0x44, 0x00)
RC627_EXPECT(kTradePqTradeRead, 0x4472F0, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0x45, 0x08)
// PqTradeConfirmState vftable 0x8D9920 slot 1 -> 0x44D110 (u8 +20, u32 +24, wstr +28; shared with PcZoneMaster).
// Its `ret 4` is at 0x44D16F.
RC627_EXPECT(kTradeConfirmReadSlot, 0x8D9924, 0x10, 0xD1, 0x44, 0x00)
RC627_EXPECT(kTradeConfirmRead, 0x44D110, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x70, 0x89, 0x4D, 0x90)
// PqTradeMoney vftable 0x8D98CC slot 1 -> 0x4143D0 (u32 +20, wstr +24; shared by 16 classes). New content: the
// EXE's own "u32 into +20" reader 0x415330 (slot 1 of 106 classes), `ret 4` at 0x415360.
RC627_EXPECT(kTradeMoneyReadSlot, 0x8D98D0, 0xD0, 0x43, 0x41, 0x00)
RC627_EXPECT(kTradeU32Read, 0x415330, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0x45, 0x08, 0x50, 0x8B, 0x4D, 0xFC, 0xE8, 0x7D, 0xEB, 0x31, 0x00, 0x8B, 0x4D, 0xFC, 0x83, 0xC1, 0x14, 0x51)
// PqTradeMoveToTradeInventory reader 0x438350 (only reference: vftable 0x8D9874 slot 1), its last read:
// push ecx (packet+48) / push edx (serializer) / call 0x402540 (wstr, cdecl) / add esp,8. The call becomes
// `mov eax,edx / nop x3` (0x402540 returns its first argument).
RC627_EXPECT(kTradeMoveHashRead, 0x438409, 0xE8, 0x32, 0xA1, 0xFC, 0xFF, 0x83, 0xC4, 0x08)

// ---- notice writers: the trailing nonce write `call eax` (virtual u32 write, thiscall with one pushed argument),
// followed by mov esp,ebp / pop ebp / ret 4. `call eax` becomes `pop eax / nop`: the pushed value is dropped. --------
// PcTradeMoney writer 0x4389E0 (only reference: vftable 0x8D98F4 slot 2)
RC627_EXPECT(kTradeMoneyNonceWrite, 0x438A93, 0xFF, 0xD0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// PcTradeInventoryChange writer 0x4386D0 (only reference: vftable 0x8D98A4 slot 2)
RC627_EXPECT(kTradeInventoryNonceWrite, 0x4387B5, 0xFF, 0xD0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)

// ---- hash checks in the handlers (thiscall(ecx=connection, packet) retn 4) -----------------------------------------
// 0x598A40 PqTradeMoveToTradeInventory: movzx edx,byte [ebp-9] ("hash differs") / test edx,edx / je 0x598B94 (equal)
RC627_EXPECT(kTradeMoveHashBranch, 0x598B56, 0x0F, 0xB6, 0x55, 0xF7, 0x85, 0xD2, 0x74, 0x36)
// 0x598C10 PqTradeMoney: movzx ecx,byte [ebp-9] / test ecx,ecx / je 0x598D55
RC627_EXPECT(kTradeMoneyHashBranch, 0x598D17, 0x0F, 0xB6, 0x4D, 0xF7, 0x85, 0xC9, 0x74, 0x36)
// 0x598DC0 PqTradeConfirmState: mov eax,[ebp-58h] (connection) / mov ecx,[eax+0F78h] / mov [ebp-20h],ecx; that value
// is the last argument pushed for the format call below. `mov` (8B) becomes `lea` (8D).
RC627_EXPECT(kTradeConfirmNonceLoad, 0x598E04, 0x8B, 0x45, 0xA8, 0x8B, 0x88, 0x78, 0x0F, 0x00, 0x00, 0x89, 0x4D, 0xE0)
// call 0x7431E0 with 6 stack arguments (CString* out, format, state, seq, character id, nonce), then add esp,18h
RC627_EXPECT(kTradeConfirmFormatCall, 0x598E36, 0xE8, 0xA5, 0xA3, 0x1A, 0x00)
// the formatter: cdecl(CString* out, const wchar_t* format, ...), 225 callers
RC627_EXPECT(kTradeFormat, 0x7431E0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x54, 0x08, 0x00, 0x00)
// the 580 format of that call: L"%d|%d|ReiCty!GoGo|%d" (first 12 characters checked)
RC627_EXPECT(kTradeConfirmFormat580, 0x8F2B88, 0x25, 0x00, 0x64, 0x00, 0x7C, 0x00, 0x25, 0x00, 0x64, 0x00, 0x7C, 0x00, 0x52, 0x00, 0x65, 0x00, 0x69, 0x00, 0x43, 0x00, 0x74, 0x00, 0x79, 0x00)

// ---- PcTradeOpen: vftable 0x8D97F0 slot 2 (+8) -> writer 0x4380E0, thiscall(ecx=packet, serializer) retn 4
// (`ret 4` at 0x438170; only reference to the writer is this slot) -----------------------------------------------------
RC627_EXPECT(kTradeOpenWriteSlot, 0x8D97F8, 0xE0, 0x80, 0x43, 0x00)
RC627_EXPECT(kTradeOpenWrite, 0x4380E0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x28, 0x89, 0x4D, 0xD8)

}  // namespace gs
}  // namespace rc627
