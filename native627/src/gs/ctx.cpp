// rc627gs area "core": per-thread "current connection" for the transport receive (0x761AE0) and send (0x7626A0)
// loops, the session-end ring that lets the areas drop their per-connection state, and the game clock settings.
//
// Every body reader/writer that needs to know the peer runs inside one of the two loops on the same thread (that is
// how login627-server.js tracks it), so the current connection is a thread-local set on entry and restored on exit,
// including when the server code raises an exception through the wrapper (the destructor of Scope runs while the
// exception unwinds; /EHa).
#include "../common/log.h"
#include "gs.h"
#include "hook_table_core.h"

namespace rc627 {
namespace gs {
namespace {

__declspec(thread) void* t_in = nullptr;
__declspec(thread) void* t_out = nullptr;

typedef int(__fastcall* ThisFn)(void* self, void* edx);
ThisFn g_recv = nullptr;
ThisFn g_send = nullptr;
ThisFn g_end = nullptr;
ThisFn g_dtor = nullptr;

// Filled from DllMain only (single thread), read-only afterwards.
typedef void (*EndFn)(void* conn);
const int kMaxEndFns = 32;
EndFn g_end_fns[kMaxEndFns];
int g_end_count = 0;

struct Scope {
    void** slot;
    void* previous;
    Scope(void** s, void* conn) : slot(s), previous(*s) { *s = conn; }
    ~Scope() { *slot = previous; }
};

int __fastcall hook_recv(void* self, void*) {
    Scope s(&t_in, self);
    return g_recv(self, nullptr);
}

int __fastcall hook_send(void* self, void*) {
    Scope s(&t_out, self);
    return g_send(self, nullptr);
}

void forget(void* conn) {
    for (int i = 0; i < g_end_count; i++) g_end_fns[i](conn);
}

int __fastcall hook_end(void* self, void*) {
    forget(self);
    return g_end(self, nullptr);
}

int __fastcall hook_dtor(void* self, void*) {
    forget(self);
    return g_dtor(self, nullptr);
}

}  // namespace

void* in_conn() { return t_in; }
void* out_conn() { return t_out; }

void at_session_end(void (*fn)(void* conn)) {
    if (g_end_count < kMaxEndFns)
        g_end_fns[g_end_count++] = fn;
    else
        log_printf("at_session_end: table full, a per-connection state will not be dropped");
}

// No switch: every other area depends on the connection context.
bool install_core() {
    bool ok = load_time_config();
    ok = expect(kEnqueue) && expect(kReleasePacket) && ok;
    ok = detour(kRecvWrap, (ThisFn)hook_recv, &g_recv) && ok;
    ok = detour(kSendWrap, (ThisFn)hook_send, &g_send) && ok;
    ok = detour(kSessionEnd, (ThisFn)hook_end, &g_end) && ok;
    ok = detour(kConnDtor, (ThisFn)hook_dtor, &g_dtor) && ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
