// rc627 codec: game time of day. Port of time-change627-clock.js (gameTimePhase627). No Win32.
#pragma once
#include <cstdint>

namespace rc627 {
namespace codec {

// Phase 1..4 (day, sunset, night, sunrise) for `now_ms` (milliseconds since 1970-01-01 00:00 of the clock the caller
// uses) with the four phase lengths in seconds. Same arithmetic as the JS: elapsed = now % cycle, then walk the
// phases. Returns 0 when a length is not positive (callers validate the configuration before they get here).
// The JS prototype feeds the UTC clock; rc627gs feeds the server's local clock (see kDefaultCycleSeconds).
int game_time_phase(int64_t now_ms, const int cycle_seconds[4]);

// Phase lengths of the native server: day 70, sunset 10, night 30, sunrise 10 minutes = a 120 minute game day,
// which with the local clock makes the day phase start at local 00:00 (the rules of this project are in
// analysis-v2\60-server627-spec\features\arbitrary-rules.csv, rows 10-time-change; the JS prototype used 25/5/25/5
// minutes on UTC).
const int kDefaultCycleSeconds[4] = {4200, 600, 1800, 600};

}  // namespace codec
}  // namespace rc627
