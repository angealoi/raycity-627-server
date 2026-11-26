// rc627gs area "playalone" (stage 4, feature 01, patch list E): PlayAlone / "crash time". 580 has nothing of it.
//
//   classes   PqPlayAloneStart 0x34520654 (+ handler), PrPlayAloneStart 0x34610655, PqHitPlayAloneBoss 0x41120702
//             (+ handler), PrHitPlayAloneBoss 0x41230703, PqPlayAloneStop 0x2E1805EC (+ handler), PcPlayAloneFinish
//             0x39C00699, PqPlayAlonePickItem 0x48B9075C (+ handler), PrPlayAlonePickItem 0x48CB075D (ray_packet.h)
//   start     the ticket (item category 39 in the racer's current inventory; its value is the group 1..4) is deleted
//             the way the quest auto-completion deletes its item (0x55EB60, then 0x5396C0), the racer must hold
//             500,000 rain; PrPlayAloneStart{0, group, token}. Any refusal: PrPlayAloneStart{1, 0, 0}
//   hit       md5 authentication with the current token, at most one per 500 ms, inside the group's time (+ 3 s):
//             PrHitPlayAloneBoss with the rain of the hit and a new token. A hit that is not counted is not answered
//   end       the tick of h_play.h (the connection's receive thread) when the time is over, or PqPlayAloneStop{1}:
//             rain with the server's money function (PcUpdateMoney), racer and car experience with the server's
//             functions, PcPlayAloneFinish with the reward candidates. PqPlayAloneStop{0}: the run is given up
//   pick      PqPlayAlonePickItem: candidates go into the cells the client chose through dbo.RAY_GiveItem (the
//             recovered BuyItem with price 0; ray-cash627.sql), then the server reloads and sends that inventory
//             (0x55E950). PrPlayAlonePickItem{session, items, result}
// State per connection, in memory: a run does not survive a channel change or a log-out (nothing is paid then).
// Every rule about amounts is arbitrary (codec\playalone_codec.h). Not run live.
#define _CRT_RAND_S
#include <cstdlib>
#include <map>

#include "../common/log.h"
#include "db.h"
#include "gs.h"
#include "h_anticheat.h"
#include "h_play.h"
#include "hook_table_bonus.h"
#include "hook_table_core.h"
#include "hook_table_playalone.h"
#include "hook_table_questauto.h"
#include "ray_packet.h"
#include "s4.h"
#include "wire_playalone.h"

