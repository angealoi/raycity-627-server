// rc627gs area "shutdown": the shutdown policy and the PcShutdownEvent body (Win32-free, unit tested in
// tests\gs_tests_shutdown.cpp). Feature 09, patch list E14.
//
// 627 client (static, read in IDA):
//   PcShutdownEvent 0x2F410611, reader 0x43F299: str8 (u32 n + n bytes, 0x43F344; not used by the handler),
//                   wstr (u32 n + 2n bytes UTF-16LE, 0x40BCF6), u8 kind. Handler 0x5B44A9: kind 1 = notice,
//                   2 / 3 = notice, then after 10 s the client sends PcShutdownClose (empty body) and exits.
//   PrUserLogin failure code 13 = stLoginShutDownTime.
// Policy (ARBITRARY: the 627 server's rule is not known; arbitrary-rules.csv 09-shutdown):
//   who     accounts with a birth year and  year - birth year < 16  (birth year 0 = unknown = not restricted)
//   when    server local time 00:00..05:59: no login (code 13), a connected account gets kind 2
//   notice  23:50..23:59: one kind 1 notice
#pragma once
#include <cstring>

#include "wire.h"

namespace rc627 {
namespace gs {

const int kShutdownAge = 16;
const int kShutdownFromHour = 0, kShutdownToHour = 6;  // [from, to)
const int kShutdownWarnMinutes = 10;
const uint32_t kLoginCodeShutdown = 13;                // PrUserLogin +24
const uint64_t kShutdownCloseGraceMs = 15000;          // the client closes after 10 s; then the server does
const uint8_t kShutdownKindNotice = 1, kShutdownKindClose = 2;

inline bool shutdown_target(unsigned birth_year, int year) {
    return birth_year != 0 && year - (int)birth_year < kShutdownAge;
}

enum ShutdownPhase { kShutdownNone = 0, kShutdownWarn, kShutdownClosed };
inline ShutdownPhase shutdown_phase(int hour, int minute) {
    if (hour >= kShutdownFromHour && hour < kShutdownToHour) return kShutdownClosed;
    const int from = (kShutdownFromHour + 23) % 24;  // the hour before the restriction starts
    if (hour == from && minute >= 60 - kShutdownWarnMinutes) return kShutdownWarn;
    return kShutdownNone;
}

// ---- PcShutdownEvent object of the DLL (the::Packet header is 20 bytes) --------------------------------------------
const int kShutdownTextMax = 120;  // UTF-16 code units
#pragma pack(push, 4)
struct ShutdownEventBody {  // at packet +20
    uint8_t kind;
    uint32_t units;
    uint16_t text[kShutdownTextMax];
};
#pragma pack(pop)
const size_t kShutdownEventSize = 20 + sizeof(ShutdownEventBody);

inline void shutdown_event_fill(ShutdownEventBody& b, uint8_t kind, const wchar_t* text) {
    b.kind = kind;
    b.units = 0;
    while (text[b.units] && b.units < (uint32_t)kShutdownTextMax) {
        b.text[b.units] = (uint16_t)text[b.units];
        b.units++;
    }
}

// body: empty str8, the text, the kind
inline int shutdown_event_write(const ShutdownEventBody& b, void* serializer) {
    void* w = writer_of(serializer);
    put32(w, 0);
    const uint32_t units = b.units <= (uint32_t)kShutdownTextMax ? b.units : (uint32_t)kShutdownTextMax;
    put32(w, units);
    if (units) put_bytes(w, b.text, (int)(units * 2));
    return put8(w, b.kind);
}

// ---- per-connection progress ---------------------------------------------------------------------------------------
struct ShutdownState {
    bool warned = false;        // the kind 1 notice of this evening was sent
    uint64_t close_sent = 0;    // when kind 2 was sent (0 = not yet)
    bool kicked = false;
};

enum ShutdownAction { kShutdownDoNothing = 0, kShutdownSendNotice, kShutdownSendClose, kShutdownKick };

// What to do for a connected, restricted account now. Resets itself outside the two windows, so the next evening
// works again for a session that stays connected.
inline ShutdownAction shutdown_step(ShutdownState& s, ShutdownPhase phase, uint64_t now_ms) {
    switch (phase) {
        case kShutdownWarn:
            if (s.warned) return kShutdownDoNothing;
            s.warned = true;
            return kShutdownSendNotice;
        case kShutdownClosed:
            if (s.close_sent == 0) {
                s.close_sent = now_ms ? now_ms : 1;
                return kShutdownSendClose;
            }
            if (!s.kicked && now_ms - s.close_sent >= kShutdownCloseGraceMs) {
                s.kicked = true;
                return kShutdownKick;
            }
            return kShutdownDoNothing;
        default:
            s = ShutdownState();
            return kShutdownDoNothing;
    }
}

// ---- login -----------------------------------------------------------------------------------------------------------
// The login route (ClientTcpCommunicator vtable slot 27) returns 13 for "account accepted" and a failure code
// otherwise; the handler 0x555940 sends every other value as PrUserLogin{0, code}. The client's shutdown text is
// failure code 13 as well, so the DLL turns an accepted login of a restricted account into this marker, and the
// handler's failure sender call turns the marker back into 13.
const int kRouteAccepted = 13;
const int kRouteShutdownMarker = 0x6270000D;
inline int login_route_filter(int route_result, bool restricted_now) {
    return route_result == kRouteAccepted && restricted_now ? kRouteShutdownMarker : route_result;
}
inline uint32_t login_fail_code(uint32_t code) {
    return code == (uint32_t)kRouteShutdownMarker ? kLoginCodeShutdown : code;
}

}  // namespace gs
}  // namespace rc627
