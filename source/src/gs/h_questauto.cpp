// rc627gs area "questauto": quest auto-completion (feature 03; reanalysis N07). 580 has nothing of it.
//
//   classes   PqQuestAutoCompletePointAdd 0x96450AB8, PcQuestAutoCompletePoint 0x760709A1,
//             QqTalkNpcAutoComplete 0x58A90841, QrTalkNpcAutoComplete 0x58BD0842 (ray_packet.h; none derives from the
//             server's QuestPacket, see there)
//   balance   points per racer, dbo.RAY_QuestAutoPoint through db.h; sent at character entry as
//             PcQuestAutoCompletePoint{0, balance}
//   charge    PqQuestAutoCompletePointAdd: the item must be in the racer's current inventory and be the charge item;
//             it is deleted the way the server's item-use handler 0x587530 deletes one (DelCarInventoryItem 0x55EB60,
//             then 0x5396C0: memory + PcRemoveInvenItem), +5 points, PcQuestAutoCompletePoint{1, balance}.
//             Refused: PcQuestAutoCompletePoint{0, balance}
//   dialog    QqTalkNpcAutoComplete{a, quest}: quest defined and balance >= 1 -> QrTalkNpcAutoComplete{a = quest,
//             b = 0} (empty strings and lists; the client opens its reward dialog for the quest); otherwise the same
//             packet with a = 0 and PcQuestAutoCompletePoint{0, balance}
//   reward    QqReward with autoComplete = 1 (body adapter of h_wire.cpp): gate in front of the 580 handler
//             0x698070. Balance >= 1: a quest whose objectives are open (state 0) is treated as done (state 1), the
//             580 handler pays the reward; when it left the quest rewarded (state 2) one point is taken and
//             PcQuestAutoCompletePoint{2, balance} sent. No balance: the request is dropped, {0, balance} sent.
// Not determined (static): whether the reward function 0x569B90 the handler calls looks at the objectives again
// (about 1000 lines, not read); if it does, the request ends without a reward and the point is not taken.
// The item must be the charge item the 627 client sends the request for: definition +22 (category) == 1 and +24
// (use value) == 13 (wire_questauto.h qa_is_charge_item; client 0x7F5525). Any other item is refused and kept.
// (Until 2026-11-25 the kind was not checked: live, a 7-day paint of category 115 was turned into 5 points.)
// Charge amount, cost and limit are arbitrary (questauto_codec.h); the definition field that would carry an amount
// is not identified.
#include "h_questauto.h"

#include <map>

#include "../common/log.h"
#include "db.h"
#include "gs.h"
#include "h_play.h"
#include "hook_table_core.h"
#include "hook_table_questauto.h"
#include "ray_packet.h"
#include "wire_questauto.h"

