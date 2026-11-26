// rc627 codec: play events (feature 08). Pure C++ (no Win32).
//
// The 627 client decides by itself when a play event is due (its own etc\playevent.jmd::playeventlist.xml) and tells
// the server with PqUpdatePlayEvent{u32 id}; the server answers PrUpdatePlayEvent{u32 id}, which makes the client run
// the event's action, and sends the per-racer history PcPlayEventLog{vec<{u32 id, u32 value}>} at entry.
// The server keeps a copy of the definitions it accepts. They are compiled in (ARBITRARY: the spec proposed reading
// the client's XML from the server folder; the KR data holds one event and the server has no jmd reader).
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace codec {

struct PlayEventDef {
    uint32_t id;
    uint16_t min_level, max_level;  // kCond_UserLevel of the client's XML; the only condition the server checks
    uint32_t max_count;             // kCond_Count maxCount (0 = no limit by count); informational
};

// KR 627 playeventlist.xml: playEvent id=1, kCond_UserLevel 1..5, kCond_Count maxCount=0 maxLogInCount=1,
// kAction_ManulStyleDialog name=helpkey. No reward (the action is a help window).
const PlayEventDef* play_event_def(uint32_t id);

enum class PlayDecision { Reply, UnknownEvent, LevelOutOfRange };
// The server does not check the event's dates (the client did, and only sends events it considers active).
PlayDecision play_decide(uint32_t id, uint32_t level);

// History kept for one racer: at most kPlayLogMax events (the KR data has one).
const int kPlayLogMax = 16;
struct PlayLog {
    int count = 0;
    uint32_t id[kPlayLogMax] = {};
    uint32_t value[kPlayLogMax] = {};
};
// value of `id` (0 when absent)
uint32_t play_log_value(const PlayLog& log, uint32_t id);
// value + 1 (saturating); a new id is appended. Returns the new value, or 0 when the log is full and `id` is new.
uint32_t play_log_add(PlayLog& log, uint32_t id);
// Takes the larger value per id from `other` (database rows merged with what this process counted meanwhile).
void play_log_merge(PlayLog& log, const PlayLog& other);

}  // namespace codec
}  // namespace rc627
