// rc627gs area "resultcodes" (stage 4, feature 34: the result values that belong to no other feature area).
//   coupon_exceed         SetUseCoupon result mapper 0x59DA80 detoured: procedure result 8 -> PrUseCoupon 8
//   login_charlist_fail   login completion 0x5566A0: the call of the character list loader (0x556E8F -> 0x567720)
//                         and, inside the loader, the procedure execution (0x567788 -> 0x764300) are replaced by
//                         wrappers; when GetCharacterList did not execute, the PrUserLogin being built is turned
//                         into {0, 14}
// Login code 13 is in the area "shutdown"; PcGetCarUpgradeInfo 2 / 3 in "upgrade". PrLotteryItem 5 is NOT
// implemented: the 580 handler 0x5F7C50 has no free-slot check of its own (the procedure decides), see the stage
// report. Rules are arbitrary (wire_resultcodes.h). No JS prototype.
#include "../common/log.h"
#include "gs.h"
#include "hook_table_resultcodes.h"
#include "wire_resultcodes.h"

namespace rc627 {
namespace gs {
namespace {

// ---- coupon -----------------------------------------------------------------------------------------------------------
typedef int(__cdecl* MapFn)(int sp_result);
MapFn g_coupon_map = nullptr;

int __cdecl hook_coupon_map(int sp_result) {
    const int legacy = g_coupon_map(sp_result);  // the result is al; the upper bytes are passed through
    const uint8_t value = coupon_result(sp_result, (uint8_t)legacy);
    if (value != (uint8_t)legacy) log_printf("coupon: procedure result %d -> PrUseCoupon %u", sp_result, (unsigned)value);
    return (legacy & ~0xFF) | value;
}

// ---- character list ---------------------------------------------------------------------------------------------------
typedef int(__fastcall* LoadFn)(void* conn, void* edx, void* list);
typedef int(__fastcall* ExecFn)(void* wrapper, void* edx, void* connector, void* flag);
// 0 = no GetCharacterList execution seen, 1 = executed, 2 = failed (set by the execution inside the loader)
__declspec(thread) int t_exec = 0;

int __fastcall hook_charlist_exec(void* wrapper, void*, void* connector, void* flag) {
    const int result = ((ExecFn)kDbExec.addr)(wrapper, nullptr, connector, flag);
    t_exec = (result & 0xFF) ? 1 : 2;
    return result;
}

int __fastcall hook_login_charlist(void* conn, void*, void* list) {
    t_exec = 0;
    const int result = ((LoadFn)kCharListLoad.addr)(conn, nullptr, list);
    if (t_exec == 2 && is_client(conn)) {
        login_reply_character_list_failed((uint8_t*)list - kPrUserLoginList);
        log_printf("login: GetCharacterList did not execute, reply changed to PrUserLogin{0, %u} (account %u)",
                   (unsigned)kLoginCodeCharacterList, (unsigned)*(const uint32_t*)((const uint8_t*)conn + kConnAccount));
    }
    t_exec = 0;
    return result;
}

}  // namespace

// Switches of this area (development only): coupon_exceed, login_charlist_fail.
bool install_resultcodes() {
    bool ok = true;
    if (dev_switch(L"coupon_exceed")) ok = detour(kCouponResultMap, (MapFn)hook_coupon_map, &g_coupon_map) && ok;
    if (dev_switch(L"login_charlist_fail")) {
        ok = expect(kCharListArgs) && expect(kCharListLoad) && expect(kDbExec) && ok;
        ok = call_replace("charlist_exec(0x567788)", kCharListExecCall.addr, kDbExec.addr, (void*)hook_charlist_exec,
                          nullptr) &&
             ok;
        ok = call_replace("login_charlist(0x556E8F)", kCharListCall.addr, kCharListLoad.addr,
                          (void*)hook_login_charlist, nullptr) &&
             ok;
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
