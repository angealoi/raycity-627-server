// rc627gs area "quest": serializer-level pieces (Win32-free, unit tested in tests\gs_tests_quest.cpp).
#pragma once
#include "wire.h"

namespace rc627 {
namespace gs {

// the::DestinationItem (typeid 0x2FF70611; carried by quest/mission objective parameters and PcCTZInfo).
// 580 writer 0x775A30: u32 id, f32 x3, f32 x3, wstring, u8, u16, u8 n, 12*n bytes, u32, vector<u32>.
// 627 reader 0xE5126D reads the same and then one more u16 (object +72, added in 594). No reader of +72 was found in
// the 627 client and its own constructors leave it unset, so the value sent is 0 (patch list D03).
const int kDestinationItemKrTail = 2;
inline void append_destination_item(void* serializer) { put16(writer_of(serializer), 0); }

// Receive side: a 627 client sends that u16 too, wherever an object slot of a client packet carries a
// DestinationItem. The 580 reader 0x7758B0 stops before it, which ends in "length mismatch". After the 580 reader
// the u16 is taken off the stream when it is there (the stream's own test, vtable +24 = 0x744040 thiscall(n) -> al;
// a 580-shaped body is left alone) and dropped: the 580 object has no member for it.
const uintptr_t kDestinationItemVtbl = 0x910024;
typedef char(__fastcall* CanReadFn)(void* reader, void* edx_unused, int bytes);
inline bool can_read(void* reader, int bytes) { return ((CanReadFn)vtable_of(reader)[6])(reader, nullptr, bytes) != 0; }
inline void get16(void* reader, uint16_t* out) { ((GetFn)vtable_of(reader)[3])(reader, nullptr, out); }
// `object_vtbl` = first dword of the object after the 580 reader ran; true when the tail was consumed
inline bool read_destination_item_tail(void* serializer, bool from_client, uintptr_t object_vtbl) {
    if (!from_client || object_vtbl != kDestinationItemVtbl) return false;
    void* reader = reader_of(serializer);
    if (!can_read(reader, kDestinationItemKrTail)) return false;
    uint16_t tail = 0;
    get16(reader, &tail);
    return true;
}

}  // namespace gs
}  // namespace rc627
