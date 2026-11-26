// rc627gs area "mission": serializer-level pieces (Win32-free, unit tested in tests\gs_tests_mission.cpp).
#pragma once
#include "wire.h"
#include "wire_car.h"

namespace rc627 {
namespace gs {

// PcPartyMissionNpcState (0x639E08C7, GS -> client broadcast): u32 count + count elements.
// 580 element writer 0x422EA0 (element = 28 bytes of memory): wstring name, u8 +4, u16 +6, u32 +8, u32 +12, f32 x3 +16.
// 627 element reader 0x419D9E reads the same, then u32 (+28) and the 6 byte structure of helper 0x49A2A3
// (u8, u8, u16, u16 at +32; the same helper PcAddNpc uses). Their meaning is not known; 0 is sent (patch list C18).
const int kPartyNpcElementKrTail = 10;
inline void append_party_npc_element(void* serializer) {
    void* w = writer_of(serializer);
    put32(w, 0);
    put8(w, 0);
    put8(w, 0);
    put16(w, 0);
    put16(w, 0);
}

// ---- stage 3 ------------------------------------------------------------------------------------------------------
namespace mission_detail {
inline uint32_t u16at(const uint8_t* p, int off) { uint16_t v; memcpy(&v, p + off, 2); return v; }
inline uint32_t u32at(const uint8_t* p, int off) { uint32_t v; memcpy(&v, p + off, 4); return v; }
}  // namespace mission_detail

// MrAccept 0x0D0A030F (C14): same six fields, other order.
//   580 writer 0x4292A0: u32 +20, u8 +24, f32 +28, u8 +32, u32 +36, u32 +40
//   627 reader 0x41FC44: u32 +20, u32 +40, u8 +32, u32 +36, f32 +28, u8 +24            (18 bytes both)
// The base writer the original calls first (0x733ED0) writes nothing. Returns the last write's result.
inline int mr_accept_write(const uint8_t* packet, void* serializer) {
    using namespace mission_detail;
    void* w = writer_of(serializer);
    put32(w, u32at(packet, 20));
    put32(w, u32at(packet, 40));
    put8(w, packet[32]);
    put32(w, u32at(packet, 36));
    put32(w, u32at(packet, 28));  // float bits
    return put8(w, packet[24]);
}

// Team member element (C10; McTeamChanged and MrMakeMission share the writer 0x494590). Element = 16 bytes of memory.
//   580: u32 +0, wstring +4, u8 +8, u16 +10, u8 +12                                           (12 bytes + string)
//   627 (reader 0x499662 / writer 0x499706, layout of the audit 90-audit\packets-1\corrected\McTeamChanged.md):
//        u32 +0, wstring +4, u8 +8, u16 +10, u16 +12, {u32, u32, u32, u16, u16} +16, u8 +32  (30 bytes + string)
// The 580 u8 at +12 goes to the 627 u16 at +12 (same member offset); the 16 byte block and the last u8 have no 580
// source: 0. (The JS prototype sent the 580 u8 as the LAST u8 and 0 as the u16; neither was verified live.)
const int kMissionMemberKrExtra = 18;
template <class WriteWide>
void* mission_member_write(void* serializer, const uint8_t* element, WriteWide write_wide) {
    using namespace mission_detail;
    put32(writer_of(serializer), u32at(element, 0));
    void* s = write_wide(serializer, element + 4);
    put8(writer_of(s), element[8]);
    put16(writer_of(s), u16at(element, 10));
    void* w = writer_of(serializer);
    put16(w, element[12]);
    put32(w, 0);
    put32(w, 0);
    put32(w, 0);
    put16(w, 0);
    put16(w, 0);
    put8(w, 0);
    return serializer;
}

// MrMakeMission 0x2268051F (C11): three more u32 (627 +180, +184, +188) after the member lists; meaning unknown: 0.
inline void append_make_mission(void* serializer) {
    void* w = writer_of(serializer);
    put32(w, 0);
    put32(w, 0);
    put32(w, 0);
}

// MrMakeMissionFail 0x3A5D069B (C12): after the shared body (u32 mission, u8 reason) 627 reads u32, u32, wstring
// (arguments of the reasons 8 / 9 / 10, which the 580 server never produces): 0, 0, empty string.
inline void append_make_mission_fail(void* serializer) {
    void* w = writer_of(serializer);
    put32(w, 0);
    put32(w, 0);
    put32(w, 0);  // wstring of length 0
}

// MrSuccess 0x114B0398 (C13): four more containers at the end (team keys, team scores, team members, team lists).
// The 580 object has none of them: four empty lists.
inline void append_mission_success(void* serializer) {
    void* w = writer_of(serializer);
    for (int i = 0; i < 4; i++) put32(w, 0);
}

// McObjectiveSuccess 0x41A60724 (C09): one more u32 (627 +48), the team the notice is for. The 627 client compares
// it with the key of the local player's team (the u32 of the {u32, u8} team entries of MrMakeMission / McTeamChanged,
// which the 580 server fills with the team number 1..16 = team object +8).
inline void append_objective_success(void* serializer, uint32_t team) { put32(writer_of(serializer), team); }

// McEvent 0x0A1D02B2 (B03): for type 4 (object +24) the 627 client writes 8 more bytes (its +72) after the common
// fields. The 580 reader 0x42A5F0 has no branch for type 4 and stops after the common fields, which is exactly where
// the 8 bytes start. The 580 object (0x48 bytes) has no member for them.
const uint8_t kMcEventTypeEatItem = 4;
const int kMcEventTypeOffset = 24;
inline bool mc_event_read_tail(void* serializer, const uint8_t* packet, uint64_t* value) {
    if (packet[kMcEventTypeOffset] != kMcEventTypeEatItem) return false;
    get_bytes(reader_of(serializer), value, 8);
    return true;
}
inline bool mc_event_write_tail(void* serializer, const uint8_t* packet, uint64_t value) {
    if (packet[kMcEventTypeOffset] != kMcEventTypeEatItem) return false;
    put_bytes(writer_of(serializer), &value, 8);
    return true;
}

}  // namespace gs
}  // namespace rc627
