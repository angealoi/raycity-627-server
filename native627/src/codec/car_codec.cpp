#include "car_codec.h"

#include <cstring>

namespace rc627 {
namespace codec {
namespace {

Result fail(const std::string& message) {
    Result r;
    r.status = Status::Error;
    r.message = message;
    return r;
}

// Same walk as packets627Cursor in packets627-wire.js.
struct Cursor {
    const uint8_t* p;
    size_t n;
    size_t at = 0;
    std::string error;

    bool advance(size_t size) {
        if (size > n - at) { error = "truncated body at offset " + std::to_string(at); return false; }
        at += size;
        return true;
    }
    // u32 unit count + width * count bytes
    bool counted(size_t width, const char* label) {
        if (n - at < 4) { error = std::string("truncated ") + label + " length"; return false; }
        uint32_t count;
        memcpy(&count, p + at, 4);
        if (count > 4096) { error = std::string(label) + " count exceeds the compatibility limit"; return false; }
        if ((size_t)count * width > n - at - 4) { error = std::string(label) + " runs past the body"; return false; }
        at += 4 + (size_t)count * width;
        return true;
    }
    bool wide(const char* label) { return counted(2, label); }
    bool end() const { return at == n; }
};

// Walks an acquire-car body up to the digest. On success `keep` = length without the digest, `car_id` = offset of
// the u16 at request +60.
bool walk_acquire(const uint8_t* in, size_t n, size_t* keep, size_t* car_id, std::string* error) {
    Cursor c{in, n};
    bool ok = c.advance(4 + 4 + 1) && c.counted(8, "acquire list 1") && c.counted(8, "acquire list 2");
    const size_t id_at = c.at;
    ok = ok && c.advance(2 + 4) && c.wide("acquire name") && c.advance(1 + 4 + 4 + 2) && c.advance(2 + 2);
    const size_t body = c.at;
    ok = ok && c.wide("acquire digest");
    if (ok && !c.end()) { ok = false; c.error = "unexpected bytes after the 627 acquire-car digest"; }
    if (!ok) { *error = c.error; return false; }
    *keep = body;
    *car_id = id_at;
    return true;
}

}  // namespace

Result normalize_acquire_car(const uint8_t* in, size_t n) {
    size_t keep = 0, car_id = 0;
    std::string error;
    if (!walk_acquire(in, n, &keep, &car_id, &error)) return fail(error);
    Result r;
    r.status = Status::Ok;
    r.out.assign(in, in + keep);
    return r;
}

int acquire_car_id_offset(const uint8_t* in, size_t n) {
    size_t keep = 0, car_id = 0;
    std::string error;
    return walk_acquire(in, n, &keep, &car_id, &error) ? (int)car_id : -1;
}

Result normalize_gift_car(const uint8_t* in, size_t n) {
    Cursor c{in, n};
    bool ok = c.advance(2 + 4) && c.wide("gift recipient") && c.wide("gift message");
    const size_t keep = c.at;
    ok = ok && c.wide("gift digest");
    if (ok && !c.end()) { ok = false; c.error = "unexpected bytes after the 627 gift-car digest"; }
    if (!ok) return fail(c.error);
    Result r;
    r.status = Status::Ok;
    r.out.assign(in, in + keep);
    return r;
}

}  // namespace codec
}  // namespace rc627
