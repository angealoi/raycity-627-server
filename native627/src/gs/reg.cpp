// rc627gs area "reg": see reg.h.
#include "reg.h"

#include <cstring>
#include <new>

#include "../common/bootstrap.h"
#include "../common/log.h"
#include "gs.h"
#include "hook_table_core.h"
#include "hook_table_reg.h"

namespace rc627 {
namespace gs {
namespace {

const uintptr_t kRegistrar = 0x9622E4;        // class registrar object; its first dword is null until first use
const uintptr_t kClientMainGroup = 0x96C9CC;  // handler group of client connections
const uintptr_t kOperatorDeleteIat = 0x8D2230;

struct InitEntry {
    const char* what;
    bool (*fn)();
};
const int kMaxInit = 64;
InitEntry g_init[kMaxInit];  // filled from DllMain only, read by the ring
int g_init_count = 0;
volatile long g_ring_ran = 0;
bool g_in_ring = false;

typedef char(__fastcall* StartFn)(void* self, void* edx);

// Replaces `call 0x523E10` at 0x4EA989: thiscall(ecx=manager), no stack arguments, result in al.
char __fastcall hook_accept_start(void* self, void*) {
    if (InterlockedExchange(&g_ring_ran, 1) == 0) {
        log_printf("init ring: %d entr%s, thread %u", g_init_count, g_init_count == 1 ? "y" : "ies",
                   (unsigned)GetCurrentThreadId());
        g_in_ring = true;
        for (int i = 0; i < g_init_count; i++) {
            if (!g_init[i].fn()) fatal("init ring: '%s' failed; see the lines above", g_init[i].what);
            log_printf("init ring: %s done", g_init[i].what);
        }
        g_in_ring = false;
    }
    return ((StartFn)kAcceptStart.addr)(self, nullptr);
}

void* persistent(size_t size) {
    // Records that the EXE keeps pointers to for the life of the process; never freed. The DLL's own heap is fine:
    // the EXE only reads them.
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

void* type_descriptor(const char* class_name) {
    TypeDescriptor* td = (TypeDescriptor*)persistent(sizeof(TypeDescriptor));
    const void* type_info_vftable = *(const void* const*)kPacketTypeInfo.addr;
    if (!td || !make_type_descriptor(*td, type_info_vftable, class_name)) {
        log_printf("reg: no type descriptor for '%s' (name too long or out of memory)", class_name);
        return nullptr;
    }
    return td;
}

DerivedClass* derive(const char* class_name, uintptr_t model_vftable, int slots) {
    DerivedClass* cls = (DerivedClass*)persistent(sizeof(DerivedClass));
    if (!cls || !derive_class(*cls, (const void*)model_vftable, slots, class_name)) {
        log_printf("reg: cannot derive '%s' from the class with vftable 0x%08X", class_name, (unsigned)model_vftable);
        return nullptr;
    }
    return cls;
}

uint32_t register_class(const char* name, void* type_descriptor, void* factory, uint32_t expected_opcode) {
    typedef uint32_t(__fastcall * Fn)(void* self, void* edx, const char* name, void* td, void* factory, uint32_t id);
    if (!g_in_ring) {
        log_printf("reg: register_class('%s') outside the init ring", name);
        return 0;
    }
    if (!type_descriptor || !factory) {
        log_printf("reg: register_class('%s'): no type descriptor or factory", name);
        return 0;
    }
    const uint32_t opcode = class_opcode(name);
    if (opcode != expected_opcode) {
        log_printf("reg: '%s' has opcode 0x%08X, the caller expects 0x%08X", name, (unsigned)opcode,
                   (unsigned)expected_opcode);
        return 0;
    }
    if (*(const void* const*)kRegistrar == nullptr) {
        log_printf("reg: the class registrar is not constructed yet ('%s')", name);
        return 0;
    }
    // The registrar keeps the name pointer in its name maps: give it a copy that is never freed.
    const size_t n = strlen(name) + 1;
    char* kept = (char*)persistent(n);
    if (!kept) return 0;
    memcpy(kept, name, n);
    const uint32_t got = ((Fn)kRegisterClass.addr)((void*)kRegistrar, nullptr, kept, type_descriptor, factory, 0);
    if (got != opcode) {
        log_printf("reg: the registrar returned 0x%08X for '%s', expected 0x%08X", (unsigned)got, name, (unsigned)opcode);
        return 0;
    }
    log_printf("reg: class '%s' registered, opcode 0x%08X, factory 0x%08X", name, (unsigned)got,
               (unsigned)(uintptr_t)factory);
    return got;
}

bool register_client_handler(void* type_descriptor, void* handler) {
    typedef int(__fastcall * Fn)(void* group, void* edx, void* td, void* handler);
    if (!g_in_ring || !type_descriptor || !handler) {
        log_printf("reg: register_client_handler outside the init ring or without descriptor/handler");
        return false;
    }
    ((Fn)kRegisterHandler.addr)((void*)kClientMainGroup, nullptr, type_descriptor, handler);
    log_printf("reg: handler 0x%08X registered in the client main group for '%s'", (unsigned)(uintptr_t)handler,
               ((const TypeDescriptor*)type_descriptor)->name);
    return true;
}

void* new_packet(size_t size, void** vftable) {
    typedef void*(__cdecl * NewFn)(size_t);
    typedef void*(__fastcall * CtorFn)(void* self, void* edx);
    if (size < 20 || !vftable) return nullptr;
    uint8_t* p = (uint8_t*)((NewFn)kOperatorNew.addr)(size);
    if (!p) return nullptr;
    memset(p, 0, size);
    ((CtorFn)kObjectCtor.addr)(p, nullptr);  // the::Object: vftable, reference count 0, +8 = 0
    *(uint32_t*)(p + 12) = 0;
    *(uint32_t*)(p + 16) = 0;
    *(void***)p = vftable;
    return p;
}

void send(void* conn, void* packet) {
    typedef int(__fastcall * EnqueueFn)(void*, void*, void*);
    InterlockedIncrement((volatile LONG*)((uint8_t*)packet + 4));
    ((EnqueueFn)kEnqueue.addr)(conn, nullptr, packet);
}

void release(void* packet) {
    typedef int(__fastcall * Fn)(void*, void*);
    ((Fn)kReleasePacket.addr)(packet, nullptr);
}

}  // namespace reg

// No switch: the ring does nothing by itself; the areas that queue work in it have their own switches.
bool install_reg() {
    bool ok = expect(kAcceptStart) && expect(kRegisterClass) && expect(kRegisterHandler) && expect(kObjectCtor) &&
              expect(kOperatorNew) && expect(kPacketTypeInfo) && expect(kPacketVtbl) && expect(kEnqueue) &&
              expect(kReleasePacket);
    // the slot is an import address table entry: filled by the loader before any DllMain of this DLL runs
    if (*(const void* const*)kOperatorDeleteIat == nullptr) {
        log_printf("reg: operator delete import slot 0x%08X is empty", (unsigned)kOperatorDeleteIat);
        ok = false;
    }
    ok = call_replace("init_ring(0x4EA989)", kInitCall.addr, kAcceptStart.addr, (void*)hook_accept_start, nullptr) && ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
