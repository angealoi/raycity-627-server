// rc627 codec: byte-level rules of the agent DLLs rc627ta / rc627ma / rc627ca (TrafficAgent, MessengerAgent,
// ChatAgent). Pure C++ (no Win32); this file is also compiled into rc627gs.dll by the wildcard build.
//
// The DLLs do not rewrite buffers: they let the 580 writers run and add the missing values through the archive.
// These functions state the same rules on bytes so they can be tested without a server (tests\ta_tests.cpp).
//
// Layouts (analysis-v2\50-diff-580-627\master\changed-master.md 6, objects\objects\DestinationItem.md; the writers
// were re-read in TrafficAgent.exe: entry writer 0x4095A0, DestinationItem writer 0x5F70D0):
//   WSTR = u32 n + n UTF-16 code units.   VEC<u32> = u32 count + count x u32.
//   NPC entry (PcAddNpc element)  580: 8 bytes, u32, u16, f32 x6, WSTR, f32, u8 kind, u16 | job list, u8, u32, 8 bytes
//                                 627: u8 u8 u16 u16 at the bar
//   DestinationItem               580: u32, f32 x6, WSTR, u8, u16, u8 n, 12 x n bytes, u32, VEC<u32>
//                                 627: + u16 at the end
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rc627 {
namespace codec {
namespace traffic {

const size_t kNpcStateSize = 6;              // u8 u8 u16 u16 the 627 client reads before the job list
const uint16_t kDestinationTail = 0;         // u16 the 627 client reads last (meaning unknown, 0)
const uint32_t kMovCarSlots = 42;            // OcParamMovCar: slot array of the 580 object (+76 .. +244)
const uint32_t kCarRunRoom = 126;            // OcParamCar: dwords between +200 and +704 of the 580 object

// The six bytes of one NPC entry: kinds 1..13 carry (0, 0, 1, 255) - the same rule rc627gs and rc627ra use
// (npc627-server.js) - everything else zeros. Values are little-endian on the wire.
void npc_state(uint8_t kind, uint8_t out[kNpcStateSize]);

// Offset inside one 580 NPC entry at which 627 expects the six bytes (right after the u16 that follows the kind
// byte), or 0 when [p, p+n) is too short to hold the fixed part.
size_t npc_insert_offset_580(const uint8_t* p, size_t n);

// [p, p+n) is one NPC entry in the 580 format; the result is the entry as 627 reads it (empty when truncated).
std::vector<uint8_t> npc_entry_to_627(const uint8_t* p, size_t n);

// Size of one DestinationItem in the 580 format starting at p, or 0 when it does not fit in n bytes.
size_t destination_size_580(const uint8_t* p, size_t n);

// [p, p+n) must be exactly one DestinationItem in the 580 format; the result has the 627 tail (empty on error).
std::vector<uint8_t> destination_to_627(const uint8_t* p, size_t n);

// Decode bounds (patch list G07 / G08): the slot index a record byte selects, and whether the 580 object has room.
inline uint32_t movcar_slot_index(uint8_t record_byte) { return (uint32_t)(record_byte & 0x7F) - 1u; }
inline bool movcar_slot_allowed(uint32_t index) { return index < kMovCarSlots; }
inline bool car_run_allowed(uint32_t position) { return position < kCarRunRoom; }

}  // namespace traffic
}  // namespace codec
}  // namespace rc627
