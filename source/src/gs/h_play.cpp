// rc627gs area "play": play events (feature 08, patch list E01) and the "character entered" / tick ring (h_play.h).
//
//   classes   PqUpdatePlayEvent 0x3B6606BC, PrUpdatePlayEvent 0x3B7606BD, PcPlayEventLog 0x27B5056D are registered
//             in the init ring as classes of their own (ray_packet.h), so the server's decoder builds the request
//             and the server's opcode lookup finds the two replies by their type
//   request   handler in the client main group: known event and the racer's level inside the event's range ->
//             count it (memory + RAY_AddPlayEventLog) and answer PrUpdatePlayEvent{id}; otherwise no answer.
//             The request is released on every path
//   history   at character entry: RAY_GetPlayEventLog -> PcPlayEventLog{(id, value)...} (count 0 when there is none)
//
// This replaces the 0.2..0.4 mechanism (the request's stamp swapped for an existing scalar packet's while the frame
// was decoded, consumed inside the onPacket hook, event 1 only, counts in memory). That mechanism was REQUIRED: a
// 627 client sends PqUpdatePlayEvent shortly after entering the field, and a server that cannot decode it closes the
// connection (live, 2026-11-25: 2.7 s after field entry). The same is now guaranteed by the registration: the init
// ring fails, and with it the server start, when one of the three classes or the handler cannot be registered, so
// there is no state in which the server runs and the request is unknown. Not run live in this form.
//
// Persistence: dbo.RAY_PlayEventLog through db.h. Without the database (not installed, away) the counts live in this
// process and are merged (larger value per event) with the database rows at the next entry.
#include "h_play.h"

#include <map>

#include "../common/log.h"
#include "db.h"
#include "gs.h"
#include "hook_table_core.h"
#include "hook_table_play.h"
#include "ray_packet.h"
#include "wire_play.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);
typedef void (*EnterFn)(void* conn, uint32_t character);
typedef void (*TickFn)(void* conn, uint32_t character, uint64_t now_ms);

const uintptr_t kConnCharacterInfo = 0xAE0;  // first dword = CharacterInfo (or null)
const uintptr_t kCharacterInfoLevel = 40;    // u16 (read as u16 by 0x6AB5F0, the quest start condition)
const uint64_t kTickEveryMs = 1000;

struct Visit {
    uint32_t account = 0;
    uint32_t character = 0;
    bool entered = false;
    uint64_t last_tick = 0;
};

SRWLOCK g_lock = SRWLOCK_INIT;
std::map<void*, Visit>* g_visits = nullptr;               // connection -> field visit of the selected character
std::map<uint32_t, codec::PlayLog>* g_logs = nullptr;     // CharacterID -> counts known to this process

struct Guard {
    Guard() { AcquireSRWLockExclusive(&g_lock); }
    ~Guard() { ReleaseSRWLockExclusive(&g_lock); }
};

const int kMaxCallbacks = 8;
EnterFn g_enter[kMaxCallbacks];  // filled from DllMain only
TickFn g_tick[kMaxCallbacks];
int g_enter_count = 0, g_tick_count = 0;

Method1 g_field_enter = nullptr;
Method1 g_handle = nullptr;
volatile long g_logged = 0;

bool identity_of(void* conn, uint32_t& account, uint32_t& character) {
    if (!is_client(conn)) return false;
    const uint8_t* c = (const uint8_t*)conn;
    if (c[kConnNoCharacter] != 0) return false;
    account = *(const uint32_t*)(c + kConnAccount);
    character = *(const uint32_t*)(c + kConnCharacter);
    return *(const uint32_t*)(c + kConnNetworkId) != 0 && character != 0;
}

// kFieldEnterWrite: a field visit starts when this packet is written for a selected character
int __fastcall hook_field_enter(void* packet, void*, void* serializer) {
    if (*(uintptr_t*)packet == kFieldEnterVtbl) {
        void* conn = out_conn();
        uint32_t account = 0, character = 0;
        if (identity_of(conn, account, character)) {
            Guard g;
            Visit& v = (*g_visits)[conn];
            if (v.account != account || v.character != character) {
                v = Visit();
                v.account = account;
                v.character = character;
            }
        }
    }
    return g_field_enter(packet, nullptr, serializer);
}

