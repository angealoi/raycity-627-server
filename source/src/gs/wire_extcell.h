// rc627gs area "extcell" (round 19): the rule of h_extcell.cpp that can be tested without the server
// (tests\gs_tests_extcell.cpp). Win32-free.
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace gs {

// Exterior cells that are locked until an exterior key (item kind 23, e.g. item 13961) opens them. The lock state of
// a car is one byte (car +54h, DB CarExtState, PcUpdateCarExtState +18h): bit set = cell open.
//   580 server 0x480500:  36 -> 1, 37 -> 2, 38 -> 4, anything else 0
//   627 client 0x488D35:  the same and 44 (glass2, a cell 580 does not have) -> 8
const uint8_t kExtCellFirst = 36, kExtCellSecond = 37, kExtCellThird = 38;
const uint8_t kExtCellGlass2 = 44;  // 2Ch
const uint8_t kExtBitGlass2 = 8;
const uint8_t kExtStateAll580 = 7, kExtStateAll627 = 15;

inline uint8_t ext_cell_bit_580(uint8_t cell) {
    switch (cell) {
        case kExtCellFirst: return 1;
        case kExtCellSecond: return 2;
        case kExtCellThird: return 4;
        default: return 0;
    }
}
inline uint8_t ext_cell_bit_627(uint8_t cell) { return cell == kExtCellGlass2 ? kExtBitGlass2 : ext_cell_bit_580(cell); }

// What the handler PqOpenExteriorCell 0x5AB7A0 answers once the key itself has been accepted (PrOpenExteriorCell +15h).
enum : uint8_t { kExtOpened = 0, kExtAlreadyOpen = 1, kExtBadCell = 2 };
inline uint8_t ext_open_result(uint8_t bit, uint8_t state) {
    if (bit == 0) return kExtBadCell;
    return (state & bit) ? kExtAlreadyOpen : kExtOpened;
}
// What the move validator 0x535D70 asks of the destination cell of the equipped inventory (0x535FF9..0x536017).
inline bool ext_cell_usable(uint8_t bit, uint8_t state) { return bit == 0 || (state & bit) != 0; }

const size_t kCarExtStateOffset = 0x54;     // u8 of the car object
const size_t kOpenExtReqCell = 0x2C;        // u8 of PqOpenExteriorCell
const size_t kOpenExtReplyResult = 0x15;    // u8 of PrOpenExteriorCell
const uint32_t kItemKindExteriorKey = 23;   // 17h

}  // namespace gs
}  // namespace rc627
