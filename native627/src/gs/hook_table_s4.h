// rc627gs hook table, area "s4" (h_s4.cpp): what the stage 4 feature areas share: the per-connection tick and the
// forced log-out function. Conventions were read from the original bytes: see tests\gs_tests_s4.cpp (s4_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// ClientTcpCommunicator vtable 0x8EA9A4 slot 5 = the per-connection timer 0x566870 (hook_table_time.h kConnTimer,
// thiscall(ecx=connection, timer id) retn 4). Data patch: the slot goes to the tick wrapper of h_s4.cpp, which then
// calls 0x566870 (so the detour of the area "time" still runs). The four other vtables that hold 0x566870
// (0x8F73F8, 0x8F7960, 0x8F7E98, 0x8F8260: communicators of other publishers) are not touched.
RC627_EXPECT(kConnTimerSlot, 0x8EA9B8, 0x70, 0x68, 0x56, 0x00)
// [GS.kick] forced log-out, thiscall(ecx=connection, const wchar_t* source file, int line) retn 8 (0x5A8EC9)
RC627_EXPECT(kForcedLogOut, 0x5A8960, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x64, 0x01, 0x00, 0x00)

}  // namespace gs
}  // namespace rc627
