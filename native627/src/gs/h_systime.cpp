// rc627gs area "systime" (patch list I01, decision D8).
//   system_time   the two `call [SetSystemTime]` of the Center link (PrCenterHello handler 0x51FCD0 at 0x51FDEE,
//                 PcCenterTimeSync handler 0x51FF30 at 0x51FF46) are replaced by `pop eax / xor eax,eax / inc eax /
//                 nop / nop`: the argument is taken off the stack, the result reads "done", the Windows clock is not
//                 touched. What follows each call is unchanged (the handler still stores the Center's tick pair at
//                 0x96C5DC / 0x96C5E0 and releases the packet). No JS prototype: the Frida runs left the calls in and
//                 they failed or succeeded with the rights of the account the server ran under.
#include "../common/log.h"
#include "gs.h"
#include "hook_table_systime.h"
#include "wire_systime.h"

namespace rc627 {
namespace gs {
namespace {

const uint32_t kSetSystemTimeSlot = 0x8D20AC;  // import slot of kernel32!SetSystemTime

bool patch_call(const Site& site, const Site& push) {
    if (!is_import_call(site.bytes, site.len, kSetSystemTimeSlot) || push.addr + push.len != site.addr) {
        log_printf("systime: %s is not listed as `push / call [0x%08X]`", site.name, (unsigned)kSetSystemTimeSlot);
        return false;
    }
    return expect(push) && expect(site) &&
           patch_bytes(site.name, site.addr, site.bytes, kSetSystemTimeReplacement, sizeof(kSetSystemTimeReplacement));
}

}  // namespace

// Switch of this area (development only): system_time.
bool install_systime() {
    if (!dev_switch(L"system_time")) return true;
    bool ok = patch_call(kSetSystemTimeHello, kSetSystemTimeHelloPush);
    ok = patch_call(kSetSystemTimeSync, kSetSystemTimeSyncPush) && ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
