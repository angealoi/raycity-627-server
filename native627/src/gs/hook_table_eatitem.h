// rc627gs hook table, area "eatitem" (h_eatitem.cpp): mission objective kind 30 and the three packets of feature 13.
// Conventions were read from the original bytes: see tests\gs_tests_eatitem.cpp (eatitem_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// ---- objective kind 30 where the objectives of a mission definition are built: 0x6684A0 --------------------------------
// cdecl(counted pointer* out, record*), plain ret 0x668BC9; callers 0x668C40 (every objective of a definition: the
// mission NPC job 0x6DFF40 ten seconds after the start, MqTalkNpc 0x6E2900) and 0x668220 (the extra objective).
//   6684B0 mov eax,[ebp+0Ch]                  record
//   6684B3 movzx ecx, byte [eax]              kind            <- these 9 bytes become `call stub / nop x4`: the stub
//   6684B6 mov [ebp-1ACh], ecx                                   stores 13h for kind 30 (class MiObjectiveDeal)
//   6684BC mov edx,[ebp-1ACh] / sub edx,1 / mov [ebp-1ACh],edx
//   6684CB cmp dword [ebp-1ACh], 1Bh / ja 0x668B74 (default: int 3 at 0x668B7D)
//   6684DE movzx ecx, byte [eax+668C10h] / jmp [ecx*4+668BCCh]: index 12h -> entry 8 -> 0x6688A0 (MiObjectiveDeal)
// This patch and the detour of 0x68BA80 below are ONE unit (h_eatitem.cpp installs both or neither, whatever the
// switch says): with only one of them a kind 30 row of MissionOJTList ends the server in the other's breakpoint.
RC627_EXPECT(kMissionObjKindLoad, 0x6684B3, 0x0F, 0xB6, 0x08, 0x89, 0x8D, 0x54, 0xFE, 0xFF, 0xFF)
RC627_EXPECT(kMissionObjBound, 0x6684CB, 0x83, 0xBD, 0x54, 0xFE, 0xFF, 0xFF, 0x1B, 0x0F, 0x87, 0x9C, 0x06, 0x00, 0x00)
RC627_EXPECT(kMissionObjDealIndex, 0x668C22, 0x08)
RC627_EXPECT(kMissionObjDealCase, 0x668BEC, 0xA0, 0x88, 0x66, 0x00)

// ---- the HANDICAP objective factory 0x687000 (not the factory of MissionOJTList rows) --------------------------------
// 0x687000 builds the one extra objective MqMakeMission adds by level difference (this = 0x96B858, table +0x144 filled
// at start by 0x682AC0 with a single hard coded row of kind 12). No row of the database reaches it, so kind 30 cannot
// arrive here: the patch below has NO EFFECT (static; native-mission-kind30.md 0.1). It is kept
// because it is harmless and its image test pins the factory's dispatch.
//   6870A7 mov ecx,[ebp-8]                    record
//   6870AA movzx edx, byte [ecx]              kind            <- 9 bytes -> `call stub / nop x4` (13h for kind 30)
//   6870AD mov [ebp-294h], edx
//   6870B3 mov eax,[ebp-294h] / sub eax,1 / mov [ebp-294h],eax
//   6870C2 cmp dword [ebp-294h], 1Bh / ja 0x688149 (default: int 3)
RC627_EXPECT(kObjFactoryKindLoad, 0x6870AA, 0x0F, 0xB6, 0x11, 0x89, 0x95, 0x6C, 0xFD, 0xFF, 0xFF)
RC627_EXPECT(kObjFactoryBound, 0x6870C2, 0x83, 0xBD, 0x6C, 0xFD, 0xFF, 0xFF, 0x1B, 0x0F, 0x87, 0x7A, 0x10, 0x00, 0x00)
// MissionObjective base initialiser, thiscall(ecx = objective, record*) retn 4 (ret at 0x68BD0F); its kind switch
// (68BB2B cmp [ebp-0Ch],1Bh / ja default = int 3) does not know 30. Displaced: push ebp / mov ebp,esp / sub esp,0Ch /
// mov [ebp-8],ecx
RC627_HOOK(kObjBaseInit, 0x68BA80, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C, 0x89, 0x4D, 0xF8)
RC627_EXPECT(kObjBaseInitBound, 0x68BB2B, 0x83, 0x7D, 0xF4, 0x1B, 0x0F, 0x87, 0xCD, 0x01, 0x00, 0x00)
// MiObjectiveDeal (vtable 0x8F9900): slot 5 init 0x68D530, slot 6 "make the client's parameter object" 0x68D580,
// thiscall(ecx = objective, counted pointer* out) retn 4 (ret at 0x68D65C). Displaced: push ebp / mov ebp,esp /
// sub esp,24h / mov [ebp-24h],ecx
RC627_EXPECT(kDealVtblSlots, 0x8F9914, 0x30, 0xD5, 0x68, 0x00, 0x80, 0xD5, 0x68, 0x00)
RC627_HOOK(kDealMakeParam, 0x68D580, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x24, 0x89, 0x4D, 0xDC)
// MOjtParamBase: vtable 0x8DEDF8 (destructor 0x49EF80, read 0x4942B0, write 0x4943C0), the model of the DLL's class
RC627_EXPECT(kParamBaseVtbl, 0x8DEDF8, 0x80, 0xEF, 0x49, 0x00, 0xB0, 0x42, 0x49, 0x00, 0xC0, 0x43, 0x49, 0x00)
// MOjtParamBase::write, thiscall(ecx = object, serializer) retn 4 (ret at 0x4944FA)
RC627_EXPECT(kParamBaseWrite, 0x4943C0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x1C, 0x89, 0x4D, 0xE4)
// copies the objective's common fields into a parameter object, thiscall(ecx = objective, object) retn 4 (0x68BE06)
RC627_EXPECT(kParamBaseFill, 0x68BD90, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC)

