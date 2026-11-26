// rc627gs hook table, area "vipskill" (h_vipskill.cpp, round 16): the VIP card skills 603 / 604 in the charm handler
// and the duplicated "skills in use" timer (specs-20261125\charm-use-failures.md sections 2 and 3,
// specs-20261125\native-round16-vip-skills.md).
// Every line was read from the bytes of backup-original\GameServer\GameServer.exe (capstone);
// tests\gs_tests_vipskill.cpp (vipskill_exe_bytes) pins them and the conventions around them.
// Sites of other tables used read-only: kPcbRefresh (0x656930, hook_table_pcbang.h).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// ---- V1: the duration limit of PqUseCharmItem (handler 0x6578B0, thiscall(ecx = session, packet)) -------------------------
// word [ebp-20h] = the skill of the charm (definition +3Ch), [ebp-10h] / [ebp-0Ch] = remaining ms of the entry in use
// + 1000 * duration of the instance row (64 bit):
//   657AEA mov dx,[ecx+3Ch] / mov [ebp-20h],dx
//   657CEF mov [ebp-10h],eax / mov [ebp-0Ch],edx / jne 657D04        high dword not 0 (flags of the adc): over
//   657CF7 cmp dword [ebp-10h],15752A00h / jbe 657E5F               <- these 13 bytes become `jmp stub / nop x8`
//   657D04 push 1Ch / call 733088 ...                                PcItemCannotUse{8, skill} (657D8C: +14h = 8,
//                                                                    +18h = word [ebp-20h]), then the handler ends
//   657E5F mov eax,[ebp-0A0h] / push eax / lea ecx,[ebp-0E0h] ...    within the limit: the handler goes on
// No branch of the handler enters 657CF7..657D03 (the jne above targets 657D04). eax / ecx / edx are loaded again by
// the server code at both exits before they are read; esi (0 since 657CE9) is kept by the cdecl helper.
RC627_EXPECT(kVsCharmSkill, 0x657AEA, 0x66, 0x8B, 0x51, 0x3C, 0x66, 0x89, 0x55, 0xE0)
RC627_EXPECT(kVsCharmTotal, 0x657CEF, 0x89, 0x45, 0xF0, 0x89, 0x55, 0xF4, 0x75, 0x0D)
RC627_EXPECT(kVsCharmLimit, 0x657CF7, 0x81, 0x7D, 0xF0, 0x00, 0x2A, 0x75, 0x15, 0x0F, 0x86, 0x5B, 0x01, 0x00, 0x00)
RC627_EXPECT(kVsCharmOver, 0x657D04, 0x6A, 0x1C, 0xE8, 0x7D, 0xB3, 0x0D, 0x00)
RC627_EXPECT(kVsCharmOverReply, 0x657D8C, 0xC6, 0x42, 0x14, 0x08, 0x0F, 0xB7, 0x45, 0xE0)
RC627_EXPECT(kVsCharmOk, 0x657E5F, 0x8B, 0x85, 0x60, 0xFF, 0xFF, 0xFF, 0x50)

// ---- V2: skill class lookup 0x4A8EF0, cdecl(u16 skill, pushed as a dword) -> al, plain ret (0x4A912A) ---------------------
// Callers (the only two `call 4A8EF0` of the EXE):
//   6565D0 call 4A8EF0 / add esp,4 / movzx ecx,al / test ecx,ecx / jne 65664A     PqUnuseSkill 0x656540: class 0 =
//                                                                                 PrUnuseSkill result 3
//   657B0C call 4A8EF0 / add esp,4 / mov [ebp-25h],al                             PqUseCharmItem
//   657E8B movzx eax,byte [ebp-11h] / test / je 6581AF / movzx ecx,byte [ebp-25h] / test / jne 658023 / push 1Ch ...
//          skill already in use ([ebp-11h]) and class 0: PcItemCannotUse{6}
// 603 / 604 are outside the function's ranges (int 3 in 580, class 0 with skill_class_unknown of area "skillparam").
// The detour displaces `push ebp / mov ebp,esp / push ecx / movzx eax,word [ebp+8]` (whole, position independent).
RC627_HOOK(kVsClassHook, 0x4A8EF0, 0x55, 0x8B, 0xEC, 0x51, 0x0F, 0xB7, 0x45, 0x08)
RC627_EXPECT(kVsClassRet, 0x4A9127, 0x8B, 0xE5, 0x5D, 0xC3)
RC627_EXPECT(kVsClassCallUnuse, 0x6565D0, 0xE8, 0x1B, 0x29, 0xE5, 0xFF, 0x83, 0xC4, 0x04, 0x0F, 0xB6, 0xC8, 0x85, 0xC9, 0x75, 0x6B)
RC627_EXPECT(kVsClassCallCharm, 0x657B0C, 0xE8, 0xDF, 0x13, 0xE5, 0xFF, 0x83, 0xC4, 0x04, 0x88, 0x45, 0xDB)
RC627_EXPECT(kVsClassCharmTest, 0x657E8B, 0x0F, 0xB6, 0x45, 0xEF, 0x85, 0xC0, 0x0F, 0x84, 0x18, 0x03, 0x00, 0x00, 0x0F, 0xB6, 0x4D, 0xDB, 0x85, 0xC9, 0x0F, 0x85, 0x80, 0x01, 0x00, 0x00)

