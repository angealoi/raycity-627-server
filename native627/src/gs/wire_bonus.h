// rc627gs area "bonus": the parts of the bonus capsule feature that only touch packet objects, serializers and plain
// memory (Win32-free, unit tested in tests\gs_tests_bonus.cpp).
//
// Objects made by the DLL (first 20 bytes = the::Packet), fields at the offsets of the 627 client's classes:
//   PqBonusCapsule     0x28AE0595  C -> GS  u8 cost +20, u32 inventory +24, u8 cell +28, u32 capsule item +32    36 bytes
//   PrBonusCapsule     0x28BB0596  GS -> C  u8 result +20, u32 inventory +24, u8 cell +28, u32 item +32, u32 count +36
//   PcUpdateBonusPoint 0x41E60727  GS -> C  u8 points +20, u8 active +21, u16 date +24, u16 time +26, u16 interval +28,
//                                           u8 mode +30                                                        32 bytes
// Wire bodies (627 readers 0x43DFB2 / 0x43E103 / 0x43088B, in this order):
//   u8 u32 u8 u32 | u8 u32 u8 u32 u32 | u8 u8 u16 u16 u16 u8
//
// PrBonusCapsule as the client reads it (0x9CB406): result 0 ok / 1 error / 2 inventory full / 3 cancelled; item != 0:
// "[name]" or "[name]xcount" and the chat line; item == 0 and count != 0: "count rain". Neither the inventory nor the
// money changes by this packet: an item needs PcUpdateInventory, rain PcUpdateMoney.
//
// What the client does with PcUpdateBonusPoint (0x5B4D36): points -> UserManager +3988, active -> +3992, interval ->
// +4000; the 4-byte time -> +3996 unless mode is 2. When points != 0 it prints "capsule points: 1 gained" (mode 0) or
// "(points - previous) gained" (mode 1); mode 2 prints nothing. So:
//   entry     two packets: {0 points, active, time, interval, mode 0} stores the time without a message, then
//             {points, active, time, interval, mode 2} sets the points without a message
//   a point   {points, active, new time, interval, mode 0}: the "1 gained" line
//   spending / cap reached / 04:00 reset   mode 2
#pragma once
#include <cstring>
#include <vector>

#include "../codec/bonus_codec.h"
#include "wire_car.h"

