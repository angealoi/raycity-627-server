// rc627ra "reg": the start-up ring and the 580 RaceAgent functions the features call (class registrar, GameRace
// handler table, packet objects, room sends, room timers). Same design as rc627gs's reg area; the RTTI records for
// classes the DLL adds come from src\gs\wire_reg.* (shared, read-only for this module).
//
// Why a ring: DllMain runs before the EXE's static initialisers (the registrar 0x7E3EC0 is empty) and long before
// RaceSystem builds the room handler tables. The ring replaces the call of the GameRace table initialisation
// (0x472C35 -> 0x43CB40): it runs the original, then every queued function, once, on the server's start-up thread.
// Note: RaceAgent opens its client listener BEFORE RaceSystem initialises (start-up order in
// analysis-v2 10-server580\RaceAgent\overview.md 1.1), but a client cannot be in a room before the tables exist.
//
// Packet classes the DLL adds derive from the::Packet (vftable 0x790674, 5 slots):
//   slot 0  the::Packet's deleting destructor (EXE operator delete): right for objects whose fields are plain values
//   slot 1  read  thiscall(packet, archive) ret 4   } written as  int __fastcall f(void* packet, void*, void* archive)
//   slot 2  write (same)                            }
// A room handler is thiscall(room, session, packet) ret 8 and must release the packet once:
//   int __fastcall h(void* room, void*, void* session, void* packet)
#pragma once
#include <cstddef>
#include <cstdint>

#include "../gs/wire_reg.h"

namespace rc627 {
namespace ra {
namespace reg {

typedef int(__fastcall* BodyFn)(void* packet, void* edx_unused, void* archive);

struct Class {
    const char* name;
    uint32_t opcode;            // must equal the Adler-32 of the name (checked)
    size_t size;                // object size, >= 20
    BodyFn read, write;
    void*(__cdecl* factory)();  // returns create(this class)
    gs::DerivedClass* cls;
};

// Queue `fn` for the ring. Call from install_<x>() only (DllMain). False from `fn` ends the server (0x627).
void at_init(const char* what, bool (*fn)());

// Ring only. Derives the class from the::Packet and registers it with the EXE's registrar.
bool define(Class& c);
// Ring only, after define(): the GameRace room table 0x7F4AC4 dispatches the class to `handler`.
bool register_race_handler(const Class& c, void* handler);

// A new object of the class from the EXE's allocator (reference count 0, fields zero), or null.
void* create(const Class& c);
inline int __fastcall read_nothing(void*, void*, void*) { return 0; }

// ---- server calls (valid any time after the EXE started) ---------------------------------------------------------
void release(void* packet);                                    // 0x4010A0
void send_to_member(void* room, uint32_t character, void* p);  // 0x46A0F0 on room+0x6C; adds the consumed reference
void broadcast(void* room, void* packet);                      // 0x4632D0; adds the consumed reference
void timer_set(void* room, uint32_t id, uint32_t ms);          // 0x693640(id, ms, 1)
void timer_kill(void* room, uint32_t id);                      // 0x693690
void finalize_all(void* room);                                 // 0x443DE0

const uint32_t kTimerChoice = 6204;  // the 580 "reward card" timer: on expiry 0x443DE0 finalizes every member

}  // namespace reg
}  // namespace ra
}  // namespace rc627
