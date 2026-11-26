#include "clock_codec.h"

namespace rc627 {
namespace codec {

int game_time_phase(int64_t now_ms, const int cycle_seconds[4]) {
    int64_t total = 0;
    for (int i = 0; i < 4; i++) {
        if (cycle_seconds[i] <= 0) return 0;
        total += (int64_t)cycle_seconds[i] * 1000;
    }
    int64_t elapsed = now_ms % total;
    if (elapsed < 0) elapsed += total;  // JS never sees negative times; keep the function total
    for (int i = 0; i < 4; i++) {
        int64_t duration = (int64_t)cycle_seconds[i] * 1000;
        if (elapsed < duration) return i + 1;
        elapsed -= duration;
    }
    return 0;
}

}  // namespace codec
}  // namespace rc627
