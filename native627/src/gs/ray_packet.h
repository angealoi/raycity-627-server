// rc627gs: packet classes that the areas play / bonus / questauto add (627-only classes the 580 server lacks).
//
// Every one of them derives from the::Packet directly in the 627 client (layout tool: bases = the::Packet >
// the::Object > RefPointee > CRefPointee), so the DLL derives them from the::Packet too (vftable 0x8D4AF8, 5 slots):
//   slot 0  the::Packet's deleting destructor 0x434920 (base destructor, then the EXE's operator delete): right for
//           an object from reg::new_packet whose fields are plain values
//   slot 1  read  (thiscall(ecx=packet, serializer) retn 4)   } the class's own, written as
//   slot 2  write (same)                                       } int __fastcall f(void* packet, void*, void* serializer)
//   slot 3, 4  the::Packet's
// Not derived from an EXE class on purpose: a class whose RTTI says QuestPacket / MissionPacket is taken by the
// quest / mission pre-dispatch (0x6A6190 / 0x6823D0, dynamic_cast) and never reaches the client main group; a
// request for a quest the racer does not have is silently dropped there.
// Ring only (reg::at_init), like everything in reg.h.
#pragma once
#include "hook_table_reg.h"
#include "reg.h"

namespace rc627 {
namespace gs {
namespace ray {

typedef int(__fastcall* BodyFn)(void* packet, void* edx_unused, void* serializer);

struct Class {
    const char* name;
    uint32_t opcode;
    size_t size;                 // object size, >= 20
    BodyFn read, write;
    void*(__cdecl* factory)();   // returns ray::create(this class); the registrar keeps the pointer
    DerivedClass* cls;
};

// Derives the class and registers it. False (logged by reg) on any failure.
inline bool define(Class& c) {
    c.cls = reg::derive(c.name, kPacketVtbl.addr, 5);
    if (!c.cls) return false;
    c.cls->vftable()[1] = (void*)c.read;
    c.cls->vftable()[2] = (void*)c.write;
    return reg::register_class(c.name, &c.cls->type, (void*)c.factory, c.opcode) != 0;
}

// A new object (reference count 0, fields zero), or null before define() / without memory.
inline void* create(const Class& c) { return c.cls ? reg::new_packet(c.size, c.cls->vftable()) : nullptr; }

// A body that is never read from a client (server -> client classes): nothing is consumed, so a client that sends
// the opcode with a body ends in the receive loop's "length mismatch" branch and the packet is dropped.
inline int __fastcall read_nothing(void*, void*, void*) { return 0; }

}  // namespace ray
}  // namespace gs
}  // namespace rc627
