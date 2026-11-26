// rc627ca.dll - ChatAgent.exe 627 adapter (patch list D06, I03, I08).
//   wire conversion  ../ta/agent.cpp (connection context, DestinationItem +u16 for game clients)
//   operations       ../ta/agent.cpp (SetSystemTime x3, Win32FileHandle::Write int3 x2)
// DllMain only patches memory. A failed required patch ends the process (bootstrap -> fatal, exit code 0x627).
// Nothing here has been run against a live 627 client yet.
#include <windows.h>

#include "../common/bootstrap.h"
#include "../common/log.h"
#include "hook_table_ca.h"

#define RC627_MODULE "ca"
#define RC627_VERSION "0.2.0"

// Imported by the patched EXE so the Windows loader pulls this DLL in before the EXE entry point.
extern "C" __declspec(dllexport) int __cdecl rc627_anchor(void) { return 0x627; }

static bool apply_patches() {
    using namespace rc627;
    using namespace rc627::ca;
    // Development switches ([features] in rc627.ini next to ChatAgent.exe); a deployment has no rc627.ini.
    const bool destination = agent::feature(L"destination", true);          // D06
    const bool file_write_trap = agent::feature(L"file_write_trap", true);  // I08
    const bool system_time = agent::feature(L"system_time", true);          // I03
    const bool recv_resume = agent::feature(L"recv_resume", true);  // length mismatch: a game client keeps receiving
    log_printf("features: destination=%d file_write_trap=%d system_time=%d recv_resume=%d", destination, file_write_trap,
               system_time, recv_resume);
    if (!(destination && file_write_trap && system_time && recv_resume))
        log_printf("features: WARNING a switch is off in rc627.ini (debugging only)");

    // Everything is attempted and reported before the verdict, so one log shows every mismatch of a wrong build.
    const agent::ConnectionSites conn = {&kSerializeLoop, &kSerializeLoopWriteCall, &kSerializeLoopEnd,
                                         &kClientConnCtorVtbl, &kClientConnOnPacketSlot, kClientConnVtbl};
    bool ok = agent::install_connection_context(conn);
    // receive side: connection context for the readers, and a game client keeps receiving after a length mismatch
    const agent::ReceiveSites recv = {&kReceiveLoop,       &kRecvMismatchTail, &kRecvRearm,
                                      &kRecvBigBufferFree, &kDeleteArray,      &kReleasePacket};
    ok = agent::expect(kReceiveLoopEnd) && ok;
    const bool receive_ok = agent::install_receive(recv, recv_resume);
    ok = receive_ok && ok;
    if (destination) {
        ok = agent::install_destination(kDestinationWrite, kDestinationEnd, kDestinationSlot, kDestinationVtbl) && ok;
        if (receive_ok)
            ok = agent::install_destination_read(kDestinationRead, kDestinationReadEnd, kDestinationReadSlot,
                                                 kDestinationVtbl) && ok;
    }
    if (file_write_trap) {
        ok = agent::patch_trap(kFileWriteTrap1) && ok;
        ok = agent::patch_trap(kFileWriteTrap2) && ok;
    }
    if (system_time) {
        ok = agent::patch_system_time(kSetSystemTime1) && ok;
        ok = agent::patch_system_time(kSetSystemTime2) && ok;
        ok = agent::patch_system_time(kSetSystemTime3) && ok;
    }
    return ok;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    return rc627::bootstrap(self, reason, RC627_MODULE, RC627_VERSION, apply_patches);
}
