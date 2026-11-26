// rc627gs area "time": time of day. Originals: time-change627-server.js (timer), time-change627-wire.js (opcode selector, channel
// list), time-change627-clock.js, time_change627_wire.py (channel list attribute), packets627-wire.js (jewel opcode).
//
//   timer     kConnTimer (timer id 6101, every 500 ms per connection): when the phase differs from the last one sent
//             on this connection (or the session is new), queue PcUpdateTimeChange (byte packet, stamp 0x40FE06EB)
//   selector  the opcode lookup call at 0x40289D is redirected to a function that answers the 627 stamps the 580
//             lookup (0x739830) does not know (time change, PrRemoveJewelItem). The play event packets are classes
//             of their own since 0.4 (h_play.cpp) and no longer pass through here.
//   channels  the channel list is the server list file held as a compressed binary XML MemBlock; for client
//             connections each serverlist/server/channel gets timeEnvironment=<phase>. The server's own zlib 1.2.3
//             (0x8A8580 uncompress, 0x8A8630 compress2) does the inflate/deflate.
#include <intrin.h>

#include <cstring>
#include <map>
#include <vector>

#include "../codec/channel_codec.h"
#include "../common/log.h"
#include "gs.h"
#include "hook_table_core.h"
#include "hook_table_time.h"
#include "wire.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);

// ---- timer --------------------------------------------------------------------------------------------------------
struct TimeSession {
    uint32_t network_id;
    int phase;
};
SRWLOCK g_lock = SRWLOCK_INIT;
std::map<void*, TimeSession>* g_sessions = nullptr;
Method1 g_timer = nullptr;  // thiscall(ecx=connection, timer id) retn 4
// what the opcode selector (below) answers; each is true only when the selector is installed
bool g_sel_time = false, g_sel_jewel = false;

struct Guard {
    Guard() { AcquireSRWLockExclusive(&g_lock); }
    ~Guard() { ReleaseSRWLockExclusive(&g_lock); }
};

bool queue_byte_packet(void* conn, uint32_t stamp, uint8_t value) {
    typedef void*(__cdecl * NewFn)();
    typedef int(__fastcall * EnqueueFn)(void*, void*, void*);
    uint8_t* p = (uint8_t*)((NewFn)kNewBytePacket.addr)();
    if (!p) return false;
    *(uint32_t*)(p + 4) = 1;
    *(uint32_t*)(p + 16) = stamp;
    *(uint8_t*)(p + 20) = value;
    ((EnqueueFn)kEnqueue.addr)(conn, nullptr, p);
    return true;
}

void on_timer(void* conn) {
    const uint8_t* c = (const uint8_t*)conn;
    if (!g_sel_time) return;  // no selector, no time packet: it would be sent with the lucky rain opcode
    if (!is_client(conn) || *(const uint32_t*)(c + kConnState) != 1 || c[kConnNoCharacter] != 0) return;
    const uint32_t network = *(const uint32_t*)(c + kConnNetworkId);
    if (network == 0) return;
    const int phase = current_phase();
    bool first;
    {
        Guard g;
        auto it = g_sessions->find(conn);
        first = it == g_sessions->end() || it->second.network_id != network;
        if (!first && it->second.phase == phase) return;
    }
    // queued outside the lock: the enqueue may end the session, which takes the same lock (session end hooks)
    if (!queue_byte_packet(conn, kOpTimeChange, (uint8_t)phase)) {
        log_printf("time change: packet allocation failed");
        return;
    }
    {
        Guard g;
        (*g_sessions)[conn] = TimeSession{network, phase};
    }
    log_printf("time change queued: phase %d network id %u", phase, (unsigned)network);
    if (first && *(const uint8_t*)kLuckyRainActive == 1 && queue_byte_packet(conn, 0, 1))
        log_printf("lucky rain initial sync queued: network id %u", (unsigned)network);
}

int __fastcall hook_timer(void* conn, void*, void* timer_id) {
    if ((uint32_t)(uintptr_t)timer_id == 6101) on_timer(conn);
    return g_timer(conn, nullptr, timer_id);
}

// ---- opcode selector -------------------------------------------------------------------------------------------------
typedef uint32_t(__fastcall* LookupFn)(void* self, void* edx, void* packet);

uint32_t __fastcall hook_select(void* self, void*, void* packet) {
    if (packet) {
        const uint8_t* p = (const uint8_t*)packet;
        const uintptr_t vt = *(const uintptr_t*)p;
        const uint32_t stamp = *(const uint32_t*)(p + 16);
        if (g_sel_time && vt == kBytePacketVtbl && stamp == kOpTimeChange) return kOpTimeChange;
        if (g_sel_jewel && vt == kRemoveJewelVtbl && is_client(out_conn())) {
            uint32_t op = ((LookupFn)kOpcodeLookup.addr)(self, nullptr, packet);
            if (op == kOp580RemoveJewel) return kOpResetSocket;
            log_printf("remove jewel: unexpected native opcode 0x%08X, left unchanged", (unsigned)op);
            return op;
        }
    }
    return ((LookupFn)kOpcodeLookup.addr)(self, nullptr, packet);
}

// ---- channel list ---------------------------------------------------------------------------------------------------
struct ListSelection {
    void* wrapper;  // the serializer the list packet is written to
    void* source;   // the packet's MemBlock
};
__declspec(thread) ListSelection t_list = {nullptr, nullptr};

// Replacement MemBlock per thread (only the length at +8 and data pointer at +12 are read by the writer);
// replaced by the thread's next conversion, like channelListBuffers in the JS.
struct Converted {
    uint8_t storage[16];
    std::vector<uint8_t> bytes;
};
__declspec(thread) Converted* t_converted = nullptr;

