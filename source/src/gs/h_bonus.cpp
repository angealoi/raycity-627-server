// rc627gs area "bonus": the bonus capsule (feature 02). 580 has nothing of it; everything here is new.
//
//   classes   PqBonusCapsule 0x28AE0595, PrBonusCapsule 0x28BB0596, PcUpdateBonusPoint 0x41E60727 (ray_packet.h)
//   points    one point per 1200 s on the same connection (a new connection = channel change starts over, as the
//             client's rule text says), at most 10 per capsule day; at 04:00 local the points are reset (rule 4)
//   entry     RAY_GetBonusCapsule -> two PcUpdateBonusPoint (wire_bonus.h explains the modes)
//   open      PqBonusCapsule{cost 1 | 5, inventory, cell, capsule item 19985 | 19984}: points >= cost -> one row of the
//             capsule's recipe (the item transform recipe of kind 3 whose input is the capsule; read from the server's
//             own recipe map, wire_bonus.h) drawn by weight the way the 580 lottery handler draws (0x5F7B40):
//               rain   paid with the server's money function [GS.money] (which sends PcUpdateMoney),
//                      PrBonusCapsule{0, inventory, cell, 0, rain}
//               item   dbo.RAY_GiveItemCount into the cell the client chose, then the server reloads and sends that
//                      inventory ([GS.invReload] 0x55E950), PrBonusCapsule{0, inventory, cell, item, count}.
//                      No room: PrBonusCapsule{2}, no points taken
//             then PcUpdateBonusPoint (mode 2). Anything else: PrBonusCapsule{1}, no points taken.
// Timer: the tick of h_play.h (the connection's own receive thread), not a thread of the DLL; a point is therefore
// credited with the first packet the client sends after the 1200 s are over.
// Persistence: dbo.RAY_BonusCapsule through db.h; without the database the points live in this process.
// Not run live. The weights of the rewards (in the database) and the reason code of the payment are arbitrary.
#define _CRT_RAND_S
#include <cstdlib>
#include <map>

#include "../common/log.h"
#include "db.h"
#include "gs.h"
#include "h_play.h"
#include "hook_table_bonus.h"
#include "hook_table_playalone.h"
#include "ray_packet.h"
#include "wire_bonus.h"

