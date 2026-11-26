#include "login_codec.h"

#include <cstdio>
#include <cstring>

namespace rc627 {
namespace codec {
namespace {

Result fail(Status s, const char* msg) {
    Result r;
    r.status = s;
    r.message = msg;
    return r;
}

Result prefix(const uint8_t* in, size_t len) {
    Result r;
    r.status = Status::Ok;
    r.out.assign(in, in + len);
    return r;
}

uint32_t u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Thrown-style error carrier so the control flow mirrors the JS (throw -> early return).
struct Err {
    Status status;
    const char* message;
};

}  // namespace

Result normalize_login(const uint8_t* in, size_t n) {
    const int64_t len = (int64_t)n;
    if (len > 65531) return fail(Status::Error, "login body exceeds the server frame limit");
    int64_t cursor = 0;
    try {
        auto advance = [&](int64_t size) {
            if (size > len - cursor) throw Err{Status::Error, "truncated login body"};
            cursor += size;
        };
        auto string = [&](int64_t width) {
            int64_t first = cursor;
            advance(4);
            int64_t size = u32(in + first);
            if (size > 4096) throw Err{Status::Error, "login string exceeds the compatibility limit"};
            advance(size * width);
        };
        string(1);
        advance(12);
        string(1);
        string(1);
        advance(1);
        int64_t firstExtra = cursor;
        string(1);
        string(1);
        int64_t resumeFixed = cursor;
        advance(31);
        int64_t secondExtra = cursor;
        string(2);
        int64_t resumePassword = cursor;
        string(2);
        advance(12);
        if (cursor != len) throw Err{Status::Error, "unexpected bytes after the 627 login body"};

        Result r;
        r.status = Status::Ok;
        r.out.reserve((size_t)(firstExtra + secondExtra - resumeFixed + cursor - resumePassword));
        r.out.insert(r.out.end(), in, in + firstExtra);
        r.out.insert(r.out.end(), in + resumeFixed, in + secondExtra);
        r.out.insert(r.out.end(), in + resumePassword, in + len);
        return r;
    } catch (const Err& e) {
        return fail(e.status, e.message);
    }
}

Result normalize_new_character(const uint8_t* in, size_t n) {
    const int64_t len = (int64_t)n;
    int64_t cursor = 0;
    try {
        auto skipWideString = [&]() {
            if (len - cursor < 4) throw Err{Status::Error, "truncated character string length"};
            int64_t length = u32(in + cursor);
            if (length > 4096 || length * 2 > len - cursor - 4)
                throw Err{Status::Error, "invalid character string length"};
            cursor += 4 + length * 2;
        };
        skipWideString();
        skipWideString();
        cursor += 3;
        skipWideString();
        cursor += 5;
        int64_t legacyEnd = cursor + 42 * 4;
        if (legacyEnd + 6 * 4 != len) throw Err{Status::Error, "unexpected 627 character equipment length"};
        // 627 sends u32 x 48 equipment slots, the 580 reader 0x41F160 takes u32 x 42 (168 bytes). The 580-shaped
        // body made here ends after slot 41; the slots 42 underneon, 43 Emblem, 44 glass2, 45 driver, 46 / 47
        // (unnamed) are not part of it and the request is always accepted (the JS prototype refused it when one of
        // them was non-zero). They are not lost: the area "slot48" of rc627gs (switch slot48_newchar) reads the same
        // six ids from the 627 body and stores them behind the 42 in the enlarged packet object, where the handler
        // loop (42 -> 48 cells) creates the starter items. The note below only names what the 580 body leaves out.
        Result r = prefix(in, (size_t)legacyEnd);
        for (int slot = 42; slot < 48; slot++) {
            const uint32_t value = u32(in + legacyEnd + 4 * (int64_t)(slot - 42));
            if (value == 0) continue;
            char item[40];
            snprintf(item, sizeof(item), " slot%d=0x%08X", slot, (unsigned)value);
            if (r.note.empty()) r.note = "627-only starter equipment outside the 580 body:";
            r.note += item;
        }
        return r;
    } catch (const Err& e) {
        return fail(e.status, e.message);
    }
}

Result normalize_change_stage(const uint8_t* in, size_t n) {
    const int64_t len = (int64_t)n;
    int64_t cursor = 0, sharedEnd = 0;
    for (int field = 0; field < 3; field++) {
        if (len - cursor < 4) return fail(Status::Error, "incomplete 627 stage string length");
        int64_t units = u32(in + cursor);
        if (units > 4096 || units * 2 > len - cursor - 4) return fail(Status::Error, "invalid 627 stage string length");
        cursor += 4 + units * 2;
        if (field == 1) sharedEnd = cursor;
    }
    if (cursor != len) return fail(Status::Error, "unexpected bytes after the 627 stage body");
    return prefix(in, (size_t)sharedEnd);
}

Result normalize_buy_car(const uint8_t* in, size_t n) {
    const int64_t len = (int64_t)n;
    const int64_t nameLengthOffset = 2 + 4 + 4;
    const int64_t fixedSuffixSize = 1 + 4 + 4 + 2;
    const int64_t stageValueSize = 4;
    const int64_t minimumSize = nameLengthOffset + 4 + fixedSuffixSize + stageValueSize;
    if (len < minimumSize) return fail(Status::Error, "truncated 627 vehicle purchase body");
    int64_t nameUnits = u32(in + nameLengthOffset);
    if (len != minimumSize + 2 * nameUnits)
        return fail(Status::Error, "invalid 627 vehicle purchase name or suffix length");
    return prefix(in, (size_t)(len - stageValueSize));
}

Result normalize_quest_reward(const uint8_t* in, size_t n) {
    const int64_t len = (int64_t)n;
    const int64_t countOffset = 16;
    const int64_t flagsOffset = countOffset + 4;
    if (len <= flagsOffset) return fail(Status::Error, "truncated 627 quest reward body");
    int64_t count = u32(in + countOffset);
    if (len != flagsOffset + count + 1) return fail(Status::Error, "invalid 627 quest reward option count");
    if (in[len - 1] != 0)
        return fail(Status::Unsupported, "627 automatic quest completion requires its own reward handler");
    return prefix(in, (size_t)(len - 1));
}

}  // namespace codec
}  // namespace rc627
