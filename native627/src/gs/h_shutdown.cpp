// rc627gs area "shutdown" (stage 4, feature 09, patch list E14): the shutdown hours for minors.
//   shutdown   init ring: classes PcShutdownEvent (0x2F410611, GS -> client, made by the DLL) and PcShutdownClose
//              (0x2F280605, client -> GS, empty body) with a handler.
//              login: the result of the login route in the PqUserLogin handler (0x555D99) goes through a filter; an
//              accepted login of a restricted account inside the hours is answered with PrUserLogin{0, 13}
//              (stLoginShutDownTime) by the handler's own failure reply (call 0x555DB8).
//              tick: a connected restricted account gets one notice (kind 1) in the 10 minutes before the hours and
//              kind 2 when they start; the client then sends PcShutdownClose after 10 s and exits. A connection
//              that is still there 15 s after kind 2 is ended by the server (forced log-out, DLL line 90001).
// The birth year is the session field +0xC46 that the login procedure (InitFromAS / InitFromLocal OUT @BirthYear)
// fills. Policy and texts are arbitrary (wire_shutdown.h); the texts are built in because the server string table
// has no entry for them. No JS prototype.
#include "../common/log.h"
#include "gs.h"
#include "hook_table_shutdown.h"
#include "s4.h"
#include "wire_shutdown.h"

