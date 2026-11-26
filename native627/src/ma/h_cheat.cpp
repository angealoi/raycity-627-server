// rc627ma: PqCheatCode handler of the 580 MessengerAgent (patch list I10, decision D6: neutralize).
//
// The handler 0x486250 (client group 0x765920) has no permission check: it runs for any logged-in client whose
// packet has u16 @+20 == 51 and a resolvable character (guild experience and other GM commands). The detour releases
// the request the way the end of the handler does (call 0x401130 at 0x488006) and returns; the 580 body never runs
// and no PrCheatCode answer is sent. No switch.
#include "../common/log.h"
#include "ma.h"

namespace rc627 {
namespace ma {
namespace {

volatile LONG g_cheat_count = 0;

typedef void(__fastcall* ReleaseFn)(void* object, void* edx);
typedef int(__fastcall* CheatFn)(void* session, void* edx, void* packet);  // thiscall(session, packet) ret 4
CheatFn g_original_cheat = nullptr;                                        // the trampoline; never called

int __fastcall hook_cheat_code(void* /*session*/, void*, void* packet) {
    LONG n;
    if (agent::should_log(&g_cheat_count, &n))
        log_printf("cheat_block: PqCheatCode #%ld ignored (type %u)", n,
                   packet ? (unsigned)*(const uint16_t*)((const uint8_t*)packet + 20) : 0u);
    if (packet) ((ReleaseFn)kReleasePacket.addr)(packet, nullptr);
    return 0;
}

}  // namespace

bool install_cheat_block() {
    bool ok = agent::expect(kCheatCodeEnd);
    ok = agent::expect(kCheatCodeRegistration) && ok;
    ok = agent::expect(kReleasePacket) && ok;
    if (!ok) return false;
    return agent::detour(kCheatCode, (CheatFn)hook_cheat_code, &g_original_cheat);
}

}  // namespace ma
}  // namespace rc627
