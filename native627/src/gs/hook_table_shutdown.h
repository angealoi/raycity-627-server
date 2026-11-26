// rc627gs hook table, area "shutdown" (h_shutdown.cpp): login refusal during the shutdown hours (feature 09).
// Conventions were read from the original bytes: see tests\gs_tests_shutdown.cpp (shutdown_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// PqUserLogin handler 0x555940, directly after the login route `call eax` (vtable slot 27) at 0x555D97:
//   0x555D99  mov [ebp-204h],eax        <- these 6 bytes become `call stub / nop`; the stub stores the filtered
//   0x555D9F  mov ecx,[ebp-204h]           result in [ebp-204h] itself. The connection is [ebp-200h].
//   0x555DA8  cmp [ebp-4],0Dh / je ...     13 = accepted
RC627_EXPECT(kLoginRouteResult, 0x555D99, 0x89, 0x85, 0xFC, 0xFD, 0xFF, 0xFF)
RC627_EXPECT(kLoginRouteResultNext, 0x555D9F, 0x8B, 0x8D, 0xFC, 0xFD, 0xFF, 0xFF, 0x89, 0x4D, 0xFC, 0x83, 0x7D, 0xFC, 0x0D, 0x74, 0x2E)
// the handler's "route failed" reply: push code / mov ecx,[ebp-200h] / call 0x5565E0
RC627_EXPECT(kLoginRouteFailArgs, 0x555DAE, 0x8B, 0x55, 0xFC, 0x52, 0x8B, 0x8D, 0x00, 0xFE, 0xFF, 0xFF)
RC627_EXPECT(kLoginRouteFailCall, 0x555DB8, 0xE8, 0x23, 0x08, 0x00, 0x00)
// sends PrUserLogin{0, code} and ends the connection, thiscall(ecx=connection, u32 code) retn 4 (0x556698)
RC627_EXPECT(kLoginFail, 0x5565E0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x34, 0x89, 0x4D, 0xCC)

}  // namespace gs
}  // namespace rc627