namespace rc627 {
namespace gs {
namespace {

const uintptr_t kConnInventory = 0xAE4;   // u32: index of the current car's inventory (0x58767C)
const uintptr_t kItemManager = 0x9649A8;
const size_t kRecordItemId = 24;          // inventory record: ItemID
const size_t kDefinitionCategory = 22;    // item definition: u16 category
const size_t kDefinitionValue = 24;       // item definition: value (the group of a PlayAlone ticket)

SRWLOCK g_lock = SRWLOCK_INIT;
std::map<void*, codec::PlayAloneRun*>* g_runs = nullptr;  // entries are never freed (connections are reused)

codec::PlayAloneRun& run_of(void* conn) {
    AcquireSRWLockExclusive(&g_lock);
    codec::PlayAloneRun*& slot = (*g_runs)[conn];
    if (!slot) slot = new codec::PlayAloneRun();
    codec::PlayAloneRun* run = slot;
    ReleaseSRWLockExclusive(&g_lock);
    return *run;
}

// ---- classes ----------------------------------------------------------------------------------------------------------
int __fastcall body_start_read(void* p, void*, void* s) { return pa_start_read(p, s); }
int __fastcall body_start_reply_write(void* p, void*, void* s) { return pa_start_reply_write(p, s); }
int __fastcall body_hit_read(void* p, void*, void* s) { return pa_hit_read(p, s); }
int __fastcall body_hit_reply_write(void* p, void*, void* s) { return pa_hit_reply_write(p, s); }
int __fastcall body_stop_read(void* p, void*, void* s) { return pa_stop_read(p, s); }
int __fastcall body_finish_write(void* p, void*, void* s) { return pa_finish_write(p, s); }
int __fastcall body_pick_read(void* p, void*, void* s) { return pa_pick_read(p, s); }
int __fastcall body_pick_reply_write(void* p, void*, void* s) { return pa_pick_reply_write(p, s); }
// a client -> server class is never written by the server
int __fastcall write_nothing(void*, void*, void*) { return 0; }

void* __cdecl new_start();
void* __cdecl new_start_reply();
void* __cdecl new_hit();
void* __cdecl new_hit_reply();
void* __cdecl new_stop();
void* __cdecl new_finish();
void* __cdecl new_pick();
void* __cdecl new_pick_reply();
ray::Class g_start = {"PqPlayAloneStart", kOpPqPlayAloneStart, kPaStartSize, body_start_read, write_nothing, new_start, nullptr};
ray::Class g_start_reply = {"PrPlayAloneStart", kOpPrPlayAloneStart, kPaStartReplySize, ray::read_nothing,
                            body_start_reply_write, new_start_reply, nullptr};
ray::Class g_hit = {"PqHitPlayAloneBoss", kOpPqHitPlayAloneBoss, kPaHitSize, body_hit_read, write_nothing, new_hit, nullptr};
ray::Class g_hit_reply = {"PrHitPlayAloneBoss", kOpPrHitPlayAloneBoss, kPaHitReplySize, ray::read_nothing,
                          body_hit_reply_write, new_hit_reply, nullptr};
ray::Class g_stop = {"PqPlayAloneStop", kOpPqPlayAloneStop, kPaStopSize, body_stop_read, write_nothing, new_stop, nullptr};
ray::Class g_finish = {"PcPlayAloneFinish", kOpPcPlayAloneFinish, kPaFinishSize, ray::read_nothing, body_finish_write,
                       new_finish, nullptr};
ray::Class g_pick = {"PqPlayAlonePickItem", kOpPqPlayAlonePickItem, kPaPickSize, body_pick_read, write_nothing, new_pick, nullptr};
ray::Class g_pick_reply = {"PrPlayAlonePickItem", kOpPrPlayAlonePickItem, kPaPickReplySize, ray::read_nothing,
                           body_pick_reply_write, new_pick_reply, nullptr};
void* __cdecl new_start() { return ray::create(g_start); }
void* __cdecl new_start_reply() { return ray::create(g_start_reply); }
void* __cdecl new_hit() { return ray::create(g_hit); }
void* __cdecl new_hit_reply() { return ray::create(g_hit_reply); }
void* __cdecl new_stop() { return ray::create(g_stop); }
void* __cdecl new_finish() { return ray::create(g_finish); }
void* __cdecl new_pick() { return ray::create(g_pick); }
void* __cdecl new_pick_reply() { return ray::create(g_pick_reply); }

// ---- server side ---------------------------------------------------------------------------------------------------------
struct LiveEnv {
    uint32_t item_id = 0;
    uint16_t category = 0;

