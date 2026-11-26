// rc627gs area "questauto": the parts of quest auto-completion that only touch packet objects and serializers
// (Win32-free, unit tested in tests\gs_tests_questauto.cpp).
//
// Objects made by the DLL (first 20 bytes = the::Packet), fields at the offsets of the 627 client's classes:
//   PqQuestAutoCompletePointAdd 0x96450AB8  C -> GS  u32 a +20, 8 bytes b +24, 8 bytes c +32, u32 d +40     44 bytes
//       client writer 0x43E303 (sender 0x7F5525): a = item record +24, b = record +16, c = record +0, d = target +16.
//       The 580 server's inventory record (64 bytes, 0x5319E0) has the item's index at +0 and its ItemID at +24, so
//       a is read as the ItemID and c as the item index; b is tried as the index when c finds nothing (INFERENCE:
//       the client's record was not compared field by field with the server's).
//   PcQuestAutoCompletePoint    0x760709A1  GS -> C  u8 kind +20, u32 points +24                             28 bytes
//   QqTalkNpcAutoComplete       0x58A90841  C -> GS  u32 a +20, u32 quest id +24                             28 bytes
//   QrTalkNpcAutoComplete       0x58BD0842  GS -> C  DLL object: u32 a +20, u32 b +24                        28 bytes
//       wire (627 reader 0x42A601): wstr, wstr, wstr, 3 x list of typed objects, u32 a, u32 b.
//       The DLL sends the three strings and the three lists empty. a = the quest to complete: the client handler
//       (0xCB4531 -> 0xB6385D) looks the quest up by a and opens its own reward dialog for it. b = quest to start
//       next: the client keeps it and sends it back as QqReward +24, where the 580 handler 0x698070 looks its
//       definition up WITHOUT a null check (0x69844D), so b is always 0 here.
#pragma once
#include "../codec/questauto_codec.h"
#include "wire_car.h"

