// Area "bonus": the capsule rules and the weighted draw (src\codec\bonus_codec.h), the three packet bodies, the reader
// of the server's recipe map and the request handler's logic (src\gs\wire_bonus.h), and the bytes of the original
// EXE that fix the conventions and layouts the area relies on.
#include "../src/gs/hook_table_bonus.h"
#include "../src/gs/hook_table_playalone.h"
#include "../src/gs/wire_bonus.h"
#include "../src/gs/wire_reg.h"
#include "gs_tests_ray.h"

#include <deque>

using namespace rc627::gs;
using namespace rc627;

RC627_TEST(bonus_opcodes) {
    CHECK(class_opcode("PqBonusCapsule") == kOpPqBonusCapsule);
    CHECK(class_opcode("PrBonusCapsule") == kOpPrBonusCapsule);
    CHECK(class_opcode("PcUpdateBonusPoint") == kOpPcUpdateBonusPoint);
}

RC627_TEST(bonus_day_and_stamp) {
    // 2026-11-25 00:00:00 local = day 20782 since 1970-01-01
    const int64_t day = 86400, midnight = 20782 * day;
    CHECK(codec::bonus_day_key(midnight + 12 * 3600) == 20261125);
    CHECK(codec::bonus_day_key(midnight + 4 * 3600) == 20261125);        // the capsule day starts at 04:00
    CHECK(codec::bonus_day_key(midnight + 4 * 3600 - 1) == 20261124);
    CHECK(codec::bonus_day_key(midnight) == 20261124);
    CHECK(codec::bonus_day_key(midnight + day + 3 * 3600) == 20261125);
    CHECK(codec::bonus_day_key(0 + 5 * 3600) == 19700101 && codec::bonus_day_key(0) == 19691231);
    CHECK(codec::bonus_day_key(11016 * day + 5 * 3600) == 20000229);     // leap day
    // client time: u16 days since 1900-01-01, u16 hour*900 + minute*15 + second/4 (0xD5F6B7 / 0xD5F7C9)
    codec::BonusStamp s = codec::bonus_stamp(midnight + 13 * 3600 + 47 * 60 + 30);
    CHECK(s.date == 25567 + 20782 && s.time == 13 * 900 + 47 * 15 + 7);
    // the client's decoder 0xD5F76F gets the same hour / minute back
    CHECK(s.time / 900 == 13 && s.time % 900 / 15 == 47 && 4 * (s.time % 900 % 15) == 28);
    CHECK(codec::bonus_stamp(0).date == 25567 && codec::bonus_stamp(0).time == 0);
    CHECK(codec::bonus_stamp(midnight + day - 1).time == 23 * 900 + 59 * 15 + 14);
    CHECK(codec::bonus_stamp((int64_t)100000 * day).date == 65535);      // clamped like the client (2079-06-06)
}

// The four rules of the dialog: a point per interval, silver 1 / gold 5, at most 10 a day, reset at 04:00.
RC627_TEST(bonus_rules) {
    static_assert(codec::kBonusIntervalSeconds == 20 * 60 && codec::kBonusDailyCap == 10 && codec::kBonusResetHour == 4,
                  "rules 1, 3 and 4 of the dialog");
    static_assert(codec::kBonusSilverItem == 19985 && codec::kBonusGoldItem == 19984, "capsule items of the client");
    codec::BonusState s;
    CHECK(codec::bonus_roll_day(s, 20261125));
    // ten points on the first day, the eleventh interval gives nothing
    for (int i = 1; i <= codec::kBonusDailyCap; i++) {
        CHECK(codec::bonus_active(s) == 1);
        CHECK(codec::bonus_earn(s, 20261125) && s.points == i && s.earned_today == i);
    }
    CHECK(codec::bonus_active(s) == 0);
    CHECK(!codec::bonus_earn(s, 20261125) && s.points == 10 && s.earned_today == 10);
    // spending does not give the day's allowance back
    codec::bonus_take(s, 5);
    CHECK(s.points == 5 && !codec::bonus_earn(s, 20261125) && s.points == 5 && s.earned_today == 10);
    // the next capsule day: the points are reset, then the first point of the new day
    CHECK(!codec::bonus_roll_day(s, 20261125) && s.points == 5);
    CHECK(codec::bonus_earn(s, 20261126) && s.points == 1 && s.earned_today == 1 && s.day_key == 20261126);
    CHECK(!codec::bonus_roll_day(s, 20261126));
    s.points = 7;
    CHECK(codec::bonus_roll_day(s, 20261127) && s.points == 0 && s.earned_today == 0 && codec::bonus_active(s) == 1);

    // a request against the state
    codec::BonusState o;
    o.points = 6;
    o.day_key = 20261125;
    CHECK(codec::bonus_check(o, 1, codec::kBonusSilverItem, 20261125) == codec::kBonusOk && o.points == 6);  // takes nothing
    codec::bonus_take(o, 1);
    CHECK(o.points == 5 && codec::bonus_check(o, 5, codec::kBonusGoldItem, 20261125) == codec::kBonusOk);
    codec::bonus_take(o, 5);
    CHECK(o.points == 0 && codec::bonus_check(o, 1, codec::kBonusSilverItem, 20261125) == codec::kBonusError);  // no points
    codec::bonus_take(o, 5);
    CHECK(o.points == 0);
    o.points = 9;
    CHECK(codec::bonus_check(o, 1, codec::kBonusGoldItem, 20261125) == codec::kBonusError);     // wrong capsule
    CHECK(codec::bonus_check(o, 5, codec::kBonusSilverItem, 20261125) == codec::kBonusError);
    CHECK(codec::bonus_check(o, 2, codec::kBonusSilverItem, 20261125) == codec::kBonusError);   // wrong cost
    CHECK(codec::bonus_check(o, 0, 0, 20261125) == codec::kBonusError && o.points == 9);
    o.points = 4;
    CHECK(codec::bonus_check(o, 5, codec::kBonusGoldItem, 20261125) == codec::kBonusError);     // too few
    CHECK(codec::bonus_check(o, 1, codec::kBonusSilverItem, 20261125) == codec::kBonusOk);
    // points of yesterday are gone when the request arrives after 04:00
    CHECK(codec::bonus_check(o, 1, codec::kBonusSilverItem, 20261126) == codec::kBonusError && o.points == 0);
}

