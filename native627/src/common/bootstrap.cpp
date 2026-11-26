#include "bootstrap.h"

#include <cstdarg>
#include <cstdint>
#include <cstdio>

#include "hook.h"
#include "ini.h"
#include "log.h"

namespace rc627 {

void fatal(const char* fmt, ...) {
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg) - 1, fmt, ap);
    va_end(ap);
    msg[sizeof(msg) - 1] = 0;
    log_printf("FATAL: %s -- terminating process (exit code 0x627)", msg);
    TerminateProcess(GetCurrentProcess(), 0x627);
    for (;;) Sleep(1000);  // not reached
}

BOOL bootstrap(HINSTANCE self, DWORD reason, const char* module, const char* version, ApplyFn apply) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    log_init(module);

    HMODULE host = GetModuleHandleW(nullptr);
    wchar_t self_path[MAX_PATH * 2] = {0};
    GetModuleFileNameW(self, self_path, (DWORD)(sizeof(self_path) / sizeof(wchar_t)));
    log_printf("rc627%s loaded: version=%s", module, version);
    log_wide("host_exe", exe_path());
    log_wide("dll", self_path);
    log_printf("host ImageBase=0x%08X (%s 0x400000)", (unsigned)(uintptr_t)host,
               (uintptr_t)host == 0x400000 ? "==" : "!=");
    if (host) {
        const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)host;
        const IMAGE_NT_HEADERS32* nt = (const IMAGE_NT_HEADERS32*)((const uint8_t*)host + dos->e_lfanew);
        log_printf("host PE: TimeDateStamp=0x%08X SizeOfImage=0x%08X Entry=0x%08X sections=%u",
                   (unsigned)nt->FileHeader.TimeDateStamp, (unsigned)nt->OptionalHeader.SizeOfImage,
                   (unsigned)nt->OptionalHeader.AddressOfEntryPoint, (unsigned)nt->FileHeader.NumberOfSections);
    }
    log_printf("rc627.ini %s", ini_exists() ? "present" : "absent (defaults)");

    if ((uintptr_t)host != 0x400000) fatal("host ImageBase is not 0x400000; hard-coded addresses would be wrong");
    if (apply && !apply()) fatal("a required patch failed; see the lines above");
    log_printf("rc627%s ready: %d patches applied", module, patch_count());
    return TRUE;
}

}  // namespace rc627