namespace rc627 {
namespace gs {

const uint32_t kOpPqQuestAutoCompletePointAdd = 0x96450AB8;
const uint32_t kOpPcQuestAutoCompletePoint = 0x760709A1;
const uint32_t kOpQqTalkNpcAutoComplete = 0x58A90841;
const uint32_t kOpQrTalkNpcAutoComplete = 0x58BD0842;
const size_t kQaPointAddSize = 44, kQaPointSize = 28, kQaTalkSize = 28;

inline uint8_t* qa_at(void* packet, size_t offset) { return (uint8_t*)packet + offset; }
inline uint32_t& qa_u32(void* packet, size_t offset) { return *(uint32_t*)qa_at(packet, offset); }

inline int qa_point_add_read(void* packet, void* serializer) {
    void* r = reader_of(serializer);
    get32(r, &qa_u32(packet, 20));
    get_bytes(r, qa_at(packet, 24), 8);
    get_bytes(r, qa_at(packet, 32), 8);
    get32(r, &qa_u32(packet, 40));
    return 0;
}
inline int qa_point_add_write(void* packet, void* serializer) {  // never sent by the server; symmetric to the read
    void* w = writer_of(serializer);
    put32(w, qa_u32(packet, 20));
    put_bytes(w, qa_at(packet, 24), 8);
    put_bytes(w, qa_at(packet, 32), 8);
    return put32(w, qa_u32(packet, 40));
}
inline int qa_point_write(void* packet, void* serializer) {
    void* w = writer_of(serializer);
    put8(w, *qa_at(packet, 20));
    return put32(w, qa_u32(packet, 24));
}
inline int qa_two_u32_read(void* packet, void* serializer) {
    void* r = reader_of(serializer);
    get32(r, &qa_u32(packet, 20));
    get32(r, &qa_u32(packet, 24));
    return 0;
}
inline int qa_two_u32_write(void* packet, void* serializer) {
    void* w = writer_of(serializer);
    put32(w, qa_u32(packet, 20));
    return put32(w, qa_u32(packet, 24));
}
inline int qa_talk_reply_write(void* packet, void* serializer) {
    void* w = writer_of(serializer);
    for (int i = 0; i < 3; i++) put32(w, 0);  // three strings of length 0
    for (int i = 0; i < 3; i++) put32(w, 0);  // three lists of 0 objects
    put32(w, qa_u32(packet, 20));
    return put32(w, qa_u32(packet, 24));
}

// ---- PqQuestAutoCompletePointAdd ---------------------------------------------------------------------------------------
// `Env`:
//   bool selected(void* conn)
//   bool find_item(void* conn, uint32_t index_low, uint32_t* item_id)   the racer's current inventory holds the item
//   bool known_item(uint32_t item_id)                                    the server has a definition for it
//   bool charge_item(uint32_t item_id)                                   that definition is the charge item
//                                                                        (qa_is_charge_item below)
//   bool consume(void* conn, uint32_t index_low)                         delete (database + memory + client notice)
//   int32_t add(void* conn, int32_t delta)                               new balance (memory + database)
//   int32_t balance(void* conn)
//   void points(void* conn, uint8_t kind, int32_t balance)               PcQuestAutoCompletePoint
//   void release(void* packet)
enum QaChargeOutcome {
    kQaCharged = 0, kQaNoCharacter, kQaNoSuchItem, kQaItemMismatch, kQaUnknownItem, kQaNotConsumed, kQaNotChargeItem
};

// The charge item, as the 627 client decides before it sends the request (item use 0x7F5525, static): item definition
// +22 (u16 category; the switch `--category`, case 0) == 1 and +24 (the "use" value; `== 99` in the same case is the
// car upgrade change ticket of wire_upgrade.h) == 13. The 580 definition has both fields at the same offsets
// (0x56FB67 / 0x56FB76 read them as u16; pinned by tests\gs_tests_playalone.cpp).
const uint16_t kQaChargeCategory = 1, kQaChargeValue = 13;
inline bool qa_is_charge_item(uint16_t category, uint16_t value) {
    return category == kQaChargeCategory && value == kQaChargeValue;
}

template <class Env>
QaChargeOutcome qa_handle_point_add(Env& env, void* conn, void* packet) {
    struct Release {
        Env& env;
        void* packet;
        ~Release() { env.release(packet); }
    } release{env, packet};
    if (!env.selected(conn)) return kQaNoCharacter;
    const uint32_t wanted_item = qa_u32(packet, 20);
    const uint32_t b_low = qa_u32(packet, 24), b_high = qa_u32(packet, 28);
    const uint32_t c_low = qa_u32(packet, 32), c_high = qa_u32(packet, 36);
    QaChargeOutcome outcome = kQaNoSuchItem;
    uint32_t index = 0, item_id = 0;
    // the server's inventory lookup only knows indexes whose high dword is 0
    if (c_high == 0 && c_low != 0 && env.find_item(conn, c_low, &item_id))
        index = c_low;
    else if (b_high == 0 && b_low != 0 && env.find_item(conn, b_low, &item_id))
        index = b_low;
    if (index != 0) {
        if (wanted_item != 0 && wanted_item != item_id)
            outcome = kQaItemMismatch;
        else if (!env.known_item(item_id))
            outcome = kQaUnknownItem;
        else if (!env.charge_item(item_id))
            outcome = kQaNotChargeItem;
        else if (!env.consume(conn, index))
            outcome = kQaNotConsumed;
        else
            outcome = kQaCharged;
    }
    if (outcome == kQaCharged)
        env.points(conn, codec::kQuestAutoKindCharge, env.add(conn, codec::kQuestAutoChargePerItem));
    else
        env.points(conn, codec::kQuestAutoKindSync, env.balance(conn));
    return outcome;
}

// ---- QqTalkNpcAutoComplete ------------------------------------------------------------------------------------------------
// `Env`: selected, balance, points, release as above, and
//   bool quest_defined(uint32_t quest)
//   void talk_reply(void* conn, uint32_t a, uint32_t b)                  QrTalkNpcAutoComplete
// Returns true when the dialog for the quest was sent.
template <class Env>
bool qa_handle_talk(Env& env, void* conn, void* packet) {
    struct Release {
        Env& env;
        void* packet;
        ~Release() { env.release(packet); }
    } release{env, packet};
    if (!env.selected(conn)) return false;
    const uint32_t quest = qa_u32(packet, 24);
    const int32_t balance = env.balance(conn);
    const bool ok = quest != 0 && env.quest_defined(quest) && balance >= codec::kQuestAutoCost;
    env.talk_reply(conn, ok ? quest : 0, 0);
    if (!ok) env.points(conn, codec::kQuestAutoKindSync, balance);
    return ok;
}

// ---- QqReward with autoComplete = 1 ---------------------------------------------------------------------------------------
// The 580 quest object: state byte at +12 (0 = objectives open, 1 = objectives done, 2 = rewarded, 3 = abandoned);
// the handler 0x698070 pays the reward only in state 1 and leaves 2 behind (0x698085, pseudocode line 216).
// `Env`: balance, add, points as above, and
//   int original()                         the 580 handler (consumes the request)
//   void drop()                            release the request without handling it
enum QaRewardOutcome { kQaRewardPaid = 0, kQaRewardNoPoints, kQaRewardRefused };

template <class Env>
QaRewardOutcome qa_gate_reward(Env& env, void* conn, uint8_t* quest_state, int* result) {
    const int32_t balance = env.balance(conn);
    if (balance < codec::kQuestAutoCost) {
        env.drop();
        env.points(conn, codec::kQuestAutoKindSync, balance);
        *result = 0;
        return kQaRewardNoPoints;
    }
    const uint8_t before = *quest_state;
    if (before == 0) *quest_state = 1;  // ARBITRARY: open objectives do not stop an auto-completion
    *result = env.original();
    if (*quest_state == 2) {
        env.points(conn, codec::kQuestAutoKindUse, env.add(conn, -codec::kQuestAutoCost));
        return kQaRewardPaid;
    }
    if (before == 0 && *quest_state == 1) *quest_state = 0;  // the reward was refused: the quest goes on as it was
    env.points(conn, codec::kQuestAutoKindSync, balance);
    return kQaRewardRefused;
}

}  // namespace gs
}  // namespace rc627
