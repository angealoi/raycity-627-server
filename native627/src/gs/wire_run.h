// rc627gs area "run": serializer-level pieces and the night RUN rules (Win32-free, unit tested in
// tests\gs_tests_run.cpp).
#pragma once
#include "wire.h"

namespace rc627 {
namespace gs {

// ---- night RUN (feature 12; the rules are ARBITRARY, features\arbitrary-rules.csv 12-night-run) ---------------------
// Which RUN is a night RUN: the <EventName> text of the RUN setting node starts with "Night" (any case). The 580
// server reads that text in the RUN start 0x6EC980 (child element, 0x7366C0) for its notice "stRUNNotifyNowWithName".
inline bool run_name_is_night(const wchar_t* name) {
    static const wchar_t kPrefix[] = L"night";
    if (!name) return false;
    for (int i = 0; kPrefix[i]; i++) {
        wchar_t c = name[i];
        if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
        if (c != kPrefix[i]) return false;
    }
    return true;
}
// Optional development aid `[run] night_hours=<from>-<to>` (local hours, 0..23, the end is exclusive, may wrap):
// a RUN that starts inside the window is a night RUN whatever its name. Empty = not used (the shipped state).
struct NightHours {
    bool set = false;
    int from = 0, to = 0;
};
inline bool parse_night_hours(const wchar_t* text, NightHours* out) {
    NightHours h;
    if (!text || !*text) {
        *out = h;
        return true;
    }
    int v[2] = {0, 0}, n = 0, digits = 0;
    for (const wchar_t* p = text;; p++) {
        if (*p >= L'0' && *p <= L'9') {
            v[n] = v[n] * 10 + (*p - L'0');
            if (++digits > 2) return false;
        } else if (*p == L'-' && n == 0 && digits) {
            n = 1;
            digits = 0;
        } else if (*p == 0 && n == 1 && digits) {
            break;
        } else {
            return false;
        }
    }
    if (v[0] > 23 || v[1] > 24) return false;
    h.set = true;
    h.from = v[0];
    h.to = v[1] % 24;
    *out = h;
    return true;
}
inline bool hour_in_night(const NightHours& h, int hour) {
    if (!h.set) return false;
    if (h.from == h.to) return true;  // the whole day
    return h.from < h.to ? (hour >= h.from && hour < h.to) : (hour >= h.from || hour < h.to);
}

// PcRUNApplyCount 0x2B1805B7 (patch list C05). 580 writer 0x45C6D0: u32 x4 (run id, channel id, max, current).
// 627 reader 0x452585 reads a fifth u32 (+36): the RUN kind of the channel, <= 2 "(run)", > 2 "(night run)"
// (client 0x5A9C53). Night RUN: 3, else 0.
const int kRunApplyCountKrTail = 4;
const uint32_t kRunKindNormal = 0, kRunKindNight = 3;
inline void append_run_apply_count(void* serializer, bool night) {
    put32(writer_of(serializer), night ? kRunKindNight : kRunKindNormal);
}

// PcRUNPrepare 0x1BA30477 (C07). 580 writer 0x45BB60 ends with u32 +68 (run id); 627 reader 0x451A43 reads one more
// u8 (+72 -> RUN object +104): night RUN flag.
const int kRunPrepareKrTail = 1;
inline void append_run_prepare(void* serializer, bool night) { put8(writer_of(serializer), night ? 1 : 0); }

// PcRUNResult 0x17560427 (C08). 580 writer 0x45C1A0: object, u32, u32, list. 627 reader 0x452060 then reads
// u8 hasReward [+ object when non-zero] and u8 isCarExp. 0, 0: the reward text still comes with the separate
// PcRUNReward the 580 server sends.
const int kRunResultKrTail = 2;
inline void append_run_result(void* serializer) {
    void* w = writer_of(serializer);
    put8(w, 0);
    put8(w, 0);
}

// ---- RUN round object (580 GameServer, class of 0x4CE760 / 0x4CF470 / 0x4CF6E0; static) -----------------------------
//   +12, +16   the two id dwords every RUNPacket of the game carries at +20 / +24 (0x4CE680: PcRUNFinish)
//   +32        state: 1 prepared, 2 running, 3 finished
//   +56, +60   destinations, 28 byte elements; +12 of an element = its time limit in ms from the round start
//   +100       players: STLport map header (leftmost at +108); node +16 character id, +20 player object
//              player +24 i16 state, +28 rank, +32 u8 out, +33 u8 "no checks" (0x4CF6E0 then skips the order / key /
//              time checks)
//   +124       progress: map header; node +16 character id, +28 destinations passed, +32 finish order (0 = not yet)
//   +152       tick of the round start in the clock of [0x96D350]
const uintptr_t kRoundIdA = 12, kRoundIdB = 16, kRoundState = 32, kRoundDestBegin = 56, kRoundDestEnd = 60;
const uintptr_t kRoundPlayers = 100, kRoundProgress = 124, kRoundStartTick = 152;
const uintptr_t kDestSize = 28, kDestLimit = 12;
const uintptr_t kPlayerState = 24, kPlayerOut = 32, kPlayerNoCheck = 33;
const uintptr_t kNodeKey = 16, kNodeValue = 20, kProgressPassed = 28, kProgressOrder = 32;
const int kRoundMaxPlayers = 1024;  // bound of every tree walk (the setting's maxTotalUser is far below)

inline uint32_t run_rd32(const uint8_t* p, uintptr_t off) {
    uint32_t v;
    memcpy(&v, p + off, 4);
    return v;
}
inline const uint8_t* run_rdp(const uint8_t* p, uintptr_t off) { return (const uint8_t*)(uintptr_t)run_rd32(p, off); }

// In-order successor in an STLport _Rb_tree (node: +0 colour, +4 parent, +8 left, +12 right); the header is the end.
inline const uint8_t* rb_next(const uint8_t* n) {
    if (run_rdp(n, 12)) {
        n = run_rdp(n, 12);
        for (int guard = 0; run_rdp(n, 8) && guard < 64; guard++) n = run_rdp(n, 8);
        return n;
    }
    const uint8_t* p = run_rdp(n, 4);
    for (int guard = 0; p && n == run_rdp(p, 12) && guard < 64; guard++) {
        n = p;
        p = run_rdp(p, 4);
    }
    return (p && run_rdp(n, 12) != p) ? p : n;
}
// f(node) for every node of the map whose header is at `header`; false from f stops. Returns the nodes visited.
template <class F>
int rb_for_each(const uint8_t* header, F f) {
    int count = 0;
    const uint8_t* n = run_rdp(header, 8);  // leftmost
    while (n && n != header && count < kRoundMaxPlayers) {
        count++;
        if (!f(n)) break;
        const uint8_t* next = rb_next(n);
        if (next == n) break;
        n = next;
    }
    return count;
}

inline uint32_t round_dest_count(const uint8_t* round) {
    const uint32_t b = run_rd32(round, kRoundDestBegin), e = run_rd32(round, kRoundDestEnd);
    return (b && e > b) ? (e - b) / (uint32_t)kDestSize : 0;
}
inline uint32_t round_last_limit_ms(const uint8_t* round) {
    const uint32_t n = round_dest_count(round);
    return n ? run_rd32(run_rdp(round, kRoundDestBegin), (n - 1) * kDestSize + kDestLimit) : 0;
}
// Night rule: nobody is put out for a destination; `kNightPassLeadMs` before the time limit of the last destination
// every player still in is passed through all destinations, in the order of the player map (ascending character id).
const uint32_t kNightPassLeadMs = 2000;
inline bool night_round_due(uint32_t elapsed_ms, uint32_t last_limit_ms) {
    if (last_limit_ms == 0) return false;
    const uint32_t lead = last_limit_ms > 2 * kNightPassLeadMs ? kNightPassLeadMs : last_limit_ms / 2;
    return elapsed_ms + lead >= last_limit_ms;
}
struct NightPass {
    uint32_t character;
    uint8_t* player;
};
// The players of a running round that are neither out nor finished. Returns how many were written to `out`.
inline int night_round_pending(const uint8_t* round, NightPass* out, int max) {
    if (run_rd32(round, kRoundState) != 2) return 0;
    int n = 0;
    rb_for_each(round + kRoundPlayers, [&](const uint8_t* node) {
        const uint32_t character = run_rd32(node, kNodeKey);
        uint8_t* player = (uint8_t*)run_rdp(node, kNodeValue);
        if (!player || player[kPlayerOut]) return true;
        bool known = false, finished = false;
        rb_for_each(round + kRoundProgress, [&](const uint8_t* p) {
            if (run_rd32(p, kNodeKey) != character) return true;
            known = true;
            finished = run_rd32(p, kProgressOrder) != 0;
            return false;
        });
        if (known && !finished && n < max) {
            out[n].character = character;
            out[n].player = player;
            n++;
        }
        return true;
    });
    return n;
}

}  // namespace gs
}  // namespace rc627
