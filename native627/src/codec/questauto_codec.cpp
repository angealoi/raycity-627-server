// rc627 codec: quest auto-completion. See questauto_codec.h.
#include "questauto_codec.h"

namespace rc627 {
namespace codec {
namespace {

uint32_t u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// 0 = well formed; otherwise the message normalize_quest_reward gives
const char* shape_error(const uint8_t* in, size_t n) {
    const int64_t len = (int64_t)n;
    const int64_t flagsOffset = 16 + 4;
    if (len <= flagsOffset) return "truncated 627 quest reward body";
    const int64_t count = u32(in + 16);
    if (len != flagsOffset + count + 1) return "invalid 627 quest reward option count";
    return nullptr;
}

}  // namespace

Result normalize_quest_reward_auto(const uint8_t* in, size_t n) {
    Result r;
    if (const char* error = shape_error(in, n)) {
        r.status = Status::Error;
        r.message = error;
        return r;
    }
    if (in[n - 1] > 1) {
        r.status = Status::Error;
        r.message = "invalid 627 quest reward automatic completion flag";
        return r;
    }
    r.status = Status::Ok;
    r.out.assign(in, in + n - 1);
    return r;
}

bool quest_reward_is_auto(const uint8_t* in, size_t n) { return !shape_error(in, n) && in[n - 1] == 1; }

bool quest_auto_add(int32_t& balance, int32_t delta) {
    const int64_t next = (int64_t)balance + delta;
    if (next < 0) return false;
    balance = next > kQuestAutoMaxBalance ? kQuestAutoMaxBalance : (int32_t)next;
    return true;
}

}  // namespace codec
}  // namespace rc627