namespace rc627 {
namespace gs {
namespace {

const uintptr_t kConnUserInfo = 0xAE0;        // `this` of the inventory functions
const uintptr_t kConnInventory = 0xAE4;       // u32: index of the current car's inventory (0x58767C)
const uintptr_t kQuestManager = 0x96C8E8;
const uintptr_t kItemManager = 0x9649A8;
const size_t kRecordItemId = 24;              // inventory record: ItemID (0x58773F)
const size_t kDefinitionCategory = 22;        // item definition: u16 category (0x587530 compares it with 9)
const size_t kDefinitionValue = 24;           // item definition: u16 use value (0x56FB76)
const uintptr_t kQuestState = 12;             // quest object: state byte

SRWLOCK g_lock = SRWLOCK_INIT;
struct Balance {
    int32_t points = 0;
    bool loaded = false;  // read from the database (or decided that it cannot be) in this process
};
std::map<uint32_t, Balance>* g_balances = nullptr;  // CharacterID -> balance known to this process
volatile long g_logged = 0;

struct Guard {
    Guard() { AcquireSRWLockExclusive(&g_lock); }
    ~Guard() { ReleaseSRWLockExclusive(&g_lock); }
};

struct PendingReward {
    void* packet;
    bool auto_complete;
};
__declspec(thread) PendingReward t_reward = {nullptr, false};

typedef int(__fastcall* RewardFn)(void* quest, void* edx, void* conn, void* packet);
RewardFn g_reward_handler = nullptr;

// ---- classes ----------------------------------------------------------------------------------------------------------
int __fastcall body_add_read(void* p, void*, void* s) { return qa_point_add_read(p, s); }
int __fastcall body_add_write(void* p, void*, void* s) { return qa_point_add_write(p, s); }
int __fastcall body_point_write(void* p, void*, void* s) { return qa_point_write(p, s); }
int __fastcall body_talk_read(void* p, void*, void* s) { return qa_two_u32_read(p, s); }
int __fastcall body_talk_write(void* p, void*, void* s) { return qa_two_u32_write(p, s); }
int __fastcall body_talk_reply_write(void* p, void*, void* s) { return qa_talk_reply_write(p, s); }

void* __cdecl new_add();
void* __cdecl new_point();
void* __cdecl new_talk();
void* __cdecl new_talk_reply();
ray::Class g_add = {"PqQuestAutoCompletePointAdd", kOpPqQuestAutoCompletePointAdd, kQaPointAddSize, body_add_read,
                    body_add_write, new_add, nullptr};
ray::Class g_point = {"PcQuestAutoCompletePoint", kOpPcQuestAutoCompletePoint, kQaPointSize, ray::read_nothing,
                      body_point_write, new_point, nullptr};
ray::Class g_talk = {"QqTalkNpcAutoComplete", kOpQqTalkNpcAutoComplete, kQaTalkSize, body_talk_read, body_talk_write,
                     new_talk, nullptr};
ray::Class g_talk_reply = {"QrTalkNpcAutoComplete", kOpQrTalkNpcAutoComplete, kQaTalkSize, ray::read_nothing,
                           body_talk_reply_write, new_talk_reply, nullptr};
void* __cdecl new_add() { return ray::create(g_add); }
void* __cdecl new_point() { return ray::create(g_point); }
void* __cdecl new_talk() { return ray::create(g_talk); }
void* __cdecl new_talk_reply() { return ray::create(g_talk_reply); }

// ---- balance -------------------------------------------------------------------------------------------------------------
// The balance of a racer as this process knows it; the first use reads the database (bounded wait, db.h).
int32_t balance_of(uint32_t character) {
    {
        Guard g;
        auto it = g_balances->find(character);
        if (it != g_balances->end() && it->second.loaded) return it->second.points;
    }
    int32_t points = 0;
    bool from_db = false;
    db::Call c = db::make_call(L"RAY_GetQuestAutoPoint", character);
    db::in(c, (int32_t)character);
    db::out(c);
    db::Result r;
    if (db::call(c, r)) {
        points = r.value[1] < 0 ? 0 : r.value[1] > codec::kQuestAutoMaxBalance ? codec::kQuestAutoMaxBalance : r.value[1];
        from_db = true;
    }
    Guard g;
    Balance& b = (*g_balances)[character];
    if (!b.loaded) {
        // without an answer the racer starts at 0 in this process; a later entry asks again
        b.points = points;
        b.loaded = from_db;
    }
    return b.points;
}

int32_t balance_add(uint32_t character, int32_t delta) {
    balance_of(character);
    int32_t now;
    bool changed;
    {
        Guard g;
        Balance& b = (*g_balances)[character];
        changed = codec::quest_auto_add(b.points, delta);
        now = b.points;
    }
    if (changed) {
        db::Call c = db::make_call(L"RAY_AddQuestAutoPoint", character);
        db::in(c, (int32_t)character);
        db::in(c, delta);
        db::out(c);
        db::out(c);
        db::post(c);
    }
    return now;
}

void send_points(void* conn, uint8_t kind, int32_t balance) {
    void* packet = ray::create(g_point);
    if (!packet) {
        log_printf("quest auto: PcQuestAutoCompletePoint allocation failed");
        return;
    }
    *qa_at(packet, 20) = kind;
    qa_u32(packet, 24) = (uint32_t)(balance < 0 ? 0 : balance);
    reg::send(conn, packet);
}

void questauto_enter(void* conn, uint32_t character) {
    const int32_t balance = balance_of(character);  // asks the database again while it has not answered yet
    send_points(conn, codec::kQuestAutoKindSync, balance);
    if (InterlockedIncrement(&g_logged) <= 20)
        log_printf("quest auto: entry, character %u: %d point(s)", (unsigned)character, (int)balance);
}

// ---- server side of the handlers --------------------------------------------------------------------------------------------
struct LiveEnv {
    uint32_t character = 0;
    uint16_t category = 0, value = 0;
    uint32_t item_id = 0;

