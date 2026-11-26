// rc627ra: per-thread "connection being serialized", development switches and the byte expectation helper.
//
// RaceAgent builds a packet's bytes inside the connection's serialization loop 0x6954F0 (thiscall, ecx = the TCP
// connection): the loop calls 0x4295C0 at 0x695663, which calls the packet's write slot. So the connection of the
// innermost active 0x6954F0 frame on the current thread tells where the bytes go. The slot is restored on exit,
// including when server code raises an exception through the wrapper (/EHa, destructor of Scope).
//
// A writer that runs outside any such frame (UDP send, a packet written into a file) sees no connection and stays
// in the 580 format; so does every connection that is not a ClientTcpCommunicator (the Center link).
#include <cstdio>
#include <cstring>

#include "../common/ini.h"
#include "../common/log.h"
#include "../gs/wire_recv.h"
#include "ra.h"

namespace rc627 {
namespace ra {
namespace {

__declspec(thread) void* t_out = nullptr;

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

void feature(const wchar_t* name, bool& value) { value = ini_feature(name, value); }

// ---- receive side (0.4.0) --------------------------------------------------------------------------------------------
// The transport receive loop 0x694930 is the same code as GameServer's 0x761AE0 (0x7EC bytes, the same instructions at
// the same offsets, only call targets differ), so the patch and the frame layout are those of rc627gs "recv"
// (src\gs\wire_recv.h): the tail of the "length mismatch" branch releases the packet, frees a large body buffer and
// arms the next receive for a game client; every other connection keeps the 580 behaviour.
__declspec(thread) void* t_in = nullptr;
ThisFn g_receive = nullptr;

int __fastcall hook_receive(void* self, void*) {
    struct Restore {
        void* value;
        ~Restore() { t_in = value; }
    } restore{t_in};
    t_in = self;
    return g_receive(self, nullptr);
}

volatile LONG g_recv_mismatch_count = 0;
bool resume_for(void* conn) { return is_client(conn); }

// cdecl(frame = ebp of 0x694930); non-zero = continue at the re-arm point
int __cdecl on_recv_mismatch(uint8_t* frame) {
    const gs::RecvMismatchFns fns = {resume_for, (int(__fastcall*)(void*, void*))kReleasePacket.addr,
                                     (void(__cdecl*)(void*))kDeleteArray.addr};
    const gs::RecvMismatch m = gs::recv_mismatch(frame, fns);
    const LONG n = InterlockedIncrement(&g_recv_mismatch_count);
    if (n <= 5 || n % 1000 == 0) {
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

// Entered by `jmp` from 0x694F72 with the registers and frame of 0x694930. No register is live at this point: the
// continuation reloads ecx from the frame and esi is restored by the function's own epilogue.
__declspec(naked) void recv_mismatch_stub() {
    __asm {
        push ebp
        call on_recv_mismatch
        add esp, 4
        test eax, eax
        jz original_tail
        mov eax, 0x6950F3  // kRecvRearm
        jmp eax
    original_tail:
        cmp dword ptr [ebp - 4], 0
        jz no_packet
        mov eax, 0x694F78  // the untouched rest of the tail: release the packet, jmp end
        jmp eax
    no_packet:
        mov eax, 0x694F8C  // the tail's own `jmp end`
        jmp eax
    }
}

typedef int(__fastcall* ReadFn)(void* self, void* edx, void* archive);  // thiscall(this, archive) ret 4
ReadFn g_destination_read = nullptr;
volatile LONG g_destination_read_count = 0;

int __fastcall hook_destination_read(void* object, void*, void* archive) {
    bool converted;
    const int result = destination_read(object, archive, reading_from_client(), &converted,
                                        [&]() { return g_destination_read(object, nullptr, archive); });
    if (converted) {
        const LONG n = InterlockedIncrement(&g_destination_read_count);
        if (n <= 5 || n % 1000 == 0)
            log_printf("destination: item #%ld id=%u received from a client, trailing u16 read", n,
                       *(const uint32_t*)((const uint8_t*)object + 12));
    }
    return result;
}

}  // namespace

void* in_conn() { return t_in; }

bool install_receive(const Features& f) {
    const uintptr_t loop = kReceiveLoop.addr;
    int32_t release_rel;
    memcpy(&release_rel, kRecvMismatchTail.bytes + 22, 4);
    // the stub's constants and the table name the same code: fixed offsets from the loop, the tail's call target
    if (kRecvMismatchTail.len != 31 || kRecvMismatchTail.addr != loop + 0x642 || kRecvMismatchTail.addr != 0x694F72 ||
        kRecvRearm.addr != loop + 0x7C3 || kRecvRearm.addr != 0x6950F3 || kRecvBigBufferFree.addr != loop + 0x71A ||
        kRecvMismatchTail.bytes[21] != 0xE8 || kRecvMismatchTail.bytes[26] != 0xE9 ||
        kRecvMismatchTail.addr + 26 + release_rel != kReleasePacket.addr) {
        log_printf("receive: table and stub disagree about the receive loop");
        return false;
    }
    bool ok = expect(kReceiveLoopEnd);
    ok = expect(kRecvMismatchTail) && ok;
    ok = expect(kRecvRearm) && ok;
    ok = expect(kRecvBigBufferFree) && ok;
    ok = expect(kDeleteArray) && ok;
    ok = expect(kReleasePacket) && ok;
    if (!ok) return false;
    ok = detour(kReceiveLoop, (ThisFn)hook_receive, &g_receive);
    if (ok && f.recv_resume) {
        uint8_t patch[6] = {0xE9, 0, 0, 0, 0, 0x90};
        const int32_t rel = (int32_t)((uintptr_t)recv_mismatch_stub - (kRecvMismatchTail.addr + 5));
        memcpy(patch + 1, &rel, 4);
        ok = patch_bytes("recv_mismatch_tail(0x694F72->stub)", kRecvMismatchTail.addr, kRecvMismatchTail.bytes, patch, 6);
    }
    if (ok && f.destination) {
        ok = expect(kDestinationReadEnd) && expect(kDestinationReadSlot);
        if (kDestinationReadSlot.addr != kDestinationVtbl + 4 ||
            *(const uint32_t*)kDestinationReadSlot.bytes != kDestinationRead.addr) {
            log_printf("receive: the::DestinationItem vtable slot 1 is not the listed reader");
            ok = false;
        }
        ok = ok && detour(kDestinationRead, (ReadFn)hook_destination_read, &g_destination_read);
    }
    return ok;
}

void* out_conn() { return t_out; }

bool install_connection_context() {
    // The loop must still reach the packet writers the way it was read, and the client class must be where the
    // vtable constant says, or the client/server decision would be wrong for every packet.
    bool ok = expect(kSerializeLoopWriteCall);
    ok = expect(kClientConnCtorVtbl) && ok;
    ok = expect(kClientConnOnPacketSlot) && ok;
    if (!ok) return false;
    return detour(kSerializeLoop, (ThisFn)hook_serialize, &g_serialize);
}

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

void load_features(Features& f) {
    feature(L"race_result", f.race_result);
    feature(L"match_member", f.match_member);
    feature(L"match_fee", f.match_fee);
    feature(L"npc", f.npc);
    feature(L"destination", f.destination);
    feature(L"no_choice_result", f.no_choice_result);
    feature(L"race_exp", f.race_exp);
    feature(L"match_reward", f.match_reward);
    feature(L"room_sp", f.room_sp);
    feature(L"pve_team_rank", f.pve_team_rank);
    feature(L"room_objects", f.room_objects);
    feature(L"file_write_trap", f.file_write_trap);
    feature(L"system_time", f.system_time);
    feature(L"decode_guard", f.decode_guard);
    feature(L"recv_resume", f.recv_resume);
}

}  // namespace ra
}  // namespace rc627