// ---- mission initialiser 0x668C40 (round 10: the definition id for MissionEatItem.txt) --------------------------------
// thiscall(ecx = mission, run-time id, definition record*) retn 8 (ret at 0x668F59); callers 0x66823D (0x668220,
// MqTalkNpc 0x6E2A6B) and 0x6E0726 (mission NPC job). Displaced: push ebp / mov ebp,esp / sub esp,88h.
//   668C63 mov edx,[ebp+0Ch] / mov eax,[edx] / mov [ecx+208h],eax     mission +520 = *definition (MissionList id)
//   668C71 mov edx,[ebp+8] / mov [ecx+270h],edx                       mission +624 = run-time id
//   668DF5 mov edx,[ebp-8] / push edx / lea eax,[ebp-0Ch] / push eax / call 0x6684A0     one objective per 36 byte
//          record of the definition (+30h..+34h)
// Detoured to keep *definition in a thread local while the objectives are built: the hook of 0x68BA80 notes it for
// every kind 30 objective.
RC627_HOOK(kMissionInit, 0x668C40, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x88, 0x00, 0x00, 0x00)
RC627_EXPECT(kMissionInitDefId, 0x668C63, 0x8B, 0x55, 0x0C, 0x8B, 0x02, 0x89, 0x81, 0x08, 0x02, 0x00, 0x00)
RC627_EXPECT(kMissionInitRuntimeId, 0x668C71, 0x8B, 0x55, 0x08, 0x89, 0x91, 0x70, 0x02, 0x00, 0x00)
RC627_EXPECT(kMissionInitBuildObjective, 0x668DF5, 0x8B, 0x55, 0xF8, 0x52, 0x8D, 0x45, 0xF4, 0x50)

