// rc627ta.dll - TrafficAgent.exe 627 adapter (patch list C17, D06, G07, G08, I04, I08).
//   wire conversion  h_npc.cpp (PcAddNpc entry), agent.cpp (connection context, DestinationItem written and read)
//   receive loop     agent.cpp (a game client keeps receiving after a "length mismatch", 0.2.0)
//   operations       agent.cpp (SetSystemTime x3, Win32FileHandle::Write int3 x2), h_guard.cpp (decode bounds)
// DllMain only patches memory (detours, one call target, bytes). A failed required patch ends the process
// (bootstrap -> fatal, exit code 0x627). Nothing here has been run against a live 627 client yet.
#include <windows.h>

#include "../common/bootstrap.h"
#include "../common/log.h"
#include "ta.h"

#define RC627_MODULE "ta"
#define RC627_VERSION "0.2.0"

// Imported by the patched EXE so the Windows loader pulls this DLL in before the EXE entry point.
extern "C" __declspec(dllexport) int __cdecl rc627_anchor(void) { return 0x627; }

static bool apply_patches() {
    using namespace rc627;
    using namespace rc627::ta;
    Features f;
    f.npc = agent::feature(L"npc", f.npc);
    f.destination = agent::feature(L"destination", f.destination);
    f.file_write_trap = agent::feature(L"file_write_trap", f.file_write_trap);
    f.system_time = agent::feature(L"system_time", f.system_time);
    f.decode_guard = agent::feature(L"decode_guard", f.decode_guard);
    f.recv_resume = agent::feature(L"recv_resume", f.recv_resume);
    log_printf("features: npc=%d destination=%d file_write_trap=%d system_time=%d decode_guard=%d recv_resume=%d", f.npc,
               f.destination, f.file_write_trap, f.system_time, f.decode_guard, f.recv_resume);
    if (!f.all_on())
        log_printf("features: WARNING a switch is off in rc627.ini (debugging only)");

    // Everything is attempted and reported before the verdict, so one log shows every mismatch of a wrong build.
    const agent::ConnectionSites conn = {&kSerializeLoop, &kSerializeLoopWriteCall, &kSerializeLoopEnd,
                                         &kClientConnCtorVtbl, &kClientConnOnPacketSlot, kClientConnVtbl};
    bool ok = agent::install_connection_context(conn);
    ok = install_npc(f) && ok;
    // receive side: connection context for the readers, and a game client keeps receiving after a length mismatch
    const agent::ReceiveSites recv = {&kReceiveLoop,       &kRecvMismatchTail, &kRecvRearm,
                                      &kRecvBigBufferFree, &kDeleteArray,      &kReleasePacket};
    ok = agent::expect(kReceiveLoopEnd) && ok;
    const bool receive_ok = agent::install_receive(recv, f.recv_resume);
    ok = receive_ok && ok;
    if (f.destination) {
        ok = agent::install_destination(kDestinationWrite, kDestinationEnd, kDestinationSlot, kDestinationVtbl) && ok;
        if (receive_ok)
            ok = agent::install_destination_read(kDestinationRead, kDestinationReadEnd, kDestinationReadSlot,
                                                 kDestinationVtbl) && ok;
    }
    if (f.file_write_trap) {
        ok = agent::patch_trap(kFileWriteTrap1) && ok;
        ok = agent::patch_trap(kFileWriteTrap2) && ok;
    }
    if (f.system_time) {
        ok = agent::patch_system_time(kSetSystemTime1) && ok;
        ok = agent::patch_system_time(kSetSystemTime2) && ok;
        ok = agent::patch_system_time(kSetSystemTime3) && ok;
    }
    ok = install_guard(f) && ok;
    return ok;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    return rc627::bootstrap(self, reason, RC627_MODULE, RC627_VERSION, apply_patches);
}