namespace {
struct RecipeRow {
    uint32_t item, count;
    uint16_t weight;
};
// The recipes of bonus-capsule-and-lucky-rain.md 1.4 (output order of the KR cache 12) with the weights of 1.6.
// The DLL does not contain them: at run time the rows come out of the server's recipe map. They are here to test the
// draw against the pool the SQL script is specified to install.
const RecipeRow kSilver6616[] = {
    {14670, 1, 40}, {14671, 1, 40}, {14672, 1, 40}, {19326, 1, 20}, {11813, 1, 30}, {19072, 1, 30}, {12640, 1, 40},
    {13800, 1, 40}, {12641, 1, 40}, {13801, 1, 40}, {3126, 1, 25},  {3124, 1, 25},  {5673, 1, 25},  {3123, 1, 25},
    {3122, 1, 25},  {5672, 1, 25},  {0, 100, 120},  {0, 500, 110},  {0, 1000, 100}, {0, 2500, 60},  {0, 5000, 50},
    {0, 25000, 20}, {0, 30000, 15}, {0, 50000, 10}, {0, 100000, 4}, {0, 1000000, 1}};
const RecipeRow kGold6615[] = {
    {14578, 1, 15}, {14575, 1, 15}, {19538, 1, 15}, {14577, 1, 15}, {14581, 1, 15},  {14579, 1, 15},  {14580, 1, 15},
    {14576, 1, 15}, {19326, 5, 50}, {18067, 3, 40}, {12805, 1, 35}, {13802, 1, 35},  {12806, 1, 35},  {13803, 1, 35},
    {12807, 1, 35}, {13804, 1, 35}, {19072, 5, 60}, {5289, 6, 60},  {0, 600, 100},   {0, 3000, 100},  {0, 6000, 90},
    {0, 15000, 60}, {0, 18000, 50}, {0, 150000, 25}, {0, 180000, 20}, {0, 300000, 10}, {0, 600000, 4}, {0, 6000000, 1}};

template <size_t N>
codec::BonusRewardTable table_of(const RecipeRow (&rows)[N]) {
    codec::BonusRewardTable t;
    for (const RecipeRow& r : rows) codec::bonus_table_add(t, r.item, r.count, r.weight);
    return t;
}
}  // namespace

