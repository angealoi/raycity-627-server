// rc627gs hook table, area "anticheat" (h_anticheat.cpp, round 12): the skip sites of the test switch
// `[test] anticheat=0`. For every anti-cheat check of the 580 GameServer two sites:
//   k<Name>Fail  the first whole instructions (5..10 bytes) of the block that runs when the check says "suspect".
//                Only with the switch off they become `jmp thunk` (+ nop); with the switch on they are compared and
//                left alone.
//   k<Name>Pass  where the same check jumps when it is satisfied (the thunk's destination); only compared.
// The conditional jumps that lead to each pair were read from the original bytes and are pinned in
// tests\gs_tests_anticheat.cpp (anticheat_exe_bytes); the table of all checks is in
// specs-20261125\native-round12-anticheat-switch.md.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// ---- MqSuccess handler 0x6762D0 (Mission_ExtInterface.cpp), thiscall(mission, connection, packet) retn 8 ---------------
// 1196 "Mission duration distrust": server elapsed < 3000 ms && distance(+290h) > 500 && !party(0x67BD50)
//   6766BD cmp eax,0BB8h / jge 676852 ... 6766DF jp 676852 ... 6766F5 jne 676852 / 6766FB <log, ForcedClose 4ACh>
RC627_EXPECT(kAcMissionDurationFail, 0x6766FB, 0x8D, 0x55, 0xAC, 0x52, 0x8B, 0x4D, 0x08)
RC627_EXPECT(kAcMissionDurationPass, 0x676852, 0x8B, 0x8D, 0x48, 0xFD, 0xFF, 0xFF)
// 1218 "(over 450km/h)": distance > 100 && !party && client elapsed(packet +20h) * 0.001 < distance / 125
//   676869 jp 676A5E ... 67687F jne 676A5E ... 6768C4 jp 676A5E / 6768CA <log, ForcedClose 4C2h>
RC627_EXPECT(kAcMissionSpeedFail, 0x6768CA, 0x8D, 0x45, 0x98, 0x50, 0x8B, 0x4D, 0x08)
RC627_EXPECT(kAcMissionSpeedPass, 0x676A5E, 0x8B, 0x8D, 0x48, 0xFD, 0xFF, 0xFF)
// 1242 "ElapsedTime Mismatched": S > C + 2000 || S + 15000 < C (S = [ebp-10h], C = packet +20h)
//   676A8C cmp [ebp-10h],ecx / ja 676AA6 ... 676A9D cmp edx,[eax+20h] / jae 676C10 / 676AA6 <log, ForcedClose 4DAh>
RC627_EXPECT(kAcMissionElapsedFail, 0x676AA6, 0x8D, 0x4D, 0x80, 0x51, 0x8B, 0x4D, 0x08)
RC627_EXPECT(kAcMissionElapsedPass, 0x676C10, 0x81, 0x7D, 0xF0, 0x20, 0x4E, 0x00, 0x00)
// last branch: driven mileage < max(0.7 x expected, 300) -> "position hack suspect" + 0x66C630 (McFailed)
//   676E96 fcomp qword [ebp-2D8h] / fnstsw ax / test ah,5 / 676EA1 jp 677074 / 676EA7 <log, fail>
RC627_EXPECT(kAcMissionMileageFail, 0x676EA7, 0x8D, 0x85, 0x6C, 0xFF, 0xFF, 0xFF)
RC627_EXPECT(kAcMissionMileagePass, 0x677074, 0x8B, 0x55, 0xE0, 0x89, 0x95, 0x88, 0xFD, 0xFF, 0xFF)

// ---- gauge check 0x6797F0 (Mission_Gauge.cpp 123), callers 0x675AD0 (McEvent) and 0x676C96 (MqSuccess) -----------------
// |team gauge - client gauge| > 2.0 sets the "mismatch" flag [ebp-54h] = 1 (-> log + ForcedClose 7Bh, result 0)
//   679865 fcomp dword [8DBEA8h] / fnstsw ax / test ah,41h / 679870 jne 67987B / 679872 mov [ebp-54h],1 / jmp 679882
RC627_EXPECT(kAcMissionGaugeFail, 0x679872, 0xC7, 0x45, 0xAC, 0x01, 0x00, 0x00, 0x00)
RC627_EXPECT(kAcMissionGaugePass, 0x67987B, 0xC7, 0x45, 0xAC, 0x00, 0x00, 0x00, 0x00)

// ---- destination arrival 0x677400 ("onArriveDest"), thiscall(mission, connection, packet, ?) retn 0Ch -------------------
// position: reported position farther than 50 m from the destination centre -> the shape test (and its "drop")
//   677599 fcomp dword [8FA968h] / fnstsw ax / test ah,41h / 6775A4 jne 677723 / 6775AA push 2Ch / call 733088 ...
RC627_EXPECT(kAcArrivePositionFail, 0x6775AA, 0x6A, 0x2C, 0xE8, 0xD7, 0xBA, 0x0B, 0x00)
RC627_EXPECT(kAcArrivePositionPass, 0x677723, 0x8B, 0x4D, 0x08, 0xE8, 0xC5, 0x95, 0xED, 0xFF)
// more than 500 m from the last recorded position: "delay is zero", "too fast" (> 120 m/s), "invalid mileage"
//   677854 cmp [ebp-80h],0 / jne 677994 / 67785E <log, drop>
//   6779DA jp 677B1C / 6779E0 <log, drop>
//   677BAA ja 677D08 / jb 677BC1 / cmp / 677BBB ja 677D08 / 677BC1 <log, drop>
RC627_EXPECT(kAcArriveDelayFail, 0x67785E, 0x8D, 0x95, 0x54, 0xFF, 0xFF, 0xFF)
RC627_EXPECT(kAcArriveFastFail, 0x6779E0, 0x8D, 0x8D, 0x44, 0xFF, 0xFF, 0xFF)
RC627_EXPECT(kAcArriveMileageFail, 0x677BC1, 0x8D, 0x8D, 0x34, 0xFF, 0xFF, 0xFF)
RC627_EXPECT(kAcArriveAcceptPass, 0x677D08, 0x8D, 0x4D, 0xA0, 0xE8, 0x00, 0xD2, 0x0C, 0x00)

