// rc627ra.dll - RaceAgent.exe 627 adapter. See NOTES.md in this folder.
//   wire conversion (h_race.cpp)  what RaceAgent writes to game clients: race result, match screens, match fee, NPC
//                                 entry, destination item
//   features (0.2.0)              reg.cpp (start-up ring, server functions), h_result.cpp (result packet without reward
//                                 cards, race experience), h_match.cpp (match reward choice), h_room.cpp (room SP, PvE
//                                 team rank, room object packets), h_ops.cpp (int3 traps, SetSystemTime, PqCheatCode),
//                                 h_guard.cpp (decode bounds)
//   0.4.0                         ctx.cpp: receive loop context, a game client keeps receiving after a "length
//                                 mismatch" (same patch as rc627gs "recv"), DestinationItem reader +u16 from clients
//   0.5.0                         h_anticheat.cpp: test switch `[test] anticheat=0` (speed / clock checks of the
//                                 checkpoint and goal-in handlers count as passed); default 1 = nothing patched
//   0.3.0                         goal-in diagnostics (h_room.cpp, log only), OcParamMovCar slots 42..47 read and
//                                 dropped (h_guard.cpp, H05), finished count in the race_exp log line
// DllMain only patches memory (detours, call targets, bytes) and queues work for the start-up ring; server functions
// are called from the ring and from hooks, never from DllMain. Objects the server frees come from the server's own
// allocator. A failed required patch ends the process (bootstrap -> fatal, exit code 0x627).
#include <windows.h>

#include "../common/bootstrap.h"
#include "../common/log.h"
#include "ra.h"

#define RC627_MODULE "ra"
#define RC627_VERSION "0.5.0"

// Imported by the patched EXE so the Windows loader pulls this DLL in before the EXE entry point.
extern "C" __declspec(dllexport) int __cdecl rc627_anchor(void) { return 0x627; }

static bool apply_patches() {
    using namespace rc627;
    using namespace rc627::ra;
    Features f;
    load_features(f);
    log_printf("features: race_result=%d match_member=%d match_fee=%d npc=%d destination=%d no_choice_result=%d "
               "race_exp=%d match_reward=%d room_sp=%d pve_team_rank=%d room_objects=%d file_write_trap=%d "
               "system_time=%d decode_guard=%d recv_resume=%d (cheat_block is always on)",
               f.race_result, f.match_member, f.match_fee, f.npc, f.destination, f.no_choice_result, f.race_exp,
               f.match_reward, f.room_sp, f.pve_team_rank, f.room_objects, f.file_write_trap, f.system_time,
               f.decode_guard, f.recv_resume);
    if (!f.all_on())
        log_printf("features: WARNING a 627 feature is switched off in rc627.ini (debugging only; the 627 client "
                   "will not work fully in this state)");
    // Everything is attempted and reported before the verdict, so one log shows every mismatch of a wrong build.
    bool ok = install_connection_context();
    ok = install_receive(f) && ok;
    ok = install_race(f) && ok;
    ok = install_reg(f) && ok;
    ok = install_result(f) && ok;
    ok = install_match(f) && ok;
    ok = install_room(f) && ok;
    ok = install_ops(f) && ok;
    ok = install_guard(f) && ok;
    ok = install_anticheat() && ok;
    return ok;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    return rc627::bootstrap(self, reason, RC627_MODULE, RC627_VERSION, apply_patches);
}
