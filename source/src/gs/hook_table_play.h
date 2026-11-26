// rc627gs hook table, area "play" (h_play.cpp): the 627 play event packets and the "character entered" / tick ring.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// field-entry packet writer whose connection starts a "visit": thiscall(ecx=packet vtable 0x8D699C, serializer) retn 4
RC627_HOOK(kFieldEnterWrite, 0x440E30, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10)
// ClientTcpCommunicator::HandlePacket (vtable slot 12), thiscall(ecx=connection, packet) retn 4
RC627_HOOK(kHandlePacket, 0x552830, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xEC, 0x01, 0x00, 0x00)

// Not hooked since stage 4 (the play event classes are registered, so the server's own decoder builds them); kept as
// checked facts because tests\gs_tests_appearance.cpp pins their calling conventions:
// frame -> packet decoder, cdecl(serializer, packet** out) returns the serializer (plain `ret`, caller cleans 8)
RC627_EXPECT(kFrameDecode, 0x4024D0, 0x55, 0x8B, 0xEC, 0x51, 0x6A, 0x04)
// packet factory by stamp, thiscall(ecx=factory, stamp) retn 4 ; called from 0x4024F6 (return 0x4024FB)
RC627_EXPECT(kPacketByStamp, 0x739560, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x64)

// the::Packet deleting destructor (slot 0 of the classes the DLL derives): base destructor 0x733E60, then
// `test [ebp+8],1` -> operator delete thunk 0x733032; thiscall(ecx=object, flags) retn 4
RC627_EXPECT(kPacketDeletingDtor, 0x434920, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0x45, 0xFC, 0xC7, 0x00, 0xF8, 0x4A, 0x8D, 0x00)
// RTTI complete object locator of the::Packet (vftable 0x8D4AF8 [-1] = 0x91EE8C): signature 0, offset 0, cdOffset 0,
// type descriptor 0x94C000, hierarchy 0x91EEA0 -> what reg::derive needs of a model class
RC627_EXPECT(kPacketLocatorSlot, 0x8D4AF4, 0x8C, 0xEE, 0x91, 0x00)
RC627_EXPECT(kPacketLocator, 0x91EE8C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC0, 0x94, 0x00, 0xA0, 0xEE, 0x91, 0x00)
// its class hierarchy descriptor: signature 0, attributes 0 (single, non-virtual inheritance), 4 classes, base array
RC627_EXPECT(kPacketHierarchy, 0x91EEA0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0xB0, 0xEE, 0x91, 0x00)

}  // namespace gs
}  // namespace rc627