namespace rc627 {
namespace gs {

const uint32_t kOpPqBonusCapsule = 0x28AE0595;
const uint32_t kOpPrBonusCapsule = 0x28BB0596;
const uint32_t kOpPcUpdateBonusPoint = 0x41E60727;
const size_t kBonusRequestSize = 36, kBonusReplySize = 40, kBonusPointSize = 32;

struct BonusRequest {
    uint8_t cost;
    uint32_t inventory;
    uint8_t cell;
    uint32_t item;
};

inline uint8_t* bonus_at(void* packet, size_t offset) { return (uint8_t*)packet + offset; }

inline int bonus_request_read(void* packet, void* serializer) {
    void* r = reader_of(serializer);
    get8(r, bonus_at(packet, 20));
    get32(r, (uint32_t*)bonus_at(packet, 24));
    get8(r, bonus_at(packet, 28));
    get32(r, (uint32_t*)bonus_at(packet, 32));
    return 0;
}
inline int bonus_request_write(void* packet, void* serializer) {  // never sent by the server; symmetric to the read
    void* w = writer_of(serializer);
    put8(w, *bonus_at(packet, 20));
    put32(w, *(uint32_t*)bonus_at(packet, 24));
    put8(w, *bonus_at(packet, 28));
    return put32(w, *(uint32_t*)bonus_at(packet, 32));
}
inline BonusRequest bonus_request_of(void* packet) {
    return BonusRequest{*bonus_at(packet, 20), *(uint32_t*)bonus_at(packet, 24), *bonus_at(packet, 28),
                        *(uint32_t*)bonus_at(packet, 32)};
}

inline void bonus_reply_fill(void* packet, uint8_t result, uint32_t inventory, uint8_t cell, uint32_t item,
                             uint32_t count) {
    *bonus_at(packet, 20) = result;
    *(uint32_t*)bonus_at(packet, 24) = inventory;
    *bonus_at(packet, 28) = cell;
    *(uint32_t*)bonus_at(packet, 32) = item;
    *(uint32_t*)bonus_at(packet, 36) = count;
}
inline int bonus_reply_write(void* packet, void* serializer) {
    void* w = writer_of(serializer);
    put8(w, *bonus_at(packet, 20));
    put32(w, *(uint32_t*)bonus_at(packet, 24));
    put8(w, *bonus_at(packet, 28));
    put32(w, *(uint32_t*)bonus_at(packet, 32));
    return put32(w, *(uint32_t*)bonus_at(packet, 36));
}

const uint8_t kBonusModeGainedOne = 0, kBonusModeGainedDifference = 1, kBonusModeSilent = 2;

inline void bonus_point_fill(void* packet, uint8_t points, uint8_t active, codec::BonusStamp stamp, uint8_t mode) {
    *bonus_at(packet, 20) = points;
    *bonus_at(packet, 21) = active;
    *(uint16_t*)bonus_at(packet, 24) = stamp.date;
    *(uint16_t*)bonus_at(packet, 26) = stamp.time;
    *(uint16_t*)bonus_at(packet, 28) = (uint16_t)codec::kBonusIntervalSeconds;
    *bonus_at(packet, 30) = mode;
}
inline int bonus_point_write(void* packet, void* serializer) {
    void* w = writer_of(serializer);
    put8(w, *bonus_at(packet, 20));
    put8(w, *bonus_at(packet, 21));
    put16(w, *(uint16_t*)bonus_at(packet, 24));
    put16(w, *(uint16_t*)bonus_at(packet, 26));
    put16(w, *(uint16_t*)bonus_at(packet, 28));
    return put8(w, *bonus_at(packet, 30));
}

// ---- the capsule's reward pool: the recipe the server holds in memory ----------------------------------------------
// The 580 server loads every item transform recipe at start-up (0x6C1ED0: GetItemTransform + GetTransformProcess) into
// a map of its item manager and builds the client's cache 12 from the same map, so what is read here is exactly the
// reward list the client shows. Layout (static; the instructions are pinned in hook_table_bonus.h):
//   item manager      the object at 0x9649A8 (`mov ecx, 9649A8h` before the call of the recipe search 0x4842C0)
//   +0x78             STLport map<u32 key, Recipe>: the tree header {color, parent = root, left, right}
//   node              {color, parent, left +8, right +12, key +16, Recipe +20}
//   Recipe (44 bytes) u32 kind +0, u32 +4, vector<{u32 item, u32 count}> inputs +8, the same for all outputs +20,
//                     vector<Group> +32
//   Group (28 bytes)  vector<{u32 item, u32 count}> rows +0, vector<u16> running weight sums +12, u8 ProcessKind +24
//   vector            {begin, end, end of storage}
// The capsule's recipe: kind 3 and a first input {capsule item, at most 1} - the test of the server's search 0x4842C0
// for the request [{capsule, 1}], which is also what the client asks its cache before it sends PqBonusCapsule. Like
// the client (and the 580 lottery handler, line 1920) exactly one recipe must match.
// The lottery handler draws one row from EVERY group; PrBonusCapsule carries one reward, so only the first group is
// used (ARBITRARY; the capsule recipes of the specification have one group, ProcessKind 3).
const uintptr_t kBonusItemManager = 0x9649A8;
const size_t kBonusRecipeMap = 0x78;
const size_t kBonusNodeLeft = 8, kBonusNodeRight = 12, kBonusNodeKey = 16, kBonusNodeRecipe = 20;
const size_t kBonusRecipeInputs = 8, kBonusRecipeGroups = 32;
const size_t kBonusGroupSize = 28, kBonusGroupSums = 12;
const uint32_t kBonusRecipeKind = 3;
const size_t kBonusMaxRecipes = 1000000;  // more nodes than that: the tree is not what this code thinks it is
const size_t kBonusMaxRows = 4096;

struct BonusRecipeScan {
    size_t recipes = 0;   // nodes visited
    int matches = 0;
    uint32_t key = 0;     // key of the (last) matching recipe
    size_t groups = 0;    // its output groups
    const char* why = "";
};

inline uint32_t bonus_mem32(const void* base, size_t offset) {
    uint32_t v;
    memcpy(&v, (const uint8_t*)base + offset, 4);
    return v;
}
inline const uint8_t* bonus_mem_ptr(const void* base, size_t offset) {
    return (const uint8_t*)(uintptr_t)bonus_mem32(base, offset);
}

// Reads the reward table of `capsule` out of the item manager at `manager`. Only reads memory; a caller inside the
// server wraps it in try / catch (the build uses /EHa) so that a layout surprise cannot take the server down.
inline bool bonus_recipe_find(const void* manager, uint32_t capsule, codec::BonusRewardTable& out, BonusRecipeScan& scan) {
    scan = BonusRecipeScan();
    const uint8_t* header = (const uint8_t*)manager + kBonusRecipeMap;
    const uint8_t* recipe = nullptr;
    std::vector<const uint8_t*> stack;
    if (const uint8_t* root = bonus_mem_ptr(header, 4)) stack.push_back(root);
    while (!stack.empty()) {
        const uint8_t* node = stack.back();
        stack.pop_back();
        if (node == header || ++scan.recipes > kBonusMaxRecipes) {
            scan.why = "the recipe map is not a tree of the expected shape";
            return false;
        }
        if (const uint8_t* left = bonus_mem_ptr(node, kBonusNodeLeft)) stack.push_back(left);
        if (const uint8_t* right = bonus_mem_ptr(node, kBonusNodeRight)) stack.push_back(right);
        const uint8_t* r = node + kBonusNodeRecipe;
        if (bonus_mem32(r, 0) != kBonusRecipeKind) continue;
        const uint8_t* in = bonus_mem_ptr(r, kBonusRecipeInputs);
        const uint8_t* in_end = bonus_mem_ptr(r, kBonusRecipeInputs + 4);
        if (!in || in_end < in + 8) continue;
        if (bonus_mem32(in, 0) != capsule || bonus_mem32(in, 4) > 1) continue;
        scan.matches++;
        scan.key = bonus_mem32(node, kBonusNodeKey);
        recipe = r;
    }
    if (scan.matches != 1) {
        scan.why = scan.matches == 0 ? "no recipe of kind 3 has the capsule as its input"
                                     : "more than one recipe of kind 3 has the capsule as its input";
        return false;
    }
    const uint8_t* group = bonus_mem_ptr(recipe, kBonusRecipeGroups);
    const uint8_t* group_end = bonus_mem_ptr(recipe, kBonusRecipeGroups + 4);
    if (!group || group_end < group + kBonusGroupSize || (size_t)(group_end - group) % kBonusGroupSize != 0) {
        scan.why = "the recipe has no output group";
        return false;
    }
    scan.groups = (size_t)(group_end - group) / kBonusGroupSize;
    const uint8_t* rows = bonus_mem_ptr(group, 0);
    const uint8_t* rows_end = bonus_mem_ptr(group, 4);
    const uint8_t* sums = bonus_mem_ptr(group, kBonusGroupSums);
    const uint8_t* sums_end = bonus_mem_ptr(group, kBonusGroupSums + 4);
    if (!rows || !sums || rows_end <= rows || sums_end <= sums) {
        scan.why = "the recipe's first output group is empty";
        return false;
    }
    const size_t n = (size_t)(rows_end - rows) / 8;
    if ((size_t)(rows_end - rows) % 8 != 0 || (size_t)(sums_end - sums) != 2 * n || n > kBonusMaxRows) {
        scan.why = "rows and weight sums of the recipe's first output group do not agree";
        return false;
    }
    out.rewards.clear();
    out.below.clear();
    for (size_t i = 0; i < n; i++) {
        uint16_t sum;
        memcpy(&sum, sums + 2 * i, 2);
        out.rewards.push_back(codec::BonusReward{bonus_mem32(rows, 8 * i), bonus_mem32(rows, 8 * i + 4)});
        out.below.push_back(sum);
    }
    if (out.below.back() == 0) {
        scan.why = "the weights of the recipe's first output group add up to 0";
        return false;
    }
    return true;
}

// ---- the request handler's logic -------------------------------------------------------------------------------------
// `Env` supplies the server side:
//   bool state(void* conn, codec::BonusState& s)        the racer's points (false: no selected character / not loaded)
//   int32_t today()                                     capsule day key now
//   const codec::BonusRewardTable* table(uint32_t capsule)   the capsule's reward pool, null when there is none
//   uint32_t random()                                   32 random bits
//   bool pay(void* conn, uint32_t rain)                 [GS.money]; false = the server refused
//   bool own_inventory(void* conn, uint32_t inventory)  the request's inventory is the racer's current one
//   uint8_t give(void* conn, const BonusRequest& rq, const codec::BonusReward& r)
//                                                       RAY_GiveItemCount: 0 given, 2 refused (no room), 1 no answer
//   void reload(void* conn, uint32_t inventory)         [GS.invReload]: sends PcUpdateInventory
//   void store(void* conn, const codec::BonusState& s)  memory + database
//   void reply(void* conn, uint8_t result, const BonusRequest& rq, uint32_t item, uint32_t count)   PrBonusCapsule
//   void points(void* conn, const codec::BonusState& s) PcUpdateBonusPoint, mode 2
//   void release(void* packet)
// Every path answers PrBonusCapsule exactly once (the client's dialog waits for it in state 3) and releases the
// request exactly once. Points are taken only after the reward was paid / given.
struct BonusOutcome {
    uint8_t result = codec::kBonusError;  // the result code sent
    codec::BonusReward reward = {0, 0};   // paid / given when result is 0, else what was drawn (or nothing)
    const char* why = "";
};

template <class Env>
BonusOutcome bonus_handle_request(Env& env, void* conn, void* packet) {
    struct Release {
        Env& env;
        void* packet;
        ~Release() { env.release(packet); }
    } release{env, packet};
    const BonusRequest rq = bonus_request_of(packet);
    BonusOutcome o;
    struct Reply {  // the one answer, whatever path is taken
        Env& env;
        void* conn;
        const BonusRequest& rq;
        BonusOutcome& o;
        ~Reply() {
            const bool ok = o.result == codec::kBonusOk;
            env.reply(conn, o.result, rq, ok ? o.reward.item : 0, ok ? o.reward.count : 0);
        }
    };
    codec::BonusState s;
    {
        Reply reply{env, conn, rq, o};
        if (!env.state(conn, s)) {
            o.why = "no selected character or the points are not loaded";
            return o;
        }
        if (codec::bonus_check(s, rq.cost, rq.item, env.today()) != codec::kBonusOk) {
            o.why = "wrong cost / capsule item or not enough points";
            return o;
        }
        const codec::BonusRewardTable* table = env.table(rq.item);
        if (!table || !codec::bonus_draw(*table, env.random(), o.reward)) {
            o.why = "no reward table for the capsule";
            return o;
        }
        if (o.reward.count == 0) {
            o.why = "the drawn row has quantity 0";
            return o;
        }
        if (o.reward.item == 0) {
            if (!env.pay(conn, o.reward.count)) {  // nothing paid: the stored points stay
                o.why = "the server refused the payment";
                return o;
            }
        } else {
            if (!env.own_inventory(conn, rq.inventory)) {
                o.why = "the request's inventory is not the racer's current inventory";
                return o;
            }
            const uint8_t given = env.give(conn, rq, o.reward);
            if (given != codec::kBonusOk) {  // nothing given: the stored points stay
                o.result = given == codec::kBonusInventoryFull ? codec::kBonusInventoryFull : codec::kBonusError;
                o.why = o.result == codec::kBonusInventoryFull ? "RAY_GiveItemCount refused (no room in the cell)"
                                                               : "the database gave no answer";
                return o;
            }
        }
        codec::bonus_take(s, rq.cost);
        env.store(conn, s);
        if (o.reward.item != 0) env.reload(conn, rq.inventory);  // PcUpdateInventory before the answer
        o.result = codec::kBonusOk;
    }
    env.points(conn, s);
    return o;
}

}  // namespace gs
}  // namespace rc627