// ---- GoqEatLuckySpot 0x6E3180, thiscall(system, connection, packet) retn 8 ----------------------------------------------
// previous spot of the connection (+1158h position, +1164h tick) more than 30 m away: elapsed 0 ms -> drop,
// distance / elapsed > 0.5 m/ms -> drop
//   6E33F4 jne 6E3437 / 6E33F6 <drop>          6E3464 jp 6E34A7 / 6E3466 <drop>
RC627_EXPECT(kAcLuckySpotZeroFail, 0x6E33F6, 0x83, 0x7D, 0xD8, 0x00, 0x74, 0x14)
RC627_EXPECT(kAcLuckySpotSpeedFail, 0x6E3466, 0x83, 0x7D, 0xD8, 0x00, 0x74, 0x14)
RC627_EXPECT(kAcLuckySpotPass, 0x6E34A7, 0x8B, 0x4D, 0x08, 0x81, 0xC1, 0x58, 0x11, 0x00, 0x00)

// ---- PqMoveField 0x565410, thiscall(connection, packet) retn 4 ----------------------------------------------------------
// client file hash (Sos) 0x719330 false -> 0x582D50 arms the timer 2F1F0016h (forced log-out 4560 some seconds later)
//   56546B test eax,eax / jne 56547A / 56546F mov ecx,[ebp-124h] / call 582D50
RC627_EXPECT(kAcMoveFieldSosFail, 0x56546F, 0x8B, 0x8D, 0xDC, 0xFE, 0xFF, 0xFF)
RC627_EXPECT(kAcMoveFieldSosPass, 0x56547A, 0x8B, 0x8D, 0xDC, 0xFE, 0xFF, 0xFF)
// "field speed-hack": server tick - packet +30h + 2000 < packet +34h -> log, forced log-out 4130
//   56579D cmp eax,[ecx+34h] / jae 5658F5 / 5657A6 <log, ForcedLogOut 1022h>
RC627_EXPECT(kAcMoveFieldClockFail, 0x5657A6, 0x8D, 0x55, 0xC4, 0x52, 0x8B, 0x8D, 0xDC, 0xFE, 0xFF, 0xFF)
RC627_EXPECT(kAcMoveFieldClockPass, 0x5658F5, 0x8B, 0x85, 0xDC, 0xFE, 0xFF, 0xFF)

// ---- field info (CTC_Pub_GS.cpp 668) in 0x631CD0: Sos check 0x719580 false -> "Field Info Change Suspect" ---------------
//   63237B test eax,eax / jne 63251D / 632383 <log, ForcedLogOut 29Ch>
RC627_EXPECT(kAcFieldInfoSosFail, 0x632383, 0x8D, 0x8D, 0xF0, 0xFB, 0xFF, 0xFF)
RC627_EXPECT(kAcFieldInfoSosPass, 0x63251D, 0xC7, 0x85, 0xDC, 0xFB, 0xFF, 0xFF, 0x0D, 0x00, 0x00, 0x00)

// ---- PcPlayCarMove 0x566050, thiscall(connection, packet) retn 4 --------------------------------------------------------
// mileage of one packet (u64 +18h) >= 987 -> 0x5A4CE0("MIL", 8): logged, not added (forced log-out with KillHack)
//   566110 ja 566523 / jb 56612B / 56611E cmp [ecx+18h],3DBh / jae 566523 / 56612B <add>   566523 push 8 / push "MIL"
RC627_EXPECT(kAcCarMoveMileageFail, 0x566523, 0x6A, 0x08, 0x68, 0x4C, 0xCF, 0x8E, 0x00)
RC627_EXPECT(kAcCarMoveMileagePass, 0x56612B, 0x8B, 0x8D, 0xF8, 0xFE, 0xFF, 0xFF)

// ---- PqDealSellItem 0x6E60A0 (GameSystem.cpp 1402): 0x5A8ED0 = distance from the last PqDealBuyItem position over
// the elapsed time > 0.1 m/ms -> forced log-out
//   6E63FF test ecx,ecx / jne 6E643C / 6E6403 push 57Ah / push file / ... call 5A8960
RC627_EXPECT(kAcDealSellSpeedFail, 0x6E6403, 0x68, 0x7A, 0x05, 0x00, 0x00)
RC627_EXPECT(kAcDealSellSpeedPass, 0x6E643C, 0xC7, 0x45, 0xD8, 0x00, 0x00, 0x00, 0x00)

}  // namespace gs
}  // namespace rc627
