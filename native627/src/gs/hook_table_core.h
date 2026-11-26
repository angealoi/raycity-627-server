// rc627gs hook table, area "core": connection context (ctx.cpp) and server functions that more than one area calls.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// ---- connection context (login627-server.js registerConnection) -------------------------------------------------
// transport receive loop, thiscall(ecx=connection) retn
RC627_HOOK(kRecvWrap, 0x761AE0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x90, 0x01, 0x00, 0x00)
// transport send loop, thiscall(ecx=connection) retn
RC627_HOOK(kSendWrap, 0x7626A0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xDC, 0x00, 0x00, 0x00)
// ClientTcpCommunicator vtable slot 11 (session end) and the destructor
RC627_HOOK(kSessionEnd, 0x551930, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xA0, 0x04, 0x00, 0x00)
RC627_HOOK(kConnDtor, 0x550670, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xF4, 0x01, 0x00, 0x00)

// ---- shared server functions ---------------------------------------------------------------------------------------
// enqueue to connection [GS.send], thiscall(ecx=connection, packet) retn 4: consumes one reference of the packet
RC627_EXPECT(kEnqueue, 0x7625A0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x20, 0x89, 0x4D)
// release a reference [GS.release], thiscall(ecx=packet)
RC627_EXPECT(kReleasePacket, 0x401CE0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x89, 0x4D)

}  // namespace gs
}  // namespace rc627
