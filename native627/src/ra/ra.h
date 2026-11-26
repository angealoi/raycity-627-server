// rc627ra: shared declarations of the RaceAgent module (switches, connection context, install entry points).
#pragma once
#include <windows.h>

#include <cstdint>

#include "../common/hook.h"
#include "hook_table_ra.h"
#include "wire.h"

namespace rc627 {
namespace ra {

// Development switches ([features] in rc627.ini next to RaceAgent.exe). They exist to isolate a problem or to run
// next to the Frida prototype (race627-agent.js converts the first three); a deployment runs with all of them on.
// The PqCheatCode block (I09) has no switch on purpose.
struct Features {
    bool race_result = true;   // C19: result record +u16
    bool match_member = true;  // C20: match member +u32 x4
    bool match_fee = true;     // C21: PqNotifyMatchFee +u8
    bool npc = true;           // C16: PcAddNpc entry 6 bytes
    bool destination = true;   // D05: DestinationItem +u16
    // 0.2.0
    bool no_choice_result = true;  // PcRaceResult for rooms without reward cards (room+470 == 0)
    bool race_exp = true;          // feature 36: character / car experience of a normal race
    bool match_reward = true;      // E13, feature 04: PcRaceChooseMatchReward / PqRaceChooseMatchReward
    bool room_sp = true;           // E17: PcRoomIncreaseSp for the first racer through a checkpoint
    bool pve_team_rank = true;     // E16: PcPveTeamRank after PcPveRank
    bool room_objects = true;      // E18: PcGameRoomAddRmObject / PcGameRoomMessageRmObject classes (no sender yet)
    bool file_write_trap = true;   // I07: Win32FileHandle::Write int3 x2 -> nop
    bool system_time = true;       // I02: SetSystemTime calls removed
    bool decode_guard = true;      // G07, G08: bounds of the OcParamCar / OcParamMovCar readers
    bool recv_resume = true;       // 0.4.0: a game client keeps receiving after a "length mismatch" (as rc627gs)
    bool all_on() const {
        return race_result && match_member && match_fee && npc && destination && no_choice_result && race_exp &&
               match_reward && room_sp && pve_team_rank && room_objects && file_write_trap && system_time &&
               decode_guard && recv_resume;
    }
};
void load_features(Features& f);

// ---- connection context (ctx.cpp) ---------------------------------------------------------------------------------
// Connection whose serialization loop (0x6954F0) the calling thread is inside, or null.
void* out_conn();
// True when the bytes being written right now go to a game client (see is_client in wire.h).
inline bool writing_to_client() { return is_client(out_conn()); }
bool install_connection_context();
// Connection whose receive loop (0x694930) the calling thread is inside, or null (set by install_receive).
void* in_conn();
inline bool reading_from_client() { return is_client(in_conn()); }
// ctx.cpp: receive loop context, "length mismatch" resume for game clients (f.recv_resume) and the DestinationItem
// reader's trailing u16 (f.destination).
struct Features;
bool install_receive(const Features& f);

// ---- helpers ------------------------------------------------------------------------------------------------------
bool expect(const Site& s);  // bytes at the site equal the table; logs the mismatch
template <class T>
inline bool detour(const Site& s, T* hook, T** original) {
    return rc627::detour_install(s.name, s.addr, s.bytes, s.len, (void*)hook, (void**)original);
}
// `call target` at the site `call` now calls `hook`; *original receives the old target. Both sites are checked first.
bool replace_call(const Site& call, const Site& target, void* hook, void** original);

// ---- module entry points ------------------------------------------------------------------------------------------
bool install_race(const Features& f);    // h_race.cpp: wire conversion (0.1.0)
bool install_reg(const Features& f);     // reg.cpp: start-up ring and the server functions the features call
bool install_result(const Features& f);  // h_result.cpp: result packet without reward cards, race experience
bool install_match(const Features& f);   // h_match.cpp: match reward choice
bool install_room(const Features& f);    // h_room.cpp: room SP, PvE team rank, room object packets
bool install_ops(const Features& f);     // h_ops.cpp: I07, I02, I09
bool install_guard(const Features& f);   // h_guard.cpp: G07, G08
bool install_anticheat();                // h_anticheat.cpp: test switch [test] anticheat=0 (0.5.0)

// h_match.cpp, used by h_result.cpp at the two places endRaceGame starts waiting for the racers.
// True when `room` is a match room and the reward choices were offered just now (the caller then waits
// codec::race::kMatchChoiceWaitMs before the members are finalized).
bool match_offer_choices(void* room);

// h_room.cpp: broadcasts a PcGameRoomAddRmObject (add) or PcGameRoomMessageRmObject with `blob` as its MemBlock.
bool room_object_send(void* room, bool add, uint32_t base, uint32_t object_id, const uint8_t* blob, size_t length);

}  // namespace ra
}  // namespace rc627
