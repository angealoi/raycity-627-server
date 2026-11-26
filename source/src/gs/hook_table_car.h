// rc627gs hook table, area "car" (h_car.cpp): vehicle acquire / gift requests, PrAcquireCar, PcGetCarUpgradeInfo,
// OcParamCar. Conventions were read from the original bytes: see tests\gs_tests_car.cpp (car_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// ---- incoming body readers: thiscall(ecx=packet, serializer) retn 4 ----------------------------------------------
// PqAcquireCar (vtable 0x8D9D80 slot 1, its only reference), ret 4 at 0x43F4AD. Displaced: push ebp / mov ebp,esp /
// sub esp,2Ch
RC627_HOOK(kPqAcquireCarRead, 0x43F3A0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x2C)
// PqGiftCar (vtable 0x8D9DCC slot 1, its only reference), ret 4 at 0x43F874. Displaced: push ebp / mov ebp,esp /
// sub esp,0C0h
RC627_HOOK(kPqGiftCarRead, 0x43F7F0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00)

// ---- shared result writer (u32 +20, u8 +24), thiscall(ecx=packet, serializer) retn 4 (ret 4 at 0x45F1F8) ---------
// Slot 2 of 24 classes: NOT detoured. Only called by the replacement slot functions of this DLL (PrAcquireCar here,
// MrMakeMissionFail in the area "mission", which includes this table).
RC627_EXPECT(kSharedResultWrite, 0x45F1A0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C, 0x89, 0x4D, 0xF4)
// PrAcquireCar vtable 0x8D9DA8 slot 2 (data patch: the slot content 0x45F1A0 -> DLL function)
RC627_EXPECT(kPrAcquireCarSlot, 0x8D9DB0, 0xA0, 0xF1, 0x45, 0x00)

// ---- PcGetCarUpgradeInfo ---------------------------------------------------------------------------------------------
// writer shared by PcGetCarUpgradeInfo and PrGetCarInfo, thiscall(ecx=packet, serializer) retn 4 (ret 4 at 0x41E6E9):
// NOT detoured, called by the replacement slot function
RC627_EXPECT(kCarInfoWrite, 0x41E690, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xF8, 0x00, 0x00, 0x00)
// PcGetCarUpgradeInfo vtable 0x8D7458 slot 2 (data patch)
RC627_EXPECT(kCarUpgradeInfoSlot, 0x8D7460, 0x90, 0xE6, 0x41, 0x00)
// PrGetCarInfo vtable 0x8D742C slot 2: checked only (it must keep the shared writer: 627 did not change that class)
RC627_EXPECT(kPrGetCarInfoSlot, 0x8D7434, 0x90, 0xE6, 0x41, 0x00)

// ---- OcParamCar -----------------------------------------------------------------------------------------------------
// OcParamCar::Write (vtable 0x8DC0A8 slot 2 at 0x8DC0B0, and the call at 0x4574A9 in OcParamDisplayCar::Write),
// thiscall(ecx=object, serializer) retn 4 (ret 4 at 0x45730D). Displaced: push ebp / mov ebp,esp / sub esp,8Ch
RC627_HOOK(kOcParamCarWrite, 0x456F30, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x8C, 0x00, 0x00, 0x00)
// OcParamBase::Write, thiscall(ecx=object, serializer) retn 4 (ret 4 at 0x456BA6)
RC627_EXPECT(kOcParamBaseWrite, 0x456B50, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x89, 0x4D, 0xF0)
// writer of the 28 byte block at OcParamCar +804, cdecl(serializer, block*) returns the serializer (plain ret)
RC627_EXPECT(kOcParamTailWrite, 0x4B1CC0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x1C, 0x8B, 0x45, 0x0C)

}  // namespace gs
}  // namespace rc627