RC627_TEST(bonus_draw) {
    // the draw of the 580 lottery handler (0x5F7B40): r = random % last sum, first row with r < sum
    static const uint16_t sums[] = {10, 10, 30, 100};  // weights 10, 0, 20, 70
    CHECK(codec::bonus_draw_index(sums, 4, 0) == 0 && codec::bonus_draw_index(sums, 4, 9) == 0);
    CHECK(codec::bonus_draw_index(sums, 4, 10) == 2 && codec::bonus_draw_index(sums, 4, 29) == 2);  // weight 0: never
    CHECK(codec::bonus_draw_index(sums, 4, 30) == 3 && codec::bonus_draw_index(sums, 4, 99) == 3);
    CHECK(codec::bonus_draw_index(sums, 4, 100) == 0 && codec::bonus_draw_index(sums, 4, 0xFFFFFFFFu) == 3);  // % 100 = 95
    static const uint16_t zero[] = {0, 0};
    CHECK(codec::bonus_draw_index(zero, 2, 5) == -1 && codec::bonus_draw_index(sums, 0, 5) == -1);

    const codec::BonusRewardTable silver = table_of(kSilver6616), gold = table_of(kGold6615);
    CHECK(silver.rewards.size() == 26 && silver.below.size() == 26 && silver.below.back() == 1000);
    CHECK(gold.rewards.size() == 28 && gold.below.size() == 28 && gold.below.back() == 1000);
    for (const codec::BonusRewardTable* t : {&silver, &gold}) {
        // every row is drawn exactly `weight` times over one period, in table order
        std::vector<unsigned> hits(t->rewards.size());
        size_t previous = 0;
        for (uint32_t r = 0; r < 1000; r++) {
            const int i = codec::bonus_draw_index(t->below.data(), t->below.size(), r);
            CHECK(i >= 0 && (size_t)i >= previous);
            if (i < 0) break;
            previous = (size_t)i;
            hits[(size_t)i]++;
        }
        const RecipeRow* rows = t == &silver ? kSilver6616 : kGold6615;
        unsigned item_weight = 0, rain_weight = 0;
        for (size_t i = 0; i < hits.size(); i++) {
            CHECK(hits[i] == rows[i].weight);
            (rows[i].item ? item_weight : rain_weight) += hits[i];
        }
        CHECK(item_weight == (t == &silver ? 510u : 540u) && rain_weight == (t == &silver ? 490u : 460u));
    }
    // boundaries between the item rows and the rain rows, and both ends
    codec::BonusReward r;
    CHECK(codec::bonus_draw(silver, 0, r) && r.item == 14670 && r.count == 1);
    CHECK(codec::bonus_draw(silver, 509, r) && r.item == 5672 && r.count == 1);          // the last item row
    CHECK(codec::bonus_draw(silver, 510, r) && r.item == 0 && r.count == 100);           // the first rain row
    CHECK(codec::bonus_draw(silver, 998, r) && r.item == 0 && r.count == 100000);
    CHECK(codec::bonus_draw(silver, 999, r) && r.item == 0 && r.count == 1000000);
    CHECK(codec::bonus_draw(silver, 1000, r) && r.item == 14670);                        // modulo the last sum
    CHECK(codec::bonus_draw(gold, 120, r) && r.item == 19326 && r.count == 5);
    CHECK(codec::bonus_draw(gold, 539, r) && r.item == 5289 && r.count == 6);
    CHECK(codec::bonus_draw(gold, 540, r) && r.item == 0 && r.count == 600);
    CHECK(codec::bonus_draw(gold, 999, r) && r.item == 0 && r.count == 6000000);
    // the ranges of the dialog's text: rain 100..1,000,000 / 600..6,000,000
    for (const RecipeRow& row : kSilver6616) CHECK(row.item != 0 || (row.count >= 100 && row.count <= 1000000));
    for (const RecipeRow& row : kGold6615) CHECK(row.item != 0 || (row.count >= 600 && row.count <= 6000000));

    // damaged tables draw nothing
    codec::BonusRewardTable bad;
    CHECK(!codec::bonus_draw(bad, 1, r));
    bad = silver;
    bad.below.pop_back();
    CHECK(!codec::bonus_draw(bad, 1, r));
    bad = codec::BonusRewardTable();
    codec::bonus_table_add(bad, 1, 1, 0);
    CHECK(!codec::bonus_draw(bad, 1, r));
    // the loader's sums are u16: 40000 + 40000 wraps, as in the server
    bad = codec::BonusRewardTable();
    codec::bonus_table_add(bad, 1, 1, 40000);
    codec::bonus_table_add(bad, 2, 1, 40000);
    CHECK(bad.below[0] == 40000 && bad.below[1] == 80000 - 65536);
}

// ---- the server's recipe map, rebuilt in the test's memory -------------------------------------------------------------
namespace {
struct FakeVector {
    const void* begin;
    const void* end;
    const void* storage_end;
};
struct FakeGroup {
    FakeVector rows, sums;
    uint8_t kind;
    uint8_t pad[3];
};
struct FakeRecipe {
    uint32_t kind, f4;
    FakeVector inputs, outputs, groups;
};
struct FakeNode {
    uint32_t color;
    FakeNode *parent, *left, *right;
    uint32_t key;
    FakeRecipe recipe;
};
static_assert(sizeof(void*) == 4, "the tests are x86, as GameServer.exe");
static_assert(sizeof(FakeGroup) == kBonusGroupSize && offsetof(FakeGroup, sums) == kBonusGroupSums &&
              offsetof(FakeGroup, kind) == 24, "group layout of 0x6C1ED0");
static_assert(sizeof(FakeRecipe) == 44 && offsetof(FakeRecipe, inputs) == kBonusRecipeInputs &&
              offsetof(FakeRecipe, groups) == kBonusRecipeGroups, "recipe layout of 0x6C1ED0 / 0x4842C0");
static_assert(offsetof(FakeNode, left) == kBonusNodeLeft && offsetof(FakeNode, right) == kBonusNodeRight &&
              offsetof(FakeNode, key) == kBonusNodeKey && offsetof(FakeNode, recipe) == kBonusNodeRecipe, "node layout");

struct Pair {
    uint32_t item, count;
};
struct FakeManager {
    uint8_t bytes[kBonusRecipeMap + 16];
    std::deque<FakeNode> nodes;
    std::deque<std::vector<Pair>> pairs;
    std::deque<std::vector<uint16_t>> sums;
    std::deque<std::vector<FakeGroup>> groups;

    FakeManager() { memset(bytes, 0, sizeof(bytes)); }
    FakeNode* header() { return (FakeNode*)(bytes + kBonusRecipeMap); }
    template <class T>
    static FakeVector vec(const std::vector<T>& v) {
        return v.empty() ? FakeVector{nullptr, nullptr, nullptr} : FakeVector{v.data(), v.data() + v.size(), v.data() + v.size()};
    }
    FakeGroup group(uint8_t kind, const std::vector<RecipeRow>& rows) {
        pairs.emplace_back();
        sums.emplace_back();
        uint16_t sum = 0;
        for (const RecipeRow& r : rows) {
            pairs.back().push_back(Pair{r.item, r.count});
            sums.back().push_back(sum = (uint16_t)(sum + r.weight));
        }
        return FakeGroup{vec(pairs.back()), vec(sums.back()), kind, {0, 0, 0}};
    }
    // a recipe as the loader builds it; inserted as an unbalanced binary search tree (the reader does not care)
    FakeNode* add(uint32_t key, uint32_t kind, const std::vector<Pair>& inputs, const std::vector<FakeGroup>& gs) {
        pairs.push_back(inputs);
        groups.push_back(gs);
        nodes.emplace_back();
        FakeNode* n = &nodes.back();
        memset(n, 0, sizeof(*n));
        n->key = key;
        n->recipe.kind = kind;
        n->recipe.inputs = vec(pairs.back());
        n->recipe.groups = vec(groups.back());
        FakeNode** slot = &header()->parent;  // header: parent = root
        FakeNode* parent = header();
        while (*slot) {
            parent = *slot;
            slot = key < parent->key ? &parent->left : &parent->right;
        }
        n->parent = parent;
        *slot = n;
        return n;
    }
};
template <size_t N>
std::vector<RecipeRow> rows_of(const RecipeRow (&rows)[N]) { return std::vector<RecipeRow>(rows, rows + N); }
}  // namespace

