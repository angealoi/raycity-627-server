// rc627gs area "recv": what happens to a received packet whose reader did not consume exactly its body
// ("length mismatch"). Win32-free; the server's functions come in as pointers so tests can drive it with a fake
// stack frame (tests\gs_tests_recv.cpp).
//
// 580 behaviour (receive loop 0x761AE0, branch 0x761FF4..0x76213C): log `packet[..] length mismatch`, destroy the
// stream, release the packet, return. The next header receive (0x762370) is NOT armed and the connection is not
// closed, so the session never receives again; a body buffer over 0x400 bytes (connection +0x8DC) is also left
// allocated. The DLL enters at 0x762122, i.e. after the server's own log line and stream clean-up, with ebp still
// the frame of 0x761AE0, and for client connections turns the branch into "drop this packet, keep receiving":
//   1. release the packet ([ebp-4]) and clear the slot, so the shared function tail does not release it again
//   2. free the big body buffer as the success path does (0x7621FA..0x76222D)
//   3. continue at 0x7622A3: arm the next header receive, return
// The wrap key (+2284) has already advanced before the decode, so the next frame decodes normally.
// Server-to-server connections keep the original behaviour (a mismatch there is a defect that should stay visible).
#pragma once
#include <cstdint>
#include <cstring>

namespace rc627 {
namespace gs {

// frame of 0x761AE0 (offsets from ebp) and the connection field it uses
const int kRecvFramePacket = -4;       // decoded packet object or null
const int kRecvFrameBody = -8;         // body buffer: u32 opcode, then the packet body
const int kRecvFrameLength = -0xC;     // number of bytes in the body buffer (opcode included)
const int kRecvFrameConn = -0x184;     // the connection (this)
const int kConnBigBodyBuffer = 0x8DC;  // heap buffer for bodies over 0x400 bytes, or null

struct RecvMismatchFns {
    bool (*resume_for)(void* conn);                      // true: this connection keeps receiving
    int(__fastcall* release)(void* packet, void* edx);   // 0x401CE0
    void(__cdecl* free_buffer)(void* buffer);            // 0x733162
};

struct RecvMismatch {
    void* conn = nullptr;
    uint32_t opcode = 0;
    uint32_t length = 0;
    bool resumed = false;
    bool freed_big_buffer = false;
};

template <class T>
inline T& frame_slot(uint8_t* frame, int offset) { return *(T*)(frame + offset); }

// Returns what was done; `resumed` tells the stub whether to continue at the re-arm point (true) or to run the
// original tail (false, nothing was changed).
inline RecvMismatch recv_mismatch(uint8_t* frame, const RecvMismatchFns& fns) {
    RecvMismatch m;
    m.conn = frame_slot<void*>(frame, kRecvFrameConn);
    m.length = frame_slot<uint32_t>(frame, kRecvFrameLength);
    const uint8_t* body = frame_slot<const uint8_t*>(frame, kRecvFrameBody);
    if (body && m.length >= 4) memcpy(&m.opcode, body, 4);
    if (!m.conn || !fns.resume_for(m.conn)) return m;
    void*& packet = frame_slot<void*>(frame, kRecvFramePacket);
    if (packet) {
        fns.release(packet, nullptr);
        packet = nullptr;
    }
    void*& big = *(void**)((uint8_t*)m.conn + kConnBigBodyBuffer);
    if (big) {
        fns.free_buffer(big);
        big = nullptr;
        m.freed_big_buffer = true;
    }
    m.resumed = true;
    return m;
}

}  // namespace gs
}  // namespace rc627
