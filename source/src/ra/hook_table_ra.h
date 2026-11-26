// rc627ra: every address this DLL touches in the 580 RaceAgent.exe (ImageBase 0x400000, sha256 80906b3b...c410),
// with the bytes expected there. tools\check_hooks_ra.py parses the RC627_HOOK / RC627_EXPECT lines of this file and
// compares the bytes with the original RaceAgent.exe; the DLL compares them with the loaded image before it patches.
//
//   RC627_HOOK(id, address, bytes...)    5+ byte detour: `bytes` is the displaced prologue (whole instructions,
//                                        position independent)
//   RC627_EXPECT(id, address, bytes...)  code/data that is checked, called, or patched in place (call_replace)
//
// Every line below was read from the bytes of backup-original\Agent\Race\RaceAgent.exe (capstone disassembly), the
// calling conventions from the function ends (ret / ret 4) and from how ecx is used. Keep one macro per line: the
// checker is line based.
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace ra {

struct Site {
    const char* name;
    uintptr_t addr;
    size_t len;
    const uint8_t* bytes;
};

#define RC627_HOOK(id, address, ...)                                \
    static const uint8_t id##_bytes[] = {__VA_ARGS__};              \
    static const Site id = {#id, (uintptr_t)(address), sizeof(id##_bytes), id##_bytes};
#define RC627_EXPECT(id, address, ...) RC627_HOOK(id, address, __VA_ARGS__)

// ---- connection context ------------------------------------------------------------------------------------------
// TCP connection serialization loop (frame builder), thiscall(ecx=connection), no stack argument, plain ret
// (end 0x6959AD: 8B E5 5D C3). Callers: 0x694581 and 0x6954CC (inside the queue-send 0x6953F0). The packet's write
// slot is reached from inside it through 0x4295C0 (call at 0x695663).
RC627_HOOK(kSerializeLoop, 0x6954F0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xDC, 0x00, 0x00, 0x00)
// that call: `call 0x4295C0` inside the loop. Checked only (a build with another loop layout is refused).
RC627_EXPECT(kSerializeLoopWriteCall, 0x695663, 0xE8, 0x58, 0x3F, 0xD9, 0xFF)
// ClientTcpCommunicator constructor 0x416E20 storing its vtable: mov dword ptr [eax], 0x7908A4
RC627_EXPECT(kClientConnCtorVtbl, 0x416E40, 0xC7, 0x00, 0xA4, 0x08, 0x79, 0x00)
// ClientTcpCommunicator vtable 0x7908A4 slot 12 (onPacket 0x4179A0); RTTI name .?AUClientTcpCommunicator@@
RC627_EXPECT(kClientConnOnPacketSlot, 0x7908D4, 0xA0, 0x79, 0x41, 0x00)

// ---- C19: race result record (RR), +u16 ---------------------------------------------------------------------------
// record writer, cdecl(archive, record*) returns the archive (end 0x4CBD68: 8B 45 08 8B E5 5D C3)
RC627_HOOK(kResultRecordWrite, 0x4CBBC0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x40)
// its only caller, the record vector writer 0x4CCCF0: `call 0x4CBBC0`
RC627_EXPECT(kResultRecordCall, 0x4CCD51, 0xE8, 0x6A, 0xEE, 0xFF, 0xFF)

// ---- C20: match member info (MRI), +u32 x4 ------------------------------------------------------------------------
// inside the member writer 0x510CB0, after the third string and before the conditional tail: `call 0x510B50`.
// This call's target is replaced (call_replace); nothing is detoured.
RC627_EXPECT(kMemberTailCall, 0x510D4D, 0xE8, 0xFE, 0xFD, 0xFF, 0xFF)
// the conditional tail writer, cdecl(archive, tail*) returns the archive; only caller is the call above
RC627_EXPECT(kMemberTailWrite, 0x510B50, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C, 0x8B, 0x45, 0x0C)
// the member writer itself (callers 0x49B6B7, 0x4CC118, 0x511740)
RC627_EXPECT(kMemberWrite, 0x510CB0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x5C, 0x8B, 0x45, 0x0C)

// ---- C21: PqNotifyMatchFee, +u8 -----------------------------------------------------------------------------------
// body writer, thiscall(ecx=packet, archive) ret 4 (end 0x428D3D: 8B E5 5D C2 04 00)
RC627_HOOK(kMatchFeeWrite, 0x428C50, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x20)
// PqNotifyMatchFee vtable 0x791568 slot 2: the only reference to the writer
RC627_EXPECT(kMatchFeeSlot, 0x791570, 0x50, 0x8C, 0x42, 0x00)

// ---- C16: PcAddNpc entry, 6 bytes before the nested job list -------------------------------------------------------
// inside the entry writer 0x531970 (only caller: PcAddNpc write 0x533080 at 0x5330E4), after the u16 at entry+50:
// `call 0x531F20` with (archive, entry+0x34). Target replaced (call_replace).
RC627_EXPECT(kNpcJobListCall, 0x531A87, 0xE8, 0x94, 0x04, 0x00, 0x00)
// job list writer, cdecl(archive, vector*) (second caller 0x531E2B is left alone)
RC627_EXPECT(kNpcJobListWrite, 0x531F20, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C, 0x8B, 0x45, 0x0C)

// ---- D05: the::DestinationItem, +u16 -------------------------------------------------------------------------------
// object writer, thiscall(ecx=object, archive) ret 4 (end 0x6752EA: 8B E5 5D C2 04 00)
RC627_HOOK(kDestinationWrite, 0x6751C0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x5C)
// the::DestinationItem vtable 0x7AD9A4 slot 2: the only reference to the writer
RC627_EXPECT(kDestinationSlot, 0x7AD9AC, 0xC0, 0x51, 0x67, 0x00)
// the same class on the receive side (0.4.0): object reader, thiscall(ecx=object, archive) ret 4 (end 0x6751B0:
// 8B E5 5D C2 04 00); vtable slot 1 is its only reference. Detour: +u16 read from game clients.
RC627_HOOK(kDestinationRead, 0x675040, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x60)
RC627_EXPECT(kDestinationReadEnd, 0x6751B0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
RC627_EXPECT(kDestinationReadSlot, 0x7AD9A8, 0x40, 0x50, 0x67, 0x00)

// ---- receive loop (0.4.0): connection context and "length mismatch" resume (same code as GameServer 0x761AE0) --------
// transport receive loop, thiscall(ecx=connection), no stack argument, plain ret (end 0x69511C: 5E 8B E5 5D C3)
RC627_HOOK(kReceiveLoop, 0x694930, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x90, 0x01, 0x00, 0x00)
RC627_EXPECT(kReceiveLoopEnd, 0x695118, 0x5E, 0x8B, 0xE5, 0x5D, 0xC3)
// tail of the mismatch branch: cmp [ebp-4],0 / jz +14h / mov eax,[ebp-4] / mov [ebp-134h],eax / mov ecx,[ebp-134h] /
// call 0x4010A0 (release) / jmp end. The first 6 bytes become `jmp stub / nop`.
RC627_EXPECT(kRecvMismatchTail, 0x694F72, 0x83, 0x7D, 0xFC, 0x00, 0x74, 0x14, 0x8B, 0x45, 0xFC, 0x89, 0x85, 0xCC, 0xFE, 0xFF, 0xFF, 0x8B, 0x8D, 0xCC, 0xFE, 0xFF, 0xFF, 0xE8, 0x14, 0xC1, 0xD6, 0xFF, 0xE9, 0x87, 0x01, 0x00, 0x00)
// end of the success path, where the stub continues: mov ecx,[ebp-184h] / call 0x6951C0 (arm the next header
// receive) / cmp [ebp-4],0 / jz
RC627_EXPECT(kRecvRearm, 0x6950F3, 0x8B, 0x8D, 0x7C, 0xFE, 0xFF, 0xFF, 0xE8, 0xC2, 0x00, 0x00, 0x00, 0x83, 0x7D, 0xFC, 0x00, 0x74, 0x14)
// what the success path does with a body buffer over 0x400 bytes (connection +0x8DC): cmp [eax+8DCh],0 / jz
RC627_EXPECT(kRecvBigBufferFree, 0x69504A, 0x83, 0xB8, 0xDC, 0x08, 0x00, 0x00, 0x00, 0x74, 0x2B)
// thunk `jmp [operator delete[]]` called there (call at 0x695066), cdecl(pointer)
RC627_EXPECT(kDeleteArray, 0x54BE5C, 0xFF, 0x25, 0xBC, 0xD1, 0x78, 0x00)
// (the tail's call goes to kReleasePacket 0x4010A0, listed with the server functions below)


// ==== 0.2.0: features (reg.cpp, h_result.cpp, h_match.cpp, h_room.cpp, h_ops.cpp) ====================================

// ---- reg: start-up ring, class registrar, room handler table, packet objects ---------------------------------------
// RaceSystem initialisation 0x472BA0 fills the three room handler tables: ... call 0x439330 / call 0x43CB40. The last
// call is replaced: the ring runs right after the GameRace table 0x7F4AC4 exists (single call site of 0x43CB40).
RC627_EXPECT(kRoomTableInitCall, 0x472C35, 0xE8, 0x06, 0x9F, 0xFC, 0xFF)
// GameRace table initialisation, cdecl, no argument, plain ret (end 0x43CFF8); `mov [ebp-4], 0x7F4AC4` = the table
RC627_EXPECT(kRoomTableInit, 0x43CB40, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xEC, 0x00, 0x00, 0x00, 0xC7, 0x45, 0xFC, 0xC4, 0x4A, 0x7F, 0x00)
// class registrar, thiscall(ecx=0x7E3EC0, const char* name, type_info*, factory, explicit id) ret 0x10 (0x54D962)
RC627_EXPECT(kRegisterClass, 0x54D550, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xE4, 0x00, 0x00, 0x00)
// a static initialiser stub that registers a class: `mov ecx, 0x7E3EC0 / call 0x54D550` (the registrar object)
RC627_EXPECT(kRegistrarStub, 0x783524, 0xB9, 0xC0, 0x3E, 0x7E, 0x00, 0xE8, 0x22, 0xA0, 0xDC, 0xFF)
// room handler registration, thiscall(ecx=table, type_info*, handler, this adjustment) ret 0xC (0x452288)
RC627_EXPECT(kRegisterRoomHandler, 0x452170, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x78, 0x89, 0x4D, 0x8C)
// how 0x43CB40 registers PqRaceChooseReward: `mov [ebp-0xDC], 0x4431E0` (handler), then adjustment 0, type, table
RC627_EXPECT(kChooseRewardRegistration, 0x43CF66, 0xC7, 0x85, 0x24, 0xFF, 0xFF, 0xFF, 0xE0, 0x31, 0x44, 0x00)
// end of that handler 0x4431E0: `ret 8` = thiscall(room, session, packet); it releases the packet once
RC627_EXPECT(kChooseRewardHandlerEnd, 0x44338A, 0xC2, 0x08, 0x00)
// the::Object constructor, thiscall(ecx=object), plain ret
RC627_EXPECT(kObjectCtor, 0x54F470, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0x45, 0xFC)
// thunk `jmp [0x78D17C]` = MSVCR80 operator new (the allocator of every packet the EXE frees)
RC627_EXPECT(kOperatorNew, 0x54BC48, 0xFF, 0x25, 0x7C, 0xD1, 0x78, 0x00)
// the::Packet vftable, 5 slots: deleting destructor 0x4CF120, read 0x4D1E60, write 0x44DCA0, 0x415DB0, 0x54F580
RC627_EXPECT(kPacketVtbl, 0x790674, 0x20, 0xF1, 0x4C, 0x00, 0x60, 0x1E, 0x4D, 0x00, 0xA0, 0xDC, 0x44, 0x00, 0xB0, 0x5D, 0x41, 0x00, 0x80, 0xF5, 0x54, 0x00)
// reference release, thiscall(ecx=object), plain ret: int3 when the count is 0, destroys at 0
RC627_EXPECT(kReleasePacket, 0x4010A0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x89, 0x4D, 0xF4)
// send to one room member, thiscall(ecx=room+0x6C, character id, packet) ret 8; consumes one reference
RC627_EXPECT(kSendToMember, 0x46A0F0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x38, 0x89, 0x4D, 0xC8)
// room timers, thiscall(ecx=room): set(id, ms, flag) ret 0xC / kill(id) ret 4
RC627_EXPECT(kTimerSet, 0x693640, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0x4D, 0xFC)
RC627_EXPECT(kTimerKill, 0x693690, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0x45, 0x08)

// ---- result: rooms without reward cards (room+470 == 0), race experience (feature 36) ------------------------------
// endRaceGame 0x4426B0, branch room+470 == 0: `call 0x5C3A20` stores the PcRaceVictoryInfo packet in room+400 (the
// packet 0x443F10 broadcasts last). Replaced: a PcRaceResult copy is stored instead (what the room+470 != 0 branch
// does at 0x442C7F..0x442D0D), because the 627 client leaves its result state 11 only for a non-victory packet.
RC627_EXPECT(kStoreResultCall, 0x442C5D, 0xE8, 0xBE, 0x0D, 0x18, 0x00)
// smart pointer assignment, thiscall(ecx=slot, source slot*) ret 4
RC627_EXPECT(kSmartAssign, 0x5C3A20, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x1C, 0x89, 0x4D, 0xE4)
// next instruction pair of the same branch: `call 0x443DE0` (finalize every member now). Replaced: deferred by timer.
RC627_EXPECT(kFinalizeAllCall, 0x442C68, 0xE8, 0x73, 0x11, 0x00, 0x00)
// finalize all members, thiscall(ecx=room), no stack argument, plain ret (0x443F07); also the timer 6204 handler
RC627_EXPECT(kFinalizeAll, 0x443DE0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x18, 0x56, 0x89, 0x4D, 0xE8)
// its tail reads room+470: != 0 -> timer 6205 (3000 ms), == 0 -> 0x443F10 at once
RC627_EXPECT(kFinalizeAllChoiceFlag, 0x443EDA, 0x0F, 0xB6, 0x91, 0xD6, 0x01, 0x00, 0x00)
// PcRaceVictoryInfo / PcRaceResult vftable stores in endRaceGame (the two classes the fix tells apart and creates)
RC627_EXPECT(kVictoryVtblStore, 0x442B66, 0xC7, 0x00, 0x08, 0x21, 0x79, 0x00)
RC627_EXPECT(kResultVtblStore, 0x442CA9, 0xC7, 0x01, 0xF0, 0x20, 0x79, 0x00)
// RaceResultPacket constructor, thiscall(ecx=object of 0x78 bytes), plain ret
RC627_EXPECT(kResultCtor, 0x44CCC0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x2C, 0x89, 0x4D, 0xD4)
// raw pointer -> smart pointer slot, thiscall(ecx=slot, object) ret 4
RC627_EXPECT(kRawAssign, 0x62A520, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x1C, 0x89, 0x4D, 0xE4)
// result data copy, thiscall(ecx=destination packet+0x14, source packet+0x14) ret 4
RC627_EXPECT(kResultCopy, 0x44CC00, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x68, 0x89, 0x4D, 0x98)
// endRaceGame, not a match room: `call 0x449580` (reward base values). Replaced: experience is filled in afterwards.
RC627_EXPECT(kRewardBaseCall, 0x442AAD, 0xE8, 0xCE, 0x6A, 0x00, 0x00)
// reward base values, thiscall(ecx=room, winner*) ret 4 (0x449DC9)
RC627_EXPECT(kRewardBase, 0x449580, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xA8, 0x01, 0x00, 0x00)
// endRaceGame reading the match flag room+332: `movzx eax, byte ptr [edx+0x14C]`
RC627_EXPECT(kMatchFlagRead, 0x442A8E, 0x0F, 0xB6, 0x82, 0x4C, 0x01, 0x00, 0x00)

// ---- match: reward choice (E13, feature 04) --------------------------------------------------------------------------
// endRaceGame, branch room+470 != 0: `push 1 / push 8000 / push 6204 / mov ecx, room / call 0x693640`. The call is
// replaced: in a match room the choices are offered here and the timer is not shorter than the choice time.
RC627_EXPECT(kCardTimerArgs, 0x442D1D, 0x6A, 0x01, 0x68, 0x40, 0x1F, 0x00, 0x00, 0x68, 0x3C, 0x18, 0x00, 0x00)
RC627_EXPECT(kCardTimerCall, 0x442D2F, 0xE8, 0x0C, 0x09, 0x25, 0x00)
// finalize one member, thiscall(ecx=room, u8 index, card) ret 8 (0x443DDC). Detour: the chosen slot is applied first.
RC627_HOOK(kFinalizeMember, 0x4438A0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x14, 0x01, 0x00, 0x00)
RC627_EXPECT(kFinalizeMemberEnd, 0x443DDC, 0xC2, 0x08, 0x00)

// ---- room: SP for the checkpoint leader (E17), PvE team rank (E16) -------------------------------------------------
// PqRaceCheckPoint handler 0x4461F0: `call 0x4458B0` with (character, lap, checkpoint, 0); al != 0 = accepted
RC627_EXPECT(kCheckpointCall, 0x44622C, 0xE8, 0x7F, 0xF6, 0xFF, 0xFF)
// checkpoint validation, thiscall(ecx=room, 4 arguments) ret 0x10 (0x44608E); second caller 0x446D09 (goal): kGoalInCall
RC627_EXPECT(kCheckpointValidate, 0x4458B0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x98, 0x01, 0x00, 0x00)
// ---- 0.3.0: goal-in diagnostics -------------------------------------------------------------------------------------
// PqRaceGoalIn handler 0x446C60: the goal is validated as a checkpoint (character, lap = room+433 + 1, checkpoint 0,
// &previous). 0x4458B0 takes the racer's result entry OUT of room+496 first and puts it back only when it accepts, so
// a refused goal ("Checkpoint mismatched ... cur:-1" in race_NNNN.log) leaves the racer without a result entry.
// The call is replaced only to log which lap was missing; arguments and result pass through unchanged.
RC627_EXPECT(kGoalInLapRead, 0x446CCD, 0x0F, 0xB6, 0x82, 0xB1, 0x01, 0x00, 0x00, 0x83, 0xC0, 0x01)
RC627_EXPECT(kGoalInCall, 0x446D09, 0xE8, 0xA2, 0xEB, 0xFF, 0xFF)
// the lap rule inside 0x4458B0: movzx edx, byte [lap] / movzx eax, byte [entry lap] / add eax, 1 / cmp edx, eax / jle
RC627_EXPECT(kValidateLapRule, 0x445A52, 0x0F, 0xB6, 0x55, 0x0C, 0x0F, 0xB6, 0x45, 0xA8, 0x83, 0xC0, 0x01, 0x3B, 0xD0, 0x7E, 0x29)
// Lua native GamePve:sendRank 0x45FA30: `call 0x4632D0` broadcasting the PcPveRank packet
RC627_EXPECT(kPveRankSendCall, 0x45FD33, 0xE8, 0x98, 0x35, 0x00, 0x00)
// room broadcast, thiscall(ecx=room, packet) ret 4 (0x4633AC); consumes one reference
RC627_EXPECT(kRoomBroadcast, 0x4632D0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x34, 0x89, 0x4D, 0xCC)

// ---- ops: I07, I02, I09 -----------------------------------------------------------------------------------------------
// Win32FileHandle::Write: `jne +1 / int3` and `je +1 / int3` (not in write mode / WriteFile failed). int3 -> nop.
RC627_EXPECT(kFileWriteTrap1, 0x55194B, 0x75, 0x01, 0xCC)
RC627_EXPECT(kFileWriteTrap2, 0x551974, 0x74, 0x01, 0xCC)
// PrCenterHello / PcCenterTimeSync handlers: `call [0x78D02C]` = SetSystemTime(SYSTEMTIME*). Replaced by
// `pop eax / xor eax,eax / inc eax / nop / nop`: the argument is dropped, the "succeeded" result is kept.
RC627_EXPECT(kSetSystemTime1, 0x414909, 0xFF, 0x15, 0x2C, 0xD0, 0x78, 0x00)
RC627_EXPECT(kSetSystemTime2, 0x414B36, 0xFF, 0x15, 0x2C, 0xD0, 0x78, 0x00)
// PqCheatCode handler (client group, no permission check), thiscall(ecx=session, packet) ret 4 (0x420F3C). Detour:
// the request is released and ignored.
RC627_HOOK(kCheatCode, 0x41B4A0, 0x55, 0x8B, 0xEC, 0xB8, 0xC0, 0x11, 0x00, 0x00)
RC627_EXPECT(kCheatCodeEnd, 0x420F3C, 0xC2, 0x04, 0x00)


// ---- guard: G07, G08 (decode bounds of OcParamCar / OcParamMovCar read from a client) --------------------------------
// OcParamMovCar read 0x4F1830, thiscall(object, archive) ret 4. Inside its record loop, after the slot index byte
// [ebp-2] = (b & 0x7F) - 1 is stored: `movzx edx, byte [ebp-2] / mov eax, [ebp-0x40]`, then `lea ecx, [eax+edx*4+0x4C]`
// (42 slots at +76; a second array of 42 x 12 bytes at +244). Detour: an index 42..47 (the six slots only the 627
// format has, H05) is read and dropped, an index >= 48 ends the read.
RC627_EXPECT(kMovCarRead, 0x4F1830, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x40, 0x89, 0x4D, 0xC0)
RC627_HOOK(kMovCarIndex, 0x4F197A, 0x0F, 0xB6, 0x55, 0xFE, 0x8B, 0x45, 0xC0)
RC627_EXPECT(kMovCarSlotAddress, 0x4F1981, 0x8D, 0x4C, 0x90, 0x4C)
// end of one record, where the loop reads the next record byte: lea ecx, [ebp-1] / push ecx / mov edx, [ebp+8]
RC627_EXPECT(kMovCarNextRecord, 0x4F19EA, 0x8D, 0x4D, 0xFF, 0x51, 0x8B, 0x55, 0x08)
// the function's exit (the loop's break target): mov esp,ebp / pop ebp / ret 4
RC627_EXPECT(kMovCarExit, 0x4F1A06, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// OcParamCar read 0x4F2000, thiscall(object, archive) ret 4. Run-length loop writing dwords at object+200+4*n with
// n = [ebp-4] and no limit (the next field is at +704: room for 126). Both stores start with
// `mov ecx, [ebp-4] / mov edx, [ebp-0x70]`. Detours: n >= 126 leaves the loop (0x4F2127, where the next field is read).
RC627_EXPECT(kCarRead, 0x4F2000, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x70, 0x89, 0x4D, 0x90)
RC627_HOOK(kCarRunZero, 0x4F20EB, 0x8B, 0x4D, 0xFC, 0x8B, 0x55, 0x90)
RC627_EXPECT(kCarRunZeroStore, 0x4F20F1, 0xC7, 0x84, 0x8A, 0xC8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RC627_HOOK(kCarRunValue, 0x4F2109, 0x8B, 0x4D, 0xFC, 0x8B, 0x55, 0x90)
RC627_EXPECT(kCarRunValueStore, 0x4F2112, 0x89, 0x84, 0x8A, 0xC8, 0x00, 0x00, 0x00)
// after the loop: push 42 / mov edx, object / add edx, 0x2C0 (the 42 bytes at +704)
RC627_EXPECT(kCarRunExit, 0x4F2127, 0x6A, 0x2A, 0x8B, 0x55, 0x90, 0x81, 0xC2, 0xC0, 0x02, 0x00, 0x00)

// ---- 0.5.0: test switch [test] anticheat (h_anticheat.cpp). k..Fail = first instruction of the block that runs when
// a check says "suspect" (becomes `jmp thunk` only with anticheat=0), k..Pass = where the satisfied check goes on.
// PqRaceCheckPoint handler 0x4461F0:
//   446395 call 446120 (speed test) / movzx edx,al / test edx,edx / 44639F je 44653F / 4463A5 mov eax,[7ED348h] <log,
//   PcRaceHackSuspect(3), leave>
RC627_EXPECT(kAcCheckpointSpeedFail, 0x4463A5, 0xA1, 0x48, 0xD3, 0x7E, 0x00)
RC627_EXPECT(kAcCheckpointSpeedPass, 0x44653F, 0x8A, 0x0D, 0x84, 0x40, 0x7F, 0x00)
//   446A4A cmp [edx+1Ch],ecx (client time, server elapsed x 1.01 + 200) / 446A4D jbe 446C25 / 446A53 <log,
//   PcRaceHackSuspect(2), leave>; 446C25 = the handler's normal end (the reply was sent before the test)
RC627_EXPECT(kAcCheckpointClockFail, 0x446A53, 0xA1, 0x48, 0xD3, 0x7E, 0x00)
RC627_EXPECT(kAcCheckpointClockPass, 0x446C25, 0x83, 0x7D, 0xF8, 0x00, 0x74, 0x14)
// PqRaceGoalIn handler 0x446C60:
//   446DB0 call 446120 / movzx edx,al / test edx,edx / 446DBA je 446F3B / 446DC0 <log, PcRaceHackSuspect(3), leave>
RC627_EXPECT(kAcGoalSpeedFail, 0x446DC0, 0xA1, 0x48, 0xD3, 0x7E, 0x00)
RC627_EXPECT(kAcGoalSpeedPass, 0x446F3B, 0x8B, 0x55, 0xE8, 0x3B, 0x55, 0xF8)
//   44702D cmp [eax+14h],edx (client time, server elapsed x 1.11 + 200) / 447030 jbe 4471A0 / 447036 <log,
//   PcRaceHackSuspect(2), leave>; 4471A0 = the goal is taken
RC627_EXPECT(kAcGoalClockFail, 0x447036, 0x8B, 0x0D, 0x48, 0xD3, 0x7E, 0x00)
RC627_EXPECT(kAcGoalClockPass, 0x4471A0, 0xC6, 0x45, 0xFF, 0x00, 0x6A, 0x00)
// the speed test itself: thiscall(room, u8 lap, u32 checkpoint) ret 8 -> al; under 30000 ms it answers 0
RC627_EXPECT(kAcSpeedTest, 0x446120, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x1C, 0x89, 0x4D, 0xF0)

}  // namespace ra
}  // namespace rc627
