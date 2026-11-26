// rc627gs hook table, area "skillresult" (h_skillresult.cpp, round 21): the result byte of PrImproveSkill
// (specs-20261125\round25-defects.md section 3, specs-20261125\native-round21-skill-result-remap.md).
// Every line was read from the bytes of backup-original\GameServer\GameServer.exe (capstone);
// tests\gs_tests_skillresult.cpp (skillresult_exe_bytes) pins them and the conventions around them.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// ---- PrImproveSkill writer 0x435400: thiscall(ecx = packet, archive) retn 4 (0x43545B) ----------------------------------
//   435400 push ebp / mov ebp,esp / sub esp,8
//   435406 mov [ebp-8],ecx / mov eax,[ebp+8] / push eax / mov ecx,[ebp-8] / call 733ED0   base writer: an empty function
//   435415 mov ecx,[ebp-8] / mov dx,[ecx+14h] / ... / push eax / archive +10h -> writer, vtable +20h (u16) / call eax
//   435438 mov ecx,[ebp-8] / mov dl,[ecx+16h] / ... / push eax / archive +10h -> writer, vtable +1Ch (u8) / call eax
//   435458 mov esp,ebp / pop ebp / ret 4
// The detour displaces `push ebp / mov ebp,esp / sub esp,8` (whole, position independent). The function reads two
// fields of the object and nothing else of it.
RC627_HOOK(kImproveWrite, 0x435400, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08)
RC627_EXPECT(kImproveWriteBody, 0x435406, 0x89, 0x4D, 0xF8, 0x8B, 0x45, 0x08, 0x50, 0x8B, 0x4D, 0xF8, 0xE8, 0xBB, 0xEA, 0x2F, 0x00, 0x8B, 0x4D, 0xF8, 0x66, 0x8B, 0x51, 0x14, 0x66, 0x89, 0x55, 0xFE, 0x66, 0x8B, 0x45, 0xFE, 0x50, 0x8B, 0x4D, 0x08, 0x8B, 0x51, 0x10, 0x8B, 0x45, 0x08, 0x8B, 0x48, 0x10, 0x8B, 0x12, 0x8B, 0x42, 0x20, 0xFF, 0xD0, 0x8B, 0x4D, 0xF8, 0x8A, 0x51, 0x16, 0x88, 0x55, 0xFD, 0x8A, 0x45, 0xFD, 0x50, 0x8B, 0x4D, 0x08, 0x8B, 0x51, 0x10, 0x8B, 0x45, 0x08, 0x8B, 0x48, 0x10, 0x8B, 0x12, 0x8B, 0x42, 0x1C, 0xFF, 0xD0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// the base writer it calls first: push ebp / mov ebp,esp / push ecx / mov [ebp-4],ecx / mov esp,ebp / pop ebp / ret 4
RC627_EXPECT(kPacketBaseWrite, 0x733ED0, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// PrImproveSkill vtable 0x8D92AC slot 2: the only reference to the writer in the file
RC627_EXPECT(kImproveWriteSlot, 0x8D92B4, 0x00, 0x54, 0x43, 0x00)

// ---- the only sender: PqImproveSkill handler 0x6533D0, thiscall(ecx = session, packet) retn 4 ---------------------------
// [ebp-0Ch] the reply, [ebp-10h] the request.
//   65340A push 18h (operator new) ... 653434 mov dword [edx],8D92ACh                       the reply object, 18h bytes
//   653483 mov edx,[ebp-0Ch] / mov byte [edx+16h],7                                          result 7 until proven otherwise
//   6534A5 mov eax,[ebp-0Ch] / mov byte [eax+16h],4                                          not a car skill (0x4A9360)
//   6536AF mov edx,[ebp-0Ch] / mov byte [edx+16h],6                                          ImproveSkill executed, result 0
//   6536C1 mov ecx,[ebp-0Ch] / mov dx,[ebp-238h] / mov [ecx+14h],dx                          @RetImprovePoint
RC627_EXPECT(kImproveReplyAlloc, 0x65340A, 0x6A, 0x18)
RC627_EXPECT(kImproveReplyVtbl, 0x653434, 0xC7, 0x02, 0xAC, 0x92, 0x8D, 0x00)
RC627_EXPECT(kImproveCodeDefault, 0x653483, 0x8B, 0x55, 0xF4, 0xC6, 0x42, 0x16, 0x07)
RC627_EXPECT(kImproveCodeInvalid, 0x6534A5, 0x8B, 0x45, 0xF4, 0xC6, 0x40, 0x16, 0x04)
RC627_EXPECT(kImproveCodeDone, 0x6536AF, 0x8B, 0x55, 0xF4, 0xC6, 0x42, 0x16, 0x06)
RC627_EXPECT(kImproveValueStore, 0x6536C1, 0x8B, 0x4D, 0xF4, 0x66, 0x8B, 0x95, 0xC8, 0xFD, 0xFF, 0xFF, 0x66, 0x89, 0x51, 0x14)
RC627_EXPECT(kImproveHandlerEnd, 0x65379A, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)

const uintptr_t kPrImproveSkillVtbl = 0x8D92AC;

}  // namespace gs
}  // namespace rc627