namespace rc627 {
namespace gs {
namespace {

const uintptr_t kConnUserInfo = 0xAE0;   // `this` of the server's money function
const uintptr_t kConnInventory = 0xAE4;  // u32: index of the current car's inventory (0x58767C)
const uint32_t kGiveWaitMs = 3000;       // RAY_GiveItemCount runs BuyItem once per piece

struct Session {
    uint32_t character = 0;
    bool loaded = false;
    codec::BonusState state;
    uint64_t interval_start = 0;   // GetTickCount64
    int64_t interval_local = 0;    // the same moment on the local clock, for the client's time stamp
};

SRWLOCK g_lock = SRWLOCK_INIT;
std::map<void*, Session>* g_sessions = nullptr;
std::map<uint32_t, codec::BonusState>* g_known = nullptr;  // CharacterID -> last state this process stored
std::map<uint32_t, codec::BonusRewardTable>* g_tables = nullptr;  // capsule item -> reward pool, read once
volatile long g_logged = 0;

struct Guard {
    Guard() { AcquireSRWLockExclusive(&g_lock); }
    ~Guard() { ReleaseSRWLockExclusive(&g_lock); }
};

int64_t local_seconds() {
    FILETIME utc, local;
    GetSystemTimeAsFileTime(&utc);
    if (!FileTimeToLocalFileTime(&utc, &local)) local = utc;
    ULARGE_INTEGER u;
    u.LowPart = local.dwLowDateTime;
    u.HighPart = local.dwHighDateTime;
    return (int64_t)((u.QuadPart - 116444736000000000ULL) / 10000000ULL);
}

int32_t today() { return codec::bonus_day_key(local_seconds()); }

// ---- classes ----------------------------------------------------------------------------------------------------------
int __fastcall body_request_read(void* p, void*, void* s) { return bonus_request_read(p, s); }
int __fastcall body_request_write(void* p, void*, void* s) { return bonus_request_write(p, s); }
int __fastcall body_reply_write(void* p, void*, void* s) { return bonus_reply_write(p, s); }
int __fastcall body_point_write(void* p, void*, void* s) { return bonus_point_write(p, s); }

void* __cdecl new_request();
void* __cdecl new_reply();
void* __cdecl new_point();
ray::Class g_request = {"PqBonusCapsule", kOpPqBonusCapsule, kBonusRequestSize, body_request_read, body_request_write,
                        new_request, nullptr};
ray::Class g_reply = {"PrBonusCapsule", kOpPrBonusCapsule, kBonusReplySize, ray::read_nothing, body_reply_write,
                      new_reply, nullptr};
ray::Class g_point = {"PcUpdateBonusPoint", kOpPcUpdateBonusPoint, kBonusPointSize, ray::read_nothing, body_point_write,
                      new_point, nullptr};
void* __cdecl new_request() { return ray::create(g_request); }
void* __cdecl new_reply() { return ray::create(g_reply); }
void* __cdecl new_point() { return ray::create(g_point); }

void send_points(void* conn, uint8_t points, uint8_t active, int64_t interval_local, uint8_t mode) {
    void* packet = ray::create(g_point);
    if (!packet) {
        log_printf("bonus: PcUpdateBonusPoint allocation failed");
        return;
    }
    bonus_point_fill(packet, points, active, codec::bonus_stamp(interval_local), mode);
    reg::send(conn, packet);
}

void store(uint32_t character, const codec::BonusState& s) {
    {
        Guard g;
        (*g_known)[character] = s;
    }
    db::Call c = db::make_call(L"RAY_SetBonusCapsule", character);
    db::in(c, (int32_t)character);
    db::in(c, s.points);
    db::in(c, s.earned_today);
    db::in(c, s.day_key);
    db::post(c);
}

// ---- entry -------------------------------------------------------------------------------------------------------------
void bonus_enter(void* conn, uint32_t character) {
    Session s;
    bool fresh;
    bool known = false;
    {
        Guard g;
        s = (*g_sessions)[conn];
        fresh = !(s.loaded && s.character == character);
        if (fresh) {
            auto it = g_known->find(character);
            if (it != g_known->end()) {  // what this process stored last is at least as new as the database row
                s.state = it->second;
                known = true;
            }
        }
    }
    const char* source = "same connection";
    if (fresh) {
        source = "memory";
        if (!known) {
            s.state = codec::BonusState();
            db::Call c = db::make_call(L"RAY_GetBonusCapsule", character);
            db::in(c, (int32_t)character);
            db::out(c);
            db::out(c);
            db::out(c);
            db::Result r;
            if (db::call(c, r)) {
                s.state.points = (uint8_t)(r.value[1] < 0 ? 0 : r.value[1] > codec::kBonusDailyCap ? codec::kBonusDailyCap : r.value[1]);
                s.state.earned_today = (uint8_t)(r.value[2] < 0 ? 0 : r.value[2] > 255 ? 255 : r.value[2]);
                s.state.day_key = r.value[3];
                source = "database";
            } else {
                source = "new: the database gave no answer";
            }
        }
        const bool had_points = s.state.points != 0 || s.state.earned_today != 0;
        const bool rolled = codec::bonus_roll_day(s.state, today());
        s.character = character;
        s.loaded = true;
        s.interval_start = GetTickCount64();
        s.interval_local = local_seconds();
        {
            Guard g;
            (*g_sessions)[conn] = s;
            if (!known) (*g_known)[character] = s.state;
        }
        if (rolled && had_points) store(character, s.state);  // the 04:00 reset happened while the racer was away
    }
    const uint8_t active = codec::bonus_active(s.state);
    send_points(conn, 0, active, s.interval_local, kBonusModeGainedOne);  // stores the time, prints nothing (0 points)
    if (s.state.points != 0) send_points(conn, s.state.points, active, s.interval_local, kBonusModeSilent);
    if (InterlockedIncrement(&g_logged) <= 20)
        log_printf("bonus: entry, character %u: %u point(s), %u earned in day %d (%s)", (unsigned)character,
                   (unsigned)s.state.points, (unsigned)s.state.earned_today, (int)s.state.day_key, source);
}

// ---- accrual -----------------------------------------------------------------------------------------------------------
void bonus_tick(void* conn, uint32_t character, uint64_t now) {
    Session s;
    bool gained;
    const int32_t day = today();
    bool reset = false;
    {
        Guard g;
        auto it = g_sessions->find(conn);
        if (it == g_sessions->end() || !it->second.loaded || it->second.character != character) return;
        if (codec::bonus_roll_day(it->second.state, day)) {  // 04:00 passed while the racer is on line
            reset = true;
            s = it->second;
        }
    }
    if (reset) {
        store(character, s.state);
        send_points(conn, s.state.points, codec::bonus_active(s.state), s.interval_local, kBonusModeSilent);
        log_printf("bonus: capsule day %d began, character %u: points reset", (int)day, (unsigned)character);
    }
    {
        Guard g;
        auto it = g_sessions->find(conn);
        if (it == g_sessions->end() || !it->second.loaded || it->second.character != character) return;
        if (now - it->second.interval_start < (uint64_t)codec::kBonusIntervalSeconds * 1000) return;
        it->second.interval_start = now;
        it->second.interval_local = local_seconds();
        gained = codec::bonus_earn(it->second.state, day);
        s = it->second;
    }
    store(character, s.state);
    send_points(conn, s.state.points, codec::bonus_active(s.state), s.interval_local,
                gained ? kBonusModeGainedOne : kBonusModeSilent);
    log_printf("bonus: interval over, character %u: %s, %u point(s), %u earned in day %d", (unsigned)character,
               gained ? "one point" : "no point (daily limit)", (unsigned)s.state.points,
               (unsigned)s.state.earned_today, (int)s.state.day_key);
}

void bonus_session_forget(void* conn) {
    if (!g_sessions) return;
    Guard g;
    g_sessions->erase(conn);
}

// ---- PqBonusCapsule ------------------------------------------------------------------------------------------------------
struct LiveEnv {
    uint32_t character = 0;

