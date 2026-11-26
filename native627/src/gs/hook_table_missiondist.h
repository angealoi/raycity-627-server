// rc627gs hook table, area "missiondist" (h_missiondist.cpp, round 12): the mileage a mission success needs.
// MqSuccess handler 0x6762D0, thiscall(mission, connection, packet) retn 8; frame ebp based, [ebp-2B8h] = mission,
// [ebp-2D8h] = the needed mileage (double). Read from the original bytes (tests\gs_tests_missiondist.cpp):
//   676DC6..676DE6  mission kind (+26Ch) 4 or 10 -> 677074 (accepted without the mileage test)
//   676DEC  mov eax,[ebp-2B8h] / fld dword [eax+344h] / fmul qword [8FA400h] (0.7) / fcomp qword [8FA3F8h] (300.0)
//           fnstsw ax / test ah,5 / jp 676E19 / fld qword [8FA3F8h] / fstp qword [ebp-2D8h] / jmp 676E31
//   676E19  mov ecx,[ebp-2B8h] / fld dword [ecx+344h] / fmul qword [8FA400h] / fstp qword [ebp-2D8h]
//   676E31  push 0 / mov ecx,[ebp-2B8h] / call 669040 (team mileage, edx:eax) / ... / fcomp qword [ebp-2D8h]
// The 0x45 bytes 676DEC..676E30 use eax, ecx and the x87 stack only and leave both free; nothing outside jumps into
// them (the only jump target inside, 676E19, is reached from 676E09). They become a call of the DLL's rule.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

RC627_EXPECT(kMissionNeedBlock, 0x676DEC, 0x8B, 0x85, 0x48, 0xFD, 0xFF, 0xFF, 0xD9, 0x80, 0x44, 0x03, 0x00, 0x00, 0xDC, 0x0D, 0x00, 0xA4, 0x8F, 0x00, 0xDC, 0x1D, 0xF8, 0xA3, 0x8F, 0x00, 0xDF, 0xE0, 0xF6, 0xC4, 0x05, 0x7A, 0x0E, 0xDD, 0x05, 0xF8, 0xA3, 0x8F, 0x00, 0xDD, 0x9D, 0x28, 0xFD, 0xFF, 0xFF, 0xEB, 0x18, 0x8B, 0x8D, 0x48, 0xFD, 0xFF, 0xFF, 0xD9, 0x81, 0x44, 0x03, 0x00, 0x00, 0xDC, 0x0D, 0x00, 0xA4, 0x8F, 0x00, 0xDD, 0x9D, 0x28, 0xFD, 0xFF, 0xFF)
RC627_EXPECT(kMissionNeedResume, 0x676E31, 0x6A, 0x00, 0x8B, 0x8D, 0x48, 0xFD, 0xFF, 0xFF, 0xE8, 0x02, 0x22, 0xFF, 0xFF)
// the two constants of the 580 rule (doubles 0.7 and 300.0), which wire_missiondist.h repeats
RC627_EXPECT(kMissionNeedFactor, 0x8FA400, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0xE6, 0x3F)
RC627_EXPECT(kMissionNeedFloor, 0x8FA3F8, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC0, 0x72, 0x40)
// the log line of a failed mileage test: push offset L"position hack suspect!! ..." (0x8FA318), then
// push 200000h / push 8EAA5Ch / ... / call 749690 (cdecl, formats with _vsnwprintf). The two mileages are pushed as
// 64 bit values (edx:eax of 0x669040, mission +378h / +37Ch) but the text prints them with %d.
RC627_EXPECT(kPositionHackFormatPush, 0x676F82, 0x68, 0x18, 0xA3, 0x8F, 0x00)

}  // namespace gs
}  // namespace rc627
