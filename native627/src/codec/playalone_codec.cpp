#include "playalone_codec.h"

#include <cstdio>
#include <cstring>

namespace rc627 {
namespace codec {

// mov.jmd::playalone_mov.xml of the 627 KR client (features\01-playalone-crashtime.md section 1)
static const PlayAloneGroup kGroups[] = {
    {1, 50006, 123000, 50, 2000, 500000,
     {{5, 30000}, {10, 70000}, {15, 100000}, {20, 150000}, {25, 200000}, {30, 200000}}},
    {2, 50003, 123000, 60, 3000, 500000,
     {{5, 30000}, {10, 70000}, {15, 100000}, {20, 150000}, {25, 200000}, {30, 200000}}},
    {3, 50000, 123000, 70, 5000, 700000,
     {{5, 30000}, {10, 70000}, {15, 100000}, {20, 150000}, {25, 200000}, {30, 200000}}},
    {4, 50009, 183000, 70, 5000, 1000000,
     {{5, 30000}, {10, 70000}, {15, 100000}, {20, 150000}, {25, 200000}, {30, 200000}}},
};

const PlayAloneGroup* playalone_group(uint32_t id) {
    for (const PlayAloneGroup& g : kGroups)
        if (g.id == id) return &g;
    return nullptr;
}

PlayAloneHit playalone_hit(PlayAloneRun& run, const PlayAloneGroup& group, uint32_t roll) {
    PlayAloneHit h = {};
    const int32_t k = (int32_t)(roll % (uint32_t)kPlayAloneRollValues) - 2;  // -2..10
    int64_t delta = (int64_t)group.hit_rain * k;
    if (run.hit < 0xFFFF) run.hit++;
    for (const PlayAloneBonus& b : group.bonus) {
        if (b.hit == run.hit) {
            delta += b.rain;
            h.bonus = 1;
            h.flag2 = 1;
        }
    }
    int64_t total = (int64_t)run.total_rain + delta;
    if (total < 0) total = 0;
    if (total > (int64_t)group.max_rain) total = group.max_rain;
    run.total_rain = (uint32_t)total;
    h.delta = (int32_t)delta;
    h.hit = run.hit;
    h.total = run.total_rain;
    return h;
}

PlayAloneResult playalone_finish(const PlayAloneRun& run, const PlayAloneGroup& group) {
    PlayAloneResult r = {};
    uint64_t rain = run.total_rain;
    if (run.hit >= 30) rain = rain * (100 + group.plus_rain_percentage) / 100;
    if (rain > group.max_rain) rain = group.max_rain;
    r.rain = (uint32_t)rain;
    r.user_exp = (uint32_t)run.hit * 100 * group.id;
    r.car_exp = (uint32_t)run.hit * 50 * group.id;
    if (run.hit >= 30) {
        r.items[0] = kPlayAloneGoldCapsule;
        r.items[1] = r.items[2] = kPlayAloneSilverCapsule;
        r.item_count = 3;
    } else if (run.hit >= 20) {
        r.items[0] = r.items[1] = kPlayAloneSilverCapsule;
        r.item_count = 2;
    } else if (run.hit >= 10) {
        r.items[0] = kPlayAloneSilverCapsule;
        r.item_count = 1;
    }
    return r;
}

// ---- MD5 (RFC 1321) -----------------------------------------------------------------------------------------------------
namespace {
inline uint32_t rol(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

void md5_block(uint32_t state[4], const uint8_t* p) {
    static const uint32_t K[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
        0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
        0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
        0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
        0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
    static const int S[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9,  14, 20, 5, 9,
                              14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                              4, 11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
    uint32_t m[16];
    for (int i = 0; i < 16; i++)
        m[i] = (uint32_t)p[4 * i] | ((uint32_t)p[4 * i + 1] << 8) | ((uint32_t)p[4 * i + 2] << 16) |
               ((uint32_t)p[4 * i + 3] << 24);
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    for (int i = 0; i < 64; i++) {
        uint32_t f;
        int g;
        if (i < 16) {
            f = (b & c) | (~b & d);
            g = i;
        } else if (i < 32) {
            f = (d & b) | (~d & c);
            g = (5 * i + 1) % 16;
        } else if (i < 48) {
            f = b ^ c ^ d;
            g = (3 * i + 5) % 16;
        } else {
            f = c ^ (b | ~d);
            g = (7 * i) % 16;
        }
        const uint32_t next = b + rol(a + f + K[i] + m[g], S[i]);
        a = d;
        d = c;
        c = b;
        b = next;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
}
}  // namespace

void md5(const uint8_t* data, size_t size, uint8_t out[16]) {
    uint32_t state[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
    size_t done = 0;
    for (; done + 64 <= size; done += 64) md5_block(state, data + done);
    uint8_t tail[128] = {};
    const size_t rest = size - done;
    if (rest) memcpy(tail, data + done, rest);
    tail[rest] = 0x80;
    const size_t total = rest + 1 + 8 <= 64 ? 64 : 128;
    const uint64_t bits = (uint64_t)size * 8;
    for (int i = 0; i < 8; i++) tail[total - 8 + i] = (uint8_t)(bits >> (8 * i));
    md5_block(state, tail);
    if (total == 128) md5_block(state, tail + 64);
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) out[4 * i + j] = (uint8_t)(state[i] >> (8 * j));
}

void playalone_auth(uint32_t token, uint16_t* out) {
    char text[48];
    const int n = snprintf(text, sizeof(text), "ghswkshfrldlswmdzhem|%d", (int)token);
    uint8_t digest[16];
    md5((const uint8_t*)text, (size_t)(n > 0 ? n : 0), digest);
    static const char* hex = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        out[2 * i] = (uint16_t)hex[digest[i] >> 4];
        out[2 * i + 1] = (uint16_t)hex[digest[i] & 15];
    }
    out[32] = 0;
}

bool playalone_auth_matches(uint32_t token, const uint16_t* text, uint32_t n) {
    if (n != 32 || !text) return false;
    uint16_t want[33];
    playalone_auth(token, want);
    return memcmp(want, text, 32 * sizeof(uint16_t)) == 0;
}

}  // namespace codec
}  // namespace rc627
