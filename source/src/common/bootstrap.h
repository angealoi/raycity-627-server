// rc627 common: shared DllMain logic for rc627gs / rc627ra / rc627aa.
#pragma once
#include <windows.h>

namespace rc627 {

// Applies this module's required patches. Return false (after logging why) if any required patch failed.
typedef bool (*ApplyFn)();

// Logs and kills the process: used when a required patch did not apply, so the server never runs half-patched.
// Uses TerminateProcess because ExitProcess under the loader lock can deadlock or run other DllMains.
__declspec(noreturn) void fatal(const char* fmt, ...);

// Call from DllMain. On DLL_PROCESS_ATTACH: opens log rc627_<module>.log, logs load facts, checks the host
// ImageBase is 0x400000 and runs `apply`; any failure -> fatal(). Other reasons are ignored.
BOOL bootstrap(HINSTANCE self, DWORD reason, const char* module, const char* version, ApplyFn apply);

}  // namespace rc627
