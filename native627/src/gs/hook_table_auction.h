// rc627gs hook table, area "auction" (h_auction.cpp): auction registration of the 627 KR client.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// PqRegisterAuctionEntry vftable 0x8E1F8C slot 1 (+4) -> body reader 0x4E09D0, thiscall(ecx=packet, serializer)
// retn 4 (`ret 4` at 0x4E0A9C; the slot is the function's only reference). Reads 25 bytes into +20..+47.
RC627_EXPECT(kAuctionRegisterReadSlot, 0x8E1F90, 0xD0, 0x09, 0x4E, 0x00)
RC627_EXPECT(kAuctionRegisterRead, 0x4E09D0, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0x45, 0x08)
// its factory: push 30h / call operator new: the object is 0x30 bytes, +44 Tax is its last field
RC627_EXPECT(kAuctionRegisterFactory, 0x4E0970, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x6A, 0x30)

// Registration fee 0x4DF910, cdecl(u32 price, u32 duration) -> u32, plain `ret`; one caller (0x59F3B4, add esp,8).
// k = 4 / 2 / 1 for 48 / 24 / 12 hours, result max(price * k / 100, 300 * k). The two immediates 4 and 2 become 1:
//   0x4DF937  C7 45 FC 04 00 00 00   mov dword [ebp-4],4      (48 h)   byte 0x4DF93A
//   0x4DF93E  EB 10                  jmp 0x4DF950
//   0x4DF940  C7 45 FC 02 00 00 00   mov dword [ebp-4],2      (24 h)   byte 0x4DF943
RC627_EXPECT(kAuctionTaxFactors, 0x4DF937, 0xC7, 0x45, 0xFC, 0x04, 0x00, 0x00, 0x00, 0xEB, 0x10, 0xC7, 0x45, 0xFC, 0x02, 0x00, 0x00, 0x00)
// the handler's price limit that the SellFee refusal relies on (0x59F1C0): mov dword [eax+18h],-1 (reply result) /
// mov ecx,[ebp-240h] / cmp dword [ecx+28h],3B9ACA00h / jbe 0x59F333
RC627_EXPECT(kAuctionPriceLimit, 0x59F291, 0xC7, 0x40, 0x18, 0xFF, 0xFF, 0xFF, 0xFF, 0x8B, 0x8D, 0xC0, 0xFD, 0xFF, 0xFF, 0x81, 0x79, 0x28, 0x00, 0xCA, 0x9A, 0x3B, 0x0F, 0x86)

}  // namespace gs
}  // namespace rc627
