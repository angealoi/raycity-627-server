// rc627gs hook table, area "cash" (h_cash.cpp): KR cash purchases without a billing server (feature 26, patch list
// I13 / I14). Conventions read from the original bytes; the epilogues and call sites below pin them
// (tests\gs_tests_cash.cpp cash_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// PqBuyStock handler of the client main group, thiscall(ecx=connection, packet) retn 4; it releases the packet.
// Detoured: after it returns, a purchase it left pending (connection +0xE94) is completed. Displaced: push ebp /
// mov ebp,esp / sub esp,72Ch
RC627_HOOK(kBuyStockHandler, 0x60BD10, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x2C, 0x07, 0x00, 0x00)
RC627_EXPECT(kBuyStockHandlerRet, 0x60D817, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// its first test: mov ecx, [eax+0E94h]  -> a request that arrives while one is pending is released without an answer
RC627_EXPECT(kBuyStockPendingTest, 0x60BD25, 0x8B, 0x88, 0x94, 0x0E, 0x00, 0x00)
// PqBuyCar handler, same convention. Displaced: push ebp / mov ebp,esp / mov eax,1440h (the call of __chkstk that
// follows is not displaced)
RC627_HOOK(kBuyCarHandler, 0x60D820, 0x55, 0x8B, 0xEC, 0xB8, 0x40, 0x14, 0x00, 0x00)
RC627_EXPECT(kBuyCarHandlerRet, 0x6106E5, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
RC627_EXPECT(kBuyCarPendingTest, 0x60D839, 0x8B, 0x88, 0x94, 0x0E, 0x00, 0x00)

// "the billing server confirmed the pending purchase" (called by the PqSlaveBuy handler 0x520470),
// thiscall(ecx=connection, CStringW* NWTID, int NWSaleID) retn 8 -> al (1 = granted). It grants through publisher
// slot 18 / 21 (NW_BuyCashItem / NW_BuyCashCar) and sends PrBuyStock / PrBuyCar itself.
RC627_EXPECT(kCashComplete, 0x617670, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x14, 0x02, 0x00, 0x00)
RC627_EXPECT(kCashCompleteRet, 0x618143, 0x8B, 0xE5, 0x5D, 0xC2, 0x08, 0x00)
// in it: cmp dword [eax+0E94h], 0  -> the pending request is the smart pointer at connection +0xE94
RC627_EXPECT(kCashPendingTest, 0x617687, 0x83, 0xB8, 0x94, 0x0E, 0x00, 0x00, 0x00)
// in it, after the grant: push 0 / mov ecx,[conn] / add ecx,0E94h / call 0x795050  -> the pending request is dropped
// with the smart pointer assignment 0x795050 (the refusal paths 6 / 7 / 8 / 9 of the function do NOT drop it)
RC627_EXPECT(kCashPendingReset, 0x617EB3, 0x6A, 0x00, 0x8B, 0x8D, 0xF4, 0xFD, 0xFF, 0xFF, 0x81, 0xC1, 0x94, 0x0E, 0x00, 0x00, 0xE8, 0x8A, 0xD1, 0x17, 0x00)
// publisher slot 21 (0x6150B0, NW_BuyCashCar): the @Price argument (wrapper +0x160 = [ebp-9E8h]) is read from the
// REQUEST (+0x1C = what the client wrote into PqBuyCar): mov eax,[ebp-0B4Ch] / mov ecx,[eax+1Ch]. The game money
// branch of the handler (0x60ECEA) and the item slot 18 (0x613DD0) take the price of the product definition (+0x50).
// Patched to that: mov eax,[ebp-0C00h] (the product definition found by the loop above, tested non-null at 0x615456) /
// mov ecx,[eax+50h]
RC627_EXPECT(kCashCarPriceRead, 0x61555C, 0x8B, 0x85, 0xB4, 0xF4, 0xFF, 0xFF, 0x8B, 0x48, 0x1C)
// the store that follows: mov [ebp-9E8h], ecx
RC627_EXPECT(kCashCarPriceStore, 0x615565, 0x89, 0x8D, 0x18, 0xF6, 0xFF, 0xFF)
// the test of the product definition before the wrapper is made: cmp dword [ebp-0C00h], 0
RC627_EXPECT(kCashCarProductTest, 0x615456, 0x83, 0xBD, 0x00, 0xF4, 0xFF, 0xFF, 0x00)
// the game money branch of the PqBuyCar handler: mov eax,[product] / add eax,50h -> BuyCar @CarPrice
RC627_EXPECT(kBuyCarMoneyPrice, 0x60ECEA, 0x8B, 0x85, 0x40, 0xFF, 0xFF, 0xFF, 0x83, 0xC0, 0x50)
// smart pointer assignment, thiscall(ecx=slot, object or 0) retn 4: adds a reference to the new object, releases the old
RC627_EXPECT(kRefAssign, 0x795050, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x1C, 0x89, 0x4D, 0xE4)
RC627_EXPECT(kRefAssignRet, 0x7950AE, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// CStringW(const wchar_t*), thiscall(ecx=CStringW*, text) retn 4 (the server's own string manager 0x96CF08); used by
// the PqBuyCar handler itself for the NWTID L"0" of an immediate purchase (0x60D820, call at the slot 21 branch)
RC627_EXPECT(kWideStringCtor, 0x462DE0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x88, 0x00, 0x00, 0x00)
RC627_EXPECT(kWideStringCtorRet, 0x462E9E, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// ~CStringW, thiscall(ecx=CStringW*) retn
RC627_EXPECT(kWideStringDtor, 0x41DA20, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x89, 0x4D, 0xF8)
RC627_EXPECT(kWideStringDtorRet, 0x41DA5B, 0x8B, 0xE5, 0x5D, 0xC3)

// ClientTcpCommunicator vtable 0x8EA9A4 slot 28 = "cash balance" of the KR publisher, 0x608D50: return 0.
// thiscall(ecx=connection) without stack arguments, result in eax. Data patch: the slot goes to the DLL.
RC627_EXPECT(kCashBalanceSlot, 0x8EAA14, 0x50, 0x8D, 0x60, 0x00)
RC627_EXPECT(kCashBalanceZero, 0x608D50, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x33, 0xC0, 0x8B, 0xE5, 0x5D, 0xC3)
// its only use, PqGetCashBalance handler 0x608E40: mov eax,[edx+70h] / call eax / push eax / mov ecx,[conn] /
// call 0x608D60  -> no argument is pushed for the slot, its result goes to the PrGetCashBalance sender
RC627_EXPECT(kCashBalanceCall, 0x608E51, 0x8B, 0x42, 0x70, 0xFF, 0xD0, 0x50, 0x8B, 0x4D, 0xF0, 0xE8, 0x01, 0xFF, 0xFF, 0xFF)
// PrGetCashBalance sender, thiscall(ecx=connection, int balance) retn 4 (-1 = send nothing)
RC627_EXPECT(kCashBalanceSend, 0x608D60, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x2C, 0x89, 0x4D, 0xD4)
RC627_EXPECT(kCashBalanceSendRet, 0x608E3A, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)

// ---- gifts of cash products (switch cash_gift) ----------------------------------------------------------------------
// PqGiftStock / PqGiftCar handlers of the client main group, thiscall(ecx=connection, packet) retn 4. After the name
// check they call the publisher's slot 22 / 23 (KR: 0x623250 / 0x623A60), which looks the receiver up
// (NW_GetCharacterName2CharacterInfo), sends PcGiftPending and keeps the request in the connection (+0xE94).
// Detoured: a gift of a cash product is completed at once (h_cash.cpp). Displaced: push ebp / mov ebp,esp /
// sub esp,98h   and   push ebp / mov ebp,esp / sub esp,58h
RC627_HOOK(kGiftStockHandler, 0x622FD0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00)
RC627_EXPECT(kGiftStockHandlerRet, 0x62323B, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
RC627_HOOK(kGiftCarHandler, 0x623900, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x58)
RC627_EXPECT(kGiftCarHandlerRet, 0x623A4C, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00)
// the enqueue of PcGiftPending in slot 22 / slot 23: mov ecx,[conn] precedes, the packet was pushed (one stack
// argument, kEnqueue of hook_table_core.h releases it). Replaced by a filter: not sent for a cash product.
RC627_EXPECT(kGiftStockPendingCall, 0x62381E, 0xE8, 0x7D, 0xED, 0x13, 0x00)
RC627_EXPECT(kGiftCarPendingCall, 0x624057, 0xE8, 0x44, 0xE5, 0x13, 0x00)
// where the two slots give the new packet its class: mov dword [ecx], offset PcGiftPending::vftable (0x8D9C98)
RC627_EXPECT(kGiftStockPendingClass, 0x6236F8, 0xC7, 0x01, 0x98, 0x9C, 0x8D, 0x00)
RC627_EXPECT(kGiftCarPendingClass, 0x623F31, 0xC7, 0x00, 0x98, 0x9C, 0x8D, 0x00)
// "the billing server confirmed the pending gift" (called by the PqSlaveGift handler 0x520620),
// thiscall(ecx=connection, CStringW* NWTID, int NWSaleID, int receiver character id) retn 0Ch -> al (1 = given).
// The receiver must equal the one the slot stored in the pending request (PqGiftStock +32, PqGiftCar +36). It gives
// through 0x6247B0 / 0x624B90 -> publisher slot 24 (0x624FF0, NW_GiftCashItem) and sends PrGiftStock / PrGiftCar.
RC627_EXPECT(kGiftComplete, 0x6253A0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xA8, 0x01, 0x00, 0x00)
RC627_EXPECT(kGiftCompleteRet, 0x625D7C, 0x8B, 0xE5, 0x5D, 0xC2, 0x0C, 0x00)
RC627_EXPECT(kGiftCompletePendingTest, 0x6253B7, 0x83, 0xB8, 0x94, 0x0E, 0x00, 0x00, 0x00)
// its caller: push [request+2Ch] / push [..+2Ch] / lea ecx,[..+28h] ; push ecx / mov ecx,[conn] / call 0x6253A0
RC627_EXPECT(kGiftCompleteCall, 0x52072C, 0x8B, 0x4D, 0xD4, 0x83, 0xC1, 0x28, 0x51, 0x8B, 0x4D, 0xF4, 0xE8, 0x65, 0x4C, 0x10, 0x00)
// product of the item shop by stock id: thiscall(ecx=0x964C60, product** out, u32 stock id) retn 8; *out gets a counted
// reference (or null) the caller releases with kReleasePacket. Product +76 (u8) = currency, 2 = cash; +80 = price.
RC627_EXPECT(kStockFind, 0x4A9EC0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x50, 0x89, 0x4D, 0xB4)
RC627_EXPECT(kStockFindRet, 0x4A9F9F, 0x8B, 0xE5, 0x5D, 0xC2, 0x08, 0x00)
// the gift functions find the product the same way: mov ecx,964C60h / call 0x4A9EC0 (0x6247B0: stock id = request +20;
// 0x624B90: request +24)
RC627_EXPECT(kGiftStockFindCall, 0x6247D0, 0xB9, 0x60, 0x4C, 0x96, 0x00, 0xE8, 0xE6, 0x56, 0xE8, 0xFF)
RC627_EXPECT(kGiftCarFindCall, 0x624BB0, 0xB9, 0x60, 0x4C, 0x96, 0x00, 0xE8, 0x06, 0x53, 0xE8, 0xFF)
// the PqGiftStock handler reads the price of the product it has just looked up WITHOUT testing the pointer:
// mov eax,[ebp-0Ch] / cmp dword [eax+50h],0  -> a request with an unknown stock id is an access violation in the
// server. The DLL answers such a request itself (PrGiftStock{2}) and does not run the handler.
RC627_EXPECT(kGiftStockUnchecked, 0x6230E7, 0x8B, 0x45, 0xF4, 0x83, 0x78, 0x50, 0x00)
// in the same handler, the name length test (request +18h string, length at -0Ch, >= 2) that comes first
RC627_EXPECT(kGiftStockNameTest, 0x622FE8, 0x8B, 0x51, 0x18, 0x8B, 0x42, 0xF4, 0x89, 0x45, 0xD8, 0x83, 0x7D, 0xD8, 0x02)
// and where it gives its reply the class: mov dword [ecx], offset PrGiftStock::vftable (0x8D9C70); object 20h bytes,
// result at +14h
RC627_EXPECT(kGiftStockReplyClass, 0x623019, 0xC7, 0x01, 0x70, 0x9C, 0x8D, 0x00)

}  // namespace gs
}  // namespace rc627