// ---- handlers of the mission group ------------------------------------------------------------------------------------
// MqMakeMission handler, thiscall(ecx, connection, packet) retn 8 (ret at 0x674218); it calls slot 6 of every
// objective (0x6733DD, 0x6735B8). Detoured to know the mission id while the parameter objects are made.
// Displaced: push ebp / mov ebp,esp / sub esp,624h
RC627_HOOK(kMakeMissionHandler, 0x6721C0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x24, 0x06, 0x00, 0x00)
// McEvent handler, thiscall(ecx = mission, connection, packet) retn 8 (ret at 0x676138); one caller (0x68277C).
// Displaced: push ebp / mov ebp,esp / sub esp,17Ch
RC627_HOOK(kMcEventHandler, 0x675790, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x7C, 0x01, 0x00, 0x00)
// what the handler does first: mission state 4 = running (6757BB cmp dword [ecx+264h],4) and, for a KR session
// (675862 mov cl,[eax+0AD8h]), the MD5 check 0x676140
RC627_EXPECT(kMissionStateTest, 0x6757BB, 0x83, 0xB9, 0x64, 0x02, 0x00, 0x00, 0x04)
RC627_EXPECT(kMcEventKrFlag, 0x675862, 0x8A, 0x88, 0xD8, 0x0A, 0x00, 0x00)
// expected check values of a McEvent, cdecl(packet, u32 a[2], u32 b[2]) -> al (plain ret 0x6762C1; the caller's
// `add esp,0Ch` at 0x675889)
RC627_EXPECT(kMcEventVerify, 0x676140, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x9C, 0x00, 0x00, 0x00)
// "this connection achieved the objective", thiscall(ecx = mission, connection, objective, u8) retn 0Ch (0x66D99F)
RC627_EXPECT(kObjectiveSuccess, 0x66D000, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x8C, 0x01, 0x00, 0x00)
// send a packet to every member of the mission, thiscall(ecx = mission, packet, 0) retn 8 (0x66DD7C); consumes one
// reference like the team sender 0x66DD80 (hook_table_mission.h)
RC627_EXPECT(kMissionSendAll, 0x66DBE0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x64, 0x89, 0x4D, 0x9C)
// team number (1..16, 0 = none) of a character, thiscall(ecx = mission, character id) retn 4 (0x66E1A4)
RC627_EXPECT(kMissionTeamOf, 0x66E0E0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x48, 0x89, 0x4D, 0xB8)
// server time of a tick: 0x46C3F0 thiscall(ecx = 0x963940, tick) = tick + [ecx+0Ch] (what McSetTimeout carries)
RC627_EXPECT(kServerTimeAdd, 0x46C3F0, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0x45, 0xFC, 0x8B, 0x4D, 0x08, 0x03, 0x48, 0x0C)