// kHandlePacket (vtable slot 12): every packet of a client connection passes through here, on its receive thread
int __fastcall hook_handle(void* conn, void*, void* packet) {
    uint32_t account = 0, character = 0;
    bool enter = false, tick = false;
    uint64_t now = 0;
    if (identity_of(conn, account, character)) {
        now = GetTickCount64();
        Guard g;
        auto it = g_visits->find(conn);
        if (it != g_visits->end() && it->second.account == account && it->second.character == character) {
            Visit& v = it->second;
            if (!v.entered) {
                v.entered = true;
                v.last_tick = now;
                enter = true;
            } else if (now - v.last_tick >= kTickEveryMs) {
                v.last_tick = now;
                tick = true;
            }
        }
    }
    // outside the lock: the callbacks send, and a send can end the session (session end takes the same lock)
    if (enter)
        for (int i = 0; i < g_enter_count; i++) g_enter[i](conn, character);
    if (tick)
        for (int i = 0; i < g_tick_count; i++) g_tick[i](conn, character, now);
    return g_handle(conn, nullptr, packet);
}

void play_session_forget(void* conn) {
    if (!g_visits) return;
    Guard g;
    g_visits->erase(conn);
}

// ---- the three classes ------------------------------------------------------------------------------------------------
int __fastcall body_scalar_read(void* packet, void*, void* serializer) { return play_scalar_read(packet, serializer); }
int __fastcall body_scalar_write(void* packet, void*, void* serializer) { return play_scalar_write(packet, serializer); }
int __fastcall body_log_write(void* packet, void*, void* serializer) { return play_log_write(packet, serializer); }

void* __cdecl new_request();
void* __cdecl new_reply();
void* __cdecl new_history();
ray::Class g_request = {"PqUpdatePlayEvent", kOpPqUpdatePlayEvent, kPlayScalarSize, body_scalar_read, body_scalar_write,
                        new_request, nullptr};
ray::Class g_reply = {"PrUpdatePlayEvent", kOpPrUpdatePlayEvent, kPlayScalarSize, ray::read_nothing, body_scalar_write,
                      new_reply, nullptr};
ray::Class g_history = {"PcPlayEventLog", kOpPcPlayEventLog, kPlayLogSize, ray::read_nothing, body_log_write,
                        new_history, nullptr};
void* __cdecl new_request() { return ray::create(g_request); }
void* __cdecl new_reply() { return ray::create(g_reply); }
void* __cdecl new_history() { return ray::create(g_history); }

// ---- history at entry ----------------------------------------------------------------------------------------------
void play_enter(void* conn, uint32_t character) {
    codec::PlayLog rows;
    bool from_db = false;
    db::Call c = db::make_call(L"RAY_GetPlayEventLog", character);
    db::in(c, (int32_t)character);
    c.columns = 2;
    c.max_rows = codec::kPlayLogMax;
    db::Result r;
    if (db::call(c, r)) {
        from_db = true;
        for (int i = 0; i < r.rows && i < codec::kPlayLogMax; i++) {
            rows.id[i] = (uint32_t)r.cells[2 * i];
            rows.value[i] = (uint32_t)r.cells[2 * i + 1];
            rows.count = i + 1;
        }
    }
    codec::PlayLog log;
    {
        Guard g;
        codec::PlayLog& known = (*g_logs)[character];
        if (from_db) codec::play_log_merge(known, rows);
        log = known;
    }
    void* packet = ray::create(g_history);
    if (!packet) {
        log_printf("play event: PcPlayEventLog allocation failed (character %u)", (unsigned)character);
        return;
    }
    play_log_fill(packet, log);
    reg::send(conn, packet);
    if (InterlockedIncrement(&g_logged) <= 10)
        log_printf("play event: PcPlayEventLog sent, character %u, %d entr%s (%s)", (unsigned)character, log.count,
                   log.count == 1 ? "y" : "ies", from_db ? "database" : "memory: the database gave no answer");
}

