// rc627gs area "run": RUN event packets, GS -> client (patch list C05, C07, C08) and the night RUN (E21, feature 12;
// no JS prototype).
//   run_apply_count  PcRUNApplyCount write 0x45C6D0: u32 appended: 3 for a night RUN of this server, else 0
//   run_prepare      PcRUNPrepare write 0x45BB60: u8 appended: 1 for a night RUN, else 0
//   run_result       PcRUNResult write 0x45C1A0: u8 0, u8 0 appended
//   night_run        which RUN is a night RUN + how its rounds are judged (ARBITRARY rules, wire_run.h):
//                    - `call 0x7366C0` at 0x6ED958 (the <EventName> read of the RUN start 0x6EC980) -> stub: a name
//                      that starts with "Night" marks the run id (manager +480) as a night RUN
//                    - detour of the round's time-limit check 0x4CF470: in a round of a night RUN nobody is put out
//                      for a missed destination; 2 s before the limit of the last destination every player still in
//                      is passed through all destinations with the server's own 0x4CF6E0 (player flag +33 set for
//                      the call, so the order / key / time checks are skipped). Reason: the 627 client does not
//                      copy the destination list of PcRUNRoundInfo in a night RUN (client 0xD38874), so it has
//                      nothing to report with PqRUNRoundDestPass (inferred).
// PcRUNApplyCount also travels GS -> Center -> every GS (0x51FBC0 "slave.all") and is read back by 0x45C640 before
// the broadcast 0x513480 to the clients. The tail is written only inside the send loop of a client connection, so
// the copy that goes through the Center keeps the 580 length and the reader 0x45C640 needs no change (C06 of the
// patch list is for a writer that is changed for every peer). Consequence: the night kind is known only on the
// server that started the RUN; another GameServer shows the same RUN as a normal one in its channel list.
#include <map>

#include "../common/ini.h"
#include "../common/log.h"
#include "gs.h"
#include "hook_table_run.h"
#include "wire_run.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);  // thiscall(this, one stack arg) retn 4

const uintptr_t kManagerRunId = 480;      // RUN manager: id of the RUN being started / running
const uintptr_t kApplyCountRunId = 20;    // PcRUNApplyCount
const uintptr_t kPrepareIdA = 20, kPrepareIdB = 24, kPrepareRunId = 68;  // PcRUNPrepare (RUNPacket ids, run id)
const uintptr_t kServerClock = 0x96D350;  // function pointer: the server's millisecond tick

// ---- which RUN is a night RUN -----------------------------------------------------------------------------------------
SRWLOCK g_lock = SRWLOCK_INIT;
std::map<uint32_t, bool>* g_night_by_run = nullptr;   // run id -> night (RUNs started by this server)
std::map<uint64_t, bool>* g_night_by_game = nullptr;  // RUNPacket id pair -> night (learnt from PcRUNPrepare)
NightHours g_hours;

struct Locked {
    Locked() { AcquireSRWLockExclusive(&g_lock); }
    ~Locked() { ReleaseSRWLockExclusive(&g_lock); }
};
template <class K>
void remember(std::map<K, bool>& m, K key, bool night) {
    if (m.size() >= 256) m.erase(m.begin());  // ids grow: the oldest goes
    m[key] = night;
}
bool night_run(uint32_t run_id) {
    Locked l;
    auto it = g_night_by_run->find(run_id);
    return it != g_night_by_run->end() && it->second;
}
bool night_game(uint64_t pair) {
    Locked l;
    auto it = g_night_by_game->find(pair);
    return it != g_night_by_game->end() && it->second;
}

