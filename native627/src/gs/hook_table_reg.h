// rc627gs hook table, area "reg" (reg.cpp): the start-up ring [GS.hook.init] and the server's packet class /
// handler registration (analysis-v2 60-server627-spec features\native-module-interface.md sections 2 and 3).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// [GS.hook.init] in the start-up function 0x4E7BD0: `mov ecx,eax / call 0x523E10` (E8 rel32). It is the only call
// of 0x523E10 (ClientWorkManager::startAcceptClient). Replaced by the init ring, which then calls 0x523E10 itself.
RC627_EXPECT(kInitCall, 0x4EA989, 0xE8, 0x82, 0x94, 0x03, 0x00)
// ClientWorkManager::startAcceptClient, thiscall(ecx=manager) retn, result in al
RC627_EXPECT(kAcceptStart, 0x523E10, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x89, 0x4D, 0xF8)
// [GS.reg] class registrar, thiscall(ecx=0x9622E4, const char* name, type_info*, factory, explicit id) retn 0x10
RC627_EXPECT(kRegisterClass, 0x739090, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xE4, 0x00, 0x00, 0x00)
// [GS.hreg] handler registration, thiscall(ecx=group, type_info*, handler) retn 8 (finds the opcode by type_info)
RC627_EXPECT(kRegisterHandler, 0x6FABB0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x70, 0x89, 0x4D, 0x94)
// [GS.objctor] the::Object constructor, thiscall(ecx=object) retn
RC627_EXPECT(kObjectCtor, 0x733E20, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0x45, 0xFC)
// [GS.new] thunk `jmp [0x8D2238]` (MSVCR80 operator new); operator delete is the IAT slot 0x8D2230
RC627_EXPECT(kOperatorNew, 0x733088, 0xFF, 0x25, 0x38, 0x22, 0x8D, 0x00)
// RTTI type descriptor of the::Packet (".?AUPacket@the@@"): its first dword is the address of the type_info vftable
// (0x902AA0), which the type descriptors made by the DLL reuse
RC627_EXPECT(kPacketTypeInfo, 0x94C000, 0xA0, 0x2A, 0x90, 0x00, 0x00, 0x00, 0x00, 0x00, 0x2E, 0x3F, 0x41, 0x55, 0x50, 0x61, 0x63, 0x6B)
// the::Packet vftable, 5 slots: deleting destructor 0x434920, read 0x4175A0, write 0x4191D0, 0x402B00, 0x733F30
RC627_EXPECT(kPacketVtbl, 0x8D4AF8, 0x20, 0x49, 0x43, 0x00, 0xA0, 0x75, 0x41, 0x00, 0xD0, 0x91, 0x41, 0x00, 0x00, 0x2B, 0x40, 0x00, 0x30, 0x3F, 0x73, 0x00)

}  // namespace gs
}  // namespace rc627
