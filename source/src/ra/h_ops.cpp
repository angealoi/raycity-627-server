// rc627ra: operational patches of the 580 RaceAgent (patch list I07, I02, I09).
//
//   I07  Win32FileHandle::Write 0x55194D / 0x551976: `int3` when the file is not in write mode or WriteFile failed
//        (the process then dies with a minidump, e.g. when the rank file cannot be written). int3 -> nop, the same
//        two bytes the 590 package patched.
//   I02  PrCenterHello / PcCenterTimeSync handlers call SetSystemTime with the Center's UTC time (0x414909,
//        0x414B36): run as administrator the agent changes the machine's clock. Each `call [SetSystemTime]` (6 bytes,
//        stdcall, one argument) becomes `pop eax / xor eax,eax / inc eax / nop / nop`: argument dropped, result 1.
//   I09  PqCheatCode handler 0x41B4A0 (client group): no permission check, so any client can run Lua, write files and
//        drive matches (decision D6: neutralize). Detour: the request is released and ignored. No switch.
#include "../common/log.h"
#include "ra.h"
#include "reg.h"
#include "room.h"

namespace rc627 {
namespace ra {
namespace {

volatile LONG g_cheat_count = 0;

// thiscall(session, packet) ret 4; the 580 handler releases the packet at its end (0x420F33).
int __fastcall hook_cheat_code(void* session, void*, void* packet) {
    const LONG n = InterlockedIncrement(&g_cheat_count);
    if (n <= 5 || n % 1000 == 0)
        log_printf("cheat_block: PqCheatCode #%ld from character %u ignored (type %u)", n,
                   (unsigned)at<uint32_t>(session, kSessionCharacter),
                   packet ? (unsigned)at<uint16_t>(packet, 20) : 0u);
    reg::release(packet);
    return 0;
}

bool patch_trap(const Site& site) {  // site = jcc +1 / int3: the int3 becomes a nop
    const uint8_t replacement[3] = {site.bytes[0], site.bytes[1], 0x90};
    return expect(site) && patch_bytes(site.name, site.addr, site.bytes, replacement, site.len);
}

bool patch_system_time(const Site& site) {
    static const uint8_t kReplacement[6] = {0x58, 0x31, 0xC0, 0x40, 0x90, 0x90};
    return expect(site) && patch_bytes(site.name, site.addr, site.bytes, kReplacement, site.len);
}

typedef int(__fastcall* CheatFn)(void*, void*, void*);
CheatFn g_original_cheat = nullptr;  // the trampoline; never called

}  // namespace

bool install_ops(const Features& f) {
    bool ok = true;
    if (f.file_write_trap) {
        ok = patch_trap(kFileWriteTrap1) && ok;
        ok = patch_trap(kFileWriteTrap2) && ok;
    }
    if (f.system_time) {
        ok = patch_system_time(kSetSystemTime1) && ok;
        ok = patch_system_time(kSetSystemTime2) && ok;
    }
    ok = expect(kCheatCodeEnd) && ok;
    ok = detour(kCheatCode, (CheatFn)hook_cheat_code, &g_original_cheat) && ok;
    return ok;
}

}  // namespace ra
}  // namespace rc627
