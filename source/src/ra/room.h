// rc627ra: layout of the 580 RaceAgent's room objects as far as the features read or write them, and the feature
// bodies that only touch that memory. Win32-free, so tests\ra_tests.cpp runs them on fake rooms.
//
// Sources (all read in RaceAgent.exe; analysis-v2 10-server580\RaceAgent\db\race-result-flow.md section 2):
//   room +0x6C   member container: +4 begin, +8 end of 20-byte entries {+0 u8 slot, +4 u32 character}
//                (0x46A0F0 walks it; 0x441420 copies the slot into the result entry)
//   room +332    u8  match room flag (endRaceGame 0x442A8E)
//   room +400    result packet smart pointer (broadcast by 0x443F10)
//   room +470    u8  reward cards on/off
//   room +496    result entries: begin, +500 end, 104 bytes each
//   entry +4 character, +16 u16 rank (0xFFFF = not finished), +24 u8 lap, +28 u32 checkpoint, +32 u8 flags
//         (1 = retired), +40 u16 display rank, +56 money, +60 time RP, +64 rank RP, +68 experience, +72 car experience
//   session +2344  character id (0x4461F0: [session+0x928])
#pragma once
#include <cstddef>
#include <cstdint>

#include "../codec/race_rules.h"

namespace rc627 {
namespace ra {

const int kRoomMembers = 0x6C;
const int kRoomMatchFlag = 332;
const int kRoomResultSlot = 400;
const int kRoomChoiceFlag = 470;
const int kRoomEntries = 496;
const int kEntrySize = 104;
const int kMemberSize = 20;
const int kSessionCharacter = 2344;
const uint16_t kRankNotFinished = 0xFFFF;
const uint8_t kEntryRetired = 1;
const uintptr_t kVictoryInfoVtbl = 0x792108;  // PcRaceVictoryInfo
const uintptr_t kRaceResultVtbl = 0x7920F0;   // PcRaceResult
const int kResultPacketSize = 0x78;           // both classes (operator new(0x78) in endRaceGame)
const int kResultPacketData = 0x14;           // RaceResultPacket data inside the packet

template <class T>
inline T& at(void* object, int offset) { return *(T*)((uint8_t*)object + offset); }
template <class T>
inline const T& at(const void* object, int offset) { return *(const T*)((const uint8_t*)object + offset); }

inline bool is_match_room(const void* room) { return at<uint8_t>(room, kRoomMatchFlag) != 0; }
inline size_t entry_count(const void* room) {
    const uint8_t* b = at<const uint8_t*>(room, kRoomEntries);
    const uint8_t* e = at<const uint8_t*>(room, kRoomEntries + 4);
    return (b && e >= b) ? (size_t)(e - b) / kEntrySize : 0;
}
inline uint8_t* entry_at(const void* room, size_t i) { return at<uint8_t*>(room, kRoomEntries) + i * kEntrySize; }
inline bool entry_finished(const uint8_t* entry) {
    return at<uint16_t>(entry, 16) != kRankNotFinished && at<uint8_t>(entry, 32) != kEntryRetired;
}

inline size_t finished_count(const void* room) {
    size_t finished = 0;
    for (size_t i = 0, n = entry_count(room); i < n; i++)
        if (entry_finished(entry_at(room, i))) finished++;
    return finished;
}

// ---- goal-in diagnostics (0.3.0) ----------------------------------------------------------------------------------
// room +433 u8: the race's last lap number (laps are 0 .. room+433; set by the lap request 0x440DB0, or copied from
// the track's lapcnt for room type 1 at 0x441E95). The goal is validated by 0x4458B0 as lap room+433 + 1, and its
// lap rule is `lap <= entry lap + 1`: the racer must have an accepted checkpoint of lap room+433 before the goal.
const int kRoomLastLap = 433;
struct RacerProgress {
    bool present;         // the racer still has a result entry
    uint8_t lap;          // entry +24
    uint32_t checkpoint;  // entry +28
};
inline RacerProgress racer_progress(const void* room, uint32_t character) {
    RacerProgress p = {false, 0, 0};
    for (size_t i = 0, n = entry_count(room); i < n; i++) {
        const uint8_t* e = entry_at(room, i);
        if (at<uint32_t>(e, 4) != character) continue;
        p.present = true;
        p.lap = at<uint8_t>(e, 24);
        p.checkpoint = at<uint32_t>(e, 28);
        break;
    }
    return p;
}
// What 0x4458B0 answers for a goal (its checkpoint rule is skipped when the "previous" pointer is given).
inline bool goal_lap_rule_passes(const RacerProgress& p, uint8_t goal_lap) {
    return p.present && (uint32_t)goal_lap <= (uint32_t)p.lap + 1;
}

// ---- feature 36 ---------------------------------------------------------------------------------------------------
// After the 580 reward base calculation (0x449580, which zeroes +68 / +72): experience from the two RP values.
// Returns the number of entries that received experience.
inline int fill_race_exp(void* room) {
    int filled = 0;
    const size_t n = entry_count(room);
    for (size_t i = 0; i < n; i++) {
        uint8_t* e = entry_at(room, i);
        const codec::race::RaceExp exp =
            codec::race::race_exp(at<uint32_t>(e, 60), at<uint32_t>(e, 64), entry_finished(e));
        at<uint32_t>(e, 68) = exp.character;
        at<uint32_t>(e, 72) = exp.car;
        if (exp.character || exp.car) filled++;
    }
    return filled;
}

// ---- E17 ----------------------------------------------------------------------------------------------------------
// True when `character` is the first racer of the room to reach (lap, checkpoint).
inline bool is_checkpoint_leader(const void* room, uint32_t character, uint8_t lap, uint32_t checkpoint) {
    const size_t n = entry_count(room);
    bool present = false;
    for (size_t i = 0; i < n; i++) {
        const uint8_t* e = entry_at(room, i);
        if (at<uint32_t>(e, 4) == character) {
            present = true;
            continue;
        }
        codec::race::Progress other;
        other.lap = at<uint8_t>(e, 24);
        other.checkpoint = at<uint32_t>(e, 28);
        other.retired = at<uint8_t>(e, 32) == kEntryRetired;
        if (!codec::race::first_through_checkpoint(lap, checkpoint, &other, 1)) return false;
    }
    return present;
}

// ---- E16 ----------------------------------------------------------------------------------------------------------
// Room slot of a character, or -1 when it is not a member.
inline int member_slot(const void* room, uint32_t character) {
    const uint8_t* b = at<const uint8_t*>(room, kRoomMembers + 4);
    const uint8_t* e = at<const uint8_t*>(room, kRoomMembers + 8);
    if (!b || e < b) return -1;
    for (; b + kMemberSize <= e; b += kMemberSize)
        if (at<uint32_t>(b, 4) == character) return at<uint8_t>(b, 0);
    return -1;
}
// Team rank from the character list of a PcPveRank packet (best first). Characters that are not members are skipped.
inline codec::race::TeamRank team_rank_of(const void* room, const uint32_t* characters, size_t count) {
    uint32_t teams[64];
    size_t n = 0;
    for (size_t i = 0; i < count && n < 64; i++) {
        const int slot = member_slot(room, characters[i]);
        teams[n++] = slot < 0 ? 0xFFFFFFFFu : (uint32_t)(slot % codec::race::kPveTeams);
    }
    return codec::race::pve_team_rank(teams, n);
}

}  // namespace ra
}  // namespace rc627
