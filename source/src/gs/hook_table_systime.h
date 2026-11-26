// rc627gs hook table, area "systime" (h_systime.cpp): the Center link no longer sets the Windows clock (patch list I01,
// decision D8). Conventions read from the original bytes; tests\gs_tests_systime.cpp pins the pushes around them.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// `call dword [0x8D20AC]` = kernel32!SetSystemTime(const SYSTEMTIME*) (stdcall, one argument). The import slot is
// called from exactly these two places of GameServer.exe.
// PrCenterHello handler 0x51FCD0 (success branch): mov ecx,[ebp-4] / add ecx,1Ch / push ecx / call
RC627_EXPECT(kSetSystemTimeHello, 0x51FDEE, 0xFF, 0x15, 0xAC, 0x20, 0x8D, 0x00)
// PcCenterTimeSync handler 0x51FF30: mov ecx,[ebp-4] / add ecx,14h / push ecx / call
RC627_EXPECT(kSetSystemTimeSync, 0x51FF46, 0xFF, 0x15, 0xAC, 0x20, 0x8D, 0x00)
// the one push in front of each call (the argument the replacement pops)
RC627_EXPECT(kSetSystemTimeHelloPush, 0x51FDE7, 0x8B, 0x4D, 0xFC, 0x83, 0xC1, 0x1C, 0x51)
RC627_EXPECT(kSetSystemTimeSyncPush, 0x51FF3F, 0x8B, 0x4D, 0xFC, 0x83, 0xC1, 0x14, 0x51)

}  // namespace gs
}  // namespace rc627
