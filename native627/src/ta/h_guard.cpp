// rc627ta: bounds for two object readers that trust the client (patch list G07, G08, TrafficAgent side).
//
//   G08  OcParamMovCar read 0x4159A0: every record starts with a byte b; (b & 0x7F) - 1 indexes a 42-slot array at
//        object+76 (and, when b has the high bit, a 42 x 12 byte array at +244) with no limit: an index up to 126
//        writes far outside both arrays.
//   G07  OcParamCar read 0x416170: a run-length list (count from the packet; a negative value -k means k zeros) is
//        expanded into dwords at object+200 with no limit; the next field is at +704, so there is room for 126.
// TrafficAgent registers these classes, but a 627 client does not send them to it (analysis-v2 60-server627-spec
// followups\07 and 08: none of the five advertised requests carries one), so this only matters for a modified client. The patch is three mid-function detours: each stands on two register loads that
// come right before the unchecked address is formed, tests the index the function keeps in its frame, and either
// continues (trampoline = the two displaced instructions, then back) or leaves the loop:
//   0x415AEA  index [ebp-2] >= 42   -> 0x415B76, the function's exit (the loop's own "end of records" target)
//   0x41625B / 0x416279  n [ebp-4] >= 126 -> 0x416297, the first instruction after the loop
// The rest of the packet is then read from the wrong position, so the transport's length check drops it.
#include "../common/log.h"
#include "ta.h"

namespace rc627 {
namespace ta {
namespace {

using agent::Site;
using agent::expect;

const uint32_t kMovCarSlots = 42;  // OcParamMovCar: slots at +76 .. +244
const uint32_t kCarRunRoom = 126;  // OcParamCar: dwords at +200 .. +704

void* g_movcar_continue = nullptr;
void* g_movcar_exit = nullptr;
void* g_car_zero_continue = nullptr;
void* g_car_value_continue = nullptr;
void* g_car_exit = nullptr;
volatile LONG g_refused = 0;

void __cdecl guard_hit(uint32_t which, uint32_t index) {
    const LONG n = InterlockedIncrement(&g_refused);
    if (n <= 5 || n % 1000 == 0)
        log_printf("decode_guard: #%ld %s index %u refused (limit %u)", n, which ? "OcParamCar run" : "OcParamMovCar slot",
                   (unsigned)index, (unsigned)(which ? kCarRunRoom : kMovCarSlots));
}

// The stubs are entered by a jmp from the middle of the reader: its frame (ebp) is live, eax/ecx/edx hold nothing
// the code after either target still needs (both targets reload them), and nothing is pending on the stack.
__declspec(naked) void hook_movcar_index() {
    __asm {
        cmp byte ptr [ebp - 2], 42
        jae refuse
        jmp dword ptr [g_movcar_continue]
    refuse:
        movzx eax, byte ptr [ebp - 2]
        push eax
        push 0
        call guard_hit
        add esp, 8
        jmp dword ptr [g_movcar_exit]
    }
}

__declspec(naked) void hook_car_run_zero() {
    __asm {
        cmp dword ptr [ebp - 4], 126
        jae refuse
        jmp dword ptr [g_car_zero_continue]
    refuse:
        push dword ptr [ebp - 4]
        push 1
        call guard_hit
        add esp, 8
        jmp dword ptr [g_car_exit]
    }
}

__declspec(naked) void hook_car_run_value() {
    __asm {
        cmp dword ptr [ebp - 4], 126
        jae refuse
        jmp dword ptr [g_car_value_continue]
    refuse:
        push dword ptr [ebp - 4]
        push 1
        call guard_hit
        add esp, 8
        jmp dword ptr [g_car_exit]
    }
}

bool mid_detour(const Site& site, void (*hook)(), void** trampoline) {
    return rc627::detour_install(site.name, site.addr, site.bytes, site.len, (void*)hook, trampoline);
}

}  // namespace

bool install_guard(const Features& f) {
    if (!f.decode_guard) return true;
    bool ok = expect(kMovCarRead);
    ok = expect(kMovCarSlotAddress) && ok;
    ok = expect(kMovCarExit) && ok;
    ok = expect(kCarRead) && ok;
    ok = expect(kCarRunZeroStore) && ok;
    ok = expect(kCarRunValueStore) && ok;
    ok = expect(kCarRunExit) && ok;
    if (!ok) return false;
    g_movcar_exit = (void*)kMovCarExit.addr;
    g_car_exit = (void*)kCarRunExit.addr;
    ok = mid_detour(kMovCarIndex, hook_movcar_index, &g_movcar_continue) && ok;
    ok = mid_detour(kCarRunZero, hook_car_run_zero, &g_car_zero_continue) && ok;
    ok = mid_detour(kCarRunValue, hook_car_run_value, &g_car_value_continue) && ok;
    return ok;
}

}  // namespace ta
}  // namespace rc627
