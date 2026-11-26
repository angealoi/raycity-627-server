// rc627ra "reg": see reg.h.
#include "reg.h"

#include <cstring>
#include <new>

#include "../common/bootstrap.h"
#include "../common/log.h"
#include "ra.h"
#include "room.h"

namespace rc627 {
namespace ra {
namespace {

const uintptr_t kRegistrar = 0x7E3EC0;      // class registrar object (kRegistrarStub); first dword null until used
const uintptr_t kRaceHandlerTable = 0x7F4AC4;  // GameRace room handler table (kRoomTableInit)

struct InitEntry {
    const char* what;
    bool (*fn)();
};
const int kMaxInit = 16;
InitEntry g_init[kMaxInit];  // filled from DllMain only, read by the ring
int g_init_count = 0;
volatile long g_ring_ran = 0;
bool g_in_ring = false;

typedef void(__cdecl* TableInitFn)();
void* g_table_init = nullptr;  // 0x43CB40

// Replaces `call 0x43CB40` at 0x472C35: cdecl, no argument.
void __cdecl hook_room_table_init() {
    ((TableInitFn)g_table_init)();
    if (InterlockedExchange(&g_ring_ran, 1) != 0) return;
    log_printf("init ring: %d entr%s, thread %u", g_init_count, g_init_count == 1 ? "y" : "ies",
               (unsigned)GetCurrentThreadId());
    g_in_ring = true;
    for (int i = 0; i < g_init_count; i++) {
        if (!g_init[i].fn()) fatal("init ring: '%s' failed; see the lines above", g_init[i].what);
        log_printf("init ring: %s done", g_init[i].what);
    }
    g_in_ring = false;
}

void* persistent(size_t size) {
    // Records the EXE keeps pointers to for the life of the process (it only reads them); never freed.
    void* p = ::operator new(size, std::nothrow);
    if (p) memset(p, 0, size);
    return p;
}

}  // namespace

namespace reg {

void at_init(const char* what, bool (*fn)()) {
    if (g_init_count < kMaxInit)
        g_init[g_init_count++] = InitEntry{what, fn};
    else
        log_printf("init ring: table full, '%s' will not run", what);
}

bool define(Class& c) {
    typedef uint32_t(__fastcall * Fn)(void* self, void* edx, const char* name, void* td, void* factory, uint32_t id);
    if (!g_in_ring) {
        log_printf("reg: define('%s') outside the init ring", c.name);
        return false;
    }
    if (gs::class_opcode(c.name) != c.opcode) {
        log_printf("reg: '%s' has opcode 0x%08X, the table says 0x%08X", c.name, (unsigned)gs::class_opcode(c.name),
                   (unsigned)c.opcode);
        return false;
    }
    if (*(const void* const*)kRegistrar == nullptr) {
        log_printf("reg: the class registrar is not constructed yet ('%s')", c.name);
        return false;
    }
    c.cls = (gs::DerivedClass*)persistent(sizeof(gs::DerivedClass));
    if (!c.cls || !gs::derive_class(*c.cls, (const void*)kPacketVtbl.addr, 5, c.name)) {
        log_printf("reg: cannot derive '%s' from the::Packet", c.name);
        c.cls = nullptr;
        return false;
    }
    c.cls->vftable()[1] = (void*)c.read;
    c.cls->vftable()[2] = (void*)c.write;
    // The registrar keeps the name pointer in its name maps: give it a copy that is never freed.
    const size_t n = strlen(c.name) + 1;
    char* kept = (char*)persistent(n);
    if (!kept) return false;
    memcpy(kept, c.name, n);
    const uint32_t got = ((Fn)kRegisterClass.addr)((void*)kRegistrar, nullptr, kept, &c.cls->type, (void*)c.factory, 0);
    if (got != c.opcode) {
        log_printf("reg: the registrar returned 0x%08X for '%s', expected 0x%08X", (unsigned)got, c.name,
                   (unsigned)c.opcode);
        return false;
    }
    log_printf("reg: class '%s' registered, opcode 0x%08X", c.name, (unsigned)got);
    return true;
}

bool register_race_handler(const Class& c, void* handler) {
    typedef int(__fastcall * Fn)(void* table, void* edx, void* td, void* handler, uint32_t adjustment);
    if (!g_in_ring || !c.cls || !handler) {
        log_printf("reg: register_race_handler('%s') outside the init ring or before define()", c.name);
        return false;
    }
    ((Fn)kRegisterRoomHandler.addr)((void*)kRaceHandlerTable, nullptr, &c.cls->type, handler, 0);
    log_printf("reg: GameRace handler 0x%08X registered for '%s'", (unsigned)(uintptr_t)handler, c.name);
    return true;
}

void* create(const Class& c) {
    typedef void*(__cdecl * NewFn)(size_t);
    typedef void*(__fastcall * CtorFn)(void* self, void* edx);
    if (!c.cls || c.size < 20) return nullptr;
    uint8_t* p = (uint8_t*)((NewFn)kOperatorNew.addr)(c.size);
    if (!p) return nullptr;
    memset(p, 0, c.size);
    ((CtorFn)kObjectCtor.addr)(p, nullptr);  // the::Object: vftable, reference count 0, +8 = 0
    *(uint32_t*)(p + 12) = 0;
    *(uint32_t*)(p + 16) = 0;
    *(void***)p = c.cls->vftable();
    return p;
}

void release(void* packet) {
    typedef int(__fastcall * Fn)(void*, void*);
    if (packet) ((Fn)kReleasePacket.addr)(packet, nullptr);
}

void send_to_member(void* room, uint32_t character, void* packet) {
    typedef int(__fastcall * Fn)(void* members, void* edx, uint32_t character, void* packet);
    InterlockedIncrement((volatile LONG*)((uint8_t*)packet + 4));
    ((Fn)kSendToMember.addr)((uint8_t*)room + kRoomMembers, nullptr, character, packet);
}

void broadcast(void* room, void* packet) {
    typedef int(__fastcall * Fn)(void* room, void* edx, void* packet);
    InterlockedIncrement((volatile LONG*)((uint8_t*)packet + 4));
    ((Fn)kRoomBroadcast.addr)(room, nullptr, packet);
}

void timer_set(void* room, uint32_t id, uint32_t ms) {
    typedef int(__fastcall * Fn)(void* room, void* edx, uint32_t id, uint32_t ms, uint32_t flag);
    ((Fn)kTimerSet.addr)(room, nullptr, id, ms, 1);
}

void timer_kill(void* room, uint32_t id) {
    typedef int(__fastcall * Fn)(void* room, void* edx, uint32_t id);
    ((Fn)kTimerKill.addr)(room, nullptr, id);
}

void finalize_all(void* room) {
    typedef int(__fastcall * Fn)(void* room, void* edx);
    ((Fn)kFinalizeAll.addr)(room, nullptr);
}

}  // namespace reg

bool install_reg(const Features&) {
    // No switch: the ring does nothing by itself, and every feature that calls the server needs these functions to
    // be the ones that were read.
    bool ok = expect(kRegisterClass);
    ok = expect(kRegistrarStub) && ok;
    ok = expect(kRegisterRoomHandler) && ok;
    ok = expect(kChooseRewardRegistration) && ok;
    ok = expect(kChooseRewardHandlerEnd) && ok;
    ok = expect(kObjectCtor) && ok;
    ok = expect(kOperatorNew) && ok;
    ok = expect(kPacketVtbl) && ok;
    ok = expect(kReleasePacket) && ok;
    ok = expect(kSendToMember) && ok;
    ok = expect(kRoomBroadcast) && ok;
    ok = expect(kTimerSet) && ok;
    ok = expect(kTimerKill) && ok;
    ok = expect(kFinalizeAll) && ok;
    ok = replace_call(kRoomTableInitCall, kRoomTableInit, (void*)hook_room_table_init, &g_table_init) && ok;
    return ok;
}

}  // namespace ra
}  // namespace rc627