// ---- time limit of an eat item mission (round 11b, specs-20261125\mission-time-limit.md D1 / D2) ----------------------
// McTimeout handler, thiscall(ecx = mission, connection, packet) retn 8 (ret at 0x6773F8); no direct caller (handler
// table). It takes the mission lock, and in state 4 only sets +652 and (gauge missions, sender = team leader) lowers
// the gauge speed; it never fails the mission. Displaced: push ebp / mov ebp,esp / sub esp,4Ch (next: push esi).
// Detoured: a mission with a kind 30 objective is failed here, the 580 body is not run for it.
RC627_HOOK(kMcTimeoutHandler, 0x677230, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x4C)
//   677250 cmp dword [ecx+264h],4          running?
//   67727A mov eax,[ebp-4Ch] / mov byte [eax+28Ch],1     mission +652 = "the time ran out" (read by 0x66D9B0 only)
RC627_EXPECT(kMcTimeoutStateTest, 0x677250, 0x83, 0xB9, 0x64, 0x02, 0x00, 0x00, 0x04)
RC627_EXPECT(kMcTimeoutFlag, 0x67727A, 0x8B, 0x45, 0xB4, 0xC6, 0x80, 0x8C, 0x02, 0x00, 0x00, 0x01)
// "this connection's team failed", thiscall(ecx = mission, connection, u8, u32, CString by value) retn 10h (0x66C780).
// State 5: nothing (the string is destroyed). Else the sender's team (0x67A8F0: any team whose state is not 5) is
// failed by 0x66C260 -> 0x66C320 (McFailed to its members, team state 5), and the mission goes to state 5 when no
// team with state <= 3 is left. The callee destroys the string (0x41DA20). Every caller holds the mission lock.
RC627_EXPECT(kMissionFail, 0x66C630, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x38, 0x89, 0x4D, 0xCC)
// the model of the DLL's call, in the McEvent handler (under the lock taken at 0x6757B0):
//   6758E1 push ecx / mov [ebp-7Ch],esp                  the slot of the string argument
//   6758E5 push 9622FCh / mov ecx,[ebp-7Ch] / call 0x41B9F0      copy of the empty string into the slot
//   6758F2 push 0 / push 0 / mov edx,[ebp+8] / push edx / mov ecx,[ebp-16Ch] / call 0x66C630
RC627_EXPECT(kMissionFailCall, 0x6758E5, 0x68, 0xFC, 0x22, 0x96, 0x00, 0x8B, 0x4D, 0x84, 0xE8, 0xFE, 0x60, 0xDA, 0xFF, 0x6A, 0x00, 0x6A, 0x00, 0x8B, 0x55, 0x08, 0x52, 0x8B, 0x8D, 0x94, 0xFE, 0xFF, 0xFF, 0xE8, 0x2B, 0x6D, 0xFF, 0xFF)
// CString copy constructor, thiscall(ecx = slot, const CString*) retn 4 (0x41BA24)
RC627_EXPECT(kCStringCopy, 0x41B9F0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x1C, 0x89, 0x4D, 0xE4)
// 0x9622FC is a CString the EXE default-constructs at start (static initialiser: mov ecx,9622FCh / call 0x41BEC0)
RC627_EXPECT(kEmptyCStringInit, 0x8C1D46, 0xB9, 0xFC, 0x22, 0x96, 0x00, 0xE8, 0x70, 0xA1, 0xB5, 0xFF)
// team objects: mission + 18Ch + 4 x team number (0x66E23B); team +0Ch = state (5 failed 0x67A7F5, 4 succeeded
// 0x677083 in the MqSuccess handler), team +30h = every objective achieved (0x66C5A0)
RC627_EXPECT(kTeamSlotRead, 0x66E23B, 0x8B, 0x94, 0x81, 0x8C, 0x01, 0x00, 0x00)
RC627_EXPECT(kTeamStateFailed, 0x67A7F5, 0xC6, 0x41, 0x0C, 0x05)
RC627_EXPECT(kTeamStateSuccess, 0x677083, 0xC6, 0x40, 0x0C, 0x04)
RC627_EXPECT(kTeamCompleteFlag, 0x66C5ED, 0x8B, 0x55, 0xF8, 0xC6, 0x42, 0x30, 0x01)
// start of the mission: mission +644 = the tick of 0x744F50 (= [0x96D350](), never 0 or -1), just before state 4
//   66AECF mov ecx,[ebp-0Ch] / add ecx,284h / call 0x745210
RC627_EXPECT(kMissionStartTick, 0x66AECF, 0x8B, 0x4D, 0xF4, 0x81, 0xC1, 0x84, 0x02, 0x00, 0x00, 0xE8, 0x33, 0xA3, 0x0D, 0x00)
RC627_EXPECT(kClockNow, 0x744F50, 0x55, 0x8B, 0xEC, 0x51, 0xFF, 0x15, 0x50, 0xD3, 0x96, 0x00)

// time limit at accept, thiscall(ecx = mission), no stack argument, plain ret (0x66CFE2), result in al; callers
// 0x674A93 (MqAccept handler) and 0x67831E. Displaced: push ebp / mov ebp,esp / sub esp,0D0h (next: mov [ebp-0B8h],ecx).
// Detoured: an eat item mission whose distance (+656) is 0 gets the length of its route first.
RC627_HOOK(kAcceptTime, 0x66CA70, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xD0, 0x00, 0x00, 0x00)
//   674A20 fld dword [ecx+28h] / fstp dword [eax+290h]   mission +656 = MqAccept +40 (the client's route distance)
//   66CC77 movzx ecx, byte [eax+280h]                    mission +640 = time mode 1..4
//   66CE6D mov ecx,[ebp-0B8h] / mov [ecx+288h],eax       mission +648 = the limit in ms
RC627_EXPECT(kAcceptDistance, 0x674A20, 0xD9, 0x41, 0x28, 0xD9, 0x98, 0x90, 0x02, 0x00, 0x00)
RC627_EXPECT(kAcceptTimeMode, 0x66CC77, 0x0F, 0xB6, 0x88, 0x80, 0x02, 0x00, 0x00)
RC627_EXPECT(kAcceptTimeLimit, 0x66CE6D, 0x8B, 0x8D, 0x48, 0xFF, 0xFF, 0xFF, 0x89, 0x81, 0x88, 0x02, 0x00, 0x00)

}  // namespace gs
}  // namespace rc627
