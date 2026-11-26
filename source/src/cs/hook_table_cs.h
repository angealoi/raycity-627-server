// rc627cs: the addresses this DLL touches in the 580 CenterServer.exe (ImageBase 0x400000, sha256 108d5075...9e4d).
// tools\check_hooks_agents.py compares these lines with the original and the import-patched CenterServer.exe; the
// DLL compares them with the loaded image before it patches. Read from backup-original\CenterServer\CenterServer.exe.
// CenterServer does not import SetSystemTime (it is the source of the time), so there is nothing else to patch.
#pragma once
#include "../ta/agent.h"

namespace rc627 {
namespace cs {

// ---- ops: I08 --------------------------------------------------------------------------------------------------------
// Win32FileHandle::Write, thiscall(ecx=file, buffer, length) ret 8
RC627_EXPECT(kFileWrite, 0x466D30, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x89, 0x4D, 0xF8)
// `jne +1 / int3` and `je +1 / int3` (not in write mode / WriteFile failed)
RC627_EXPECT(kFileWriteTrap1, 0x466D4B, 0x75, 0x01, 0xCC)
RC627_EXPECT(kFileWriteTrap2, 0x466D74, 0x74, 0x01, 0xCC)

}  // namespace cs
}  // namespace rc627