RC627_TEST(bonus_recipe_map) {
    codec::BonusRewardTable t;
    BonusRecipeScan scan;
    {   // an empty map
        FakeManager m;
        CHECK(!bonus_recipe_find(m.bytes, codec::kBonusSilverItem, t, scan) && scan.matches == 0 && scan.recipes == 0);
    }
    FakeManager m;
    m.add(5000, 1, {{100, 1}, {101, 1}}, {m.group(3, {{200, 1, 1}})});                          // an ordinary recipe
    m.add(2502, 3, {{19000, 1}}, {m.group(3, {{0, 500, 10}, {300, 1, 10}})});                   // another lottery item
    m.add(6616, 3, {{codec::kBonusSilverItem, 1}}, {m.group(3, rows_of(kSilver6616))});
    m.add(6615, 3, {{codec::kBonusGoldItem, 1}}, {m.group(3, rows_of(kGold6615))});
    m.add(7000, 2, {{codec::kBonusSilverItem, 1}}, {m.group(3, {{1, 1, 1}})});                  // the capsule, wrong kind
    m.add(100, 3, {{codec::kBonusSilverItem, 2}}, {m.group(3, {{1, 1, 1}})});                   // needs two capsules
    m.add(9000, 3, {}, {m.group(3, {{1, 1, 1}})});                                              // no input
    CHECK(bonus_recipe_find(m.bytes, codec::kBonusSilverItem, t, scan));
    CHECK(scan.matches == 1 && scan.key == 6616 && scan.recipes == 7 && scan.groups == 1);
    const codec::BonusRewardTable silver = table_of(kSilver6616);
    CHECK(t.rewards.size() == 26 && t.below == silver.below);
    for (size_t i = 0; i < t.rewards.size() && i < 26; i++)
        CHECK(t.rewards[i].item == kSilver6616[i].item && t.rewards[i].count == kSilver6616[i].count);
    CHECK(bonus_recipe_find(m.bytes, codec::kBonusGoldItem, t, scan) && scan.key == 6615);
    CHECK(t.rewards.size() == 28 && t.below.back() == 1000 && t.rewards[8].item == 19326 && t.rewards[8].count == 5 &&
          t.rewards[27].item == 0 && t.rewards[27].count == 6000000);
    CHECK(!bonus_recipe_find(m.bytes, 12345, t, scan) && scan.matches == 0 && scan.recipes == 7);

    // like the client and the lottery handler: exactly one recipe
    m.add(6617, 3, {{codec::kBonusSilverItem, 1}, {5, 1}}, {m.group(3, {{1, 1, 1}})});
    CHECK(!bonus_recipe_find(m.bytes, codec::kBonusSilverItem, t, scan) && scan.matches == 2);
    CHECK(bonus_recipe_find(m.bytes, codec::kBonusGoldItem, t, scan) && scan.matches == 1);

    {   // more than one output group: the first one is the pool
        FakeManager two;
        two.add(1, 3, {{codec::kBonusGoldItem, 1}}, {two.group(3, {{0, 600, 7}, {5289, 6, 3}}), two.group(4, {{9, 9, 9}})});
        CHECK(bonus_recipe_find(two.bytes, codec::kBonusGoldItem, t, scan) && scan.groups == 2);
        CHECK(t.rewards.size() == 2 && t.rewards[1].item == 5289 && t.rewards[1].count == 6 && t.below[0] == 7 &&
              t.below[1] == 10);
    }
    {   // damaged or useless recipes are refused, not drawn from
        FakeManager bad;
        FakeNode* n = bad.add(1, 3, {{codec::kBonusSilverItem, 1}}, {});
        CHECK(!bonus_recipe_find(bad.bytes, codec::kBonusSilverItem, t, scan) && scan.matches == 1);  // no group
        std::vector<FakeGroup> g = {bad.group(3, {{1, 1, 5}, {2, 1, 5}})};
        n->recipe.groups = FakeManager::vec(g);
        CHECK(bonus_recipe_find(bad.bytes, codec::kBonusSilverItem, t, scan));
        g[0].sums.end = (const uint8_t*)g[0].sums.end - 2;                                            // one sum short
        CHECK(!bonus_recipe_find(bad.bytes, codec::kBonusSilverItem, t, scan));
        g[0] = bad.group(3, {{1, 1, 0}, {2, 1, 0}});                                                  // weights 0
        CHECK(!bonus_recipe_find(bad.bytes, codec::kBonusSilverItem, t, scan));
        g[0] = bad.group(3, {});                                                                      // empty group
        CHECK(!bonus_recipe_find(bad.bytes, codec::kBonusSilverItem, t, scan));
        // a "tree" that leads back to its header does not hang the reader
        FakeManager loop;
        FakeNode* a = loop.add(1, 1, {}, {});
        a->left = loop.header();
        CHECK(!bonus_recipe_find(loop.bytes, codec::kBonusSilverItem, t, scan));
    }
}

