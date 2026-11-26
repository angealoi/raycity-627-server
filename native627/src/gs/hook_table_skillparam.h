// rc627gs hook table, area "skillparam" (h_skillparam.cpp): the display parameter rows of the legend skills 707 / 708.
// Conventions were read from the original bytes: see tests\gs_tests_skillparam.cpp (skillparam_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// Skill definition loader 0x704550 ("reading SkillDef..."): after the loop that files the hard coded rows of the
// table 0x96CCC0 (23 rows of 20 bytes for the skills 701..706, ended by a zero id at 0x96CE8C) it builds cache 11:
//   70583E push 0Bh / ... / 705854 mov ecx,[ebp-6B4h] / 70585A add ecx,54h / 70585D call 0x707DB0
// The call is replaced: the DLL files the rows of 707 / 708 first, then runs 0x707DB0.
RC627_EXPECT(kSkillCacheBuildCall, 0x70585D, 0xE8, 0x4E, 0x25, 0x00, 0x00)
// cache builder, thiscall(ecx = manager + 0x54, map = manager + 0x24, manager + 0x3C, 11) retn 0Ch (ret at 0x707E4F)
RC627_EXPECT(kSkillCacheBuild, 0x707DB0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00)
// the loop the rows are filed with (the DLL does the same for its rows):
//   705781 movzx edx, word [ecx + 0x96CCC0]        row id, 20 byte rows
//   70579E push eax / 7057A5 add ecx,24h / 7057A8 call 0x661A80      find(map, &id)
//   70582A push ecx / 705831 add ecx,28h / 705834 call 0x4A9590      push_back(node + 0x28, row + 4)
RC627_EXPECT(kSkillRowLoop, 0x705781, 0x0F, 0xB7, 0x91, 0xC0, 0xCC, 0x96, 0x00)
RC627_EXPECT(kSkillRowPushArg, 0x70582A, 0x51, 0x8B, 0x8D, 0x2C, 0xFE, 0xFF, 0xFF, 0x83, 0xC1, 0x28)
// map find, thiscall(ecx = map, u16* id) retn 4 (ret at 0x661B04): the node, or the map itself when absent
RC627_EXPECT(kSkillMapFind, 0x661A80, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x89, 0x4D, 0xF0)
// vector<16 byte row>::push_back, thiscall(ecx = vector, row*) retn 4 (ret at 0x4A9613); copies the row (the three
// strings are reference counted: copy constructor 0x4A99A0)
RC627_EXPECT(kSkillRowPush, 0x4A9590, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x38, 0x89, 0x4D, 0xCC)

// ---- round 8: using 707 / 708 (PqUseSkill handler 0x655290) -----------------------------------------------------------
// After the item check the handler branches on the skill id:
//   655E1E mov ecx,[ebp-30Ch] / 655E24 sub ecx,1F5h / 655E2A mov [ebp-30Ch],ecx / 655E30 cmp [ebp-30Ch],0CDh /
//   655E3A ja 656361 (default: PrUseSkill result 1) / 655E46 movzx eax, byte [edx+656470h] / jmp [eax*4+656460h]
// The byte table has 206 entries (501..706): 0 = 501..510 and 705, 1 = 701 / 706, 2 = 702..704, 3 = default; it is
// followed by the next function, so it cannot grow. The `sub ecx,1F5h` (6 bytes) becomes `call stub / nop`: the stub
// turns 707 into 702 and 708 into 703 (cache 11 of the KR client gives them the rows of 702 / 703) and subtracts.
// Nothing jumps to 655E24..655E3F (IDA: no code reference), ecx is the only register the instruction writes.
RC627_EXPECT(kSkillUseSwitchSub, 0x655E24, 0x81, 0xE9, 0xF5, 0x01, 0x00, 0x00)
RC627_EXPECT(kSkillUseSwitchBound, 0x655E2A, 0x89, 0x8D, 0xF4, 0xFC, 0xFF, 0xFF, 0x81, 0xBD, 0xF4, 0xFC, 0xFF, 0xFF, 0xCD, 0x00, 0x00, 0x00, 0x0F, 0x87, 0x21, 0x05, 0x00, 0x00)
// the last ten entries of the byte table (697..706) and the two bytes behind it (int 3 padding)
RC627_EXPECT(kSkillUseSwitchIndexTail, 0x656534, 0x03, 0x03, 0x03, 0x03, 0x01, 0x02, 0x02, 0x02, 0x00, 0x01, 0xCC, 0xCC)
// ---- round 8: skill class lookup 0x4A8EF0, cdecl(u16 skill) -> al -------------------------------------------------------
// Called by the PqUnuseSkill handler (0x6565D0) and the PqUseCharmItem handler (0x657B0C). A skill id that is not in
// its hard coded ranges ends in `mov eax,1 / test eax,eax / je +1 / int 3 / xor al,al / leave / ret`: with the KR
// definitions (707, 708, 154..160, 603..605, charm skills above 2005) a client request reaches the int 3. The int 3
// becomes a nop, so an unknown skill is class 0 (PqUnuseSkill: result 3 "cannot be cancelled").
RC627_EXPECT(kSkillClassUnknown, 0x4A911B, 0xB8, 0x01, 0x00, 0x00, 0x00, 0x85, 0xC0, 0x74, 0x01, 0xCC, 0x32, 0xC0, 0x8B, 0xE5, 0x5D, 0xC3)
RC627_EXPECT(kSkillClassEntry, 0x4A8EF0, 0x55, 0x8B, 0xEC, 0x51, 0x0F, 0xB7, 0x45, 0x08)

}  // namespace gs
}  // namespace rc627
