// rc627gs area "hacksuspect": the rule for PqHackSuspect types (Win32-free, unit tested in
// tests\gs_tests_hacksuspect.cpp). Feature 18, patch list G02.
//
// 580 handler 0x5827A0: type 99 is logged, every other type ends the session (forced log-out line 8920).
// The 627 client reports more (analysis-v2 60-server627-spec features\18-hack-suspect.md section 1):
//   1  distance to the mission NPC > 50 when a mission is accepted     4  boost gauge moved the wrong way
//   5  car ability string does not match                                 6  speed without input for > 10 frames
//   7  counter race                                                      99 RaceStockCar.xml check failed
// Rule of this server (ARBITRARY: the 627 server's own rule is not known; arbitrary-rules.csv 18-hack-suspect):
//   2, 3      end the session, as the 580 server did (these types existed before 627)
//   5         counted per connection: the third report within 10 minutes ends the session
//   others    recorded (log + counter per connection), the session goes on
#pragma once
#include <cstdint>

namespace rc627 {
namespace gs {

const uint32_t kHackTypeNative = 99;
const int kHackStrikeLimit = 3;                    // type 5 reports ...
const uint64_t kHackStrikeWindowMs = 10 * 60000;   // ... within this time
const int kHackCountedTypes = 8;                   // counters for types 0..7

enum HackVerdict {
    kHackNative = 0,  // type 99: the 580 handler logs it (unchanged path)
    kHackRecord,      // logged and counted, session goes on
    kHackKick,        // forced log-out 8920
};

struct HackState {
    uint64_t strikes[kHackStrikeLimit] = {0, 0, 0};  // times of the last type 5 reports, 0 = empty
    uint32_t counts[kHackCountedTypes] = {0, 0, 0, 0, 0, 0, 0, 0};
    uint32_t other = 0;  // types >= 8 except 99
};

inline HackVerdict hack_decide(uint32_t type, HackState& s, uint64_t now_ms) {
    if (type == kHackTypeNative) return kHackNative;
    if (type < (uint32_t)kHackCountedTypes) s.counts[type]++; else s.other++;
    if (type == 2 || type == 3) return kHackKick;
    if (type != 5) return kHackRecord;
    // keep the reports that are still inside the window, add this one
    int kept = 0;
    uint64_t next[kHackStrikeLimit] = {0, 0, 0};
    for (int i = 0; i < kHackStrikeLimit; i++)
        if (s.strikes[i] != 0 && now_ms - s.strikes[i] < kHackStrikeWindowMs && kept < kHackStrikeLimit - 1)
            next[kept++] = s.strikes[i];
    next[kept++] = now_ms ? now_ms : 1;
    for (int i = 0; i < kHackStrikeLimit; i++) s.strikes[i] = next[i];
    return kept >= kHackStrikeLimit ? kHackKick : kHackRecord;
}

// how many reports of this type the connection has made (after hack_decide)
inline uint32_t hack_count(const HackState& s, uint32_t type) {
    return type < (uint32_t)kHackCountedTypes ? s.counts[type] : s.other;
}

}  // namespace gs
}  // namespace rc627
