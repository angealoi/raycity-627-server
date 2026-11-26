#include "slot48_codec.h"

#include <cstring>

namespace rc627 {
namespace codec {

namespace {
uint32_t u32(const uint8_t* p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}
}  // namespace

bool new_character_ext(const uint8_t* body, size_t n, uint32_t out[kEquipCellsExt]) {
    const int64_t len = (int64_t)n;
    int64_t cursor = 0;
    auto skip_wide = [&]() {
        if (len - cursor < 4) return false;
        const int64_t length = u32(body + cursor);
        if (length > 4096 || length * 2 > len - cursor - 4) return false;
        cursor += 4 + length * 2;
        return true;
    };
    if (!body || !skip_wide() || !skip_wide()) return false;
    cursor += 3;
    if (cursor > len || !skip_wide()) return false;
    cursor += 5;
    const int64_t ext = cursor + 4 * (int64_t)kEquipCellsLegacy;
    if (ext + 4 * (int64_t)kEquipCellsExt != len) return false;
    for (int i = 0; i < kEquipCellsExt; i++) out[i] = u32(body + ext + 4 * i);
    return true;
}

int rle_expand(const int32_t* list, uint32_t count, int32_t* out, int capacity) {
    int n = 0;
    for (uint32_t i = 0; i < count; i++) {
        const int32_t v = list[i];
        if (v > 0) {
            if (n >= capacity) return -1;
            out[n++] = v;
        } else if (v < 0) {
            const int64_t run = -(int64_t)v;
            if (run > capacity - n) return -1;
            for (int64_t k = 0; k < run; k++) out[n++] = 0;
        } else {
            return -1;  // the packer never emits 0
        }
    }
    return n;
}

uint32_t rle_pack(const int32_t* values, int count, int32_t* out) {
    uint32_t n = 0;
    int32_t run = 0;  // the negative counter the packer keeps in the next free list slot
    for (int i = 0; i < count; i++) {
        if (values[i] > 0) {
            if (run < 0) {
                out[n++] = run;
                run = 0;
            }
            out[n++] = values[i];
        } else {
            --run;
        }
    }
    if (run < 0) out[n++] = run;
    return n;
}

}  // namespace codec
}  // namespace rc627