RC627_TEST(bonus_bodies) {
    // request 627 writer 0x43E028: u8 cost, u32 inventory, u8 cell, u32 capsule item (19985 = 0x4E11)
    static const uint8_t body[] = {0x01, 0x78, 0x56, 0x34, 0x12, 0x09, 0x11, 0x4E, 0x00, 0x00, 0xEE};
    RayReader reader = {ray_reader_vtable(), body};
    FakeSerializer in = {{}, &reader};
    RayPacket request;
    bonus_request_read(request.p(), &in);
    CHECK(reader.cursor == body + 10);
    const BonusRequest rq = bonus_request_of(request.p());
    CHECK(rq.cost == 1 && rq.inventory == 0x12345678 && rq.cell == 9 && rq.item == codec::kBonusSilverItem);
    CHECK(request.u8(20) == 1 && request.u32(24) == 0x12345678 && request.u8(28) == 9 && request.u32(32) == 19985);

    FakeWriter w = {g_vt};
    FakeSerializer out = {{}, &w};
    // reply 627 reader 0x43E103: u8, u32, u8, u32, u32
    RayPacket reply;
    bonus_reply_fill(reply.p(), 0, 0x12345678, 9, 0, 5000);
    reset();
    bonus_reply_write(reply.p(), &out);
    static const uint8_t reply_wire[] = {0x00, 0x78, 0x56, 0x34, 0x12, 0x09, 0, 0, 0, 0, 0x88, 0x13, 0, 0};
    static const int reply_widths[] = {1, 4, 1, 4, 4};
    CHECK(g_bytes.size() == sizeof(reply_wire) && memcmp(g_bytes.data(), reply_wire, sizeof(reply_wire)) == 0);
    CHECK(g_widths.size() == 5 && memcmp(g_widths.data(), reply_widths, sizeof(reply_widths)) == 0);
    // an item reward: item 19326 (0x4B7E) x 5
    bonus_reply_fill(reply.p(), 0, 0x12345678, 9, 19326, 5);
    reset();
    bonus_reply_write(reply.p(), &out);
    static const uint8_t item_wire[] = {0x00, 0x78, 0x56, 0x34, 0x12, 0x09, 0x7E, 0x4B, 0, 0, 0x05, 0, 0, 0};
    CHECK(g_bytes.size() == sizeof(item_wire) && memcmp(g_bytes.data(), item_wire, sizeof(item_wire)) == 0);

    // points 627 reader 0x43088B: u8, u8, (u16, u16), u16, u8 = 9 bytes
    RayPacket point;
    bonus_point_fill(point.p(), 7, 1, codec::BonusStamp{0x1234, 0x5678}, kBonusModeSilent);
    reset();
    bonus_point_write(point.p(), &out);
    static const uint8_t point_wire[] = {0x07, 0x01, 0x34, 0x12, 0x78, 0x56, 0xB0, 0x04, 0x02};  // 1200 = 0x04B0
    static const int point_widths[] = {1, 1, 2, 2, 2, 1};
    CHECK(g_bytes.size() == 9 && memcmp(g_bytes.data(), point_wire, 9) == 0);
    CHECK(g_widths.size() == 6 && memcmp(g_widths.data(), point_widths, sizeof(point_widths)) == 0);
    // the client stores the 4-byte time as one dword at +24: date low, time high
    CHECK(point.u32(24) == 0x56781234);
    static_assert(kBonusRequestSize >= 36 && kBonusReplySize >= 40 && kBonusPointSize >= 31, "object sizes");
}

namespace {
struct BonusEnv {
    bool has_state = true, pays = true, has_table = true, own = true;
    uint8_t give_result = codec::kBonusOk;
    codec::BonusState st;
    codec::BonusRewardTable pool = table_of(kSilver6616);
    uint32_t random_value = 0;
    std::vector<const char*> calls;  // order of the side effects
    int released = 0, replies = 0, point_packets = 0, stored = 0, paid = 0, given = 0, reloads = 0;
    uint8_t reply_result = 0xFF;
    uint32_t reply_item = 0xFFFFFFFF, reply_count = 0xFFFFFFFF, paid_rain = 0, reload_inventory = 0, table_capsule = 0;
    BonusRequest reply_rq = {}, give_rq = {};
    codec::BonusReward give_reward = {};
    codec::BonusState stored_state, sent_state;
    bool state(void*, codec::BonusState& s) { s = st; return has_state; }
    int32_t today() { return 20261125; }
    const codec::BonusRewardTable* table(uint32_t capsule) { table_capsule = capsule; return has_table ? &pool : nullptr; }
    uint32_t random() { return random_value; }
    bool pay(void*, uint32_t rain) { calls.push_back("pay"); paid++; paid_rain = rain; return pays; }
    bool own_inventory(void*, uint32_t) { return own; }
    uint8_t give(void*, const BonusRequest& rq, const codec::BonusReward& r) {
        calls.push_back("give"); given++; give_rq = rq; give_reward = r; return give_result;
    }
    void reload(void*, uint32_t inventory) { calls.push_back("reload"); reloads++; reload_inventory = inventory; }
    void store(void*, const codec::BonusState& s) { calls.push_back("store"); stored++; stored_state = s; }
    void reply(void*, uint8_t result, const BonusRequest& rq, uint32_t item, uint32_t count) {
        calls.push_back("reply"); replies++; reply_result = result; reply_rq = rq; reply_item = item; reply_count = count;
    }
    void points(void*, const codec::BonusState& s) { calls.push_back("points"); point_packets++; sent_state = s; }
    void release(void*) { released++; }
    bool order(std::initializer_list<const char*> expected) const {
        if (calls.size() != expected.size()) return false;
        size_t i = 0;
        for (const char* e : expected)
            if (strcmp(calls[i++], e) != 0) return false;
        return true;
    }
};
RayPacket bonus_request(uint8_t cost, uint32_t item) {
    RayPacket p;
    p.u8(20) = cost;
    p.u32(24) = 111;
    p.u8(28) = 4;
    p.u32(32) = item;
    return p;
}
}  // namespace

