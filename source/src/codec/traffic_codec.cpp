#include "traffic_codec.h"

#include <cstring>

namespace rc627 {
namespace codec {
namespace traffic {
namespace {

bool read_u32(const uint8_t* p, size_t n, size_t at, uint32_t* out) {
    if (at > n || n - at < 4) return false;
    memcpy(out, p + at, 4);
    return true;
}

// Advances *at over a WSTR; false when it does not fit.
bool skip_wstr(const uint8_t* p, size_t n, size_t* at) {
    uint32_t units;
    if (!read_u32(p, n, *at, &units)) return false;
    const size_t left = n - *at - 4;
    if (units > left / 2) return false;
    *at += 4 + (size_t)units * 2;
    return true;
}

}  // namespace

void npc_state(uint8_t kind, uint8_t out[kNpcStateSize]) {
    const bool legacy = kind >= 1 && kind <= 13;
    out[0] = 0;
    out[1] = 0;
    out[2] = legacy ? 1 : 0;  // u16 1
    out[3] = 0;
    out[4] = legacy ? 255 : 0;  // u16 255
    out[5] = 0;
}

size_t npc_insert_offset_580(const uint8_t* p, size_t n) {
    size_t at = 8 + 4 + 2 + 24;  // 8 bytes, u32, u16, f32 x6
    if (!skip_wstr(p, n, &at)) return 0;
    if (n - at < 4 + 1 + 2) return 0;  // f32, u8 kind, u16
    return at + 4 + 1 + 2;
}

std::vector<uint8_t> npc_entry_to_627(const uint8_t* p, size_t n) {
    std::vector<uint8_t> out;
    const size_t at = npc_insert_offset_580(p, n);
    if (!at) return out;
    uint8_t state[kNpcStateSize];
    npc_state(p[at - 3], state);  // the kind byte is followed by the u16
    out.reserve(n + kNpcStateSize);
    out.insert(out.end(), p, p + at);
    out.insert(out.end(), state, state + kNpcStateSize);
    out.insert(out.end(), p + at, p + n);
    return out;
}

size_t destination_size_580(const uint8_t* p, size_t n) {
    size_t at = 4 + 24;  // u32 id, f32 x6
    if (!skip_wstr(p, n, &at)) return 0;
    if (n - at < 1 + 2 + 1) return 0;  // u8, u16, u8 count
    const size_t points = p[at + 3];
    at += 4;
    if (n - at < points * 12) return 0;
    at += points * 12;
    uint32_t count;
    if (!read_u32(p, n, at + 4, &count)) return 0;  // u32, then the vector's count
    at += 8;
    if (count > (n - at) / 4) return 0;
    return at + (size_t)count * 4;
}

std::vector<uint8_t> destination_to_627(const uint8_t* p, size_t n) {
    std::vector<uint8_t> out;
    if (!n || destination_size_580(p, n) != n) return out;
    out.assign(p, p + n);
    out.push_back((uint8_t)(kDestinationTail & 0xFF));
    out.push_back((uint8_t)(kDestinationTail >> 8));
    return out;
}

}  // namespace traffic
}  // namespace codec
}  // namespace rc627
