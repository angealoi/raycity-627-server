// rc627 agents: code shared by rc627ta.dll, rc627ma.dll, rc627ca.dll and rc627cs.dll (each DLL compiles
// src\ta\agent.cpp itself; nothing is shared at run time). The four 580 EXEs are built from the same framework, so
// the connection context, the DestinationItem tail and the operational patches differ only in addresses, which each
// module lists in its own hook_table_<module>.h.
#pragma once
#include <windows.h>

#include <cstddef>
#include <cstdint>

#include "../common/hook.h"
#include "agent_wire.h"

namespace rc627 {
namespace agent {

struct Site {
    const char* name;
    uintptr_t addr;
    size_t len;
    const uint8_t* bytes;
};

//   RC627_HOOK(id, address, bytes...)    5+ byte detour: `bytes` is the displaced code (whole instructions,
//                                        position independent)
//   RC627_EXPECT(id, address, bytes...)  code/data that is checked, called, or patched in place
// tools\check_hooks_agents.py parses these lines (one macro per line) and compares them with the EXE files.
#define RC627_HOOK(id, address, ...)                   \
    static const uint8_t id##_bytes[] = {__VA_ARGS__}; \
    static const ::rc627::agent::Site id = {#id, (uintptr_t)(address), sizeof(id##_bytes), id##_bytes};
#define RC627_EXPECT(id, address, ...) RC627_HOOK(id, address, __VA_ARGS__)

// ---- helpers ------------------------------------------------------------------------------------------------------
bool expect(const Site& s);  // bytes at the site equal the table; logs the mismatch
template <class T>
inline bool detour(const Site& s, T* hook, T** original) {
    return rc627::detour_install(s.name, s.addr, s.bytes, s.len, (void*)hook, (void**)original);
}
// `call target` at the site `call` now calls `hook`; *original receives the old target. Both sites are checked first.
bool replace_call(const Site& call, const Site& target, void* hook, void** original);
// [features] <name> in rc627.ini next to the EXE (development switch; a deployment has no rc627.ini)
bool feature(const wchar_t* name, bool default_value);
// First few events of a kind are logged in full, then every 1000th.
bool should_log(volatile LONG* counter, LONG* n);

// ---- connection context -------------------------------------------------------------------------------------------
// The TCP connection whose serialization loop the calling thread is inside decides the wire format: 627 for the
// module's ClientTcpCommunicator, 580 for everything else (Center link, writes outside a frame).
struct ConnectionSites {
    const Site* loop;            // serialization loop, thiscall(ecx=connection), plain ret (detoured)
    const Site* loop_write_call; // the loop's call that reaches the packet's write slot (checked)
    const Site* loop_end;        // the loop's `mov esp,ebp / pop ebp / ret` (checked: no stack argument)
    const Site* ctor_vtbl;       // ClientTcpCommunicator constructor: mov dword ptr [eax], vtable (checked)
    const Site* on_packet_slot;  // vtable slot 12 (checked)
    uintptr_t client_vtbl;
};
bool install_connection_context(const ConnectionSites& sites);
void* out_conn();          // connection of the innermost active loop frame on this thread, or null
bool writing_to_client();  // out_conn() is a ClientTcpCommunicator

// ---- D06: the::DestinationItem writer (+u16 for game clients) ------------------------------------------------------
// `write`: thiscall(ecx=object, archive) ret 4 (detoured); `end`: its `mov esp,ebp / pop ebp / ret 4`; `slot`: the
// class's vtable slot 2, the only reference to the writer.
bool install_destination(const Site& write, const Site& end, const Site& slot, uintptr_t destination_vtbl);

// The same class on the receive side (+u16 from game clients). `read`: thiscall(ecx=object, archive) ret 4 (detoured);
// `end`: its `mov esp,ebp / pop ebp / ret 4`; `slot`: the class's vtable slot 1, the only reference to the reader.
// Needs install_receive (the connection whose receive loop the thread is inside decides).
bool install_destination_read(const Site& read, const Site& end, const Site& slot, uintptr_t destination_vtbl);

// ---- receive loop --------------------------------------------------------------------------------------------------
// The transport receive loop is the same code in every 580 server EXE (GameServer 0x761AE0: 0x7EC bytes, the same
// instructions at the same offsets, only call targets differ), so the offsets below are fixed and the frame layout is
// the one of src\gs\wire_recv.h. Two things are installed:
//   context  the loop is detoured: in_conn() = the connection whose packet the calling thread is decoding
//   resume   (`resume` true) the tail of the "length mismatch" branch (loop + 0x642) goes to a stub: for a game client
//            the packet is released, a large body buffer freed and the next receive armed (loop + 0x7C3); every
//            other connection keeps the 580 behaviour (the link stops receiving). Same patch as rc627gs "recv".
struct ReceiveSites {
    const Site* loop;          // receive loop, thiscall(ecx=connection), plain ret (detoured)
    const Site* tail;          // loop + 0x642, 31 bytes: cmp [ebp-4],0 / jz / ... / call release / jmp end
    const Site* rearm;         // loop + 0x7C3: mov ecx,[ebp-184h] / call arm / cmp [ebp-4],0 / jz
    const Site* big_free;      // loop + 0x71A: cmp dword [eax+8DCh],0 / jz (what the success path does with the buffer)
    const Site* delete_array;  // thunk `jmp [operator delete[]]` called there, cdecl(pointer)
    const Site* release;       // reference release, thiscall(ecx=object), the target of the tail's call
};
const uintptr_t kRecvTailOffset = 0x642, kRecvRearmOffset = 0x7C3, kRecvBigFreeOffset = 0x71A;
bool install_receive(const ReceiveSites& sites, bool resume);
void* in_conn();             // connection of the innermost active receive loop frame on this thread, or null
bool reading_from_client();  // in_conn() is a ClientTcpCommunicator

// ---- operational patches -------------------------------------------------------------------------------------------
// I08: Win32FileHandle::Write `jcc +1 / int3` -> `jcc +1 / nop` (not in write mode / WriteFile failed no longer kills
// the process; the function then returns 0 like any failed write).
bool patch_trap(const Site& site);
// I03..I05: `call [SetSystemTime]` (6 bytes, stdcall, one argument) -> `pop eax / xor eax,eax / inc eax / nop / nop`.
bool patch_system_time(const Site& site);

}  // namespace agent
}  // namespace rc627