// The client's dialog waits for PrBonusCapsule: every path answers exactly once and releases the request once.
RC627_TEST(bonus_request_paths) {
    int conn = 0;
    {   // silver, rain row: paid, points taken and stored, answered with the rain, points sent
        BonusEnv env;
        env.st.points = 3;
        env.st.day_key = 20261125;
        env.random_value = 900;  // the 5000 rain row: 900..949
        RayPacket rq = bonus_request(1, codec::kBonusSilverItem);
        const BonusOutcome o = bonus_handle_request(env, &conn, rq.p());
        CHECK(o.result == 0 && o.reward.item == 0 && o.reward.count == 5000);
        CHECK(env.released == 1 && env.replies == 1 && env.reply_result == 0 && env.reply_item == 0 && env.reply_count == 5000);
        CHECK(env.reply_rq.inventory == 111 && env.reply_rq.cell == 4 && env.table_capsule == codec::kBonusSilverItem);
        CHECK(env.paid == 1 && env.paid_rain == 5000 && env.stored == 1 && env.stored_state.points == 2);
        CHECK(env.point_packets == 1 && env.sent_state.points == 2 && env.given == 0 && env.reloads == 0);
        CHECK(env.order({"pay", "store", "reply", "points"}));
    }
    {   // silver, item row: given into the client's cell, inventory reloaded BEFORE the answer, points taken after
        BonusEnv env;
        env.st.points = 1;
        env.st.day_key = 20261125;
        env.random_value = 125;  // 14670: 0..39, 14671: ..79, 14672: ..119, 19326: 120..139
        RayPacket rq = bonus_request(1, codec::kBonusSilverItem);
        const BonusOutcome o = bonus_handle_request(env, &conn, rq.p());
        CHECK(o.result == 0 && o.reward.item == 19326 && o.reward.count == 1);
        CHECK(env.given == 1 && env.give_rq.inventory == 111 && env.give_rq.cell == 4 && env.give_reward.item == 19326 &&
              env.give_reward.count == 1);
        CHECK(env.reloads == 1 && env.reload_inventory == 111 && env.paid == 0);
        CHECK(env.replies == 1 && env.reply_result == 0 && env.reply_item == 19326 && env.reply_count == 1);
        CHECK(env.stored == 1 && env.stored_state.points == 0 && env.sent_state.points == 0 && env.released == 1);
        CHECK(env.order({"give", "store", "reload", "reply", "points"}));
    }
    {   // gold with 5 points, an item with a quantity
        BonusEnv env;
        env.pool = table_of(kGold6615);
        env.st.points = 5;
        env.st.day_key = 20261125;
        env.random_value = 500;  // 5289 x 6: 480..539
        RayPacket rq = bonus_request(5, codec::kBonusGoldItem);
        const BonusOutcome o = bonus_handle_request(env, &conn, rq.p());
        CHECK(o.result == 0 && env.table_capsule == codec::kBonusGoldItem);
        CHECK(env.give_reward.item == 5289 && env.give_reward.count == 6 && env.reply_item == 5289 && env.reply_count == 6);
        CHECK(env.stored_state.points == 0 && env.released == 1 && env.replies == 1);
    }
    {   // gold, rain
        BonusEnv env;
        env.pool = table_of(kGold6615);
        env.st.points = 7;
        env.st.day_key = 20261125;
        env.random_value = 999;
        RayPacket rq = bonus_request(5, codec::kBonusGoldItem);
        CHECK(bonus_handle_request(env, &conn, rq.p()).result == 0);
        CHECK(env.paid_rain == 6000000 && env.reply_item == 0 && env.reply_count == 6000000 && env.stored_state.points == 2);
    }
    {   // no room in the inventory: result 2, the points stay, nothing is reloaded
        BonusEnv env;
        env.st.points = 3;
        env.st.day_key = 20261125;
        env.random_value = 0;
        env.give_result = codec::kBonusInventoryFull;
        RayPacket rq = bonus_request(1, codec::kBonusSilverItem);
        const BonusOutcome o = bonus_handle_request(env, &conn, rq.p());
        CHECK(o.result == 2 && env.reply_result == 2 && env.reply_item == 0 && env.reply_count == 0);
        CHECK(env.given == 1 && env.stored == 0 && env.reloads == 0 && env.point_packets == 0 && env.released == 1 &&
              env.replies == 1);
    }
    {   // the database does not answer: result 1, the points stay
        BonusEnv env;
        env.st.points = 3;
        env.st.day_key = 20261125;
        env.give_result = codec::kBonusError;
        RayPacket rq = bonus_request(1, codec::kBonusSilverItem);
        CHECK(bonus_handle_request(env, &conn, rq.p()).result == 1);
        CHECK(env.reply_result == 1 && env.stored == 0 && env.reloads == 0 && env.released == 1 && env.replies == 1);
    }
    {   // an item for an inventory that is not the racer's current one: nothing is given
        BonusEnv env;
        env.st.points = 3;
        env.st.day_key = 20261125;
        env.own = false;
        RayPacket rq = bonus_request(1, codec::kBonusSilverItem);
        CHECK(bonus_handle_request(env, &conn, rq.p()).result == 1);
        CHECK(env.given == 0 && env.stored == 0 && env.replies == 1 && env.reply_result == 1 && env.released == 1);
        // rain does not need the inventory
        BonusEnv rain;
        rain.st.points = 3;
        rain.st.day_key = 20261125;
        rain.own = false;
        rain.random_value = 510;
        RayPacket rq2 = bonus_request(1, codec::kBonusSilverItem);
        CHECK(bonus_handle_request(rain, &conn, rq2.p()).result == 0 && rain.paid_rain == 100);
    }
    {   // no recipe for the capsule: result 1, the points stay
        BonusEnv env;
        env.st.points = 3;
        env.st.day_key = 20261125;
        env.has_table = false;
        RayPacket rq = bonus_request(1, codec::kBonusSilverItem);
        CHECK(bonus_handle_request(env, &conn, rq.p()).result == 1);
        CHECK(env.paid == 0 && env.given == 0 && env.stored == 0 && env.replies == 1 && env.released == 1);
        BonusEnv zero;  // a row with quantity 0 is a data error, not a reward
        zero.st.points = 3;
        zero.st.day_key = 20261125;
        zero.pool = codec::BonusRewardTable();
        codec::bonus_table_add(zero.pool, 0, 0, 10);
        RayPacket rq2 = bonus_request(1, codec::kBonusSilverItem);
        CHECK(bonus_handle_request(zero, &conn, rq2.p()).result == 1 && zero.paid == 0 && zero.stored == 0);
    }
    {   // not enough points: result 1, nothing drawn, paid or stored
        BonusEnv env;
        env.st.points = 0;
        env.st.day_key = 20261125;
        RayPacket rq = bonus_request(1, codec::kBonusSilverItem);
        CHECK(bonus_handle_request(env, &conn, rq.p()).result == 1);
        CHECK(env.released == 1 && env.replies == 1 && env.reply_result == 1 && env.reply_count == 0);
        CHECK(env.paid == 0 && env.given == 0 && env.stored == 0 && env.point_packets == 0 && env.table_capsule == 0);
    }
    {   // points of the day before 04:00 are gone
        BonusEnv env;
        env.st.points = 9;
        env.st.day_key = 20261124;
        RayPacket rq = bonus_request(1, codec::kBonusSilverItem);
        CHECK(bonus_handle_request(env, &conn, rq.p()).result == 1 && env.paid == 0 && env.given == 0 && env.stored == 0);
    }
    {   // the server refuses the payment: the points stay
        BonusEnv env;
        env.st.points = 3;
        env.st.day_key = 20261125;
        env.random_value = 600;
        env.pays = false;
        RayPacket rq = bonus_request(1, codec::kBonusSilverItem);
        CHECK(bonus_handle_request(env, &conn, rq.p()).result == 1);
        CHECK(env.released == 1 && env.replies == 1 && env.reply_result == 1 && env.stored == 0 && env.paid == 1);
    }
    {   // no state (no character / not entered)
        BonusEnv env;
        env.has_state = false;
        RayPacket rq = bonus_request(1, codec::kBonusSilverItem);
        CHECK(bonus_handle_request(env, &conn, rq.p()).result == 1);
        CHECK(env.released == 1 && env.replies == 1 && env.reply_result == 1 && env.paid == 0);
    }
    {   // nonsense request
        BonusEnv env;
        env.st.points = 10;
        env.st.day_key = 20261125;
        RayPacket rq = bonus_request(200, 1);
        CHECK(bonus_handle_request(env, &conn, rq.p()).result == 1);
        CHECK(env.released == 1 && env.replies == 1 && env.paid == 0 && env.given == 0 && env.stored == 0);
    }
}

