// rc627ra: the 627-only packet classes the DLL adds to the 580 RaceAgent - object layouts (the DLL's own choice,
// the client never sees them) and body readers / writers (the client's wire layout). Win32-free: the bodies only use
// the archive, so tests\ra_tests.cpp runs them against a fake archive and compares with codec\race_rules.
//
// Every object starts with the the::Packet header (20 bytes: vftable, reference count, +8, +12, opcode).
// Wire layouts: analysis-v2 50-diff-580-627\race\packets\<name>.md (read from the 627 KR client).
#pragma once
#include <cstddef>
#include <cstdint>

#include "../codec/race_rules.h"
#include "wire.h"

namespace rc627 {
namespace ra {
namespace pkt {

template <class T>
inline T& field(void* packet, int offset) { return *(T*)((uint8_t*)packet + offset); }

// ---- PcRaceChooseMatchReward 0x67D508E1 (RA -> client): u32, u8, u32, u8 x12 = 21 bytes ----------------------------
const uint32_t kChooseMatchRewardOpcode = 0x67D508E1;
const int kChooseMatchRewardSize = 44;  // +20 u32 character, +24 u8 rank, +28 u32 rain, +32 u8[12] slots
inline void fill_choose_match_reward(void* p, uint32_t character, uint8_t rank, uint32_t rain,
                                     const codec::race::MatchChoice& c) {
    field<uint32_t>(p, 20) = character;
    field<uint8_t>(p, 24) = rank;
    field<uint32_t>(p, 28) = rain;
    for (int i = 0; i < codec::race::kMatchSlots; i++) {
        field<uint8_t>(p, 32 + 3 * i) = c.slot[i].kind;
        field<uint8_t>(p, 33 + 3 * i) = c.slot[i].mult10;
        field<uint8_t>(p, 34 + 3 * i) = c.slot[i].zero;
    }
}
inline int __fastcall write_choose_match_reward(void* p, void*, void* archive) {
    void* w = writer_of(archive);
    put32(w, field<uint32_t>(p, 20));
    put8(w, field<uint8_t>(p, 24));
    put32(w, field<uint32_t>(p, 28));
    for (int i = 0; i < 12; i++) put8(w, field<uint8_t>(p, 32 + i));
    return 0;
}

// ---- PqRaceChooseMatchReward 0x690908EF (client -> RA): u8 slot -----------------------------------------------------
const uint32_t kChooseMatchRewardRequestOpcode = 0x690908EF;
const int kChooseMatchRewardRequestSize = 24;  // +20 u8 slot
inline int __fastcall read_choose_match_reward_request(void* p, void*, void* archive) {
    get8(writer_of(archive), &field<uint8_t>(p, 20));
    return 0;
}
inline int __fastcall write_choose_match_reward_request(void* p, void*, void* archive) {
    put8(writer_of(archive), field<uint8_t>(p, 20));
    return 0;
}

// ---- PcRoomIncreaseSp 0x3411063D (RA -> client): u32 delta ----------------------------------------------------------
const uint32_t kRoomIncreaseSpOpcode = 0x3411063D;
const int kRoomIncreaseSpSize = 24;  // +20 u32 delta
inline int __fastcall write_room_increase_sp(void* p, void*, void* archive) {
    put32(writer_of(archive), field<uint32_t>(p, 20));
    return 0;
}

// ---- PcPveTeamRank 0x21C904F1 (RA -> client): u32 base, VEC<u32>, VEC<u32> -------------------------------------------
const uint32_t kPveTeamRankOpcode = 0x21C904F1;
const int kPveTeamRankSize = 24 + (int)sizeof(codec::race::TeamRank);  // +20 u32 base, +24 TeamRank
inline int __fastcall write_pve_team_rank(void* p, void*, void* archive) {
    void* w = writer_of(archive);
    const codec::race::TeamRank& rank = field<codec::race::TeamRank>(p, 24);
    const uint32_t n = rank.count <= (uint32_t)codec::race::kMaxTeams ? rank.count : (uint32_t)codec::race::kMaxTeams;
    put32(w, field<uint32_t>(p, 20));
    put32(w, n);
    for (uint32_t i = 0; i < n; i++) put32(w, rank.team[i]);
    put32(w, n);
    for (uint32_t i = 0; i < n; i++) put32(w, rank.score[i]);
    return 0;
}

// ---- PcGameRoomAddRmObject 0x552607E9 / PcGameRoomMessageRmObject 0x7B1909A5: u32 base, u32 id, u32 n + bytes -------
const uint32_t kAddRmObjectOpcode = 0x552607E9;
const uint32_t kMessageRmObjectOpcode = 0x7B1909A5;
const int kRmBlobMax = 256;
const int kRmObjectSize = 32 + kRmBlobMax;  // +20 u32 base, +24 u32 object id, +28 u32 length, +32 bytes
inline int __fastcall write_room_object(void* p, void*, void* archive) {
    void* w = writer_of(archive);
    const uint32_t n = field<uint32_t>(p, 28) <= (uint32_t)kRmBlobMax ? field<uint32_t>(p, 28) : (uint32_t)kRmBlobMax;
    put32(w, field<uint32_t>(p, 20));
    put32(w, field<uint32_t>(p, 24));
    put32(w, n);
    for (uint32_t i = 0; i < n; i++) put8(w, field<uint8_t>(p, 32 + (int)i));
    return 0;
}

}  // namespace pkt
}  // namespace ra
}  // namespace rc627
