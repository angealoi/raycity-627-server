#include "mission_codec.h"

#include <cstring>

namespace rc627 {
namespace codec {

Result normalize_mission_accept(const uint8_t* in, size_t n) {
    Result r;
    if (n < 21) {
        r.status = Status::Error;
        r.message = "truncated 627 mission accept body";
        return r;
    }
    uint32_t units;
    memcpy(&units, in + 17, 4);
    if (units > 4096 || n != 21 + 2 * (size_t)units) {
        r.status = Status::Error;
        r.message = "invalid 627 mission accept digest length";
        return r;
    }
    r.status = Status::Ok;
    r.out.resize(kMissionAcceptLegacyBytes);
    memcpy(&r.out[0], in, 4);        // mission id
    r.out[4] = in[16];               // accept
    memcpy(&r.out[5], in + 8, 8);    // 8 bytes (+32)
    memcpy(&r.out[13], in + 4, 4);   // x (+40)
    return r;
}

}  // namespace codec
}  // namespace rc627