// ---- V3: the timer of the "skills in use" refresh 0x656930 ----------------------------------------------------------------
// When the list is not empty the refresh arms the session timer 10000 for min(shortest remaining time, 300000) + 1000
// ms, inside the lock of the list ([ebp-18h], left at 656FEC):
//   656FD1 push 1 / mov eax,[ebp-20h] / add eax,3E8h / push eax / push 2710h / mov ecx,[ebp-314h]
//   656FE7 call 7657F0                                               <- the call is replaced
// 0x7657F0 thiscall(ecx = session, event, delay ms, char one_shot) retn 0Ch -> al: only when the session state (+1Ch,
// 0x765210) is 1 it hands the timer to the manager 0x9642A0 (0x7684D0, the only caller), which allocates a node, takes
// the tick of [0x96D350] and adds the delay; it never looks for a timer of the same session and event. Timers are
// removed by event only through 0x765840 (-> 0x768830), and no caller of it passes 2710h.
// The timer comes back as the session event 2710h: handler 0x566870 (leaves at once when the session state is not 1),
//   5669F7 cmp [ebp-284h],2710h / je 566E74
//   566E74 push 0 / push 0 / mov ecx,[ebp-280h] / 566E7E call 656930 <- the call is replaced
RC627_EXPECT(kVsTimerArgs, 0x656FD1, 0x6A, 0x01, 0x8B, 0x45, 0xE0, 0x05, 0xE8, 0x03, 0x00, 0x00, 0x50, 0x68, 0x10, 0x27, 0x00, 0x00, 0x8B, 0x8D, 0xEC, 0xFC, 0xFF, 0xFF)
RC627_EXPECT(kVsTimerCall, 0x656FE7, 0xE8, 0x04, 0xE8, 0x10, 0x00)
RC627_EXPECT(kVsTimerAdd, 0x7657F0, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0x4D, 0xFC, 0xE8, 0x11, 0xFA, 0xFF, 0xFF)
RC627_EXPECT(kVsTimerAddRet, 0x76582F, 0x8B, 0xE5, 0x5D, 0xC2, 0x0C, 0x00)
RC627_EXPECT(kVsTimerClock, 0x768641, 0xFF, 0x15, 0x50, 0xD3, 0x96, 0x00, 0x89, 0x45, 0xF0, 0x8B, 0x45, 0xF0, 0x03, 0x45, 0x10)
RC627_EXPECT(kVsTimerEvent, 0x5669F7, 0x81, 0xBD, 0x7C, 0xFD, 0xFF, 0xFF, 0x10, 0x27, 0x00, 0x00, 0x0F, 0x84, 0x6D, 0x04, 0x00, 0x00)
RC627_EXPECT(kVsTimerFireArgs, 0x566E74, 0x6A, 0x00, 0x6A, 0x00, 0x8B, 0x8D, 0x80, 0xFD, 0xFF, 0xFF)
RC627_EXPECT(kVsTimerFireCall, 0x566E7E, 0xE8, 0xAD, 0xFA, 0x0E, 0x00)

}  // namespace gs
}  // namespace rc627
