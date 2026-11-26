// rc627gs area "misc": serializer-level pieces (Win32-free, unit tested in tests\gs_tests_run.cpp).
#pragma once
#include "wire.h"
#include "wire_car.h"

namespace rc627 {
namespace gs {

// PqNotifyMatchFee 0x350D0637, client -> GS reply (patch list B14). 580 reader 0x40B3A0: u32 x5, FEEINFO, u32 (+56).
// The 627 writer 0x4D7051 adds one u8 (+60: 1 for the "Saver" matches) at the very end. The 580 object (0x3C bytes)
// has no member for it and the handler 0x5AE020 has no use for it: read and dropped.
template <class Original>
int match_fee_read(void* serializer, uint8_t* saver_flag, Original original) {
    const int result = original();
    uint8_t local = 0;
    get8(reader_of(serializer), saver_flag ? saver_flag : &local);
    return result;
}

// ---- classes the 627 client cannot decode (F02) ------------------------------------------------------------------
// A packet of a class that is missing from the 627 registry makes the client raise 0xE0001101 and drop the TCP
// connection. Such a packet is taken out where it would enter the send queue of a client connection.
//   push     0x762DF0  thiscall(ecx=connection, packet) retn 4 -> al; takes over the reference passed in
//   release  0x401CE0  thiscall(ecx=packet)
struct QueuePushFns {
    char(__fastcall* push)(void* conn, void* edx_unused, void* packet);
    int(__fastcall* release)(void* packet, void* edx_unused);
};
inline bool class_in(uintptr_t vtable, const uintptr_t* blocked, int count) {
    for (int i = 0; i < count; i++)
        if (blocked[i] == vtable) return true;
    return false;
}
// Returns what the push returns; for a blocked packet 0 ("nothing to start"), after releasing the reference the
// push would have taken over. *blocked_out tells which happened.
inline char queue_push_filtered(void* conn, void* packet, bool conn_is_client, const uintptr_t* blocked, int count,
                                const QueuePushFns& fns, bool* blocked_out) {
    const bool block = conn_is_client && packet && class_in(*(const uintptr_t*)packet, blocked, count);
    if (blocked_out) *blocked_out = block;
    if (!block) return fns.push(conn, nullptr, packet);
    fns.release(packet, nullptr);
    return 0;
}

}  // namespace gs
}  // namespace rc627
