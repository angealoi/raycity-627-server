// rc627ca: every address this DLL touches in the 580 ChatAgent.exe (ImageBase 0x400000, sha256 0dcaffdb...6f1b),
// with the bytes expected there. tools\check_hooks_agents.py parses the RC627_HOOK / RC627_EXPECT lines and compares
// them with the original and the import-patched ChatAgent.exe; the DLL compares them with the loaded image before
// it patches. Read from backup-original\Agent\Chat\ChatAgent.exe (capstone). Keep one macro per line.
#pragma once
#include "../ta/agent.h"

namespace rc627 {
namespace ca {

// ---- connection context ------------------------------------------------------------------------------------------
// TCP connection serialization loop, thiscall(ecx=connection), no stack argument, plain ret (0x5A1690). Callers:
// 0x5A0261 and 0x5A11AC. The packet's write slot is reached through 0x40ABC0 (call at 0x5A1343).
RC627_HOOK(kSerializeLoop, 0x5A11D0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xDC, 0x00, 0x00, 0x00)
RC627_EXPECT(kSerializeLoopWriteCall, 0x5A1343, 0xE8, 0x78, 0x98, 0xE6, 0xFF)
RC627_EXPECT(kSerializeLoopEnd, 0x5A168D, 0x8B, 0xE5, 0x5D, 0xC3)
// ClientTcpCommunicator constructor storing its vtable: mov dword ptr [eax], 0x66715C
RC627_EXPECT(kClientConnCtorVtbl, 0x43D734, 0xC7, 0x00, 0x5C, 0x71, 0x66, 0x00)
// ClientTcpCommunicator vtable 0x66715C slot 12 (onPacket 0x43D9A0); RTTI name .?AUClientTcpCommunicator@@
RC627_EXPECT(kClientConnOnPacketSlot, 0x66718C, 0xA0, 0xD9, 0x43, 0x00)

// ---- D06: the::DestinationItem, +u16 -------------------------------------------------------------------------------
// object writer, thiscall(ecx=object, archive) ret 4 (end 0x58120A: 8B E5 5D C2 04 00)
RC627_HOOK(kDestinationWrite, 0x5810E0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x5C)
RC627_EXPECT(kDestinationEnd, 0x58120A, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// the::DestinationItem vtable 0x6727D4 slot 2: the only reference to the writer
RC627_EXPECT(kDestinationSlot, 0x6727DC, 0xE0, 0x10, 0x58, 0x00)

// ---- receive loop: connection context and "length mismatch" resume (same code as GameServer 0x761AE0) ----------------
// transport receive loop, thiscall(ecx=connection), no stack argument, plain ret (end 0x5A0DFC: 5E 8B E5 5D C3)
RC627_HOOK(kReceiveLoop, 0x5A0610, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x90, 0x01, 0x00, 0x00)
RC627_EXPECT(kReceiveLoopEnd, 0x5A0DF8, 0x5E, 0x8B, 0xE5, 0x5D, 0xC3)
// tail of the mismatch branch: cmp [ebp-4],0 / jz +14h / mov eax,[ebp-4] / mov [ebp-134h],eax / mov ecx,[ebp-134h] /
// call 0x401230 (release) / jmp end. The first 6 bytes become `jmp stub / nop`.
RC627_EXPECT(kRecvMismatchTail, 0x5A0C52, 0x83, 0x7D, 0xFC, 0x00, 0x74, 0x14, 0x8B, 0x45, 0xFC, 0x89, 0x85, 0xCC, 0xFE, 0xFF, 0xFF, 0x8B, 0x8D, 0xCC, 0xFE, 0xFF, 0xFF, 0xE8, 0xC4, 0x05, 0xE6, 0xFF, 0xE9, 0x87, 0x01, 0x00, 0x00)
// end of the success path, where the stub continues: mov ecx,[ebp-184h] / call 0x5A0EA0 (arm the next header
// receive) / cmp [ebp-4],0 / jz
RC627_EXPECT(kRecvRearm, 0x5A0DD3, 0x8B, 0x8D, 0x7C, 0xFE, 0xFF, 0xFF, 0xE8, 0xC2, 0x00, 0x00, 0x00, 0x83, 0x7D, 0xFC, 0x00, 0x74, 0x14)
// what the success path does with a body buffer over 0x400 bytes (connection +0x8DC): cmp [eax+8DCh],0 / jz
RC627_EXPECT(kRecvBigBufferFree, 0x5A0D2A, 0x83, 0xB8, 0xDC, 0x08, 0x00, 0x00, 0x00, 0x74, 0x2B)
// thunk `jmp [operator delete[]]` called there (call at 0x5A0D46), cdecl(pointer)
RC627_EXPECT(kDeleteArray, 0x45756C, 0xFF, 0x25, 0x88, 0x21, 0x66, 0x00)
// reference release, thiscall(ecx=object), plain ret: the target of the tail's call
RC627_EXPECT(kReleasePacket, 0x401230, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x89, 0x4D, 0xF4)

// ---- D06, receive side: the::DestinationItem reader, +u16 from game clients ----------------------------------------
// object reader, thiscall(ecx=object, archive) ret 4 (end 0x5810D0: 8B E5 5D C2 04 00)
RC627_HOOK(kDestinationRead, 0x580F60, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x60)
RC627_EXPECT(kDestinationReadEnd, 0x5810D0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// the::DestinationItem vtable slot 1: the only reference to the reader
RC627_EXPECT(kDestinationReadSlot, 0x6727D8, 0x60, 0x0F, 0x58, 0x00)

// ---- ops: I08, I03 ---------------------------------------------------------------------------------------------------
// Win32FileHandle::Write 0x463E00: `jne +1 / int3` and `je +1 / int3` (not in write mode / WriteFile failed)
RC627_EXPECT(kFileWriteTrap1, 0x463E1B, 0x75, 0x01, 0xCC)
RC627_EXPECT(kFileWriteTrap2, 0x463E44, 0x74, 0x01, 0xCC)
// PrCenterHello handler 0x433A60 (failure and success branch) and PcCenterTimeSync handler 0x433C30:
// `call [0x662040]` = kernel32!SetSystemTime(SYSTEMTIME*)
RC627_EXPECT(kSetSystemTime1, 0x433B0D, 0xFF, 0x15, 0x40, 0x20, 0x66, 0x00)
RC627_EXPECT(kSetSystemTime2, 0x433B3A, 0xFF, 0x15, 0x40, 0x20, 0x66, 0x00)
RC627_EXPECT(kSetSystemTime3, 0x433C46, 0xFF, 0x15, 0x40, 0x20, 0x66, 0x00)

// ---- server facts ----------------------------------------------------------------------------------------------------
const uintptr_t kClientConnVtbl = 0x66715C;   // ClientTcpCommunicator
const uintptr_t kDestinationVtbl = 0x6727D4;  // the::DestinationItem

}  // namespace ca
}  // namespace rc627
