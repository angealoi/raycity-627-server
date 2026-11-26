// rc627gs area "luckyjackpot": the Win32-free part. The jackpot judge of the lucky rain event (0x4F3070) as a model
// of what the server code does before and after the patch, and the layout facts the DLL reads.
// Unit tested in tests\gs_tests_luckyjackpot.cpp.
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace gs {

const uintptr_t kBonusEventSystem = 0x96BF48;
const uintptr_t kLuckyRainOn = 0x120;  // u8: the lucky rain event is running
const unsigned kLuckyGrades = 3;       // combo grade of the request: 0 (< 5), 1 (5..9), 2 (>= 10)
const unsigned kLuckyJackpotColumn = 2;  // column of the item table that is the jackpot

// Offset of "the jackpot of this grade was given in this event" in the BonusEventSystem; 0 for a grade the server
// has no flag for (the judge then answers 1 and sets nothing, in 580 and after the patch).
inline uintptr_t lucky_jackpot_flag(uint32_t grade) { return grade < kLuckyGrades ? 0x123 - grade : 0; }

// 580: the answer is 1 only when the flag is 1 already, and only this function sets it -> never.
inline uint8_t lucky_jackpot_580(uint8_t* flags3, uint32_t grade) {
    if (grade >= kLuckyGrades) return 1;
    if (!flags3[grade]) return 0;
    flags3[grade] = 1;
    return 1;
}
// After the patch (ARBITRARY rule): the first jackpot roll of a grade in an event wins, later ones do not.
inline uint8_t lucky_jackpot_627(uint8_t* flags3, uint32_t grade) {
    if (grade >= kLuckyGrades) return 1;
    if (flags3[grade]) return 0;
    flags3[grade] = 1;
    return 1;
}

}  // namespace gs
}  // namespace rc627
