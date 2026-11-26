// rc627cs.dll - CenterServer.exe (patch list I08 only: Win32FileHandle::Write int3 x2 -> nop).
// Optional: the patch list marks I08 as not needed on current evidence, and CenterServer has no other row. The 627
// server works with the original CenterServer.exe; this DLL exists so that EXE can be handled like the other six.
// A failed patch ends the process (exit code 0x627).
#include <windows.h>

#include "../common/bootstrap.h"
#include "../common/log.h"
#include "hook_table_cs.h"

#define RC627_MODULE "cs"
#define RC627_VERSION "0.1.0"

// Imported by the patched EXE so the Windows loader pulls this DLL in before the EXE entry point.
extern "C" __declspec(dllexport) int __cdecl rc627_anchor(void) { return 0x627; }

static bool apply_patches() {
    using namespace rc627;
    using namespace rc627::cs;
    const bool file_write_trap = agent::feature(L"file_write_trap", true);  // development switch
    log_printf("features: file_write_trap=%d", file_write_trap);
    bool ok = agent::expect(kFileWrite);
    if (file_write_trap) {
        ok = agent::patch_trap(kFileWriteTrap1) && ok;
        ok = agent::patch_trap(kFileWriteTrap2) && ok;
    }
    return ok;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    return rc627::bootstrap(self, reason, RC627_MODULE, RC627_VERSION, apply_patches);
}
