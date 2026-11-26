// rc627 codec, area "car": 627 -> 580 body normalisers of the vehicle requests. No Win32.
// Ported from packets627-wire.js (normalizeAcquireCar627 / normalizeGiftCar627); the error texts are the JS texts;
// the golden comparison (tests\gs_tests_car.cpp, tests\golden\cases_car_mission.tsv) covers status, text and bytes.
// Input starts after the opcode.
#pragma once
#include "login_codec.h"

namespace rc627 {
namespace codec {

// PqAcquireCar 0x1D9C04A1 (patch list B10). 627 writer 0x43412A, 580 reader 0x43F3A0:
//   u32 +20, [0x43A640: u32 +24, u8 +28, list of 8 byte records, list of 8 byte records], u16 +60 (car id), u32 +64,
//   wstring +68, u8 +72, u32 +76, u32 +80, u16 +84, [0x402A80: u16, u16 at +56]
// 627 appends a wstring digest MD5("%d|%d|ReiCty!GoGo|%d"); the 580 server has no check for it: removed.
Result normalize_acquire_car(const uint8_t* in, size_t n);
// Offset of the car id (u16, request +60) inside a body that normalize_acquire_car accepted; -1 otherwise.
int acquire_car_id_offset(const uint8_t* in, size_t n);

// PqGiftCar 0x108A0361 (B12). 580 reader 0x43F7F0: u16 +20, u32 +24, wstring +28, wstring +32.
// 627 appends a wstring digest MD5("%d|%d|ReiCty!GoGo|%dRAYCITY"): removed.
Result normalize_gift_car(const uint8_t* in, size_t n);

}  // namespace codec
}  // namespace rc627