    bool selected(void* conn) {
        character = selected_character(conn);
        return character != 0;
    }
    bool find_item(void* conn, uint32_t index_low, uint32_t* id) {
        typedef char(__fastcall * FindFn)(void* self, void* edx, uint32_t inventory, uint32_t index_low, void* record);
        uint8_t record[64] = {0};
        const uint32_t inventory = *(const uint32_t*)((const uint8_t*)conn + kConnInventory);
        if (!((FindFn)kInventoryFind.addr)((uint8_t*)conn + kConnUserInfo, nullptr, inventory, index_low, record))
            return false;
        *id = item_id = *(const uint32_t*)(record + kRecordItemId);
        return true;
    }
    bool known_item(uint32_t id) {
        typedef void*(__fastcall * DefFn)(void* self, void* edx, void** out, uint32_t item);
        void* definition = nullptr;
        ((DefFn)kItemDefinition.addr)((void*)kItemManager, nullptr, &definition, id);
        if (!definition) return false;
        category = *(const uint16_t*)((const uint8_t*)definition + kDefinitionCategory);
        value = *(const uint16_t*)((const uint8_t*)definition + kDefinitionValue);
        reg::release(definition);  // the reference *out carries (0x401CE0, as 0x587530 does)
        return true;
    }
    bool charge_item(uint32_t) { return qa_is_charge_item(category, value); }  // after known_item
    bool consume(void* conn, uint32_t index_low) {
        typedef char(__fastcall * DeleteFn)(void* conn, void* edx, uint32_t low, uint32_t high, uint32_t user_action);
        typedef char(__fastcall * RemoveFn)(void* self, void* edx, void* conn, uint32_t inventory, uint32_t low, uint32_t high);
        if (!((DeleteFn)kItemDelete.addr)(conn, nullptr, index_low, 0, 2)) return false;
        const uint32_t inventory = *(const uint32_t*)((const uint8_t*)conn + kConnInventory);
        ((RemoveFn)kInventoryRemove.addr)((uint8_t*)conn + kConnUserInfo, nullptr, conn, inventory, index_low, 0);
        return true;
    }
    int32_t add(void*, int32_t delta) { return balance_add(character, delta); }
    int32_t balance(void*) { return balance_of(character); }
    void points(void* conn, uint8_t kind, int32_t balance) { send_points(conn, kind, balance); }
    bool quest_defined(uint32_t quest) {
        typedef void*(__fastcall * QuestFn)(void* self, void* edx, uint32_t quest);
        return ((QuestFn)kQuestDefLookup.addr)((void*)kQuestManager, nullptr, quest) != nullptr;
    }
    void talk_reply(void* conn, uint32_t a, uint32_t b) {
        void* packet = ray::create(g_talk_reply);
        if (!packet) {
            log_printf("quest auto: QrTalkNpcAutoComplete allocation failed");
            return;
        }
        qa_u32(packet, 20) = a;
        qa_u32(packet, 24) = b;
        reg::send(conn, packet);
    }
    void release(void* packet) { reg::release(packet); }
};

// [GS.handler]: thiscall(ecx=connection, packet) retn 4; each owns one reference of its packet
int __fastcall point_add_handler(void* conn, void*, void* packet) {
    const uint32_t a = qa_u32(packet, 20), b = qa_u32(packet, 24), c = qa_u32(packet, 32);
    LiveEnv env;
    const QaChargeOutcome outcome = qa_handle_point_add(env, conn, packet);  // releases the packet
    static const char* const kText[] = {"charged", "no selected character", "no such item in the current inventory",
                                        "the item is not the one named in the request", "the item has no definition",
                                        "the item could not be deleted",
                                        "the item is not a charge item (category 1, value 13): kept"};
    log_printf("quest auto: PqQuestAutoCompletePointAdd{item %u, b %u, c %u} character %u: %s (item %u, category %u, "
               "value %u)",
               (unsigned)a, (unsigned)b, (unsigned)c, (unsigned)env.character, kText[outcome], (unsigned)env.item_id,
               (unsigned)env.category, (unsigned)env.value);
    return 0;
}

int __fastcall talk_handler(void* conn, void*, void* packet) {
    const uint32_t a = qa_u32(packet, 20), quest = qa_u32(packet, 24);
    LiveEnv env;
    const bool ok = qa_handle_talk(env, conn, packet);  // releases the packet
    log_printf("quest auto: QqTalkNpcAutoComplete{%u, quest %u} character %u: %s", (unsigned)a, (unsigned)quest,
               (unsigned)env.character, ok ? "dialog sent" : "refused (no character, unknown quest or no points)");
    return 0;
}

// ---- gate in front of the 580 QqReward handler --------------------------------------------------------------------------------
struct RewardEnv : LiveEnv {
    void* quest;
    void* conn;
    void* packet;
    int original() { return g_reward_handler(quest, nullptr, conn, packet); }
    void drop() { reg::release(packet); }
};

int __fastcall hook_reward_handler(void* quest, void*, void* conn, void* packet) {
    const PendingReward pending = t_reward;
    t_reward = PendingReward{nullptr, false};
    if (!pending.auto_complete || pending.packet != packet || !is_client(conn))
        return g_reward_handler(quest, nullptr, conn, packet);
    RewardEnv env;
    env.quest = quest;
    env.conn = conn;
    env.packet = packet;
    if (!env.selected(conn)) return g_reward_handler(quest, nullptr, conn, packet);
    const uint32_t quest_id = *(const uint32_t*)((const uint8_t*)packet + 20);
    int result = 0;
    const uint8_t before = *((const uint8_t*)quest + kQuestState);
    const QaRewardOutcome outcome = qa_gate_reward(env, conn, (uint8_t*)quest + kQuestState, &result);
    static const char* const kText[] = {"rewarded, one point taken", "no points: request dropped",
                                        "the server did not pay the reward: no point taken"};
    log_printf("quest auto: QqReward{quest %u, autoComplete} character %u, quest state %u -> %u: %s", (unsigned)quest_id,
               (unsigned)env.character, (unsigned)before, (unsigned)*((const uint8_t*)quest + kQuestState),
               kText[outcome]);
    return result;
}

bool init_questauto() {
    if (!ray::define(g_add) || !ray::define(g_point) || !ray::define(g_talk) || !ray::define(g_talk_reply)) return false;
    return reg::register_client_handler(&g_add.cls->type, (void*)point_add_handler) &&
           reg::register_client_handler(&g_talk.cls->type, (void*)talk_handler);
}

bool g_active = false;

}  // namespace

NormalizeFn questauto_reward_normalizer() {
    return dev_switch(L"quest_autocomplete") ? codec::normalize_quest_reward_auto : codec::normalize_quest_reward;
}

bool questauto_reward_peek(void* serializer) {
    const uint8_t* stream = *(const uint8_t* const*)((const uint8_t*)serializer + 16);
    const uint8_t* start = *(const uint8_t* const*)(stream + 4);
    const uint8_t* end = *(const uint8_t* const*)(stream + 8);
    if (!start || end <= start) return false;
    return codec::quest_reward_is_auto(start, (size_t)(end - start));
}

void questauto_reward_read(void* packet, bool auto_complete) {
    t_reward = PendingReward{packet, g_active && auto_complete};
}

// Switch of this area (development only): quest_autocomplete. Off: the four classes are not registered and a
// QqReward with autoComplete = 1 is dropped by the body adapter as before stage 4. The entry packet needs the area
// "play" (switch play_event).
bool install_questauto() {
    if (!dev_switch(L"quest_autocomplete")) return true;
    g_balances = new std::map<uint32_t, Balance>();
    bool ok = expect(kReleasePacket) && expect(kQuestRewardHandlerRet) && expect(kQuestRewardStateCheck) &&
              expect(kQuestDefLookupCall) && expect(kQuestDefLookup) && expect(kQuestDefLookupRet) &&
              expect(kInventoryFind) && expect(kInventoryFindRet) && expect(kInventoryFindCall) &&
              expect(kItemDefinition) && expect(kItemDefinitionRet) && expect(kItemDefinitionArgs) &&
              expect(kItemDelete) && expect(kItemDeleteRet) && expect(kInventoryRemove) && expect(kInventoryRemoveRet);
    ok = detour(kQuestRewardHandler, (RewardFn)hook_reward_handler, &g_reward_handler) && ok;
    g_active = ok;
    at_character_enter(questauto_enter);
    reg::at_init("quest_autocomplete", init_questauto);
    return ok;
}

}  // namespace gs
}  // namespace rc627
