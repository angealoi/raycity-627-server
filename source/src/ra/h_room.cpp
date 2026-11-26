// rc627ra: 627-only room packets (feature 14). Client layouts are read from the 627 KR client; WHEN the server sends
// them is an ARBITRARY rule of this project (codec\race_rules.h), because no 627 server exists.
//
//   E17  PcRoomIncreaseSp{u32}: the first racer of the room through a checkpoint gets +kCheckpointLeaderSp.
//        Hook: the validation call inside the PqRaceCheckPoint handler (0x44622C -> 0x4458B0, al != 0 = accepted).
//        The client adds the value with its "from the server" flag (0x59D3C1, a5 = 1), so no PqHackSuspect follows.
//   goal-in diagnostics (0.3.0): the same validation called by the PqRaceGoalIn handler (0x446D09) is wrapped to log
//        an accepted / refused goal with the racer's last accepted lap and checkpoint. Behaviour is unchanged.
//   E16  PcPveTeamRank{u32, VEC<u32> teams, VEC<u32> scores}: sent right after every PcPveRank (the broadcast call
//        inside the Lua native GamePve:sendRank, 0x45FD33 -> 0x4632D0). The first list of PcPveRank (+24) is taken
//        as the characters in rank order (inference); team = room slot % 2. No shipped Lua script calls sendRank,
//        so this path does not run with the 580 scripts.
//   E18  PcGameRoomAddRmObject / PcGameRoomMessageRmObject: the two classes are registered (so the server can
//        serialize them), and room_object_send() below sends one. NOTHING calls it yet: the object body the client
//        reads from the blob (RmGame / RmTeam / RmTimedGauge, all Lua scripted objects) is not understood far enough
//        to build one that the client accepts - see NOTES.md.
#include <cstring>

#include "../common/log.h"
#include "packets.h"
#include "ra.h"
#include "reg.h"
#include "room.h"

