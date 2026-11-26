// rc627gs hook table, area "resultcodes" (h_resultcodes.cpp): result values added by the 627 client (feature 34).
// Conventions were read from the original bytes: see tests\gs_tests_resultcodes.cpp (resultcodes_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// SetUseCoupon result -> PrUseCoupon value, cdecl(int) returns al, plain ret at 0x59DAB3 (3 callers: 0x59DBD0,
// 0x59DD4D, 0x59E408). Displaced: push ebp / mov ebp,esp / push ecx / mov eax,[ebp+8]
RC627_HOOK(kCouponResultMap, 0x59DA80, 0x55, 0x8B, 0xEC, 0x51, 0x8B, 0x45, 0x08)

// login completion 0x5566A0: lea edx,[PrUserLogin+3Ch] / push edx / mov ecx,conn / call 0x567720
RC627_EXPECT(kCharListArgs, 0x556E82, 0x8B, 0x55, 0xFC, 0x83, 0xC2, 0x3C, 0x52, 0x8B, 0x8D, 0x94, 0xFC, 0xFF, 0xFF)
RC627_EXPECT(kCharListCall, 0x556E8F, 0xE8, 0x8C, 0x08, 0x01, 0x00)
// character list loader (GetCharacterList), thiscall(ecx=connection, list*) retn 4 (0x567972); 9 callers
RC627_EXPECT(kCharListLoad, 0x567720, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x18, 0x01, 0x00, 0x00)
// in the loader: lea ecx,[procedure wrapper] / call 0x764300; the result (al) is not looked at by the 580 code
RC627_EXPECT(kCharListExecCall, 0x567788, 0xE8, 0x73, 0xCB, 0x1F, 0x00)
// [GS.exec] execute a procedure wrapper, thiscall(ecx=wrapper, connector, flag) retn 8 (0x764BE1), al = executed
RC627_EXPECT(kDbExec, 0x764300, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x00, 0x02, 0x00, 0x00)

}  // namespace gs
}  // namespace rc627
