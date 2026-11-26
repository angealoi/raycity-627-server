// rc627gs area "defguard": the Win32-free part. A small "seen before" set, so that one warning line is written per
// missing id and place instead of one per request. Unit tested in tests\gs_tests_defguard.cpp.
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace gs {

const size_t kSeenIdsMax = 64;

// Not thread safe: the caller holds a lock.
struct SeenIds {
    uint32_t place[kSeenIdsMax];
    uint32_t id[kSeenIdsMax];
    size_t count = 0;
    uint32_t dropped = 0;  // (place, id) pairs that did not fit any more

    // 1 = first time (log it), 0 = seen before, 2 = first pair that does not fit (log once that more exist).
    int note(uint32_t at, uint32_t value) {
        for (size_t i = 0; i < count; i++)
            if (place[i] == at && id[i] == value) return 0;
        if (count < kSeenIdsMax) {
            place[count] = at;
            id[count] = value;
            count++;
            return 1;
        }
        return ++dropped == 1 ? 2 : 0;
    }
};

}  // namespace gs
}  // namespace rc627
