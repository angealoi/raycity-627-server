// rc627ma.dll - MessengerAgent.exe 627 adapter (patch list D06, I05, I08, I10).
//   wire conversion  ../ta/agent.cpp (connection context, DestinationItem +u16 for game clients)
//   operations       ../ta/agent.cpp (SetSystemTime x3, Win32FileHandle::Write int3 x2), h_cheat.cpp (PqCheatCode)
//   guild            h_guild_login.cpp (round 18: PqNotifyConnect's handler runs once after every messenger login)
//                    h_guild_keys.cpp (round 20: content keys hasNewGuild2010 / hasNewGuild2011 always read as true)
//   skills           h_skill_result.cpp (round 21: PrImproveSkill result in 627 numbers, 580 6..9 -> 7..10)
// DllMain only patches memory. A failed required patch ends the process (bootstrap -> fatal, exit code 0x627).
// Nothing here has been run against a live 627 client yet.
#include <windows.h>

#include "../common/bootstrap.h"
#include "../common/log.h"
#include "ma.h"

#define RC627_MODULE "ma"
#define RC627_VERSION "0.5.0-round21"

// Imported by the patched EXE so the Windows loader pulls this DLL in before the EXE entry point.
extern "C" __declspec(dllexport) int __cdecl rc627_anchor(void) { return 0x627; }

static bool apply_patches() {
    using namespace rc627;
    using namespace rc627::ma;
    Features f;
    f.destination = agent::feature(L"destination", f.destination);
    f.file_write_trap = agent::feature(L"file_write_trap", f.file_write_trap);
    f.system_time = agent::feature(L"system_time", f.system_time);
    f.recv_resume = agent::feature(L"recv_resume", f.recv_resume);
    f.guild_login_notify = agent::feature(L"guild_login_notify", f.guild_login_notify);
    f.guild_keys_forced = agent::feature(L"guild_keys_forced", f.guild_keys_forced);
    f.content_setting_log = agent::feature(L"content_setting_log", f.content_setting_log);
    f.skill_result_remap = agent::feature(L"skill_result_remap", f.skill_result_remap);
    log_printf("features: destination=%d file_write_trap=%d system_time=%d recv_resume=%d guild_login_notify=%d "
               "guild_keys_forced=%d content_setting_log=%d skill_result_remap=%d (cheat_block is always on)",
               f.destination, f.file_write_trap, f.system_time, f.recv_resume, f.guild_login_notify,
               f.guild_keys_forced, f.content_setting_log, f.skill_result_remap);
    if (!f.all_on()) log_printf("features: WARNING a switch is off in rc627.ini (debugging only)");

    // Everything is attempted and reported before the verdict, so one log shows every mismatch of a wrong build.
    const agent::ConnectionSites conn = {&kSerializeLoop, &kSerializeLoopWriteCall, &kSerializeLoopEnd,
                                         &kClientConnCtorVtbl, &kClientConnOnPacketSlot, kClientConnVtbl};
    bool ok = agent::install_connection_context(conn);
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
    ok = install_cheat_block() && ok;
    if (f.guild_login_notify) ok = install_guild_login() && ok;
    if (f.guild_keys_forced || f.content_setting_log)
        ok = install_guild_keys(f.guild_keys_forced, f.content_setting_log) && ok;
    if (f.skill_result_remap) ok = install_skill_result() && ok;
    return ok;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    return rc627::bootstrap(self, reason, RC627_MODULE, RC627_VERSION, apply_patches);
}
