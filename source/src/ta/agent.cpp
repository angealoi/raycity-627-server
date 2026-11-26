// rc627 agents: shared implementation (see agent.h). Compiled into each agent DLL.
//
// A 580 agent builds a packet's bytes inside the connection's serialization loop (thiscall, ecx = the TCP
// connection): the loop calls the "write object" dispatcher, which calls the packet's write slot. So the connection of
// the innermost active loop frame on the current thread tells where the bytes go. The slot is restored on exit,
// including when server code raises an exception through the wrapper (/EHa, destructor of Scope).
#include "agent.h"

#include <cstdio>

#include "../common/ini.h"
#include "../common/log.h"
#include "../gs/wire_recv.h"

namespace rc627 {
namespace agent {
namespace {

__declspec(thread) void* t_out = nullptr;
uintptr_t g_client_vtbl = 0;

typedef int(__fastcall* ThisFn)(void* self, void* edx);
ThisFn g_serialize = nullptr;

struct Scope {
    void* previous;
    explicit Scope(void* conn) : previous(t_out) { t_out = conn; }
    ~Scope() { t_out = previous; }
};

int __fastcall hook_serialize(void* self, void*) {
    Scope s(self);
    return g_serialize(self, nullptr);
}

typedef int(__fastcall* WriteFn)(void* self, void* edx, void* archive);  // thiscall(this, archive) ret 4
WriteFn g_destination = nullptr;
uintptr_t g_destination_vtbl = 0;
volatile LONG g_destination_count = 0;

int __fastcall hook_destination(void* object, void*, void* archive) {
    bool converted;
    const int result = destination_write(object, archive, writing_to_client(), g_destination_vtbl, &converted,
                                         [&]() { return g_destination(object, nullptr, archive); });
    LONG n;
    if (converted && should_log(&g_destination_count, &n))
        log_printf("destination: item #%ld id=%u appended u16 0", n, *(const uint32_t*)((const uint8_t*)object + 12));
    return result;
}

// ---- receive side ----------------------------------------------------------------------------------------------------
__declspec(thread) void* t_in = nullptr;
ThisFn g_receive = nullptr;

int __fastcall hook_receive(void* self, void*) {
    void* const previous = t_in;
    struct Restore {
        void* value;
        ~Restore() { t_in = value; }
    } restore{previous};
    t_in = self;
    return g_receive(self, nullptr);
}

WriteFn g_destination_read = nullptr;
uintptr_t g_destination_read_vtbl = 0;
volatile LONG g_destination_read_count = 0;

int __fastcall hook_destination_read(void* object, void*, void* archive) {
    bool converted;
    const int result = destination_read(object, archive, reading_from_client(), g_destination_read_vtbl, &converted,
                                        [&]() { return g_destination_read(object, nullptr, archive); });
    LONG n;
    if (converted && should_log(&g_destination_read_count, &n))
        log_printf("destination: item #%ld id=%u received from a client, trailing u16 read", n,
                   *(const uint32_t*)((const uint8_t*)object + 12));
    return result;
}

// "length mismatch" tail (see agent.h). The frame offsets are those of gs\wire_recv.h.
uintptr_t g_recv_rearm = 0, g_recv_tail_release = 0, g_recv_tail_end = 0;
int(__fastcall* g_recv_release)(void*, void*) = nullptr;
void(__cdecl* g_recv_delete)(void*) = nullptr;
volatile LONG g_recv_mismatch_count = 0;

bool resume_for(void* conn) { return is_client(conn, g_client_vtbl); }

// cdecl(frame = ebp of the receive loop); non-zero = continue at the re-arm point
int __cdecl on_recv_mismatch(uint8_t* frame) {
    const gs::RecvMismatchFns fns = {resume_for, g_recv_release, g_recv_delete};
    const gs::RecvMismatch m = gs::recv_mismatch(frame, fns);
    LONG n;
    if (should_log(&g_recv_mismatch_count, &n)) {
        if (m.resumed)
            log_printf("recv: #%ld length mismatch opcode 0x%08X, %u bytes (with opcode) from a client: packet "
                       "dropped, connection keeps receiving%s",
                       n, (unsigned)m.opcode, (unsigned)m.length, m.freed_big_buffer ? " (large body buffer freed)" : "");
        else
            log_printf("recv: #%ld length mismatch opcode 0x%08X, %u bytes (with opcode) on a server link (connection "
                       "vtable 0x%08X): original behaviour, this link stops receiving",
                       n, (unsigned)m.opcode, (unsigned)m.length, m.conn ? (unsigned)*(uintptr_t*)m.conn : 0u);
    }
    return m.resumed ? 1 : 0;
}

// Entered by `jmp` from the tail with the registers and frame of the receive loop. No register is live at this
// point: the continuation reloads ecx from the frame and esi is restored by the function's own epilogue.
__declspec(naked) void recv_mismatch_stub() {
    __asm {
        push ebp
        call on_recv_mismatch
        add esp, 4
        test eax, eax
        jz original_tail
        jmp dword ptr [g_recv_rearm]
    original_tail:
        cmp dword ptr [ebp - 4], 0
        jz no_packet
        jmp dword ptr [g_recv_tail_release]
    no_packet:
        jmp dword ptr [g_recv_tail_end]
    }
}

}  // namespace

bool expect(const Site& s) {
    if (bytes_match(s.addr, s.bytes, s.len)) return true;
    char want[160];
    size_t o = 0;
    for (size_t i = 0; i < s.len && o + 4 < sizeof(want); i++)
        o += (size_t)_snprintf_s(want + o, sizeof(want) - o, _TRUNCATE, "%02X ", s.bytes[i]);
    log_printf("expect FAIL %s @0x%08X: bytes [%s] not present (or unreadable)", s.name, (unsigned)s.addr, want);
    return false;
}

bool replace_call(const Site& call, const Site& target, void* hook, void** original) {
    if (!expect(call) || !expect(target)) return false;
    uintptr_t old_target = 0;
    if (!call_replace(call.name, call.addr, target.addr, hook, &old_target)) return false;
    if (original) *original = (void*)old_target;
    return true;
}

bool feature(const wchar_t* name, bool default_value) { return ini_feature(name, default_value); }

bool should_log(volatile LONG* counter, LONG* n) {
    *n = InterlockedIncrement(counter);
    return *n <= 5 || *n % 1000 == 0;
}

void* out_conn() { return t_out; }
bool writing_to_client() { return is_client(t_out, g_client_vtbl); }

bool install_connection_context(const ConnectionSites& sites) {
    // The loop must still reach the packet writers the way it was read, and the client class must be where the
    // vtable constant says, or the client/server decision would be wrong for every packet.
    bool ok = expect(*sites.loop_write_call);
    ok = expect(*sites.loop_end) && ok;
    ok = expect(*sites.ctor_vtbl) && ok;
    ok = expect(*sites.on_packet_slot) && ok;
    // the constructor stores exactly the vtable the decision compares against, and the slot belongs to that vtable
    if (sites.ctor_vtbl->len != 6 || *(const uint32_t*)(sites.ctor_vtbl->bytes + 2) != sites.client_vtbl ||
        sites.on_packet_slot->addr != sites.client_vtbl + 4 * 12) {
        log_printf("connection context: the table's client vtable 0x%08X does not match its own sites",
                   (unsigned)sites.client_vtbl);
        ok = false;
    }
    if (!ok) return false;
    g_client_vtbl = sites.client_vtbl;
    return detour(*sites.loop, (ThisFn)hook_serialize, &g_serialize);
}

bool install_destination(const Site& write, const Site& end, const Site& slot, uintptr_t destination_vtbl) {
    bool ok = expect(end);
    ok = expect(slot) && ok;
    if (slot.addr != destination_vtbl + 4 * 2 || slot.len != 4 || *(const uint32_t*)slot.bytes != write.addr) {
        log_printf("destination: vtable 0x%08X slot 2 is not the listed writer", (unsigned)destination_vtbl);
        ok = false;
    }
    if (!ok) return false;
    g_destination_vtbl = destination_vtbl;
    return detour(write, (WriteFn)hook_destination, &g_destination);
}

void* in_conn() { return t_in; }
bool reading_from_client() { return is_client(t_in, g_client_vtbl); }

bool install_receive(const ReceiveSites& sites, bool resume) {
    if (!g_client_vtbl) {
        log_printf("receive: install_connection_context must run first");
        return false;
    }
    bool ok = expect(*sites.tail);
    ok = expect(*sites.rearm) && ok;
    ok = expect(*sites.big_free) && ok;
    ok = expect(*sites.delete_array) && ok;
    ok = expect(*sites.release) && ok;
    // the table lists the loop this code was read for: fixed offsets, the tail's `jz +14h`, its `call release` and
    // its `jmp end` (which is the instruction right behind the listed bytes' jump)
    const Site& tail = *sites.tail;
    int32_t release_rel = 0;
    if (tail.len == 31) memcpy(&release_rel, tail.bytes + 22, 4);
    static const uint8_t kTailHead[6] = {0x83, 0x7D, 0xFC, 0x00, 0x74, 0x14};
    if (tail.len != 31 || memcmp(tail.bytes, kTailHead, 6) != 0 || tail.bytes[21] != 0xE8 || tail.bytes[26] != 0xE9 ||
        tail.addr + 26 + release_rel != sites.release->addr || tail.addr != sites.loop->addr + kRecvTailOffset ||
        sites.rearm->addr != sites.loop->addr + kRecvRearmOffset ||
        sites.big_free->addr != sites.loop->addr + kRecvBigFreeOffset || sites.delete_array->len != 6 ||
        sites.delete_array->bytes[0] != 0xFF || sites.delete_array->bytes[1] != 0x25) {
        log_printf("receive: the table's receive loop sites do not have the expected shape");
        ok = false;
    }
    if (!ok) return false;
    ok = detour(*sites.loop, (ThisFn)hook_receive, &g_receive);
    if (!resume || !ok) return ok;
    g_recv_rearm = sites.rearm->addr;
    g_recv_tail_release = tail.addr + 6;  // the untouched rest of the tail: release the packet, jmp end
    g_recv_tail_end = tail.addr + 26;     // the tail's own `jmp end`
    g_recv_release = (int(__fastcall*)(void*, void*))sites.release->addr;
    g_recv_delete = (void(__cdecl*)(void*))sites.delete_array->addr;
    uint8_t patch[6] = {0xE9, 0, 0, 0, 0, 0x90};
    const int32_t rel = (int32_t)((uintptr_t)recv_mismatch_stub - (tail.addr + 5));
    memcpy(patch + 1, &rel, 4);
    // only the first 6 bytes change; patch_bytes compares exactly those
    return patch_bytes("recv_mismatch_tail(->stub)", tail.addr, tail.bytes, patch, 6);
}

bool install_destination_read(const Site& read, const Site& end, const Site& slot, uintptr_t destination_vtbl) {
    bool ok = expect(end);
    ok = expect(slot) && ok;
    if (slot.addr != destination_vtbl + 4 * 1 || slot.len != 4 || *(const uint32_t*)slot.bytes != read.addr) {
        log_printf("destination: vtable 0x%08X slot 1 is not the listed reader", (unsigned)destination_vtbl);
        ok = false;
    }
    if (!g_receive) {
        log_printf("destination: install_receive must run first");
        ok = false;
    }
    if (!ok) return false;
    g_destination_read_vtbl = destination_vtbl;
    return detour(read, (WriteFn)hook_destination_read, &g_destination_read);
}

bool patch_trap(const Site& site) {
    if (site.len != 3 || site.bytes[2] != 0xCC) return false;
    const uint8_t replacement[3] = {site.bytes[0], site.bytes[1], 0x90};
    return expect(site) && patch_bytes(site.name, site.addr, site.bytes, replacement, site.len);
}

bool patch_system_time(const Site& site) {
    static const uint8_t kReplacement[6] = {0x58, 0x31, 0xC0, 0x40, 0x90, 0x90};
    if (site.len != 6 || site.bytes[0] != 0xFF || site.bytes[1] != 0x15) return false;
    return expect(site) && patch_bytes(site.name, site.addr, site.bytes, kReplacement, site.len);
}

}  // namespace agent
}  // namespace rc627
