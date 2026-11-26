// rc627gs area "s4": shared pieces of the stage 4 features (s4.h).
//   tick   ClientTcpCommunicator vtable slot 5 (0x8EA9B8) 0x566870 -> wrapper: on the 500 ms timer 6101 the tick
//          functions of the feature areas run (at most once a second per connection), then the server's timer
//          function 0x566870 is called as before.
// No switch: the areas that use the tick have their own switches; without them the wrapper only forwards.
#include "s4.h"

#include "../common/log.h"
#include "hook_table_reg.h"
#include "hook_table_s4.h"
#include "hook_table_time.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);
typedef void (*TickFn)(void* conn, uint64_t now_ms);

const int kMaxTicks = 16;
TickFn g_ticks[kMaxTicks];  // filled from DllMain only
int g_tick_count = 0;
s4::ConnMap<uint64_t>* g_last = nullptr;
const uint32_t kTimerHalfSecond = 6101;
const uint64_t kTickEveryMs = 1000;

int __fastcall slot_conn_timer(void* conn, void*, void* timer_id) {
    if ((uint32_t)(uintptr_t)timer_id == kTimerHalfSecond && g_tick_count && s4::logged_in(conn)) {
        const uint64_t now = s4::now_ms();
        const bool due = g_last->with(conn, [&](uint64_t& last) {
            if (last != 0 && now - last < kTickEveryMs) return false;
            last = now;
            return true;
        });
        if (due)
            for (int i = 0; i < g_tick_count; i++) g_ticks[i](conn, now);
    }
    return ((Method1)kConnTimer.addr)(conn, nullptr, timer_id);
}

void forget(void* conn) {
    if (g_last) g_last->erase(conn);
}

}  // namespace

namespace s4 {

void at_tick(TickFn fn) {
    if (g_tick_count < kMaxTicks)
        g_ticks[g_tick_count++] = fn;
    else
        log_printf("s4: tick table full, a feature will not run its periodic work");
}

DerivedClass* make_class(const char* name, BodyFn read, BodyFn write) {
    DerivedClass* cls = reg::derive(name, kPacketVtbl.addr, 5);
    if (!cls) return nullptr;
    if (read) cls->vftable()[1] = (void*)read;
    if (write) cls->vftable()[2] = (void*)write;
    return cls;
}

bool register_class(DerivedClass* cls, const char* name, void* factory, uint32_t opcode, void* handler) {
    if (!cls) return false;
    if (!reg::register_class(name, &cls->type, factory, opcode)) return false;
    return handler ? reg::register_client_handler(&cls->type, handler) : true;
}

void kick(void* conn, const wchar_t* source, int line) {
    typedef int(__fastcall * Fn)(void* conn, void* edx, const wchar_t* file, int line);
    ((Fn)kForcedLogOut.addr)(conn, nullptr, source, line);
}

}  // namespace s4

bool install_s4() {
    g_last = new s4::ConnMap<uint64_t>();
    at_session_end(forget);
    bool ok = expect(kForcedLogOut);
    // kConnTimer may already be detoured by the area "time": the slot still holds its address
    ok = patch_u32("conn_timer_slot5(0x566870->DLL)", kConnTimerSlot.addr, (uint32_t)kConnTimer.addr,
                   (uint32_t)(uintptr_t)slot_conn_timer) &&
         ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
