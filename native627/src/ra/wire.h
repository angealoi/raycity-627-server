// rc627ra: the parts of the RaceAgent wire adapters that only touch archive objects. They take the archive as an
// argument, so tests\ra_tests.cpp can drive them with a fake archive (and with the real 580 writer code copied out of
// the EXE) and no server process. Win32-free.
//
// RaceAgent archive layout (read from the writers 0x4CBBC0 / 0x510CB0 / 0x428C50, same framework as GameServer):
//   archive +16 -> stream { vtable: +28 u8, +32 u16, +36 u32, +40 bytes }   (thiscall(value), callee pops)
#pragma once
#include <cstddef>
#include <cstdint>

#include "../codec/race_codec.h"

namespace rc627 {
namespace ra {

// ---- server facts (580 RaceAgent.exe) ----------------------------------------------------------------------------
const uintptr_t kClientConnVtbl = 0x7908A4;   // ClientTcpCommunicator (constructor 0x416E20, destructor 0x417380)
const uintptr_t kMatchFeeVtbl = 0x791568;     // PqNotifyMatchFee
const uintptr_t kDestinationVtbl = 0x7AD9A4;  // the::DestinationItem

// A TCP connection object whose bytes go to a game client. Everything else (the Center link, any other
// communicator class) keeps the 580 format.
inline bool is_client(const void* conn) { return conn && *(const uintptr_t*)conn == kClientConnVtbl; }

// ---- writer access ---------------------------------------------------------------------------------------------
typedef int(__fastcall* PutFn)(void* writer, void* edx_unused, uint32_t value);

inline void* writer_of(void* archive) { return *(void**)((uint8_t*)archive + 16); }
inline void** vtable_of(void* object) { return *(void***)object; }
inline int put8(void* writer, uint32_t v) { return ((PutFn)vtable_of(writer)[7])(writer, nullptr, v & 0xFF); }
inline int put16(void* writer, uint32_t v) { return ((PutFn)vtable_of(writer)[8])(writer, nullptr, v & 0xFFFF); }
inline int put32(void* writer, uint32_t v) { return ((PutFn)vtable_of(writer)[9])(writer, nullptr, v); }

// ---- reader access (packet read slots: archive +16 -> stream { vtable: +8 u8, +12 u16, +16 u32 }, value by pointer) ----
typedef int(__fastcall* GetFn)(void* reader, void* edx_unused, void* out);
inline int get8(void* reader, uint8_t* out) { return ((GetFn)vtable_of(reader)[2])(reader, nullptr, out); }
inline int get32(void* reader, uint32_t* out) { return ((GetFn)vtable_of(reader)[4])(reader, nullptr, out); }
inline int get16(void* reader, uint16_t* out) { return ((GetFn)vtable_of(reader)[3])(reader, nullptr, out); }
// vtable +24: "can n more bytes be read" (thiscall(n) ret 4, result in al); the fixed-width readers do not test
typedef char(__fastcall* CanReadFn)(void* reader, void* edx_unused, int bytes);
inline bool can_read(void* reader, int bytes) { return ((CanReadFn)vtable_of(reader)[6])(reader, nullptr, bytes) != 0; }

// ---- C19: result record -------------------------------------------------------------------------------------------
// 627 reads one more u16 after the record's last u32 (+64): the display rank the 580 server already keeps at +40.
inline uint16_t record_display_rank(const void* record) {
    return *(const uint16_t*)((const uint8_t*)record + codec::race::kRecordDisplayRankOffset);
}
inline void append_result_record(void* archive, const void* record) {
    put16(writer_of(archive), record_display_rank(record));
}

// ---- C20: match member --------------------------------------------------------------------------------------------
// 627 reads u32 x4 between the member's third string and the conditional tail. Meaning unknown: zeros.
inline void insert_member_extra(void* archive) {
    void* w = writer_of(archive);
    for (int i = 0; i < codec::race::kMemberExtraCount; i++) put32(w, 0);
}

// ---- C21: PqNotifyMatchFee ----------------------------------------------------------------------------------------
// 627 reads one more u8 at the end. 0 = the client shows the fee confirmation (580 behaviour).
inline void append_match_fee(void* archive) { put8(writer_of(archive), codec::race::kMatchFeeAutoAccept); }

// ---- C16: PcAddNpc entry ------------------------------------------------------------------------------------------
// 627 reads u8,u8,u16,u16 after the u16 at entry+50 and before the job list. Same rule as rc627gs (npc627-server.js):
// kinds 1..13 carry (0,0,1,255), everything else zeros.
const int kNpcEntryJobList = 0x34;  // the job list vector lives at entry+0x34
const int kNpcEntryKind = 48;       // u8
inline void insert_npc_state(void* archive, uint8_t kind) {
    const bool legacy = codec::race::npc_uses_legacy_level(kind);
    void* w = writer_of(archive);
    put8(w, 0);
    put8(w, 0);
    put16(w, legacy ? 1u : 0u);
    put16(w, legacy ? 255u : 0u);
}

// ---- D05: the::DestinationItem ------------------------------------------------------------------------------------
// 627 reads one more u16 at the end (+72 in its object). Meaning unknown: 0.
inline void append_destination(void* archive) { put16(writer_of(archive), 0); }

// ---- hook bodies ---------------------------------------------------------------------------------------------------
// The DLL's hooks (h_race.cpp) and the tests call these same functions; `original` runs the 580 code. `to_client`
// is the connection decision (ctx.cpp). Each returns what the 580 code returned and reports whether it converted.
template <class Call>
void* result_record_write(void* archive, const void* record, bool to_client, bool* converted, Call original) {
    void* result = original();  // the 580 record first, then the value 627 reads last
    *converted = to_client;
    if (to_client) append_result_record(archive, record);
    return result;
}

// Stands in for the conditional tail writer at its only call site, i.e. right after the member's third string.
template <class Call>
void* member_tail_write(void* archive, bool to_client, bool* converted, Call original) {
    *converted = to_client;
    if (to_client) insert_member_extra(archive);
    return original();
}

template <class Call>
int match_fee_write(const void* packet, void* archive, bool to_client, bool* converted, Call original) {
    const int result = original();
    *converted = to_client && *(const uintptr_t*)packet == kMatchFeeVtbl;
    if (*converted) append_match_fee(archive);
    return result;
}

// Stands in for the job list writer at the call site inside the PcAddNpc entry writer; `list` is entry+0x34.
template <class Call>
void* npc_joblist_write(void* archive, const void* list, bool to_client, bool* converted, Call original) {
    *converted = to_client;
    if (to_client) insert_npc_state(archive, ((const uint8_t*)list - kNpcEntryJobList)[kNpcEntryKind]);
    return original();
}

template <class Call>
int destination_write(const void* object, void* archive, bool to_client, bool* converted, Call original) {
    const int result = original();
    *converted = to_client && *(const uintptr_t*)object == kDestinationVtbl;
    if (*converted) append_destination(archive);
    return result;
}

// Receive side of the::DestinationItem (0.4.0): a 627 client sends the trailing u16 too. After the 580 reader, for a
// game client and the class's own vtable, the u16 is taken off the stream when it is there (a 580-shaped body is left
// alone). The value is not stored: the 580 object has no member for it.
const int kDestinationTailBytes = 2;
template <class Call>
int destination_read(const void* object, void* archive, bool from_client, bool* converted, Call original) {
    const int result = original();
    *converted = false;
    if (from_client && *(const uintptr_t*)object == kDestinationVtbl) {
        void* reader = writer_of(archive);
        if (can_read(reader, kDestinationTailBytes)) {
            uint16_t tail = 0;
            get16(reader, &tail);
            *converted = true;
        }
    }
    return result;
}

}  // namespace ra
}  // namespace rc627
