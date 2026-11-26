// rc627 codec: play events. See play_codec.h.
#include "play_codec.h"

namespace rc627 {
namespace codec {
namespace {
const PlayEventDef kDefs[] = {
    {1, 1, 5, 0},
};

int find(const PlayLog& log, uint32_t id) {
    for (int i = 0; i < log.count; i++)
        if (log.id[i] == id) return i;
    return -1;
}
}  // namespace

const PlayEventDef* play_event_def(uint32_t id) {
    for (const PlayEventDef& d : kDefs)
        if (d.id == id) return &d;
    return nullptr;
}

PlayDecision play_decide(uint32_t id, uint32_t level) {
    const PlayEventDef* d = play_event_def(id);
    if (!d) return PlayDecision::UnknownEvent;
    if (level < d->min_level || level > d->max_level) return PlayDecision::LevelOutOfRange;
    return PlayDecision::Reply;
}

uint32_t play_log_value(const PlayLog& log, uint32_t id) {
    const int i = find(log, id);
    return i < 0 ? 0 : log.value[i];
}

uint32_t play_log_add(PlayLog& log, uint32_t id) {
    int i = find(log, id);
    if (i < 0) {
        if (log.count >= kPlayLogMax) return 0;
        i = log.count++;
        log.id[i] = id;
        log.value[i] = 0;
    }
    if (log.value[i] < 0x7FFFFFFFu) log.value[i]++;
    return log.value[i];
}

void play_log_merge(PlayLog& log, const PlayLog& other) {
    for (int k = 0; k < other.count; k++) {
        int i = find(log, other.id[k]);
        if (i < 0) {
            if (log.count >= kPlayLogMax) continue;
            i = log.count++;
            log.id[i] = other.id[k];
            log.value[i] = 0;
        }
        if (other.value[k] > log.value[i]) log.value[i] = other.value[k];
    }
}

}  // namespace codec
}  // namespace rc627
