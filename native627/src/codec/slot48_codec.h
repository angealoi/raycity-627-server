// rc627 codec: pure pieces of the 48 equipment cell support (feature 20). No Win32.
//   - the six 627-only starter equipment ids at the end of a 627 PqNewCharacter body
//   - the option run-length list of OcParamCar (packer 0x455560 / reader 0x456BB0 of the 580 GameServer), widened
//     from 42 * 3 to 48 * 3 values
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace codec {

const int kEquipCellsLegacy = 42;  // 580: cells 0..41
const int kEquipCellsKr = 48;      // 627: + 42 underneon, 43 Emblem, 44 glass2, 45 driver, 46, 47
const int kEquipCellsExt = kEquipCellsKr - kEquipCellsLegacy;
const int kOptionsPerCell = 3;

// 627 PqNewCharacter body (after the opcode): wstr, wstr, 3 bytes, wstr, 5 bytes, u32 x 48. Same walk as
// normalize_new_character (login_codec.cpp). Returns true and the cells 42..47 when the body has exactly that shape.
bool new_character_ext(const uint8_t* body, size_t n, uint32_t out[kEquipCellsExt]);

// Option list of OcParamCar as 0x455560 packs it: a value > 0 stands for itself, a value -k for k empty entries.
// rle_expand writes the entries to `out` and returns their number, or -1 when the list is malformed (a zero in the
// list, more than `capacity` entries).
int rle_expand(const int32_t* list, uint32_t count, int32_t* out, int capacity);
// Packs `count` entries (values <= 0 are empty) the way 0x455560 does; `out` needs room for `count` values.
// Returns the number of list values.
uint32_t rle_pack(const int32_t* values, int count, int32_t* out);

}  // namespace codec
}  // namespace rc627
