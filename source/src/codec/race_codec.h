// rc627 codec: byte-level model of the three RaceAgent structures whose wire format differs between the 580 server
// and the 627 KR client. Pure C++ (no Win32). rc627ra.dll does not rewrite buffers (it lets the 580 writers run and
// adds the missing values through the archive); these functions state the same rule on bytes so that the rule can be
// tested against the JS prototype's output and against the real 580 writer code (tests\ra_tests.cpp).
//
// Layouts (analysis-v2\50-diff-580-627\race\structs.md; each re-read in RaceAgent.exe and in the 627 client):
//   WSTR = u32 n + n UTF-16 code units.   VEC<u32> = u32 count + count x u32.
//   RR  (result record)  580: u8 u32 WSTR u16 u16 u16 u32 u32 u8 u8 u32 u32 u32          627: + u16 (display rank)
//   MRI (match member)   580: u32 WSTR u32 WSTR VEC<u32> WSTR | u8 f [u8 u32 u8 if f] u8  627: u32 x4 at the bar
//   FEE (PqNotifyMatchFee body) 580: u32 x5, u8 u32 u32 OPT_TREE, u32                    627: + u8
//   OPT_TREE = u8 flag, flag != 0: TREE.  TREE = WSTR key, WSTR value, u32 a + (WSTR,WSTR) x a, u32 c + TREE x c
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace rc627 {
namespace codec {
namespace race {

const int kRecordDisplayRankOffset = 40;  // u16 in the 580 server's 104-byte record object; not on the 580 wire
const int kMemberExtraCount = 4;          // u32 values 627 reads after the member's third string
const uint8_t kMatchFeeAutoAccept = 0;    // 627 trailing u8: 0 = show the confirmation window
const int kTreeDepthLimit = 32;

struct Out {
    bool ok = false;
    std::vector<uint8_t> out;  // valid when ok
    std::string message;       // valid when !ok
};

// Size in bytes of one structure in the 580 wire format starting at p, or 0 when it does not fit in n bytes.
size_t record_size_580(const uint8_t* p, size_t n);
size_t member_size_580(const uint8_t* p, size_t n);
size_t match_fee_size_580(const uint8_t* p, size_t n);
// Offset inside a 580 member at which 627 expects the four extra u32 (0 when the member is truncated).
size_t member_insert_offset(const uint8_t* p, size_t n);

// [p, p+n) must be exactly one structure in the 580 format; the result is the same structure as 627 reads it.
Out record_to_627(const uint8_t* p, size_t n, uint16_t display_rank);
Out member_to_627(const uint8_t* p, size_t n);
Out match_fee_to_627(const uint8_t* p, size_t n);

// PcAddNpc: kinds whose 6-byte state carries the legacy required level (same rule as rc627gs).
inline bool npc_uses_legacy_level(uint8_t kind) { return kind >= 1 && kind <= 13; }

}  // namespace race
}  // namespace codec
}  // namespace rc627
