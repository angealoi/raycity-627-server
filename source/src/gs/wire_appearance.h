// rc627gs area "appearance": the equipment cell -> item type rule (Win32-free, tests\gs_tests_appearance.cpp).
#pragma once
#include <cstdint>
#include <cstring>

namespace rc627 {
namespace gs {

const int kLegacyEquipCells = 42;       // 580: cells 0..41, table of u16 at 0x8DE240
const int kEquipCells627 = 48;          // 627: cells 0..47, table of u16 at client 0x01077F08
const uint16_t kAppearanceTypeA = 126;  // KR appearance item types, cells 42 and 43
const uint16_t kAppearanceTypeB = 127;
// Cells 42..47 of the 627 client's table (its first 42 entries equal the 580 table): underneon 126, emblem 127,
// glass2 102, driver 128, 129, 130.
const uint16_t kEquipCellTypes627[kEquipCells627 - kLegacyEquipCells] = {126, 127, 102, 128, 129, 130};

// The 580 table for cells 0..41, the 627 client's values for 42..47 (42 / 43 as kr-appearance-loader.py
// enableslots; 44..47 added with the item kinds 128..130, area "itemkinds"), 0 for anything above (the 580
// function reads past its table there).
inline uint16_t equip_cell_type(uint8_t cell, const uint8_t* legacy_table) {
    if (cell >= kEquipCells627) return 0;
    if (cell >= kLegacyEquipCells) return kEquipCellTypes627[cell - kLegacyEquipCells];
    uint16_t v;
    memcpy(&v, legacy_table + 2 * (size_t)cell, 2);
    return v;
}

}  // namespace gs
}  // namespace rc627