    bool selected(void* conn) { return selected_character(conn) != 0 && s4::user_info(conn) != nullptr; }
    codec::PlayAloneRun& run(void* conn) { return run_of(conn); }
    bool ticket(void* conn, uint32_t index_low, uint32_t* group) {
        typedef char(__fastcall * FindFn)(void* self, void* edx, uint32_t inventory, uint32_t index_low, void* record);
        typedef void*(__fastcall * DefFn)(void* self, void* edx, void** out, uint32_t item);
        uint8_t record[64] = {0};
        const uint32_t inventory = s4::conn_u32(conn, kConnInventory);
        if (!((FindFn)kInventoryFind.addr)((uint8_t*)conn + s4::kConnUserInfo, nullptr, inventory, index_low, record))
            return false;
        item_id = *(const uint32_t*)(record + kRecordItemId);
        void* definition = nullptr;
        ((DefFn)kItemDefinition.addr)((void*)kItemManager, nullptr, &definition, item_id);
        if (!definition) return false;
        category = *(const uint16_t*)((const uint8_t*)definition + kDefinitionCategory);
        *group = *(const uint16_t*)((const uint8_t*)definition + kDefinitionValue);
        reg::release(definition);  // the reference *out carries
        return category == codec::kPlayAloneItemCategory;
    }
    uint32_t money(void* conn) {
        const uint8_t* info = (const uint8_t*)s4::user_info(conn);
        return info ? *(const uint32_t*)(info + s4::kUserInfoMoney) : 0;
    }
    bool consume(void* conn, uint32_t index_low) {
        typedef char(__fastcall * DeleteFn)(void* conn, void* edx, uint32_t low, uint32_t high, uint32_t user_action);
        typedef char(__fastcall * RemoveFn)(void* self, void* edx, void* conn, uint32_t inventory, uint32_t low, uint32_t high);
        if (!((DeleteFn)kItemDelete.addr)(conn, nullptr, index_low, 0, 2)) return false;
        ((RemoveFn)kInventoryRemove.addr)((uint8_t*)conn + s4::kConnUserInfo, nullptr, conn,
                                          s4::conn_u32(conn, kConnInventory), index_low, 0);
        return true;
    }
    uint32_t random() {
        unsigned int v = 0;
        if (rand_s(&v) != 0) v = (unsigned int)GetTickCount() * 2654435761u;
        return v;
    }
    uint64_t now() { return GetTickCount64(); }
    bool pay(void* conn, uint32_t rain) {
        typedef char(__fastcall * MoneyFn)(void* self, void* edx, uint32_t type, int32_t delta, void* conn, uint32_t flush);
        return ((MoneyFn)kBonusMoney.addr)((uint8_t*)conn + s4::kConnUserInfo, nullptr, codec::kPlayAloneMoneyType,
                                           (int32_t)rain, conn, 0) != 0;
    }
    void exp(void* conn, uint32_t racer, uint32_t car) {
        typedef char(__fastcall * RacerFn)(void* self, void* edx, int32_t amount, void* conn, uint32_t a, uint32_t b);
        typedef char(__fastcall * CarFn)(void* self, void* edx, int32_t amount, void* conn, uint32_t a);
        void* holder = (uint8_t*)conn + s4::kConnUserInfo;
        if (racer && !((RacerFn)kRacerExp.addr)(holder, nullptr, (int32_t)racer, conn, 0, 0))
            log_printf("playalone: the server refused %u racer experience for character %u", (unsigned)racer,
                       (unsigned)s4::character_id(conn));
        if (car && !((CarFn)kCarExp.addr)(holder, nullptr, (int32_t)car, conn, 0))
            log_printf("playalone: the server refused %u car experience for character %u", (unsigned)car,
                       (unsigned)s4::character_id(conn));
    }
    bool give(void* conn, uint32_t inventory, uint32_t cell, uint32_t item) {
        const uint32_t character = s4::character_id(conn);
        db::Call c = db::make_call(L"RAY_GiveItem", character);
        db::in(c, (int32_t)character);
        db::in(c, (int32_t)(inventory ? inventory : s4::conn_u32(conn, kConnInventory)));
        db::in(c, (int32_t)cell);
        db::in(c, (int32_t)item);
        db::out(c);
        db::Result r;
        const bool ok = db::call(c, r) && r.value[4] == 0;
        log_printf("playalone: reward item %u for character %u, inventory %u cell %u: %s", (unsigned)item,
                   (unsigned)character, (unsigned)inventory, (unsigned)cell,
                   ok ? "given" : r.ok ? "refused by RAY_GiveItem" : "the database gave no answer");
        return ok;
    }
    void reload(void* conn, uint32_t inventory) {
        typedef void*(__fastcall * ReloadFn)(void* conn, void* edx, void** out, uint32_t inventory);
        void* object = nullptr;
        ((ReloadFn)kInventoryReload.addr)(conn, nullptr, &object, inventory ? inventory : s4::conn_u32(conn, kConnInventory));
        if (object) reg::release(object);
    }
    void start_reply(void* conn, uint32_t result, uint16_t group, uint32_t token) {
        void* p = ray::create(g_start_reply);
        if (!p) return;
        pa_u32(p, 20) = result;
        pa_u16(p, 24) = group;
        pa_u32(p, 28) = token;
        reg::send(conn, p);
    }
    void hit_reply(void* conn, const codec::PlayAloneHit& h, uint32_t token) {
        void* p = ray::create(g_hit_reply);
        if (!p) return;
        pa_u32(p, 20) = (uint32_t)h.delta;
        pa_u16(p, 24) = h.hit;
        pa_u32(p, 28) = h.total;
        *pa_at(p, 32) = h.bonus;
        *pa_at(p, 33) = h.flag2;
        pa_u32(p, 36) = token;
        reg::send(conn, p);
    }
    void finish(void* conn, uint32_t session, uint16_t hit, const codec::PlayAloneResult& r) {
        void* p = ray::create(g_finish);
        if (p) {
            pa_u32(p, 20) = session;
            pa_u16(p, 24) = hit;
            pa_u32(p, 28) = r.rain;
            pa_u32(p, 32) = r.user_exp;
            pa_u32(p, 36) = r.car_exp;
            pa_u32(p, 40) = (uint32_t)r.item_count;
            for (int i = 0; i < r.item_count && i < codec::kPlayAloneMaxItems; i++) pa_u32(p, 44 + 4 * i) = r.items[i];
            reg::send(conn, p);
        }
        log_printf("playalone: character %u finished: %u hit(s), %u rain, %u / %u experience, %d reward candidate(s), "
                   "session %u", (unsigned)s4::character_id(conn), (unsigned)hit, (unsigned)r.rain, (unsigned)r.user_exp,
                   (unsigned)r.car_exp, r.item_count, (unsigned)session);
    }
    void pick_reply(void* conn, uint32_t session, const uint32_t* items, uint32_t n, uint8_t result) {
        void* p = ray::create(g_pick_reply);
        if (!p) return;
        pa_u32(p, 20) = session;
        pa_u32(p, 24) = n > kPaMaxPick ? kPaMaxPick : n;
        for (uint32_t i = 0; i < n && i < kPaMaxPick; i++) pa_u32(p, 28 + 4 * i) = items[i];
        *pa_at(p, 60) = result;
        reg::send(conn, p);
    }
    void release(void* packet) { reg::release(packet); }
};

// [GS.handler]: thiscall(ecx=connection, packet) retn 4; each owns one reference of its packet
int __fastcall start_handler(void* conn, void*, void* packet) {
    const uint32_t ctx = pa_u32(packet, 20), index = pa_u32(packet, 24);
    LiveEnv env;
    const PaStartOutcome outcome = pa_handle_start(env, conn, packet);  // releases the packet
    static const char* const kText[] = {"started", "no selected character", "damaged body or 64 bit item index",
                                        "a run is going on", "the item is not a ticket in the current inventory",
                                        "the ticket's group is not defined", "less than 500,000 rain",
                                        "the ticket could not be deleted"};
    const codec::PlayAloneRun& run = run_of(conn);
    log_printf("playalone: PqPlayAloneStart{ctx %u, item index %u} character %u: %s (item %u, category %u, group %u)",
               (unsigned)ctx, (unsigned)index, (unsigned)s4::character_id(conn), kText[outcome], (unsigned)env.item_id,
               (unsigned)env.category, (unsigned)(outcome == kPaStarted ? run.group : 0));
    return 0;
}

volatile long g_hit_logged = 0;
int __fastcall hit_handler(void* conn, void*, void* packet) {
    LiveEnv env;
    if (!anticheat_on()) {
        // round 12, test switch `[test] anticheat=0`: no minimum interval between two hits (the token authentication
        // and the run's time are rules of the protocol and stay)
        codec::PlayAloneRun& pending = run_of(conn);
        if (pending.state == codec::kPlayAloneRunning && pending.last_hit != 0) {
            if (env.now() - pending.last_hit < codec::kPlayAloneMinHitGapMs)
                anticheat_skipped("PlayAlone: hit less than 500 ms after the previous one");
            pending.last_hit = 0;
        }
    }
    const PaHitOutcome outcome = pa_handle_hit(env, conn, packet);
    static const char* const kText[] = {"counted", "no run", "after the time", "authentication does not match the token",
                                        "less than 500 ms after the previous hit"};
    const long n = InterlockedIncrement(&g_hit_logged);
    if (outcome != kPaHitCounted || n <= 40 || n % 100 == 0) {
        const codec::PlayAloneRun& run = run_of(conn);
        log_printf("playalone: PqHitPlayAloneBoss character %u: %s (hit %u, total %u)", (unsigned)s4::character_id(conn),
                   kText[outcome], (unsigned)run.hit, (unsigned)run.total_rain);
    }
    return 0;
}

int __fastcall stop_handler(void* conn, void*, void* packet) {
    const unsigned wait = *pa_at(packet, 20);
    LiveEnv env;
    const PaStopOutcome outcome = pa_handle_stop(env, conn, packet);
    static const char* const kText[] = {"no run", "run given up without a result", "settled"};
    log_printf("playalone: PqPlayAloneStop{%u} character %u: %s", wait, (unsigned)s4::character_id(conn), kText[outcome]);
    return 0;
}

int __fastcall pick_handler(void* conn, void*, void* packet) {
    const uint32_t session = pa_u32(packet, 20), inventory = pa_u32(packet, 28), n = pa_u32(packet, 32);
    const unsigned mode = *pa_at(packet, 24);
    LiveEnv env;
    const uint8_t result = pa_handle_pick(env, conn, packet);
    log_printf("playalone: PqPlayAlonePickItem{session %u, mode %u, inventory %u, %u item(s)} character %u: result %u",
               (unsigned)session, mode, (unsigned)inventory, (unsigned)n, (unsigned)s4::character_id(conn),
               (unsigned)result);
    return 0;
}

void playalone_tick(void* conn, uint32_t, uint64_t) {
    LiveEnv env;
    pa_tick(env, conn);  // logs through env.finish when the time was over
}

void playalone_reset(void* conn) {
    if (!g_runs) return;
    AcquireSRWLockExclusive(&g_lock);
    auto it = g_runs->find(conn);
    if (it != g_runs->end() && it->second) *it->second = codec::PlayAloneRun();
    ReleaseSRWLockExclusive(&g_lock);
}
void playalone_enter(void* conn, uint32_t) { playalone_reset(conn); }

bool init_playalone() {
    ray::Class* const classes[] = {&g_start, &g_start_reply, &g_hit, &g_hit_reply, &g_stop, &g_finish, &g_pick, &g_pick_reply};
    for (ray::Class* c : classes)
        if (!ray::define(*c)) return false;
    return reg::register_client_handler(&g_start.cls->type, (void*)start_handler) &&
           reg::register_client_handler(&g_hit.cls->type, (void*)hit_handler) &&
           reg::register_client_handler(&g_stop.cls->type, (void*)stop_handler) &&
           reg::register_client_handler(&g_pick.cls->type, (void*)pick_handler);
}

}  // namespace

// Switch of this area (development only): play_alone. The end of a run by time needs the area "play" (switch
// play_event) for the tick; without it a run ends only with the client's stop button.
bool install_playalone() {
    if (!dev_switch(L"play_alone")) return true;
    if (!dev_switch(L"play_event"))
        log_printf("playalone: play_event is off, so no tick: a run is not ended when its time is over");
    g_runs = new std::map<void*, codec::PlayAloneRun*>();
    if (!(expect(kReleasePacket) && expect(kRacerExp) && expect(kRacerExpRet) && expect(kCarExp) && expect(kCarExpRet) &&
          expect(kInventoryReload) && expect(kInventoryReloadRet) && expect(kBonusMoney) && expect(kBonusMoneyRet) &&
          expect(kInventoryFind) && expect(kInventoryFindRet) && expect(kItemDefinition) && expect(kItemDefinitionRet) &&
          expect(kItemDelete) && expect(kItemDeleteRet) && expect(kInventoryRemove) && expect(kInventoryRemoveRet)))
        return false;
    at_session_end(playalone_reset);
    at_character_enter(playalone_enter);
    at_character_tick(playalone_tick);
    reg::at_init("play_alone", init_playalone);
    return true;
}

}  // namespace gs
}  // namespace rc627
