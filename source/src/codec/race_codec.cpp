#include "race_codec.h"

#include <cstring>

namespace rc627 {
namespace codec {
namespace race {
namespace {

// Bounds-checked cursor over a byte range. Every step returns false once the range is exhausted.
struct Cur {
    const uint8_t* p;
    size_t n;
    size_t at = 0;
    bool skip(size_t k) {
        if (k > n - at) return false;
        at += k;
        return true;
    }
    bool u8(uint8_t* v) {
        if (n - at < 1) return false;
        *v = p[at++];
        return true;
    }
    bool u32(uint32_t* v) {
        if (n - at < 4) return false;
        memcpy(v, p + at, 4);
        at += 4;
        return true;
    }
    bool wstr() {
        uint32_t units;
        if (!u32(&units)) return false;
        if (units > (n - at) / 2) return false;
        at += (size_t)units * 2;
        return true;
    }
    bool vec_u32() {
        uint32_t count;
        if (!u32(&count)) return false;
        if (count > (n - at) / 4) return false;
        at += (size_t)count * 4;
        return true;
    }
    bool tree(int depth) {
        if (depth > kTreeDepthLimit) return false;
        uint32_t attrs, children;
        if (!wstr() || !wstr() || !u32(&attrs)) return false;
        for (uint32_t i = 0; i < attrs; i++)
            if (!wstr() || !wstr()) return false;
        if (!u32(&children)) return false;
        for (uint32_t i = 0; i < children; i++)
            if (!tree(depth + 1)) return false;
        return true;
    }
};

bool walk_record(Cur& c) {
    // u8 slot, u32 character, WSTR, u16 x3, u32, u32, u8, u8, u32 x3
    return c.skip(1) && c.skip(4) && c.wstr() && c.skip(6) && c.skip(8) && c.skip(2) && c.skip(12);
}

// Walks the member up to the point where 627 has its four extra u32.
bool walk_member_head(Cur& c) { return c.skip(4) && c.wstr() && c.skip(4) && c.wstr() && c.vec_u32() && c.wstr(); }

bool walk_member_tail(Cur& c) {
    uint8_t flag;
    if (!c.u8(&flag)) return false;
    if (flag != 0 && !c.skip(1 + 4 + 1)) return false;
    return c.skip(1);
}

bool walk_match_fee(Cur& c) {
    uint8_t has_tree;
    if (!c.skip(20) || !c.skip(1 + 4 + 4) || !c.u8(&has_tree)) return false;
    if (has_tree != 0 && !c.tree(0)) return false;
    return c.skip(4);
}

Out fail(const char* message) {
    Out o;
    o.message = message;
    return o;
}

void push_u16(std::vector<uint8_t>& v, uint16_t x) {
    v.push_back((uint8_t)x);
    v.push_back((uint8_t)(x >> 8));
}

}  // namespace

size_t record_size_580(const uint8_t* p, size_t n) {
    Cur c{p, n};
    return walk_record(c) ? c.at : 0;
}

size_t member_insert_offset(const uint8_t* p, size_t n) {
    Cur c{p, n};
    return walk_member_head(c) ? c.at : 0;
}

size_t member_size_580(const uint8_t* p, size_t n) {
    Cur c{p, n};
    return walk_member_head(c) && walk_member_tail(c) ? c.at : 0;
}

size_t match_fee_size_580(const uint8_t* p, size_t n) {
    Cur c{p, n};
    return walk_match_fee(c) ? c.at : 0;
}

Out record_to_627(const uint8_t* p, size_t n, uint16_t display_rank) {
    const size_t size = record_size_580(p, n);
    if (size == 0) return fail("truncated result record");
    if (size != n) return fail("bytes after the result record");
    Out o;
    o.ok = true;
    o.out.assign(p, p + n);
    push_u16(o.out, display_rank);
    return o;
}

Out member_to_627(const uint8_t* p, size_t n) {
    const size_t size = member_size_580(p, n);
    if (size == 0) return fail("truncated match member");
    if (size != n) return fail("bytes after the match member");
    const size_t at = member_insert_offset(p, n);
    Out o;
    o.ok = true;
    o.out.assign(p, p + at);
    o.out.insert(o.out.end(), (size_t)kMemberExtraCount * 4, 0);
    o.out.insert(o.out.end(), p + at, p + n);
    return o;
}

Out match_fee_to_627(const uint8_t* p, size_t n) {
    const size_t size = match_fee_size_580(p, n);
    if (size == 0) return fail("truncated match fee body");
    if (size != n) return fail("bytes after the match fee body");
    Out o;
    o.ok = true;
    o.out.assign(p, p + n);
    o.out.push_back(kMatchFeeAutoAccept);
    return o;
}

}  // namespace race
}  // namespace codec
}  // namespace rc627
