// rc627aa: the sites of the 580 AuctionAgent.exe (ImageBase 0x400000) that the 0.5.0 additions touch: connection
// context, the::DestinationItem (patch list D06, AA row) and the receive loop's "length mismatch" tail. The older
// patches of rc627aa keep their addresses in dllmain.cpp. Every line was read from the bytes of
// backup-original\Agent\Auction\AuctionAgent.exe (capstone); the functions are the same framework code as
// TrafficAgent's (instruction for instruction: serialization loop 0x616B00, receive loop 0x615F40, DestinationItem
// reader / writer 0x5F6F50 / 0x5F70D0). Checked against the EXE file by tests\gs_tests_aa.cpp (aa_agent_sites).
#pragma once
#include "../ta/agent.h"

namespace rc627 {
namespace aa {

// ---- connection context ------------------------------------------------------------------------------------------
// TCP connection serialization loop, thiscall(ecx=connection), no stack argument, plain ret (0x5DB280). The packet's
// write slot is reached through 0x432E10 (call at 0x5DAF33).
RC627_HOOK(kSerializeLoop, 0x5DADC0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xDC, 0x00, 0x00, 0x00)
RC627_EXPECT(kSerializeLoopWriteCall, 0x5DAF33, 0xE8, 0xD8, 0x7E, 0xE5, 0xFF)
RC627_EXPECT(kSerializeLoopEnd, 0x5DB27D, 0x8B, 0xE5, 0x5D, 0xC3)
// ClientTcpCommunicator constructor 0x40AE40 storing its vtable: mov dword ptr [eax], 0x69D81C
RC627_EXPECT(kClientConnCtorVtbl, 0x40AE54, 0xC7, 0x00, 0x1C, 0xD8, 0x69, 0x00)
// ClientTcpCommunicator vtable 0x69D81C slot 12 (onPacket 0x40AFA0); RTTI name .?AUClientTcpCommunicator@@
RC627_EXPECT(kClientConnOnPacketSlot, 0x69D84C, 0xA0, 0xAF, 0x40, 0x00)

// ---- D06: the::DestinationItem, +u16 (written to and read from game clients) ----------------------------------------
// object writer, thiscall(ecx=object, archive) ret 4 (end 0x5BAFEA: 8B E5 5D C2 04 00)
RC627_HOOK(kDestinationWrite, 0x5BAEC0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x5C)
RC627_EXPECT(kDestinationEnd, 0x5BAFEA, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// the::DestinationItem vtable 0x6AE6C4 slot 2: the only reference to the writer
RC627_EXPECT(kDestinationSlot, 0x6AE6CC, 0xC0, 0xAE, 0x5B, 0x00)
// object reader, thiscall(ecx=object, archive) ret 4 (end 0x5BAEB0: 8B E5 5D C2 04 00); slot 1 is its only reference
RC627_HOOK(kDestinationRead, 0x5BAD40, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x60)
RC627_EXPECT(kDestinationReadEnd, 0x5BAEB0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
RC627_EXPECT(kDestinationReadSlot, 0x6AE6C8, 0x40, 0xAD, 0x5B, 0x00)

// ---- receive loop: connection context and "length mismatch" resume (same code as GameServer 0x761AE0) ----------------
// transport receive loop, thiscall(ecx=connection), no stack argument, plain ret (end 0x5DA9EC: 5E 8B E5 5D C3)
RC627_HOOK(kReceiveLoop, 0x5DA200, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x90, 0x01, 0x00, 0x00)
RC627_EXPECT(kReceiveLoopEnd, 0x5DA9E8, 0x5E, 0x8B, 0xE5, 0x5D, 0xC3)
// tail of the mismatch branch: cmp [ebp-4],0 / jz +14h / mov eax,[ebp-4] / mov [ebp-134h],eax / mov ecx,[ebp-134h] /
// call 0x401130 (release) / jmp end. The first 6 bytes become `jmp stub / nop`.
RC627_EXPECT(kRecvMismatchTail, 0x5DA842, 0x83, 0x7D, 0xFC, 0x00, 0x74, 0x14, 0x8B, 0x45, 0xFC, 0x89, 0x85, 0xCC, 0xFE, 0xFF, 0xFF, 0x8B, 0x8D, 0xCC, 0xFE, 0xFF, 0xFF, 0xE8, 0xD4, 0x68, 0xE2, 0xFF, 0xE9, 0x87, 0x01, 0x00, 0x00)
// end of the success path, where the stub continues: mov ecx,[ebp-184h] / call 0x5DAA90 (arm the next header
// receive) / cmp [ebp-4],0 / jz
RC627_EXPECT(kRecvRearm, 0x5DA9C3, 0x8B, 0x8D, 0x7C, 0xFE, 0xFF, 0xFF, 0xE8, 0xC2, 0x00, 0x00, 0x00, 0x83, 0x7D, 0xFC, 0x00, 0x74, 0x14)
// what the success path does with a body buffer over 0x400 bytes (connection +0x8DC): cmp [eax+8DCh],0 / jz
RC627_EXPECT(kRecvBigBufferFree, 0x5DA91A, 0x83, 0xB8, 0xDC, 0x08, 0x00, 0x00, 0x00, 0x74, 0x2B)
// thunk `jmp [operator delete[]]` called there (call at 0x5DA936), cdecl(pointer)
RC627_EXPECT(kDeleteArray, 0x4901D4, 0xFF, 0x25, 0xAC, 0xB1, 0x69, 0x00)
// reference release, thiscall(ecx=object), plain ret: the target of the tail's call
RC627_EXPECT(kReleasePacket, 0x401130, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x89, 0x4D, 0xF4)

// ---- server facts ----------------------------------------------------------------------------------------------------
const uintptr_t kClientConnVtbl = 0x69D81C;   // ClientTcpCommunicator
const uintptr_t kDestinationVtbl = 0x6AE6C4;  // the::DestinationItem

}  // namespace aa
}  // namespace rc627