namespace {
bool exe_has(uint32_t va, const std::vector<uint8_t>& bytes) {
    std::vector<uint8_t> b;
    return rc627_test_exe_bytes(va, bytes.size(), b) && b == bytes;
}
}  // namespace

RC627_TEST(bonus_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, bonus EXE byte test skipped\n"); return; }
    std::vector<uint8_t> b;
    CHECK(ray_site_in_exe(kBonusMoney) && ray_site_in_exe(kBonusMoneyRet));
    // a caller (0x5B7CC0, MoneyType 15): push 0 / push connection / push delta / push 0Fh / lea ecx,[conn+0AE0h] / call
    //   -> thiscall(ecx = connection + 0xAE0, type, delta, connection, flush), four stack arguments (retn 10h above)
    // found by its unique tail: 6A 0F (push 0Fh) ... 81 C1 E0 0A 00 00 (add ecx,0AE0h) E8 rel32 -> 0x533B80
    CHECK(rc627_test_exe_bytes(0x5B7CC0, 0x1200, b));
    int calls = 0;
    for (size_t i = 0; i + 11 <= b.size(); i++) {
        if (b[i] == 0x81 && b[i + 1] == 0xC1 && b[i + 2] == 0xE0 && b[i + 3] == 0x0A && b[i + 4] == 0 && b[i + 5] == 0 &&
            b[i + 6] == 0xE8) {
            int32_t rel;
            memcpy(&rel, &b[i + 7], 4);
            if (0x5B7CC0 + (int32_t)i + 11 + rel == (int32_t)kBonusMoney.addr) calls++;
        }
    }
    CHECK(calls >= 1);
    // the function reads its first stack argument as a byte (MoneyType) and compares it with 4
    static const uint8_t type_read[] = {0x0F, 0xB6, 0x4D, 0x08, 0x83, 0xF9, 0x04};
    CHECK(rc627_test_exe_bytes(0x533B98, sizeof(type_read), b) && memcmp(b.data(), type_read, sizeof(type_read)) == 0);

    // [GS.invReload] 0x55E950: thiscall(ecx = connection, inventory** out, u32 inventory idx) retn 8.
    // Callee: prologue, `mov [ebp-78h], ecx` (this), epilogue `mov esp,ebp / pop ebp / retn 8`.
    CHECK(ray_site_in_exe(kInventoryReload) && ray_site_in_exe(kInventoryReloadRet));
    CHECK(exe_has(0x55EB52, {0xC2, 0x08, 0x00}));
    // Caller (the 580 lottery handler, after its SetItemTransform): two pushes - the inventory idx of the request
    // (packet +14h) first, then the address of the out pointer - ecx = the connection, and a call whose rel32 lands on
    // 0x55E950. No `add esp` follows (the callee pops): the next instruction stores eax.
    CHECK(ray_site_in_exe(kBonusReloadCaller));
    CHECK(kBonusReloadCaller.len == 22 && kBonusReloadCaller.bytes[17] == 0xE8);
    int32_t rel;
    memcpy(&rel, kBonusReloadCaller.bytes + 18, 4);
    CHECK((uint32_t)(kBonusReloadCaller.addr + 22 + rel) == (uint32_t)kInventoryReload.addr);
    CHECK(exe_has(0x5FAC01, {0x89, 0x85}));  // mov [ebp+...], eax
    // the connection's current inventory idx is the u32 at +0xAE4 (item use handler: mov edx,[ecx+0AE4h])
    CHECK(exe_has(0x58767C, {0x8B, 0x91, 0xE4, 0x0A, 0x00, 0x00}));

    // the recipe map the reward pool is read from (wire_bonus.h): every offset the reader uses is an instruction of
    // the server's own search 0x4842C0, lottery handler 0x5F7C50 or loader 0x6C1ED0
    CHECK(ray_site_in_exe(kBonusRecipeManager) && ray_site_in_exe(kBonusRecipeMapFirst) &&
          ray_site_in_exe(kBonusRecipeMapHeader) && ray_site_in_exe(kBonusRecipeNodeValue) &&
          ray_site_in_exe(kBonusRecipeInputList) && ray_site_in_exe(kBonusRecipeInputItem) &&
          ray_site_in_exe(kBonusRecipeGroupList) && ray_site_in_exe(kBonusRecipeGroupSize) &&
          ray_site_in_exe(kBonusRecipeGroupSums) && ray_site_in_exe(kBonusRecipeLoaderMap));
    uint32_t manager;
    memcpy(&manager, kBonusRecipeManager.bytes + 1, 4);
    CHECK(manager == kBonusItemManager);
    CHECK(kBonusRecipeMapHeader.bytes[2] == kBonusRecipeMap && kBonusRecipeLoaderMap.bytes[2] == kBonusRecipeMap);
    CHECK(kBonusRecipeMapFirst.bytes[2] == kBonusRecipeMap + kBonusNodeLeft);     // header.left = first node
    CHECK(kBonusRecipeNodeValue.bytes[2] == kBonusNodeRecipe && kBonusRecipeInputList.bytes[2] == kBonusRecipeInputs);
    CHECK(kBonusRecipeGroupList.bytes[2] == kBonusRecipeGroups && kBonusRecipeGroupSize.bytes[2] == kBonusGroupSize &&
          kBonusRecipeGroupSums.bytes[2] == kBonusGroupSums);
    // the mov ecx, 9649A8h is followed at once by the call of the search 0x4842C0, which is thiscall with five stack
    // arguments (retn 14h): kind, inputs, out, flag, 0
    CHECK(exe_has(0x5F8079, {0xE8, 0x42, 0xC2, 0xE8, 0xFF}) && 0x5F8079 + 5 + (int32_t)0xFFE8C242 == 0x4842C0);
    CHECK(exe_has(0x484464, {0x8B, 0xE5, 0x5D, 0xC2, 0x14, 0x00}));
    // and the kind pushed for a lottery (capsule) recipe is 3: push 3 right before the mov ecx
    CHECK(exe_has(0x5F8072, {0x6A, 0x03}));
    // the draw 0x5F7B40 is cdecl(random, sums*): plain ret; it divides by the u16 before the vector's end
    // (movzx ecx, word [edx-2] ... div ecx)
    CHECK(exe_has(0x5F7BDB, {0x8B, 0xE5, 0x5D, 0xC3}));
    CHECK(exe_has(0x5F7B88, {0x0F, 0xB7, 0x4A, 0xFE, 0x8B, 0x45, 0x08, 0x33, 0xD2, 0xF7, 0xF1}));
    // the loader: ProcessKind (row +36) below 3 is an input, from 3 on an output: cmp eax,3 / jge
    CHECK(exe_has(0x6C213A, {0x83, 0xF8, 0x03, 0x7D}));
}
