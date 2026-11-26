// rc627 codec, area "mission": 627 -> 580 body normaliser of MqAccept. No Win32.
// Ported from packets627-wire.js (normalizeAccept627); golden comparison in tests\gs_tests_mission.cpp.
#pragma once
#include "login_codec.h"

namespace rc627 {
namespace codec {

// MqAccept 0x0D03030E (patch list B04). Input starts after the opcode.
//   627 writer 0x41FAFB: u32 mission (+20) | u32 x (+40) | 8 bytes (+32) | u8 accept (+24) | wstring token
//   580 reader 0x429030: u32 mission (+20) | u8 accept (+24) | 8 bytes (+32) | u32 x (+40)          = 17 bytes
// The token (MD5 of "wkrdjqwkdwpqkfrmaksentpdynn|%d|%d") has no check in the 580 server: removed.
const size_t kMissionAcceptLegacyBytes = 17;
Result normalize_mission_accept(const uint8_t* in, size_t n);

}  // namespace codec
}  // namespace rc627
