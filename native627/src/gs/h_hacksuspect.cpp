// rc627gs area "hacksuspect" (stage 4, feature 18, patch list G02).
//   hack_suspect   PqHackSuspect handler 0x5827A0 detoured: the type (packet +20) is judged by the rule in
//                  wire_hacksuspect.h before the 580 handler runs; the handler's forced log-out for "type != 99"
//                  (call at 0x582D19, line 8920) goes through the DLL and is made only when the rule says so.
// The 580 handler itself still writes its "Client Hacking Suspect: ... type[%d]" line to the server log and
// releases the packet in every path. No JS prototype. The rule is arbitrary (see wire_hacksuspect.h).
#include "../common/log.h"
#include "gs.h"
#include "h_anticheat.h"
#include "hook_table_hacksuspect.h"
#include "hook_table_s4.h"
#include "s4.h"
#include "wire_hacksuspect.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);
typedef int(__fastcall* KickFn)(void* conn, void* edx, const wchar_t* file, int line);

Method1 g_handler = nullptr;
s4::ConnMap<HackState>* g_state = nullptr;
// verdict of the request the calling thread is handling (the kick call is reached inside the handler)
__declspec(thread) int t_verdict = kHackKick;
__declspec(thread) bool t_inside = false;

int __fastcall hook_handler(void* conn, void*, void* packet) {
    if (!packet || !is_client(conn)) return g_handler(conn, nullptr, packet);
    const uint32_t type = *(const uint32_t*)((const uint8_t*)packet + 20);  // read before the handler releases it
    uint32_t count = 0;
    HackVerdict verdict = g_state->with(conn, [&](HackState& s) {
        const HackVerdict v = hack_decide(type, s, s4::now_ms());
        count = hack_count(s, type);
        return v;
    });
    // round 12, test switch `[test] anticheat=0`: a report is never a reason to end the session (it is still counted)
    if (verdict == kHackKick && !anticheat_on()) {
        anticheat_skipped("PqHackSuspect: forced log-out 8920");
        verdict = kHackRecord;
    }
    if (verdict != kHackNative && (verdict == kHackKick || count <= 3 || count % 50 == 0))
        log_printf("hack suspect: type %u report %u of this connection, network id %u character %u -> %s", (unsigned)type,
                   (unsigned)count, (unsigned)s4::network_id(conn), (unsigned)s4::character_id(conn),
                   verdict == kHackKick ? "forced log-out 8920" : "recorded, session goes on");
    const int previous = t_verdict;
    const bool was_inside = t_inside;
    t_verdict = verdict;
    t_inside = true;
    const int result = g_handler(conn, nullptr, packet);
    t_verdict = previous;
    t_inside = was_inside;
    return result;
}

// Replaces `call 0x5A8960` at 0x582D19: thiscall(ecx=connection, file, line) retn 8.
int __fastcall hook_kick(void* conn, void*, const wchar_t* file, int line) {
    if (t_inside && t_verdict != kHackKick) return 0;  // the caller ignores the result
    return ((KickFn)kForcedLogOut.addr)(conn, nullptr, file, line);
}

void forget(void* conn) {
    if (g_state) g_state->erase(conn);
}

}  // namespace

// Switch of this area (development only): hack_suspect.
bool install_hacksuspect() {
    if (!dev_switch(L"hack_suspect")) return true;
    g_state = new s4::ConnMap<HackState>();
    at_session_end(forget);
    bool ok = expect(kForcedLogOut);
    ok = detour(kHackSuspectHandler, (Method1)hook_handler, &g_handler) && ok;
    ok = call_replace("hack_suspect_kick(0x582D19)", kHackSuspectKickCall.addr, kForcedLogOut.addr, (void*)hook_kick,
                      nullptr) &&
         ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