Method1 g_list_write = nullptr;
typedef int(__cdecl* WriteBlockFn)(void* serializer, void* block);
WriteBlockFn g_write_block = nullptr;

int __fastcall hook_list_write(void* packet, void*, void* serializer) {
    ListSelection previous = t_list;
    if (*(uintptr_t*)packet == kChannelListVtbl && is_client(out_conn())) {
        void* source = *(void**)((uint8_t*)packet + 20);
        if (source) t_list = ListSelection{serializer, source};
    }
    struct Restore {
        ListSelection p;
        ~Restore() { t_list = p; }
    } restore{previous};
    return g_list_write(packet, nullptr, serializer);
}

// Returns a MemBlock-shaped replacement, or null (reason logged) to leave the native list untouched.
void* convert_list(void* block) {
    typedef int(__cdecl * UncompressFn)(void* dest, uint32_t* destLen, const void* src, uint32_t srcLen);
    typedef int(__cdecl * Compress2Fn)(void* dest, uint32_t* destLen, const void* src, uint32_t srcLen, int level);
    const uint8_t* b = (const uint8_t*)block;
    const uint32_t size = *(const uint32_t*)(b + 8);
    const uint8_t* data = *(const uint8_t* const*)(b + 12);
    if (size == 0 || size > 65520 || !data) return nullptr;

    std::string err;
    codec::WrapperView view;
    if (!codec::wrapper_parse(data, size, view, err)) { log_printf("channel time: %s", err.c_str()); return nullptr; }
    std::vector<uint8_t> plain(view.plain_size ? view.plain_size : 1);
    uint32_t plain_len = view.plain_size;
    if (((UncompressFn)kUncompress.addr)(plain.data(), &plain_len, view.deflated, (uint32_t)view.deflated_size) != 0 ||
        plain_len != view.plain_size) {
        log_printf("channel time: the native channel list did not inflate to its declared size");
        return nullptr;
    }
    if (codec::adler32_start0(plain.data(), plain_len) != view.checksum) {
        log_printf("channel time: the native channel list checksum does not match");
        return nullptr;
    }
    const int phase = current_phase();
    std::vector<uint8_t> tree;
    if (!codec::channel_add_time_environment(plain.data(), plain_len, phase, tree, err)) {
        log_printf("channel time: %s", err.c_str());
        return nullptr;
    }
    std::vector<uint8_t> deflated(tree.size() + tree.size() / 8 + 64);
    uint32_t deflated_len = (uint32_t)deflated.size();
    if (((Compress2Fn)kCompress2.addr)(deflated.data(), &deflated_len, tree.data(), (uint32_t)tree.size(), 9) != 0) {
        log_printf("channel time: compress2 failed");
        return nullptr;
    }
    std::vector<uint8_t> wire = codec::wrapper_build(codec::adler32_start0(tree.data(), tree.size()),
                                                     (uint32_t)tree.size(), deflated.data(), deflated_len);
    if (wire.size() > 65520) {
        log_printf("channel time: converted list is %u bytes, over the native frame", (unsigned)wire.size());
        return nullptr;
    }
    if (!t_converted) t_converted = new Converted();
    Converted* c = t_converted;
    c->bytes.swap(wire);
    memset(c->storage, 0, sizeof(c->storage));
    *(uint32_t*)(c->storage + 8) = (uint32_t)c->bytes.size();
    *(const uint8_t**)(c->storage + 12) = c->bytes.data();
    log_printf("channel time: phase %d, list %u -> %u bytes", phase, (unsigned)size, (unsigned)c->bytes.size());
    return c->storage;
}

int __cdecl hook_write_block(void* serializer, void* block) {
    if (t_list.wrapper == serializer && t_list.source == block) {
        if (void* replacement = convert_list(block)) block = replacement;
    }
    return g_write_block(serializer, block);
}

void time_session_forget(void* conn) {
    if (!g_sessions) return;
    Guard g;
    g_sessions->erase(conn);
}

}  // namespace

// Switches of this area (development only): time_change, remove_jewel, channel_time.
bool install_time() {
    bool ok = true;
    const bool time_change = dev_switch(L"time_change");
    const bool remove_jewel = dev_switch(L"remove_jewel");
    // The selector first. A time packet is the server's one-byte packet, whose native opcode is
    // PcUpdateLuckyRainEvent's (0x61B408AA); only the selector sends it as PcUpdateTimeChange. Without the selector a
    // time packet would switch the client's weather to rain, so the timer is installed only when the selector is
    // (bonus-capsule-and-lucky-rain.md 2.5). The failure itself still ends the start-up (return false -> 0x627).
    bool selector = false;
    if (time_change || remove_jewel) {
        selector = expect(kOpcodeLookup) &&
                   call_replace("opcode_selector(0x40289D)", kOpcodeCall.addr, kOpcodeLookup.addr, (void*)hook_select, nullptr);
        ok = selector && ok;
    }
    g_sel_time = time_change && selector;
    g_sel_jewel = remove_jewel && selector;
    if (time_change && selector) {
        at_session_end(time_session_forget);
        g_sessions = new std::map<void*, TimeSession>();
        ok = expect(kNewBytePacket) && expect(kEnqueue) && ok;
        ok = detour(kConnTimer, (Method1)hook_timer, &g_timer) && ok;
    } else if (time_change) {
        log_printf("time change: the opcode selector is not installed, so the time timer is not installed either "
                   "(a time packet would leave as PcUpdateLuckyRainEvent)");
    }
    if (dev_switch(L"channel_time")) {
        ok = expect(kUncompress) && expect(kCompress2) && ok;
        ok = detour(kChannelListWrite, (Method1)hook_list_write, &g_list_write) && ok;
        ok = detour(kWriteMemBlock, (WriteBlockFn)hook_write_block, &g_write_block) && ok;
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
