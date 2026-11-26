// rc627ra: bounds for two object readers that trust the client (patch list G07, G08, RaceAgent side).
//
//   G08  OcParamMovCar read 0x4F1830: every record starts with a byte b; (b & 0x7F) - 1 indexes a 42-slot array at
//        object+76 (and, when b has the high bit, a 42 x 12 byte array at +244) with no limit: an index up to 126
//        writes far outside both arrays.
//   G07  OcParamCar read 0x4F2000: a run-length list (count from the packet; a negative value -k means k zeros) is
//        expanded into dwords at object+200 with no limit; the next field is at +704, so there is room for 126.
// A 627 client does not send these classes to RaceAgent (analysis-v2 60-server627-spec followups\07), so this only
// matters for a modified client. The patch is three mid-function detours: each stands on two register loads that
// come right before the unchecked address is formed, tests the index the function keeps in its frame, and either
// continues (trampoline = the two displaced instructions, then back) or leaves the loop:
//   0x4F197A  index [ebp-2] 42..47 -> the record is read and dropped, then 0x4F19EA (the loop's "next record")
//             index [ebp-2] >= 48   -> 0x4F1A06, the function's exit (the loop's own "end of records" target)
//   0x4F20EB / 0x4F2109  n [ebp-4] >= 126 -> 0x4F2127, the first instruction after the loop
// H05 (0.3.0): the 627 OcParamMovCar has 48 slots and the same record stream (client reader 0x44D0A3: slots at +76,
// vectors at +268 = 76 + 48 * 4). 580 has no room for slots 42..47, so their records are consumed from the stream
// (u32, and three more u32 when the record byte has the high bit) and the values are dropped; the records after them
// are read normally. After a refused index (>= 48) or OcParamCar run the rest of the packet is read from the wrong
// position, so the transport's length check drops it.
#include "../common/log.h"
#include "ra.h"

namespace rc627 {
namespace ra {
namespace {

const uint32_t kMovCarSlots = 42;     // OcParamMovCar: slots at +76 .. +244
const uint32_t kMovCarSlots627 = 48;  // slots a 627 peer may name (42..47 are read and dropped)
const uint32_t kCarRunRoom = 126;  // OcParamCar: dwords at +200 .. +704

void* g_movcar_continue = nullptr;
void* g_movcar_exit = nullptr;
void* g_movcar_next = nullptr;
void* g_car_zero_continue = nullptr;
void* g_car_value_continue = nullptr;
void* g_car_exit = nullptr;
volatile LONG g_refused = 0;

void __cdecl guard_hit(uint32_t which, uint32_t index) {
    const LONG n = InterlockedIncrement(&g_refused);
    if (n <= 5 || n % 1000 == 0)
        log_printf("decode_guard: #%ld %s index %u refused (limit %u)", n, which ? "OcParamCar run" : "OcParamMovCar slot",
                   (unsigned)index, (unsigned)(which ? kCarRunRoom : kMovCarSlots627));
}

// A record of slot 42..47: the same bytes the 580 loop would read for it, into nothing.
volatile LONG g_dropped = 0;
void __cdecl movcar_drop_record(void* archive, uint32_t index, uint32_t record_byte) {
    void* reader = writer_of(archive);
    uint32_t scratch = 0;
    get32(reader, &scratch);
    if (record_byte & 0x80)
        for (int i = 0; i < 3; i++) get32(reader, &scratch);
    const LONG n = InterlockedIncrement(&g_dropped);
    if (n <= 5 || n % 1000 == 0)
        log_printf("decode_guard: #%ld OcParamMovCar slot %u (627 only) read and dropped", n, (unsigned)index);
}

// The stubs are entered by a jmp from the middle of the reader: its frame (ebp) is live, eax/ecx/edx hold nothing
// the code after either target still needs (both targets reload them), and nothing is pending on the stack.
__declspec(naked) void hook_movcar_index() {
    __asm {
        cmp byte ptr [ebp - 2], 42
        jae extra
        jmp dword ptr [g_movcar_continue]
    extra:
        cmp byte ptr [ebp - 2], 48
        jae refuse
        movzx eax, byte ptr [ebp - 1]  // the record byte (bit 7 = three more values follow)
        push eax
        movzx eax, byte ptr [ebp - 2]
        push eax
        push dword ptr [ebp + 8]  // the archive
        call movcar_drop_record
        add esp, 12
        jmp dword ptr [g_movcar_next]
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
    ok = expect(kMovCarNextRecord) && ok;
    ok = expect(kCarRead) && ok;
    ok = expect(kCarRunZeroStore) && ok;
    ok = expect(kCarRunValueStore) && ok;
    ok = expect(kCarRunExit) && ok;
    if (!ok) return false;
    g_movcar_exit = (void*)kMovCarExit.addr;
    g_movcar_next = (void*)kMovCarNextRecord.addr;
    g_car_exit = (void*)kCarRunExit.addr;
    ok = mid_detour(kMovCarIndex, hook_movcar_index, &g_movcar_continue) && ok;
    ok = mid_detour(kCarRunZero, hook_car_run_zero, &g_car_zero_continue) && ok;
    ok = mid_detour(kCarRunValue, hook_car_run_value, &g_car_value_continue) && ok;
    return ok;
}

}  // namespace ra
}  // namespace rc627