namespace rc627 {
namespace gs {
namespace {

const uint32_t kOpShutdownEvent = 0x2F410611;
const uint32_t kOpShutdownClose = 0x2F280605;
const int kLineShutdownKick = 90001;

// Korean, written as escapes so the source stays ASCII. Notice: "You are subject to the shutdown rule. The
// connection ends in 10 minutes (00:00)."  Close: "Shutdown hours (00:00~06:00). The connection is ended."
const wchar_t kTextNotice[] =
    L"\uC167\uB2E4\uC6B4\uC81C \uC801\uC6A9 \uB300\uC0C1\uC785\uB2C8\uB2E4. 10\uBD84 \uB4A4(00:00) "
    L"\uC811\uC18D\uC774 \uC885\uB8CC\uB429\uB2C8\uB2E4.";
const wchar_t kTextClose[] =
    L"\uC167\uB2E4\uC6B4\uC81C \uC801\uC6A9 \uC2DC\uAC04(00:00~06:00)\uC785\uB2C8\uB2E4. "
    L"\uC811\uC18D\uC744 \uC885\uB8CC\uD569\uB2C8\uB2E4.";

DerivedClass* g_event_class = nullptr;
DerivedClass* g_close_class = nullptr;
s4::ConnMap<ShutdownState>* g_state = nullptr;

bool restricted_now(void* conn, ShutdownPhase* phase) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    *phase = shutdown_phase(t.wHour, t.wMinute);
    // the evening notice belongs to the day that is about to start; the age is taken at the current date
    return shutdown_target(s4::birth_year(conn), t.wYear);
}

// ---- classes -----------------------------------------------------------------------------------------------------
int __fastcall event_write(void* packet, void*, void* serializer) {
    return shutdown_event_write(*(const ShutdownEventBody*)((const uint8_t*)packet + 20), serializer);
}
void* __cdecl event_factory() { return s4::new_packet(g_event_class, kShutdownEventSize); }
void* __cdecl close_factory() { return s4::new_packet(g_close_class, 20); }

bool send_event(void* conn, uint8_t kind, const wchar_t* text) {
    uint8_t* p = (uint8_t*)event_factory();
    if (!p) return false;
    shutdown_event_fill(*(ShutdownEventBody*)(p + 20), kind, text);
    reg::send(conn, p);
    return true;
}

// PcShutdownClose: thiscall(ecx=connection, packet) retn 4; releases the packet
int __fastcall close_handler(void* conn, void*, void* packet) {
    log_printf("shutdown: PcShutdownClose from network id %u (the client exits by itself)",
               (unsigned)s4::network_id(conn));
    if (packet) reg::release(packet);
    return 0;
}

bool init_shutdown() {
    g_event_class = s4::make_class("PcShutdownEvent", nullptr, event_write);
    g_close_class = s4::make_class("PcShutdownClose", nullptr, nullptr);
    return s4::register_class(g_event_class, "PcShutdownEvent", (void*)event_factory, kOpShutdownEvent, nullptr) &&
           s4::register_class(g_close_class, "PcShutdownClose", (void*)close_factory, kOpShutdownClose,
                              (void*)close_handler);
}

// ---- connected accounts ----------------------------------------------------------------------------------------------
void on_tick(void* conn, uint64_t now) {
    ShutdownPhase phase;
    if (!restricted_now(conn, &phase)) return;
    const ShutdownAction action =
        g_state->with(conn, [&](ShutdownState& s) { return shutdown_step(s, phase, now); });
    switch (action) {
        case kShutdownSendNotice:
            send_event(conn, kShutdownKindNotice, kTextNotice);
            log_printf("shutdown: notice (kind 1) sent, network id %u birth year %u", (unsigned)s4::network_id(conn),
                       (unsigned)s4::birth_year(conn));
            break;
        case kShutdownSendClose:
            send_event(conn, kShutdownKindClose, kTextClose);
            log_printf("shutdown: close (kind 2) sent, network id %u birth year %u", (unsigned)s4::network_id(conn),
                       (unsigned)s4::birth_year(conn));
            break;
        case kShutdownKick:
            log_printf("shutdown: network id %u still connected %u ms after kind 2: forced log-out %d",
                       (unsigned)s4::network_id(conn), (unsigned)kShutdownCloseGraceMs, kLineShutdownKick);
            s4::kick(conn, L"rc627gs\\h_shutdown.cpp", kLineShutdownKick);
            break;
        default:
            break;
    }
}

void forget(void* conn) {
    if (g_state) g_state->erase(conn);
}

// ---- login -----------------------------------------------------------------------------------------------------------
int __stdcall route_result_filter(void* conn, int result) {
    if (result != kRouteAccepted) return result;
    ShutdownPhase phase;
    const bool target = restricted_now(conn, &phase);
    const int filtered = login_route_filter(result, target && phase == kShutdownClosed);
    if (filtered != result)
        log_printf("shutdown: login refused with code 13, account %u birth year %u", (unsigned)s4::account_id(conn),
                   (unsigned)s4::birth_year(conn));
    return filtered;
}

// Called from 0x555D99 in place of `mov [ebp-204h],eax` (ebp is the handler's frame; [ebp-200h] = connection).
__declspec(naked) void stub_route_result() {
    __asm {
        push eax
        push dword ptr [ebp - 0x200]
        call route_result_filter
        mov dword ptr [ebp - 0x204], eax
        ret
    }
}

typedef int(__fastcall* FailFn)(void* conn, void* edx, uint32_t code);
// Replaces `call 0x5565E0` at 0x555DB8: thiscall(ecx=connection, code) retn 4.
int __fastcall hook_route_fail(void* conn, void*, uint32_t code) {
    return ((FailFn)kLoginFail.addr)(conn, nullptr, login_fail_code(code));
}

}  // namespace

// Switch of this area (development only): shutdown.
bool install_shutdown() {
    if (!dev_switch(L"shutdown")) return true;
    g_state = new s4::ConnMap<ShutdownState>();
    at_session_end(forget);
    s4::at_tick(on_tick);
    reg::at_init("shutdown", init_shutdown);
    bool ok = expect(kLoginRouteResultNext) && expect(kLoginRouteFailArgs) && expect(kLoginFail);
    uint8_t call_stub[6] = {0xE8, 0, 0, 0, 0, 0x90};
    const uint32_t rel = (uint32_t)(uintptr_t)stub_route_result - (uint32_t)(kLoginRouteResult.addr + 5);
    memcpy(call_stub + 1, &rel, 4);
    ok = patch_bytes("login_route_result(0x555D99)", kLoginRouteResult.addr, kLoginRouteResult.bytes, call_stub,
                     sizeof(call_stub)) &&
         ok;
    ok = call_replace("login_route_fail(0x555DB8)", kLoginRouteFailCall.addr, kLoginFail.addr, (void*)hook_route_fail,
                      nullptr) &&
         ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
