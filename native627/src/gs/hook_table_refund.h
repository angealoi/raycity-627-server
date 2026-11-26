// rc627gs hook table, area "refund" (h_refund.cpp): match entry fee refund (feature 05, E12).
// Conventions were read from the original bytes: see tests\gs_tests_refund.cpp (refund_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// PqNotifyMatchFee handler, thiscall(ecx=connection, packet) retn 4 (0x5AE5CA); registered at 0x54E6D5 (its only
// reference). Packet +20 = match id, +24 = fee. Displaced: push ebp / mov ebp,esp / sub esp,15Ch
RC627_HOOK(kMatchFeeHandler, 0x5AE020, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x5C, 0x01, 0x00, 0x00)
// in that handler, the charge: push 0 / push conn / push -fee / push 8Eh (142) / lea ecx,[conn+0AE0h] / call
RC627_EXPECT(kMatchFeeChargeArgs, 0x5AE434, 0x6A, 0x00, 0x8B, 0x85, 0xA8, 0xFE, 0xFF, 0xFF, 0x50, 0x8B, 0x4D, 0xF8, 0xF7, 0xD9, 0x51, 0x68, 0x8E, 0x00, 0x00, 0x00)
RC627_EXPECT(kMatchFeeChargeCall, 0x5AE454, 0xE8, 0x27, 0x57, 0xF8, 0xFF)
// [GS.money] change the money of the loaded character (SetCharacterMoney + PcUpdateMoney),
// thiscall(ecx=connection+0xAE0, int money type, int delta, connection or null, int flush only) retn 10h
// (0x533E46), al = done
RC627_EXPECT(kMoneyChange, 0x533B80, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xDC, 0x01, 0x00, 0x00)
// Center link: handler of the six CharacterPacket notices (race results among them) that are passed on to the
// character's session, thiscall(ecx=center link, packet) retn 4 (0x51D09F). Packet +16 = opcode, +20 = character
// id. Displaced: push ebp / mov ebp,esp / sub esp,34h
RC627_HOOK(kCharacterRelay, 0x51CFB0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x34)

}  // namespace gs
}  // namespace rc627