    bool state(void* conn, codec::BonusState& s) {
        character = selected_character(conn);
        if (!character) return false;
        Guard g;
        auto it = g_sessions->find(conn);
        if (it == g_sessions->end() || !it->second.loaded || it->second.character != character) return false;
        s = it->second.state;
        return true;
    }
    int32_t today() { return rc627::gs::today(); }
    // The recipe map is filled once at start-up, before the server accepts a client; it is only read afterwards
    // (by the server's own transform handlers too). The result is kept: std::map never moves its elements.
    const codec::BonusRewardTable* table(uint32_t capsule) {
        {
            Guard g;
            auto it = g_tables->find(capsule);
            if (it != g_tables->end()) return &it->second;
        }
        codec::BonusRewardTable t;
        BonusRecipeScan scan;
        bool found = false;
        try {  // /EHa: an access violation in a layout this code did not expect ends here, not in the server
            found = bonus_recipe_find((const void*)kBonusItemManager, capsule, t, scan);
        } catch (...) {
            scan.why = "reading the server's recipe map faulted";
        }
        if (!found) {
            log_printf("bonus: no reward pool for capsule item %u: %s (%u recipe(s) looked at, %d match(es))",
                       (unsigned)capsule, scan.why, (unsigned)scan.recipes, scan.matches);
            return nullptr;
        }
        uint32_t items = 0;
        for (const codec::BonusReward& r : t.rewards) items += r.item != 0;
        log_printf("bonus: reward pool of capsule item %u = recipe %u: %u row(s) (%u item(s), %u rain), weights add up "
                   "to %u%s", (unsigned)capsule, (unsigned)scan.key, (unsigned)t.rewards.size(), (unsigned)items,
                   (unsigned)(t.rewards.size() - items), (unsigned)t.below.back(),
                   scan.groups > 1 ? "; the recipe has more output groups, only the first is used" : "");
        Guard g;
        return &g_tables->insert(std::make_pair(capsule, t)).first->second;
    }
    uint32_t random() {
        unsigned int v = 0;
        if (rand_s(&v) != 0) v = (unsigned int)GetTickCount() * 2654435761u;
        return v;
    }
    bool pay(void* conn, uint32_t amount) {
        typedef char(__fastcall * MoneyFn)(void* self, void* edx, uint32_t type, int32_t delta, void* conn, uint32_t flush);
        if (amount > 0x7FFFFFFF) return false;
        return ((MoneyFn)kBonusMoney.addr)((uint8_t*)conn + kConnUserInfo, nullptr, codec::kBonusMoneyType,
                                           (int32_t)amount, conn, 0) != 0;
    }
    // The 580 handlers that put an item into an inventory the client names (PqBindItem, PqLotteryItem) insist on the
    // same: request inventory == connection +0xAE4.
    bool own_inventory(void* conn, uint32_t inventory) {
        const uint32_t current = *(const uint32_t*)((const uint8_t*)conn + kConnInventory);
        if (inventory != 0 && inventory == current) return true;
        log_printf("bonus: the request names inventory %u, the racer's current inventory is %u", (unsigned)inventory,
                   (unsigned)current);
        return false;
    }
    uint8_t give(void* conn, const BonusRequest& rq, const codec::BonusReward& reward) {
        (void)conn;
        db::Call c = db::make_call(L"RAY_GiveItemCount", character);
        db::in(c, (int32_t)character);
        db::in(c, (int32_t)rq.inventory);
        db::in(c, (int32_t)rq.cell);
        db::in(c, (int32_t)reward.item);
        db::in(c, (int32_t)reward.count);
        db::out(c);
        db::Result r;
        if (!db::call(c, r, kGiveWaitMs)) return codec::kBonusError;
        return r.value[5] == 0 ? codec::kBonusOk : codec::kBonusInventoryFull;
    }
    void reload(void* conn, uint32_t inventory) {
        typedef void*(__fastcall * ReloadFn)(void* conn, void* edx, void** out, uint32_t inventory);
        void* object = nullptr;
        ((ReloadFn)kInventoryReload.addr)(conn, nullptr, &object, inventory);
        if (object) reg::release(object);  // the reference *out carries
    }
    void store(void* conn, const codec::BonusState& s) {
        {
            Guard g;
            auto it = g_sessions->find(conn);
            if (it != g_sessions->end()) it->second.state = s;
        }
        rc627::gs::store(character, s);
    }
    void reply(void* conn, uint8_t result, const BonusRequest& rq, uint32_t item, uint32_t count) {
        void* packet = ray::create(g_reply);
        if (!packet) {
            log_printf("bonus: PrBonusCapsule allocation failed");
            return;
        }
        bonus_reply_fill(packet, result, rq.inventory, rq.cell, item, count);
        reg::send(conn, packet);
    }
    void points(void* conn, const codec::BonusState& s) {
        int64_t interval_local = local_seconds();
        {
            Guard g;
            auto it = g_sessions->find(conn);
            if (it != g_sessions->end()) interval_local = it->second.interval_local;
        }
        send_points(conn, s.points, codec::bonus_active(s), interval_local, kBonusModeSilent);
    }
    void release(void* packet) { reg::release(packet); }
};

// [GS.handler]: thiscall(ecx=connection, packet) retn 4; owns one reference of the packet
int __fastcall bonus_request_handler(void* conn, void*, void* packet) {
    const BonusRequest rq = bonus_request_of(packet);
    LiveEnv env;
    const BonusOutcome o = bonus_handle_request(env, conn, packet);  // releases the packet
    log_printf("bonus: PqBonusCapsule{cost %u, inventory %u, cell %u, item %u} character %u: result %u, reward item %u "
               "x %u%s%s", (unsigned)rq.cost, (unsigned)rq.inventory, (unsigned)rq.cell, (unsigned)rq.item,
               (unsigned)env.character, (unsigned)o.result, (unsigned)o.reward.item, (unsigned)o.reward.count,
               o.result == codec::kBonusOk ? (o.reward.item ? " (given)" : " (rain, paid)") : " (not given): ", o.why);
    return 0;
}

bool init_bonus() {
    if (!ray::define(g_request) || !ray::define(g_reply) || !ray::define(g_point)) return false;
    return reg::register_client_handler(&g_request.cls->type, (void*)bonus_request_handler);
}

}  // namespace

// Switch of this area (development only): bonus_capsule. Needs the area "play" (switch play_event) for the entry and
// tick ring; without it the request is still answered, with result 1.
bool install_bonus() {
    if (!dev_switch(L"bonus_capsule")) return true;
    if (!dev_switch(L"play_event"))
        log_printf("bonus: play_event is off, so no entry / tick: points are neither loaded nor earned");
    g_sessions = new std::map<void*, Session>();
    g_known = new std::map<uint32_t, codec::BonusState>();
    g_tables = new std::map<uint32_t, codec::BonusRewardTable>();
    if (!(expect(kBonusMoney) && expect(kBonusMoneyRet) && expect(kInventoryReload) && expect(kInventoryReloadRet) &&
          expect(kBonusReloadCaller) && expect(kBonusRecipeManager) && expect(kBonusRecipeMapFirst) &&
          expect(kBonusRecipeMapHeader) && expect(kBonusRecipeNodeValue) && expect(kBonusRecipeInputList) &&
          expect(kBonusRecipeInputItem) && expect(kBonusRecipeGroupList) && expect(kBonusRecipeGroupSize) &&
          expect(kBonusRecipeGroupSums) && expect(kBonusRecipeLoaderMap)))
        return false;
    at_session_end(bonus_session_forget);
    at_character_enter(bonus_enter);
    at_character_tick(bonus_tick);
    reg::at_init("bonus_capsule", init_bonus);
    return true;
}

}  // namespace gs
}  // namespace rc627
