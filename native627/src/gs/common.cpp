// rc627gs: development switches, byte expectations and the game clock.
#include <cstdio>
#include <cstring>
#include <cwchar>

#include "../codec/clock_codec.h"
#include "../common/hook.h"
#include "../common/ini.h"
#include "../common/log.h"
#include "gs.h"

namespace rc627 {
namespace gs {
namespace {
int g_cycle[4] = {codec::kDefaultCycleSeconds[0], codec::kDefaultCycleSeconds[1], codec::kDefaultCycleSeconds[2],
                  codec::kDefaultCycleSeconds[3]};

// Filled from DllMain only (single thread), read-only afterwards.
struct Switch {
    wchar_t name[40];
    bool value;
    bool default_on;
};
const int kMaxSwitches = 128;
Switch g_switches[kMaxSwitches];
int g_switch_count = 0;
}  // namespace

bool dev_switch(const wchar_t* name, bool default_on) {
    for (int i = 0; i < g_switch_count; i++)
        if (!wcscmp(g_switches[i].name, name)) return g_switches[i].value;
    const bool value = ini_feature(name, default_on);
    if (g_switch_count < kMaxSwitches) {
        Switch& s = g_switches[g_switch_count++];
        wcsncpy_s(s.name, name, _TRUNCATE);
        s.value = value;
        s.default_on = default_on;
    } else {
        log_printf("dev_switch: table full, '%ls' is not listed in the switches line", name);
    }
    return value;
}

void log_dev_switches() {
    char line[2048];
    size_t o = 0;
    bool off = false;
    for (int i = 0; i < g_switch_count; i++) {
        const Switch& s = g_switches[i];
        int n = _snprintf_s(line + o, sizeof(line) - o, _TRUNCATE, "%s%ls=%d", i ? " " : "", s.name, s.value ? 1 : 0);
        if (n < 0) break;
        o += (size_t)n;
        if (s.default_on && !s.value) off = true;
    }
    log_printf("switches: %s", o ? line : "(none)");
    if (off)
        log_printf("switches: WARNING a 627 feature is switched off in rc627.ini (development only; the 627 client "
                   "will not work fully in this state)");
}

bool expect(const Site& s) {
    if (bytes_match(s.addr, s.bytes, s.len)) return true;
    char want[160];
    size_t o = 0;
    for (size_t i = 0; i < s.len && o + 4 < sizeof(want); i++)
        o += (size_t)_snprintf_s(want + o, sizeof(want) - o, _TRUNCATE, "%02X ", s.bytes[i]);
    log_printf("expect FAIL %s @0x%08X: bytes [%s] not present (or unreadable)", s.name, (unsigned)s.addr, want);
    return false;
}

int current_phase() {
    // Server local time, so that the day phase starts at local 00:00 with the default cycle (a 120 minute game day
    // divides 24 hours): features\arbitrary-rules.csv, 10-time-change.
    FILETIME utc, local;
    GetSystemTimeAsFileTime(&utc);
    if (!FileTimeToLocalFileTime(&utc, &local)) local = utc;
    ULARGE_INTEGER u;
    u.LowPart = local.dwLowDateTime;
    u.HighPart = local.dwHighDateTime;
    // FILETIME = 100 ns since 1601-01-01; the codec takes milliseconds since 1970-01-01 (here: of the local clock)
    int64_t ms = (int64_t)((u.QuadPart - 116444736000000000ULL) / 10000ULL);
    return codec::game_time_phase(ms, g_cycle);
}

bool load_time_config() {
    wchar_t def[96];
    swprintf_s(def, L"%d,%d,%d,%d", g_cycle[0], g_cycle[1], g_cycle[2], g_cycle[3]);
    wchar_t buf[96];
    ini_string(L"time", L"cycle", def, buf, 96);
    int v[4];
    wchar_t tail = 0;
    int n = swscanf_s(buf, L"%d , %d , %d , %d %c", &v[0], &v[1], &v[2], &v[3], &tail, 1);
    if (n != 4) {
        log_printf("ini: [time] cycle='%ls' is not 'day,sunset,night,sunrise' in seconds", buf);
        return false;
    }
    for (int i = 0; i < 4; i++)
        if (v[i] < 1 || v[i] > 86400) {
            log_printf("ini: [time] cycle value %d out of range 1..86400", v[i]);
            return false;
        }
    for (int i = 0; i < 4; i++) g_cycle[i] = v[i];
    log_printf("time cycle (seconds, server local clock): day=%d sunset=%d night=%d sunrise=%d", v[0], v[1], v[2], v[3]);
    return true;
}

}  // namespace gs
}  // namespace rc627
