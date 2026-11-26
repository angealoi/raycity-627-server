// rc627ma: the guild state (PrGetGuildGP, PcUpdateGuildSkill, cid -> guild map) is pushed right after every messenger
// login (round 18, spec ..\..\..\specs-20261125\native-round18-ma-guild-np.md).
//
// Why: the 627 client asks for it exactly once, when the first PcUpdateGuild arrives from the GameServer
// (PqNotifyConnect + PqGetGuildGP to "messenger"). In the stage 20 logs that moment was 7..12 ms before PrLoginAgent,
// and the 580 receive gate 0x474D30 releases every packet except PqLoginAgent while session +0x908 is 0 - no answer,
// no log. The client never asks again, so its guild points stayed 0 and guild skills could not be used.
//
// What: the handler of the successful login job (0x475220, key 0x1F2F0001 in the client group) is detoured. When the
// original turned +0x908 from 0 to 1 (it has sent PrLoginAgent and the friend lists by then), the server's own
// PqNotifyConnect handler 0x47ED50 is called for the session with a null packet: it only reads session +0x914 and
// releases the packet when it is not null (0x47EF2B). Everything behind it is 580 code, including the content key
// test `hasNewGuild2010` in 0x4A0360 (without the key nothing is sent; the key is added on the SQL side).
// A late PqNotifyConnect of the client runs the same path again: the map entry is replaced (0x4A07B0 first), the
// member list is searched by character id (0x490920) and the daily bonus is guarded by ChkGuildDailyLog.
// Switch: [features] guild_login_notify (default on). Not run against a live client yet.
#include "../common/log.h"
#include "guild_login.h"
#include "ma.h"

namespace rc627 {
namespace ma {
namespace {

volatile LONG g_notify_count = 0;

typedef int(__fastcall* LoginJobFn)(void* session, void* edx, int a2, int a3, void* job);  // thiscall, ret 0xC
typedef int(__fastcall* NotifyFn)(void* session, void* edx, void* packet);                // thiscall, ret 4
LoginJobFn g_original_login_job = nullptr;

inline uint8_t logged_in(const void* session) { return *((const uint8_t*)session + kSessionLoggedIn); }
inline uint32_t field(const void* session, size_t offset) { return *(const uint32_t*)((const uint8_t*)session + offset); }

int __fastcall hook_login_job(void* session, void*, int a2, int a3, void* job) {
    const uint8_t before = logged_in(session);
    const int result = g_original_login_job(session, nullptr, a2, a3, job);
    if (login_notify_due(before, logged_in(session))) {
        LONG n;
        const bool log = agent::should_log(&g_notify_count, &n);
        const uint32_t character = field(session, kSessionCharacter);
        ((NotifyFn)kNotifyConnect.addr)(session, nullptr, nullptr);
        if (log)
            log_printf("guild_login: #%ld character %u logged in, PqNotifyConnect path run (guild %u)", n, character,
                       field(session, kSessionGuild));
    }
    return result;
}

}  // namespace

bool install_guild_login() {
    // the gate that makes the client's own request disappear, and the place the flag is set
    bool ok = agent::expect(kOnPacket);
    ok = agent::expect(kLoginGate) && ok;
    ok = agent::expect(kLoginGateOpcode) && ok;
    ok = agent::expect(kLoginJobOkSetFlag) && ok;
    ok = agent::expect(kLoginJobOkEnd) && ok;
    ok = agent::expect(kLoginJobOkRegistration) && ok;
    // the function called here: prologue, the session field it reads, the guild system call, null packet, ret 4
    ok = agent::expect(kNotifyConnect) && ok;
    ok = agent::expect(kNotifyConnectCid) && ok;
    ok = agent::expect(kNotifyConnectGuildCall) && ok;
    ok = agent::expect(kNotifyConnectNullPacket) && ok;
    ok = agent::expect(kNotifyConnectEnd) && ok;
    ok = agent::expect(kNotifyConnectRegistration) && ok;
    if (!ok) return false;
    if (!agent::detour(kLoginJobOk, (LoginJobFn)hook_login_job, &g_original_login_job)) return false;
    log_printf("guild_login: login job 0x%X detoured, PqNotifyConnect 0x%X runs once after every messenger login",
               (unsigned)kLoginJobOk.addr, (unsigned)kNotifyConnect.addr);
    return true;
}

}  // namespace ma
}  // namespace rc627