// Called by the stub with the RUN manager and the wide string 0x7366C0 returned (one pointer to the text).
void __cdecl on_event_name(void* manager, void** name) {
    if (!manager || !name) return;
    const wchar_t* text = (const wchar_t*)*name;
    const uint32_t run_id = *(const uint32_t*)((const uint8_t*)manager + kManagerRunId);
    SYSTEMTIME now;
    GetLocalTime(&now);
    const bool by_name = run_name_is_night(text);
    const bool night = by_name || hour_in_night(g_hours, now.wHour);
    {
        Locked l;
        remember(*g_night_by_run, run_id, night);
    }
    log_printf("run: RUN %u starts, event name '%ls': %s", (unsigned)run_id, text ? text : L"",
               night ? (by_name ? "night RUN (name)" : "night RUN ([run] night_hours)") : "normal RUN");
}

uintptr_t g_child_text = 0;  // 0x7366C0

// Replaces `call 0x7366C0` at 0x6ED958. On entry: ecx = setting node, [esp+4] = out, [esp+8] = key, ebp = the frame
// of 0x6EC980 ([ebp-0A6Ch] = RUN manager). Runs the original (thiscall, retn 8), then on_event_name; eax = out.
__declspec(naked) void stub_event_name() {
    __asm {
        push dword ptr [esp + 8]
        push dword ptr [esp + 8]
        call dword ptr [g_child_text]
        push eax
        push eax
        push dword ptr [ebp - 0xA6C]
        call on_event_name
        add esp, 8
        pop eax
        ret 8
    }
}

// ---- writers ---------------------------------------------------------------------------------------------------------
Method1 g_apply_write = nullptr, g_prepare_write = nullptr, g_result_write = nullptr;
volatile long g_apply_logged = 0, g_prepare_logged = 0, g_result_logged = 0;

int __fastcall hook_apply_write(void* packet, void*, void* serializer) {
    const bool client = is_client(out_conn());
    int result = g_apply_write(packet, nullptr, serializer);
    if (client) {
        const uint32_t run_id = *(const uint32_t*)((const uint8_t*)packet + kApplyCountRunId);
        const bool night = night_run(run_id);
        append_run_apply_count(serializer, night);
        if (InterlockedIncrement(&g_apply_logged) <= 3)
            log_printf("run: PcRUNApplyCount written with the 627 tail (RUN %u, kind %u) (first 3 logged)",
                       (unsigned)run_id, (unsigned)(night ? kRunKindNight : kRunKindNormal));
    }
    return result;
}

int __fastcall hook_prepare_write(void* packet, void*, void* serializer) {
    const uint8_t* p = (const uint8_t*)packet;
    const uint32_t run_id = *(const uint32_t*)(p + kPrepareRunId);
    // The game's PcRUNPrepare (0x4CB780) carries the run id at +68; the PcRUNPrepare of a round (0x4CE0B0) leaves +68
    // zero but has the same two RUNPacket id dwords, and so has the round object: the pair is how both are found.
    const uint64_t pair = ((uint64_t)run_rd32(p, kPrepareIdB) << 32) | run_rd32(p, kPrepareIdA);
    const bool by_run = night_run(run_id);
    const bool night = by_run || night_game(pair);
    if (by_run) {
        Locked l;
        remember(*g_night_by_game, pair, true);
    }
    const bool client = is_client(out_conn());
    int result = g_prepare_write(packet, nullptr, serializer);
    if (client) {
        append_run_prepare(serializer, night);
        if (InterlockedIncrement(&g_prepare_logged) <= 3)
            log_printf("run: PcRUNPrepare written with the 627 tail (RUN %u, night %d) (first 3 logged)",
                       (unsigned)run_id, night ? 1 : 0);
    }
    return result;
}

int __fastcall hook_result_write(void* packet, void*, void* serializer) {
    const bool client = is_client(out_conn());
    int result = g_result_write(packet, nullptr, serializer);
    if (client) {
        append_run_result(serializer);
        if (InterlockedIncrement(&g_result_logged) <= 3)
            log_printf("run: PcRUNResult written with the 627 tail (first 3 logged)");
    }
    return result;
}

// ---- night round judge -------------------------------------------------------------------------------------------------
typedef void(__fastcall* RoundFn)(void* round, void* edx);  // thiscall(round), plain ret
typedef char(__fastcall* DestPassFn)(void* round, void* edx, uint32_t character, int state, uint32_t dest,
                                     uint32_t key);  // thiscall, retn 10h
