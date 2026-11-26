#include "trade_codec.h"

#include <cstdio>

namespace rc627 {
namespace codec {
namespace {
// splitmix64 finalizer
inline uint64_t mix(uint64_t z) {
    z ^= z >> 30;
    z *= 0xBF58476D1CE4E5B9ull;
    z ^= z >> 27;
    z *= 0x94D049BB133111EBull;
    z ^= z >> 31;
    return z;
}
}  // namespace

uint32_t trade_open_key(uint64_t k0, uint64_t k1, uint32_t trade_id) {
    uint64_t z = mix(k0 + 0x9E3779B97F4A7C15ull * ((uint64_t)trade_id + 1));
    z = mix(z ^ k1);
    z = mix(z + k0);
    const uint32_t key = (uint32_t)(z ^ (z >> 32)) & kTradeOpenKeyMax;
    return key ? key : 1;
}

std::string trade_confirm_plain(uint32_t state, uint32_t change_seq, uint32_t character_id, uint32_t open_key) {
    char text[96];
    // the same conversions as the server's wide "%d" on these u32 values
    snprintf(text, sizeof(text), "%d|%d|ReiCty!GoGo|%d.%d", (int)state, (int)change_seq, (int)character_id,
             (int)open_key);
    return text;
}

}  // namespace codec
}  // namespace rc627
