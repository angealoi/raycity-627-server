// rc627gs area "reg": the start-up ring [GS.hook.init] and helpers to add packet classes and handlers to the 580
// GameServer (analysis-v2 60-server627-spec features\native-module-interface.md sections 1.2, 2, 3, 3.1).
//
// Why a ring: DllMain runs before the EXE's static initialisers, when the class registrar (0x9622E4) does not exist
// yet, so nothing can be registered from install_<area>(). The ring replaces the call at 0x4EA989 (the server's
// start-up, just before the client listener opens): by then the EXE's own classes and the main client handler
// group are registered and no client is connected. It runs once, on the server's main thread.
//
// Use from an area module:
//   bool install_x() { ... expect(the sites the init function needs) ...; reg::at_init("x", init_x); return ok; }
//   bool init_x() {            // in the ring; false = the server is terminated (0x627), like a failed patch
//       void* td = reg::type_descriptor("PqSomething");
//       if (!reg::register_class("PqSomething", td, factory, 0x12345678)) return false;
//       return reg::register_client_handler(td, handler);
//   }
// Three ways to provide the class, cheapest first:
//   alias      factory = an existing EXE factory, handler = the EXE's handler of that class: a 627-only request whose
//              body equals an existing one (h_rune.cpp). Objects are genuine EXE objects; they cannot be SENT under
//              the new name (typeid is the EXE class).
//   derived    reg::derive("PrSomething", model vftable, 5) gives a vftable + RTTI of a new class that inherits an
//              EXE packet class; override read/write (slots 1, 2). Create objects with the model's factory and
//              then store cls->vftable() at +0, or with reg::new_packet. Register cls->type as the type descriptor.
//   handler    __thiscall h(connection, packet) retn 4, written as  int __fastcall h(void* conn, void*, void* pkt);
//              it must release one reference of the packet (reg::release) before it returns.
// Rules of the heap boundary: every object the EXE may free is allocated with the EXE's operator new
// (reg::new_packet does); the DLL never deletes an EXE object, it releases references.
#pragma once
#include <cstddef>
#include <cstdint>

#include "wire_reg.h"

namespace rc627 {
namespace gs {
namespace reg {

// Queue `fn` for the ring. Call from install_<area>() only (DllMain). `what` is a literal used in the log.
void at_init(const char* what, bool (*fn)());

// A type descriptor for a class the DLL adds (never freed). Null (logged) when the name does not fit.
void* type_descriptor(const char* class_name);
// A derived class record (never freed); see wire_reg.h derive_class. Null (logged) on failure.
DerivedClass* derive(const char* class_name, uintptr_t model_vftable, int slots);

// [GS.reg]. Ring only. Returns the opcode, or 0 (logged) when the name's opcode is not `expected_opcode`, the
// registrar is not constructed, or the registrar returned something else.
uint32_t register_class(const char* name, void* type_descriptor, void* factory, uint32_t expected_opcode);
// [GS.hreg] into the client main group 0x96C9CC. Ring only, after register_class of the same descriptor.
bool register_client_handler(void* type_descriptor, void* handler);

// A the::Packet-shaped object of `size` bytes (>= 20) from the EXE's allocator: the::Object constructor, +12 = 0,
// +16 = 0, vftable stored, the rest zeroed. Reference count 0. Null when the allocation fails.
void* new_packet(size_t size, void** vftable);
// [GS.send]: adds the reference the enqueue consumes, so the caller's own reference count is unchanged. A packet
// fresh from a factory (count 0) is destroyed by the server after sending.
void send(void* conn, void* packet);
// [GS.release]
void release(void* packet);

}  // namespace reg
}  // namespace gs
}  // namespace rc627