namespace rc627 {
namespace ra {
namespace {

namespace race = codec::race;

// ---- E17 ----------------------------------------------------------------------------------------------------------
void* __cdecl make_sp();
reg::Class g_sp = {"PcRoomIncreaseSp", pkt::kRoomIncreaseSpOpcode, pkt::kRoomIncreaseSpSize, reg::read_nothing,
                   pkt::write_room_increase_sp, make_sp, nullptr};
void* __cdecl make_sp() { return reg::create(g_sp); }

void* g_validate = nullptr;  // 0x4458B0
volatile LONG g_sp_count = 0;

// Replaces `call 0x4458B0` at 0x44622C: thiscall(room, character, lap (u8), checkpoint, 0) ret 0x10, result in al.
int __fastcall hook_checkpoint_validate(void* room, void*, uint32_t character, uint32_t lap, uint32_t checkpoint,
                                        uint32_t zero) {
    typedef int(__fastcall * Fn)(void* room, void* edx, uint32_t character, uint32_t lap, uint32_t checkpoint,
                                 uint32_t zero);
    const int result = ((Fn)g_validate)(room, nullptr, character, lap, checkpoint, zero);
    if ((result & 0xFF) != 0 && g_sp.cls && is_checkpoint_leader(room, character, (uint8_t)lap, checkpoint)) {
        void* p = reg::create(g_sp);
        if (p) {
            pkt::field<uint32_t>(p, 20) = race::kCheckpointLeaderSp;
            reg::send_to_member(room, character, p);
            const LONG n = InterlockedIncrement(&g_sp_count);
            if (n <= 5 || n % 1000 == 0)
                log_printf("room_sp: #%ld character %u first through lap %u checkpoint %u: PcRoomIncreaseSp %u", n,
                           (unsigned)character, (unsigned)(lap & 0xFF), (unsigned)checkpoint,
                           (unsigned)race::kCheckpointLeaderSp);
        }
    }
    return result;
}

bool init_sp() { return reg::define(g_sp); }

// ---- goal-in diagnostics (0.3.0) ----------------------------------------------------------------------------------
// Replaces `call 0x4458B0` at 0x446D09 (PqRaceGoalIn handler): thiscall(room, character, lap = room+433 + 1 (u8),
// checkpoint 0, &previous checkpoint) ret 0x10. Nothing is changed: the hook only writes down why 580 refused a goal,
// because a refused goal still ends the race (the member is marked finished) while the racer's result entry is gone.
void* g_goal_validate = nullptr;  // 0x4458B0
volatile LONG g_goal_accepted = 0, g_goal_refused = 0;

int __fastcall hook_goal_validate(void* room, void*, uint32_t character, uint32_t lap, uint32_t checkpoint,
                                  uint32_t* previous) {
    typedef int(__fastcall * Fn)(void* room, void* edx, uint32_t character, uint32_t lap, uint32_t checkpoint,
                                 uint32_t* previous);
    const RacerProgress before = racer_progress(room, character);  // 0x4458B0 erases the entry when it refuses
    const int result = ((Fn)g_goal_validate)(room, nullptr, character, lap, checkpoint, previous);
    const unsigned goal_lap = (unsigned)(lap & 0xFF);
    if ((result & 0xFF) != 0) {
        const LONG n = InterlockedIncrement(&g_goal_accepted);
        if (n <= 20 || n % 1000 == 0)
            log_printf("goal_in: #%ld character %u accepted (goal lap %u; last checkpoint was lap %u checkpoint %u)", n,
                       (unsigned)character, goal_lap, (unsigned)before.lap, (unsigned)before.checkpoint);
    } else {
        const LONG n = InterlockedIncrement(&g_goal_refused);
        if (n <= 20 || n % 1000 == 0) {
            if (before.present)
                log_printf("goal_in: REFUSED #%ld character %u: the goal is lap %u and needs an accepted checkpoint of "
                           "lap %u first, the last accepted one is lap %u checkpoint %u. 580 dropped the racer's "
                           "result entry (no rank, no reward)",
                           n, (unsigned)character, goal_lap, goal_lap ? goal_lap - 1 : 0, (unsigned)before.lap,
                           (unsigned)before.checkpoint);
            else
                log_printf("goal_in: REFUSED #%ld character %u: no result entry (an earlier refused checkpoint or "
                           "goal already dropped it)",
                           n, (unsigned)character);
        }
    }
    return result;
}

// ---- E16 ----------------------------------------------------------------------------------------------------------
void* __cdecl make_team_rank();
reg::Class g_team_rank = {"PcPveTeamRank", pkt::kPveTeamRankOpcode, pkt::kPveTeamRankSize, reg::read_nothing,
                          pkt::write_pve_team_rank, make_team_rank, nullptr};
void* __cdecl make_team_rank() { return reg::create(g_team_rank); }

void* g_rank_broadcast = nullptr;  // 0x4632D0

// Replaces `call 0x4632D0` at 0x45FD33: thiscall(room, PcPveRank packet) ret 4; the callee consumes a reference.
int __fastcall hook_pve_rank_send(void* room, void*, void* packet) {
    typedef int(__fastcall * Fn)(void* room, void* edx, void* packet);
    void* team = nullptr;
    if (packet && g_team_rank.cls) {
        // PcPveRank: +20 u32 base, +24 vector<u32> {begin, end, capacity}
        const uint32_t* begin = at<const uint32_t*>(packet, 24);
        const uint32_t* end = at<const uint32_t*>(packet, 28);
        const size_t count = (begin && end >= begin) ? (size_t)(end - begin) : 0;
        team = reg::create(g_team_rank);
        if (team) {
            pkt::field<uint32_t>(team, 20) = at<uint32_t>(packet, 20);
            pkt::field<race::TeamRank>(team, 24) = team_rank_of(room, begin, count);
        }
    }
    const int result = ((Fn)g_rank_broadcast)(room, nullptr, packet);
    if (team) {
        log_printf("pve_team_rank: PcPveTeamRank with %u team(s) after PcPveRank",
                   (unsigned)pkt::field<race::TeamRank>(team, 24).count);
        reg::broadcast(room, team);
    }
    return result;
}

bool init_team_rank() { return reg::define(g_team_rank); }

// ---- E18 ----------------------------------------------------------------------------------------------------------
void* __cdecl make_add_object();
void* __cdecl make_message_object();
reg::Class g_add_object = {"PcGameRoomAddRmObject", pkt::kAddRmObjectOpcode, pkt::kRmObjectSize, reg::read_nothing,
                           pkt::write_room_object, make_add_object, nullptr};
reg::Class g_message_object = {"PcGameRoomMessageRmObject", pkt::kMessageRmObjectOpcode, pkt::kRmObjectSize,
                               reg::read_nothing, pkt::write_room_object, make_message_object, nullptr};
void* __cdecl make_add_object() { return reg::create(g_add_object); }
void* __cdecl make_message_object() { return reg::create(g_message_object); }

bool init_objects() { return reg::define(g_add_object) && reg::define(g_message_object); }

}  // namespace

// Broadcasts a room object packet (add = PcGameRoomAddRmObject, otherwise PcGameRoomMessageRmObject) with `blob`
// as its MemBlock. Not called by anything yet (see the header of this file).
bool room_object_send(void* room, bool add, uint32_t base, uint32_t object_id, const uint8_t* blob, size_t length) {
    reg::Class& c = add ? g_add_object : g_message_object;
    if (!c.cls || length > (size_t)pkt::kRmBlobMax) return false;
    void* p = reg::create(c);
    if (!p) return false;
    pkt::field<uint32_t>(p, 20) = base;
    pkt::field<uint32_t>(p, 24) = object_id;
    pkt::field<uint32_t>(p, 28) = (uint32_t)length;
    if (length) memcpy(&pkt::field<uint8_t>(p, 32), blob, length);
    reg::broadcast(room, p);
    return true;
}

bool install_room(const Features& f) {
    bool ok = true;
    // always on: it only logs (no switch, like the PqCheatCode block)
    ok = expect(kGoalInLapRead) && ok;
    ok = expect(kValidateLapRule) && ok;
    ok = replace_call(kGoalInCall, kCheckpointValidate, (void*)hook_goal_validate, &g_goal_validate) && ok;
    if (f.room_sp) {
        ok = replace_call(kCheckpointCall, kCheckpointValidate, (void*)hook_checkpoint_validate, &g_validate) && ok;
        reg::at_init("room SP (PcRoomIncreaseSp)", init_sp);
    }
    if (f.pve_team_rank) {
        ok = replace_call(kPveRankSendCall, kRoomBroadcast, (void*)hook_pve_rank_send, &g_rank_broadcast) && ok;
        reg::at_init("PvE team rank (PcPveTeamRank)", init_team_rank);
    }
    if (f.room_objects) reg::at_init("room objects (PcGameRoomAddRmObject, PcGameRoomMessageRmObject)", init_objects);
    return ok;
}

}  // namespace ra
}  // namespace rc627
