// rc627 codec: the rules and packet bodies of the 627-only race features that rc627ra adds to the 580 RaceAgent.
// Pure C++ (no Win32), so the rules can be unit tested (tests\ra_tests.cpp) and the same code runs in the DLL.
//
// Nothing here comes from a 627 server (none exists). The packet LAYOUTS are read from the 627 KR client; every
// NUMBER marked "arbitrary" is a rule this project chose (analysis-v2 60-server627-spec features\arbitrary-rules.csv,
// features 04 / 14 / 36) and can be changed freely without breaking the client.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rc627 {
namespace codec {
namespace race {

// ---- feature 36: race experience (arbitrary) ------------------------------------------------------------------------
// The 580 RaceAgent leaves the result entry's character experience (+68) and car experience (+72) at 0.
//   character = (time RP + rank RP) x 3, car = (time RP + rank RP) x 2, nothing for a racer who did not finish.
const uint32_t kExpPerRpCharacter = 3;  // arbitrary
const uint32_t kExpPerRpCar = 2;        // arbitrary
struct RaceExp {
    uint32_t character, car;
};
RaceExp race_exp(uint32_t rp_time, uint32_t rp_rank, bool finished);

// ---- "no reward choice" rooms ---------------------------------------------------------------------------------------
// Delay between PcRaceVictoryInfo and PcRaceResult when the room has no reward cards. The 627 client enters its
// result state 10 two seconds after the victory packet and expects the stored packet to still be the victory packet
// then (client 0xC085DC case 9); from state 11 on it waits for a result packet of another class (0xC0B4B8 case 10).
// So the delay must be well above 2000 ms; the value itself is arbitrary.
const uint32_t kNoChoiceResultDelayMs = 5000;  // arbitrary (> 2000 + frame/network jitter)

// ---- feature 04: match reward choice (arbitrary rules, client layout) ------------------------------------------------
// PcRaceChooseMatchReward body, 21 bytes: u32 character, u8 rank, u32 base rain, 4 slots x {u8 kind, u8 mult10, u8 0}.
const int kMatchSlots = 4;
const uint32_t kMatchChoiceWaitMs = 10000;  // arbitrary: time the racers have to choose; unanswered = slot 0
enum MatchKind : uint8_t {                  // arbitrary meaning of a slot's first value
    kMatchRain = 1,       // multiplies the match reward's rain
    kMatchExp = 2,        // ... the character experience
    kMatchCarExp = 3,     // ... the car experience
    kMatchRainAndExp = 4  // ... rain and character experience
};
struct MatchSlot {
    uint8_t kind, mult10, zero;  // mult10 = multiplier x 10
};
struct MatchChoice {
    MatchSlot slot[kMatchSlots];
};
// Slot i gets kind i+1 and a multiplier drawn from {10, 15, 20, 30} with `random` (any 32-bit source).
MatchChoice make_match_choice(uint32_t (*random)(void* context), void* context);
// Applies one slot to the three reward values of a match result entry (saturating at 0xFFFFFFFF).
void apply_match_slot(const MatchSlot& slot, uint32_t& rain, uint32_t& exp, uint32_t& car_exp);
std::vector<uint8_t> encode_choose_match_reward(uint32_t character, uint8_t rank, uint32_t rain, const MatchChoice& c);

// Who was offered what, per room. Not thread safe: the DLL guards it with one lock.
class MatchChoiceBook {
   public:
    // Starts (or restarts) the offers of a room; forgets whatever the room had.
    void begin(const void* room);
    void offer(const void* room, uint32_t character, const MatchChoice& choice);
    bool has(const void* room) const;
    void forget(const void* room);
    struct Chosen {
        bool accepted;    // the character was offered a choice in this room, had not chosen, slot < 4
        bool all_chosen;  // after this call every offered character has chosen
    };
    Chosen choose(const void* room, uint32_t character, uint8_t slot);
    // The slot to apply for a character (its choice, or slot 0), once: false when the character was not offered a
    // choice in this room or its reward was already taken. The room is forgotten when every reward was taken.
    bool take(const void* room, uint32_t character, MatchSlot* slot, uint8_t* index);
    size_t rooms() const { return rooms_.size(); }

   private:
    struct Member {
        uint32_t character;
        MatchChoice choice;
        int chosen;  // -1 = not yet
        bool taken;
    };
    struct Room {
        const void* room;
        std::vector<Member> members;
    };
    std::vector<Room> rooms_;
    Room* find(const void* room);
};

// ---- feature 14: room SP, PvE team rank (arbitrary rules, client layouts) ---------------------------------------------
const uint32_t kCheckpointLeaderSp = 10;  // arbitrary: PcRoomIncreaseSp for the first racer through a checkpoint
struct Progress {
    uint8_t lap;
    uint32_t checkpoint;
    bool retired;
};
// True when no other racer has reached (lap, checkpoint) yet. `others` excludes the racer itself.
bool first_through_checkpoint(uint8_t lap, uint32_t checkpoint, const Progress* others, size_t count);
std::vector<uint8_t> encode_room_increase_sp(uint32_t delta);

// PcPveTeamRank body: u32 base, VEC<u32> teams (best first), VEC<u32> scores (same order).
// Score of a team = sum over its racers of (racers - position), i.e. the first of n racers brings n points (arbitrary).
const int kPveTeams = 2;  // arbitrary: PvE team = room slot % 2
const int kMaxTeams = 8;
struct TeamRank {
    uint32_t count;
    uint32_t team[kMaxTeams], score[kMaxTeams];
};
// teams[i] = team of the racer at position i (0 = best); values >= kMaxTeams are ignored.
TeamRank pve_team_rank(const uint32_t* teams, size_t racers);
std::vector<uint8_t> encode_pve_team_rank(uint32_t base, const TeamRank& rank);

// PcGameRoomAddRmObject / PcGameRoomMessageRmObject body: u32 base, u32 object id, u32 length + bytes.
std::vector<uint8_t> encode_room_object(uint32_t base, uint32_t object_id, const uint8_t* blob, size_t length);

}  // namespace race
}  // namespace codec
}  // namespace rc627
