// rc627gs area "systime" (and rc627aa): the bytes that replace `call dword [SetSystemTime]` (FF 15 imm32, 6 bytes,
// stdcall with one argument): pop eax (the argument) / xor eax,eax / inc eax (the call's "success") / nop / nop.
// The same six bytes as rc627ra / rc627ta / rc627ma / rc627ca use (decision D8: a game server does not set the clock
// of the machine it runs on; all seven run on one machine here and the Center's time is that machine's time).
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {

const uint8_t kSetSystemTimeReplacement[6] = {0x58, 0x31, 0xC0, 0x40, 0x90, 0x90};

// `site` is an indirect call through an import slot: FF 15 <slot>
inline bool is_import_call(const uint8_t* site, size_t len, uint32_t slot) {
    return len == 6 && site[0] == 0xFF && site[1] == 0x15 && site[2] == (uint8_t)slot &&
           site[3] == (uint8_t)(slot >> 8) && site[4] == (uint8_t)(slot >> 16) && site[5] == (uint8_t)(slot >> 24);
}

}  // namespace rc627
