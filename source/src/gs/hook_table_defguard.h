// rc627gs hook table, area "defguard" (h_defguard.cpp): quest ids of a dealer NPC that have no quest definition.
// The quest definition lookup is 0x6A03B0, thiscall(ecx = 0x96C8E8, quest id) retn 4 (ret at 0x6A0438), null when
// the id is not in the map. Both sites below loop over the quest ids of a dealer (vector of u32 at object +70h).
// Conventions and loop anchors were read from the original bytes: tests\gs_tests_defguard.cpp.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// ---- 0x6DEAD0 "has this dealer a quest for the character": thiscall(ecx = dealer, connection) retn 4 -> al --------
// One caller, 0x6E446A in the handler 0x6E4270 (the flag at +25h of the answer element).
//   6DEAFC mov ecx,[ebp-8] / add ecx,1 / mov [ebp-8],ecx          next index            <- "continue"
//   6DEB05 mov edx,[ebp-8] / cmp edx,[ebp-4] / jae 6DEB55          end of the list: al = 0
//   6DEB0D mov eax,[ebp-18h] / mov ecx,[eax+70h] / mov [ebp-14h],ecx
//   6DEB16 mov edx,[ebp-8] / mov eax,[ebp-14h] / mov ecx,[eax+edx*4] / push ecx    quest id
//   6DEB20 mov ecx,96C8E8h / call 6A03B0 / mov [ebp-0Ch],eax
//   6DEB2D cmp dword [ebp-0Ch],0 / jne 6DEB34 / int 3     <- these 7 bytes become `jmp stub / nop x2`
//   6DEB34 push 0 / mov edx,[ebp+8] / push edx / mov eax,[ebp-0Ch] / push eax / mov ecx,96BCE0h / call 6AB5F0
// The frame is ebp based (leaves by mov esp,ebp) and nothing is pushed at 0x6DEB2D: the lookup popped its argument.
RC627_EXPECT(kDealerHasQuestNext, 0x6DEAFC, 0x8B, 0x4D, 0xF8, 0x83, 0xC1, 0x01, 0x89, 0x4D, 0xF8)
RC627_EXPECT(kDealerHasQuestLookup, 0x6DEB16, 0x8B, 0x55, 0xF8, 0x8B, 0x45, 0xEC, 0x8B, 0x0C, 0x90, 0x51, 0xB9, 0xE8, 0xC8, 0x96, 0x00, 0xE8, 0x86, 0x18, 0xFC, 0xFF, 0x89, 0x45, 0xF4)
RC627_EXPECT(kDealerHasQuestAssert, 0x6DEB2D, 0x83, 0x7D, 0xF4, 0x00, 0x75, 0x01, 0xCC)
RC627_EXPECT(kDealerHasQuestResume, 0x6DEB34, 0x6A, 0x00, 0x8B, 0x55, 0x08, 0x52, 0x8B, 0x45, 0xF4, 0x50)

// ---- handler 0x6E4C80 "the quests of a dealer": thiscall(ecx, connection, packet) retn 8 (ret at 0x6E52EE) ----------
// First loop: every quest id of the dealer -> definition -> filters -> collected (0x69CDB0). The definition is used
// without a test (null: access violation at 0x6E4DCA). The second loop (0x6E4EB7) only looks up ids the first one
// collected, so it needs no guard.
//   6E4D94 mov edx,[ebp-28h] / add edx,4 / mov [ebp-28h],edx      next id               <- "continue"
//   6E4DB4 mov eax,[ebp-28h] / mov ecx,[eax] / push ecx / mov ecx,96C8E8h / call 6A03B0
//   6E4DC4 mov [ebp-2Ch],eax / mov edx,[ebp-2Ch] / mov eax,[edx]   <- these 8 bytes become `jmp stub / nop x3`
//   6E4DCC push eax / mov ecx,[ebp-18h] / call 6A7270
RC627_EXPECT(kDealerQuestsNext, 0x6E4D94, 0x8B, 0x55, 0xD8, 0x83, 0xC2, 0x04, 0x89, 0x55, 0xD8)
RC627_EXPECT(kDealerQuestsLookup, 0x6E4DB4, 0x8B, 0x45, 0xD8, 0x8B, 0x08, 0x51, 0xB9, 0xE8, 0xC8, 0x96, 0x00, 0xE8, 0xEC, 0xB5, 0xFB, 0xFF)
RC627_EXPECT(kDealerQuestsUse, 0x6E4DC4, 0x89, 0x45, 0xD4, 0x8B, 0x55, 0xD4, 0x8B, 0x02)
RC627_EXPECT(kDealerQuestsResume, 0x6E4DCC, 0x50, 0x8B, 0x4D, 0xE8, 0xE8, 0x9B, 0x24, 0xFC, 0xFF)

}  // namespace gs
}  // namespace rc627