RoundFn g_round_timeouts = nullptr;

void __fastcall hook_round_timeouts(void* round, void*) {
    const uint8_t* r = (const uint8_t*)round;
    const uint64_t pair = ((uint64_t)run_rd32(r, kRoundIdB) << 32) | run_rd32(r, kRoundIdA);
    if (!night_game(pair)) {
        g_round_timeouts(round, nullptr);
        return;
    }
    if (run_rd32(r, kRoundState) != 2) return;
    typedef uint32_t(__stdcall * ClockFn)();
    const ClockFn clock = *(ClockFn*)kServerClock;
    const uint32_t dests = round_dest_count(r);
    if (!clock || dests == 0) return;
    const uint32_t elapsed = clock() - run_rd32(r, kRoundStartTick);
    if (!night_round_due(elapsed, round_last_limit_ms(r))) return;
    static NightPass pending[kRoundMaxPlayers];  // the round update runs on one thread (RUN manager lock 0x73E360)
    static SRWLOCK pass_lock = SRWLOCK_INIT;
    AcquireSRWLockExclusive(&pass_lock);
    const int n = night_round_pending(r, pending, kRoundMaxPlayers);
    int passed = 0;
    for (int i = 0; i < n; i++) {
        uint8_t* player = pending[i].player;
        const uint8_t no_check = player[kPlayerNoCheck];
        const int state = *(const int16_t*)(player + kPlayerState);
        player[kPlayerNoCheck] = 1;
        const char rc = ((DestPassFn)kRunRoundDestPass.addr)(round, nullptr, pending[i].character, state, dests, 0);
        player[kPlayerNoCheck] = no_check;
        if (rc == 0) passed++;
    }
    ReleaseSRWLockExclusive(&pass_lock);
    if (n)
        log_printf("run: night round %08X/%08X: %d of %d player(s) passed at %u ms (%u destinations)",
                   (unsigned)run_rd32(r, kRoundIdA), (unsigned)run_rd32(r, kRoundIdB), passed, n, (unsigned)elapsed,
                   (unsigned)dests);
}

}  // namespace

// Switches of this area (development only): run_apply_count, run_prepare, run_result, night_run.
bool install_run() {
    bool ok = true;
    g_night_by_run = new std::map<uint32_t, bool>();
    g_night_by_game = new std::map<uint64_t, bool>();
    if (dev_switch(L"run_apply_count"))
        ok = detour(kRunApplyCountWrite, (Method1)hook_apply_write, &g_apply_write) && ok;
    if (dev_switch(L"run_prepare")) ok = detour(kRunPrepareWrite, (Method1)hook_prepare_write, &g_prepare_write) && ok;
    if (dev_switch(L"run_result")) ok = detour(kRunResultWrite, (Method1)hook_result_write, &g_result_write) && ok;
    if (dev_switch(L"night_run")) {
        wchar_t text[32];
        ini_string(L"run", L"night_hours", L"", text, 32);
        if (!parse_night_hours(text, &g_hours)) {
            log_printf("run: [run] night_hours='%ls' is not <from>-<to> in hours", text);
            ok = false;
        } else if (g_hours.set) {
            log_printf("run: [run] night_hours %d-%d: every RUN that starts in this window is a night RUN", g_hours.from,
                       g_hours.to);
        }
        ok = expect(kRunManagerFrame) && expect(kXmlChildText) && expect(kRunRoundDestPass) && expect(kRunRoundClock) &&
             ok;
        g_child_text = kXmlChildText.addr;
        ok = call_replace("run_event_name(0x6ED958)", kRunEventNameCall.addr, kXmlChildText.addr, (void*)stub_event_name,
                          nullptr) &&
             ok;
        ok = detour(kRunRoundTimeouts, (RoundFn)hook_round_timeouts, &g_round_timeouts) && ok;
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
