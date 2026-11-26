// rc627gs hook table, area "hacksuspect" (h_hacksuspect.cpp): PqHackSuspect types of the 627 client (G02).
// Conventions were read from the original bytes: see tests\gs_tests_hacksuspect.cpp (hacksuspect_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// PqHackSuspect handler, thiscall(ecx=connection, packet) retn 4 (ret 4 at 0x582D43); registered at 0x54DF41 (its
// only reference). Packet +20 = u32 type. Displaced: push ebp / mov ebp,esp / sub esp,158h
RC627_HOOK(kHackSuspectHandler, 0x5827A0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x58, 0x01, 0x00, 0x00)
// in that handler, the branch for type != 99 (jne at 0x58296D -> 0x582D09): push 22D8h (8920) / push file /
// mov ecx,conn / call 0x5A8960 (hook_table_s4.h kForcedLogOut). The call is replaced by the rule of the DLL.
RC627_EXPECT(kHackSuspectKickCall, 0x582D19, 0xE8, 0x42, 0x5C, 0x02, 0x00)

}  // namespace gs
}  // namespace rc627
