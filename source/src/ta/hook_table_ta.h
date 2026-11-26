// rc627ta: every address this DLL touches in the 580 TrafficAgent.exe (ImageBase 0x400000, sha256 f2ca41b2...dbd6),
// with the bytes expected there. tools\check_hooks_agents.py parses the RC627_HOOK / RC627_EXPECT lines of this file
// and compares the bytes with the original and the import-patched TrafficAgent.exe; the DLL compares them with the
// loaded image before it patches.
//
// Every line below was read from the bytes of backup-original\Agent\Traffic\TrafficAgent.exe (capstone disassembly).
// The functions are the same framework code as RaceAgent's (instruction for instruction, only call targets differ:
// compared with RA 0x6954F0, 0x531970, 0x6751C0, 0x4F1830, 0x4F2000). Keep one macro per line: the checker is line
// based.
#pragma once
#include "agent.h"

namespace rc627 {
namespace ta {

// ---- connection context ------------------------------------------------------------------------------------------
// TCP connection serialization loop, thiscall(ecx=connection), no stack argument, plain ret (0x616FC0). Callers:
// 0x615B91 and 0x616ADC. The packet's write slot is reached through 0x40ED80 (call at 0x616C73).
RC627_HOOK(kSerializeLoop, 0x616B00, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xDC, 0x00, 0x00, 0x00)
RC627_EXPECT(kSerializeLoopWriteCall, 0x616C73, 0xE8, 0x08, 0x81, 0xDF, 0xFF)
RC627_EXPECT(kSerializeLoopEnd, 0x616FBD, 0x8B, 0xE5, 0x5D, 0xC3)
// ClientTcpCommunicator constructor 0x46C4A0 storing its vtable: mov dword ptr [eax], 0x696DA4
RC627_EXPECT(kClientConnCtorVtbl, 0x46C4B4, 0xC7, 0x00, 0xA4, 0x6D, 0x69, 0x00)
// ClientTcpCommunicator vtable 0x696DA4 slot 12 (onPacket 0x46C680); RTTI name .?AUClientTcpCommunicator@@
RC627_EXPECT(kClientConnOnPacketSlot, 0x696DD4, 0x80, 0xC6, 0x46, 0x00)

// ---- C17: PcAddNpc entry, 6 bytes before the nested job list -------------------------------------------------------
// entry writer, cdecl(archive, entry*) (only caller: PcAddNpc write 0x40BA60 at 0x40BAC4)
RC627_EXPECT(kNpcEntryWrite, 0x4095A0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x64, 0x8B, 0x45, 0x0C)
RC627_EXPECT(kNpcEntryCall, 0x40BAC4, 0xE8, 0xD7, 0xDA, 0xFF, 0xFF)
// inside the entry writer, after the u16 at entry+50: `call 0x409CB0` with (archive, entry+0x34). Target replaced.
RC627_EXPECT(kNpcJobListCall, 0x4096B7, 0xE8, 0xF4, 0x05, 0x00, 0x00)
// the arguments of that call: mov ecx,[ebp+0xC] / add ecx,0x34 / push ecx / mov edx,[ebp+8] / push edx
RC627_EXPECT(kNpcJobListArgs, 0x4096AC, 0x8B, 0x4D, 0x0C, 0x83, 0xC1, 0x34, 0x51, 0x8B, 0x55, 0x08, 0x52)
// job list writer, cdecl(archive, vector*) (second caller 0x409A5B is left alone)
RC627_EXPECT(kNpcJobListWrite, 0x409CB0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C, 0x8B, 0x45, 0x0C)

// ---- D06: the::DestinationItem, +u16 -------------------------------------------------------------------------------
// object writer, thiscall(ecx=object, archive) ret 4 (end 0x5F71FA: 8B E5 5D C2 04 00)
RC627_HOOK(kDestinationWrite, 0x5F70D0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x5C)
RC627_EXPECT(kDestinationEnd, 0x5F71FA, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// the::DestinationItem vtable 0x6A7EF4 slot 2: the only reference to the writer
RC627_EXPECT(kDestinationSlot, 0x6A7EFC, 0xD0, 0x70, 0x5F, 0x00)

// ---- receive loop: connection context and "length mismatch" resume (same code as GameServer 0x761AE0) ----------------
// transport receive loop, thiscall(ecx=connection), no stack argument, plain ret (end 0x61672C: 5E 8B E5 5D C3)
RC627_HOOK(kReceiveLoop, 0x615F40, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x90, 0x01, 0x00, 0x00)
RC627_EXPECT(kReceiveLoopEnd, 0x616728, 0x5E, 0x8B, 0xE5, 0x5D, 0xC3)
// tail of the mismatch branch: cmp [ebp-4],0 / jz +14h / mov eax,[ebp-4] / mov [ebp-134h],eax / mov ecx,[ebp-134h] /
// call 0x401290 (release) / jmp end. The first 6 bytes become `jmp stub / nop`.
RC627_EXPECT(kRecvMismatchTail, 0x616582, 0x83, 0x7D, 0xFC, 0x00, 0x74, 0x14, 0x8B, 0x45, 0xFC, 0x89, 0x85, 0xCC, 0xFE, 0xFF, 0xFF, 0x8B, 0x8D, 0xCC, 0xFE, 0xFF, 0xFF, 0xE8, 0xF4, 0xAC, 0xDE, 0xFF, 0xE9, 0x87, 0x01, 0x00, 0x00)
// end of the success path, where the stub continues: mov ecx,[ebp-184h] / call 0x6167D0 (arm the next header
// receive) / cmp [ebp-4],0 / jz
RC627_EXPECT(kRecvRearm, 0x616703, 0x8B, 0x8D, 0x7C, 0xFE, 0xFF, 0xFF, 0xE8, 0xC2, 0x00, 0x00, 0x00, 0x83, 0x7D, 0xFC, 0x00, 0x74, 0x14)
// what the success path does with a body buffer over 0x400 bytes (connection +0x8DC): cmp [eax+8DCh],0 / jz
RC627_EXPECT(kRecvBigBufferFree, 0x61665A, 0x83, 0xB8, 0xDC, 0x08, 0x00, 0x00, 0x00, 0x74, 0x2B)
// thunk `jmp [operator delete[]]` called there (call at 0x616676), cdecl(pointer)
RC627_EXPECT(kDeleteArray, 0x4C8F22, 0xFF, 0x25, 0xEC, 0x01, 0x69, 0x00)
// reference release, thiscall(ecx=object), plain ret: the target of the tail's call
RC627_EXPECT(kReleasePacket, 0x401290, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x89, 0x4D, 0xF4)

// ---- D06, receive side: the::DestinationItem reader, +u16 from game clients ----------------------------------------
// object reader, thiscall(ecx=object, archive) ret 4 (end 0x5F70C0: 8B E5 5D C2 04 00)
RC627_HOOK(kDestinationRead, 0x5F6F50, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x60)
RC627_EXPECT(kDestinationReadEnd, 0x5F70C0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// the::DestinationItem vtable slot 1: the only reference to the reader
RC627_EXPECT(kDestinationReadSlot, 0x6A7EF8, 0x50, 0x6F, 0x5F, 0x00)

// ---- ops: I08, I04 ---------------------------------------------------------------------------------------------------
// Win32FileHandle::Write 0x4D60D0: `jne +1 / int3` and `je +1 / int3` (not in write mode / WriteFile failed)
RC627_EXPECT(kFileWriteTrap1, 0x4D60EB, 0x75, 0x01, 0xCC)
RC627_EXPECT(kFileWriteTrap2, 0x4D6114, 0x74, 0x01, 0xCC)
// PrCenterHello handler 0x448180 (failure and success branch) and PcCenterTimeSync handler 0x448350:
// `call [0x6900C0]` = kernel32!SetSystemTime(SYSTEMTIME*)
RC627_EXPECT(kSetSystemTime1, 0x44822D, 0xFF, 0x15, 0xC0, 0x00, 0x69, 0x00)
RC627_EXPECT(kSetSystemTime2, 0x44825A, 0xFF, 0x15, 0xC0, 0x00, 0x69, 0x00)
RC627_EXPECT(kSetSystemTime3, 0x448366, 0xFF, 0x15, 0xC0, 0x00, 0x69, 0x00)

// ---- guard: G07, G08 (decode bounds of OcParamCar / OcParamMovCar) --------------------------------------------------
// OcParamMovCar read 0x4159A0, thiscall(object, archive) ret 4. Inside its record loop, after the slot index byte
// [ebp-2] = (b & 0x7F) - 1 is stored: `movzx edx, byte [ebp-2] / mov eax, [ebp-0x40]`, then `lea ecx, [eax+edx*4+0x4C]`
// (42 slots at +76; a second array of 42 x 12 bytes at +244). Detour: an index >= 42 ends the read.
RC627_EXPECT(kMovCarRead, 0x4159A0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x40, 0x89, 0x4D, 0xC0)
RC627_HOOK(kMovCarIndex, 0x415AEA, 0x0F, 0xB6, 0x55, 0xFE, 0x8B, 0x45, 0xC0)
RC627_EXPECT(kMovCarSlotAddress, 0x415AF1, 0x8D, 0x4C, 0x90, 0x4C)
// the function's exit (the loop's break target): mov esp,ebp / pop ebp / ret 4
RC627_EXPECT(kMovCarExit, 0x415B76, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// OcParamCar read 0x416170, thiscall(object, archive) ret 4. Run-length loop writing dwords at object+200+4*n with
// n = [ebp-4] and no limit (the next field is at +704: room for 126). Both stores start with
// `mov ecx, [ebp-4] / mov edx, [ebp-0x70]`. Detours: n >= 126 leaves the loop (0x416297, where the next field is read).
RC627_EXPECT(kCarRead, 0x416170, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x70, 0x89, 0x4D, 0x90)
RC627_HOOK(kCarRunZero, 0x41625B, 0x8B, 0x4D, 0xFC, 0x8B, 0x55, 0x90)
RC627_EXPECT(kCarRunZeroStore, 0x416261, 0xC7, 0x84, 0x8A, 0xC8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RC627_HOOK(kCarRunValue, 0x416279, 0x8B, 0x4D, 0xFC, 0x8B, 0x55, 0x90)
RC627_EXPECT(kCarRunValueStore, 0x416282, 0x89, 0x84, 0x8A, 0xC8, 0x00, 0x00, 0x00)
// after the loop: push 42 / mov edx, object / add edx, 0x2C0 (the 42 bytes at +704)
RC627_EXPECT(kCarRunExit, 0x416297, 0x6A, 0x2A, 0x8B, 0x55, 0x90, 0x81, 0xC2, 0xC0, 0x02, 0x00, 0x00)

// ---- server facts ----------------------------------------------------------------------------------------------------
const uintptr_t kClientConnVtbl = 0x696DA4;   // ClientTcpCommunicator
const uintptr_t kDestinationVtbl = 0x6A7EF4;  // the::DestinationItem

}  // namespace ta
}  // namespace rc627
