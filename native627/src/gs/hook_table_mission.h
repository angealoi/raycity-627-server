// rc627gs hook table, area "mission" (h_mission.cpp). Conventions were read from the original bytes: see
// tests\gs_tests_mission.cpp (mission_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// PcPartyMissionNpcState element writer, cdecl(serializer, element*) returns the serializer (plain `ret` 0x422F55).
// Displaced: push ebp / mov ebp,esp / sub esp,30h.
RC627_HOOK(kPartyNpcElementWrite, 0x422EA0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x30)
// its only caller: `call 0x422EA0` in the list writer 0x427DF0 (28 byte elements), which in turn is only called by
// the packet's body writer 0x427D10
RC627_EXPECT(kPartyNpcElementCall, 0x427E51, 0xE8, 0x4A, 0xB0, 0xFF, 0xFF)

// ---- stage 3: body readers / writers, all thiscall(ecx=packet, serializer) retn 4 --------------------------------
// Each is slot 1 (read) or slot 2 (write) of exactly one vtable and has no direct caller.
// MqAccept::read (vtable 0x8D7C08), ret 4 at 0x4290B0. Displaced: push ebp / mov ebp,esp / push ecx / mov [ebp-4],ecx
RC627_HOOK(kMqAcceptRead, 0x429030, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC)
// MrAccept::write (vtable 0x8D7C2C), ret 4 at 0x42937A. Displaced: push ebp / mov ebp,esp / sub esp,1Ch
RC627_HOOK(kMrAcceptWrite, 0x4292A0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x1C)
// MrMakeMission::write (vtable 0x8D7B64), ret 4 at 0x42369E. Displaced: push ebp / mov ebp,esp / sub esp,0F0h
RC627_HOOK(kMrMakeMissionWrite, 0x4232C0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xF0, 0x00, 0x00, 0x00)
// McObjectiveSuccess::write (vtable 0x8D7CC0), ret 4 at 0x4297BA. Displaced: push ebp / mov ebp,esp / sub esp,20h
RC627_HOOK(kMcObjectiveSuccessWrite, 0x4296C0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x20)
// MrSuccess::write (vtable 0x8D7D30), ret 4 at 0x42A192. Displaced: push ebp / mov ebp,esp / sub esp,0B0h
RC627_HOOK(kMrSuccessWrite, 0x429E60, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xB0, 0x00, 0x00, 0x00)
// McEvent::read / ::write (vtable 0x8D7D98), ret 4 at 0x42A7CB / 0x42AA17. Displaced: push ebp / mov ebp,esp /
// sub esp,34h (44h)
RC627_HOOK(kMcEventRead, 0x42A5F0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x34)
RC627_HOOK(kMcEventWrite, 0x42A7D0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x44)

// mission team member element writer (McTeamChanged, MrMakeMission), cdecl(serializer, element*) returns the
// serializer (plain `ret` at 0x494638). Displaced: push ebp / mov ebp,esp / sub esp,24h
RC627_HOOK(kMissionMemberWrite, 0x494590, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x24)
// its only caller: `call 0x494590` in the member list writer 0x424D00
RC627_EXPECT(kMissionMemberCall, 0x424D5A, 0xE8, 0x31, 0xF8, 0x06, 0x00)

// send a packet to the members of one team, thiscall(ecx=mission, packet, team 1..16) retn 8 (ret 8 at 0x66DED2).
// Displaced: push ebp / mov ebp,esp / sub esp,54h. Detoured to remember the team of a McObjectiveSuccess.
RC627_HOOK(kMissionTeamSend, 0x66DD80, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x54)

// MrMakeMissionFail vtable 0x8D7B90 slot 2 (data patch: the shared writer 0x45F1A0 of hook_table_car.h -> DLL)
RC627_EXPECT(kMrMakeMissionFailSlot, 0x8D7B98, 0xA0, 0xF1, 0x45, 0x00)

}  // namespace gs
}  // namespace rc627