// ---- request handler ---------------------------------------------------------------------------------------------------
struct LiveEnv {
    bool selected(void* conn, uint32_t& character, uint32_t& level) {
        uint32_t account = 0;
        if (!identity_of(conn, account, character)) return false;
        level = character_level(conn);
        return true;
    }
    void record(void*, uint32_t character, uint32_t event) {
        {
            Guard g;
            codec::play_log_add((*g_logs)[character], event);
        }
        db::Call c = db::make_call(L"RAY_AddPlayEventLog", character);
        db::in(c, (int32_t)character);
        db::in(c, (int32_t)event);
        db::out(c);
        db::post(c);
    }
    void reply(void* conn, uint32_t event) {
        void* packet = ray::create(g_reply);
        if (!packet) {
            log_printf("play event: PrUpdatePlayEvent allocation failed");
            return;
        }
        packet_u32(packet, 20) = event;
        reg::send(conn, packet);
    }
    void release(void* packet) { reg::release(packet); }
};

// [GS.handler]: thiscall(ecx=connection, packet) retn 4; owns one reference of the packet
int __fastcall play_request_handler(void* conn, void*, void* packet) {
    const uint32_t event = packet_u32(packet, 20);
    const uint32_t character = selected_character(conn);
    const uint32_t level = character_level(conn);
    LiveEnv env;
    const PlayOutcome outcome = play_handle_request(env, conn, packet);  // releases the packet
    if (InterlockedIncrement(&g_logged) <= 30) {
        static const char* const kText[] = {"answered with PrUpdatePlayEvent", "no selected character: consumed, no answer",
                                            "unknown event: consumed, no answer",
                                            "level outside the event's range: consumed, no answer"};
        log_printf("play event: PqUpdatePlayEvent{%u} character %u level %u: %s", (unsigned)event, (unsigned)character,
                   (unsigned)level, kText[outcome]);
    }
    return 0;
}

bool init_play() {
    if (!ray::define(g_request) || !ray::define(g_reply) || !ray::define(g_history)) return false;
    return reg::register_client_handler(&g_request.cls->type, (void*)play_request_handler);
}

}  // namespace

void at_character_enter(EnterFn fn) {
    if (g_enter_count < kMaxCallbacks)
        g_enter[g_enter_count++] = fn;
    else
        log_printf("play: enter table full, a feature will not see character entries");
}

void at_character_tick(TickFn fn) {
    if (g_tick_count < kMaxCallbacks)
        g_tick[g_tick_count++] = fn;
    else
        log_printf("play: tick table full, a feature will not run its periodic work");
}

uint32_t selected_character(void* conn) {
    uint32_t account = 0, character = 0;
    return identity_of(conn, account, character) ? character : 0;
}

uint32_t character_level(void* conn) {
    if (!is_client(conn)) return 0;
    const uint8_t* info = *(const uint8_t* const*)((const uint8_t*)conn + kConnCharacterInfo);
    return info ? *(const uint16_t*)(info + kCharacterInfoLevel) : 0;
}

// Switch of this area (development only): play_event. It also carries the entry / tick ring of bonus and questauto.
bool install_play() {
    if (dev_switch(L"play_event_db", false))
        log_printf("ini: play_event_db is obsolete (play events are stored through the DLL's database connection, "
                   "switch ray_db); ignored");
    if (!dev_switch(L"play_event")) return true;
    g_visits = new std::map<void*, Visit>();
    g_logs = new std::map<uint32_t, codec::PlayLog>();
    at_session_end(play_session_forget);
    bool ok = expect(kEnqueue) && expect(kReleasePacket) && expect(kFrameDecode) && expect(kPacketByStamp) &&
              expect(kPacketDeletingDtor) && expect(kPacketLocatorSlot) && expect(kPacketLocator) &&
              expect(kPacketHierarchy);
    ok = detour(kFieldEnterWrite, (Method1)hook_field_enter, &g_field_enter) && ok;
    ok = detour(kHandlePacket, (Method1)hook_handle, &g_handle) && ok;
    // first in the enter ring: the history goes out before the other features' entry packets
    if (g_enter_count < kMaxCallbacks) {
        for (int i = g_enter_count; i > 0; i--) g_enter[i] = g_enter[i - 1];
        g_enter[0] = play_enter;
        g_enter_count++;
    }
    reg::at_init("play_event", init_play);
    return ok;
}

}  // namespace gs
}  // namespace rc627
