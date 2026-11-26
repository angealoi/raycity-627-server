// rc627 agents (ta / ma / ca): the parts of the wire adapters that only touch archive objects. They take the archive
// as an argument, so tests\ta_tests.cpp can drive them with a fake archive and no server process. Win32-free.
//
// Archive layout (same network framework in every 580 server EXE; read in TrafficAgent.exe from the NPC entry
// writer 0x4095A0: `mov edx,[ecx+0x10] ... mov eax,[edx+0x20] / call eax` writes a u16):
//   archive +16 -> stream { vtable: +28 u8, +32 u16, +36 u32 }   (thiscall(value), callee pops)
#pragma once
#include <cstddef>
#include <cstdint>

#include "../codec/traffic_codec.h"

namespace rc627 {
namespace agent {

typedef int(__fastcall* PutFn)(void* writer, void* edx_unused, uint32_t value);

inline void* writer_of(void* archive) { return *(void**)((uint8_t*)archive + 16); }
inline void** vtable_of(void* object) { return *(void***)object; }
inline int put8(void* writer, uint32_t v) { return ((PutFn)vtable_of(writer)[7])(writer, nullptr, v & 0xFF); }
inline int put16(void* writer, uint32_t v) { return ((PutFn)vtable_of(writer)[8])(writer, nullptr, v & 0xFFFF); }
inline int put32(void* writer, uint32_t v) { return ((PutFn)vtable_of(writer)[9])(writer, nullptr, v); }

// ---- reader access (packet read slots: archive +16 -> stream { vtable: +8 u8, +12 u16, +16 u32, +24 can read n }) ------
// The stream's readers copy and advance without a bounds test; `can read` (thiscall(n) ret 4, result in al) is the
// test the server's own length-prefixed readers make first. Same class in every 580 server EXE (GameServer vtable
// 0x9060D0: 0x743FA0 u16, 0x744040 can read; the same bytes are in the four agents).
typedef void*(__fastcall* GetFn)(void* reader, void* edx_unused, void* out);
typedef char(__fastcall* CanReadFn)(void* reader, void* edx_unused, int bytes);
inline bool can_read(void* reader, int bytes) { return ((CanReadFn)vtable_of(reader)[6])(reader, nullptr, bytes) != 0; }
inline void get16(void* reader, uint16_t* out) { ((GetFn)vtable_of(reader)[3])(reader, nullptr, out); }

// A TCP connection object whose bytes go to a game client: its first dword is the module's ClientTcpCommunicator
// vtable. Everything else (the Center link, any other communicator class) keeps the 580 format.
inline bool is_client(const void* conn, uintptr_t client_vtbl) {
    return conn && *(const uintptr_t*)conn == client_vtbl;
}

// ---- D06: the::DestinationItem -------------------------------------------------------------------------------------
// 627 reads one more u16 at the end. `original` runs the 580 writer; converted only for the class's own vtable (a
// derived class with its own tail must not get the value in the middle of its body).
template <class Call>
int destination_write(const void* object, void* archive, bool to_client, uintptr_t destination_vtbl, bool* converted,
                      Call original) {
    const int result = original();
    *converted = to_client && *(const uintptr_t*)object == destination_vtbl;
    if (*converted) put16(writer_of(archive), codec::traffic::kDestinationTail);
    return result;
}

// The receive side of the same class: a 627 client sends the u16 too (object slots of chat / relay packets may carry a
// DestinationItem), and a reader that leaves it in the body ends in "length mismatch". `original` runs the 580
// reader; then, for a client connection and the class's own vtable, the u16 is taken off the stream when it is there
// (a body without it, i.e. the 580 layout, is left alone). The value is not stored: the 580 object has no member.
const int kDestinationTailBytes = 2;
template <class Call>
int destination_read(const void* object, void* archive, bool from_client, uintptr_t destination_vtbl, bool* converted,
                     Call original) {
    const int result = original();
    *converted = false;
    if (from_client && *(const uintptr_t*)object == destination_vtbl) {
        void* reader = writer_of(archive);
        if (can_read(reader, kDestinationTailBytes)) {
            uint16_t tail = 0;
            get16(reader, &tail);
            *converted = true;
        }
    }
    return result;
}

// ---- C17: PcAddNpc entry (TrafficAgent) ----------------------------------------------------------------------------
// 627 reads u8,u8,u16,u16 after the u16 at entry+50 and before the job list. The hook stands in for the job list
// writer at its call site inside the entry writer; `list` is entry+0x34, the kind byte is entry+48.
const int kNpcEntryJobList = 0x34;
const int kNpcEntryKind = 48;
inline uint8_t npc_kind_of_list(const void* list) { return ((const uint8_t*)list - kNpcEntryJobList)[kNpcEntryKind]; }
inline void insert_npc_state(void* archive, uint8_t kind) {
    uint8_t s[codec::traffic::kNpcStateSize];
    codec::traffic::npc_state(kind, s);
    void* w = writer_of(archive);
    put8(w, s[0]);
    put8(w, s[1]);
    put16(w, (uint32_t)s[2] | ((uint32_t)s[3] << 8));
    put16(w, (uint32_t)s[4] | ((uint32_t)s[5] << 8));
}
template <class Call>
void* npc_joblist_write(void* archive, const void* list, bool to_client, bool* converted, Call original) {
    *converted = to_client;
    if (to_client) insert_npc_state(archive, npc_kind_of_list(list));
    return original();
}

}  // namespace agent
}  // namespace rc627
