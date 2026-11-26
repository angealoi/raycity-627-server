// Area "questauto": the QqReward normaliser that accepts autoComplete = 1 and the balance rule
// (src\codec\questauto_codec.h), the four packet bodies and the logic of the two handlers and of the reward gate
// (src\gs\wire_questauto.h), and the conventions of the server functions the area calls (original EXE bytes).
#include "../src/gs/hook_table_questauto.h"
#include "../src/gs/hook_table_wire.h"
#include "../src/gs/wire_questauto.h"
#include "../src/gs/wire_reg.h"
#include "gs_tests_ray.h"

using namespace rc627::gs;
using namespace rc627;

RC627_TEST(questauto_opcodes) {
    CHECK(class_opcode("PqQuestAutoCompletePointAdd") == kOpPqQuestAutoCompletePointAdd);
    CHECK(class_opcode("PcQuestAutoCompletePoint") == kOpPcQuestAutoCompletePoint);
    CHECK(class_opcode("QqTalkNpcAutoComplete") == kOpQqTalkNpcAutoComplete);
    CHECK(class_opcode("QrTalkNpcAutoComplete") == kOpQrTalkNpcAutoComplete);
    CHECK(class_opcode("QqReward") == 0x0DCB0327);
}

namespace {
std::vector<uint8_t> reward_body(uint32_t options, int flag) {
    std::vector<uint8_t> body = seq(16, 1);  // quest, next quest, selection, u32
    u32le(body, options);
    for (uint32_t i = 0; i < options; i++) body.push_back((uint8_t)(0x30 + i));
    if (flag >= 0) body.push_back((uint8_t)flag);
    return body;
}
}  // namespace

RC627_TEST(questauto_reward_normalizer) {
    // autoComplete = 0: exactly what normalize_quest_reward gives
    std::vector<uint8_t> plain = reward_body(2, 0);
    codec::Result a = codec::normalize_quest_reward_auto(plain.data(), plain.size());
    codec::Result old = codec::normalize_quest_reward(plain.data(), plain.size());
    CHECK(a.status == codec::Status::Ok && old.status == codec::Status::Ok && a.out == old.out);
    CHECK(a.out.size() == plain.size() - 1 && !codec::quest_reward_is_auto(plain.data(), plain.size()));
    // autoComplete = 1: the old normaliser refuses (the request used to be dropped: N07), the new one accepts and
    // gives the same 580 body
    std::vector<uint8_t> autoc = reward_body(2, 1);
    CHECK(codec::normalize_quest_reward(autoc.data(), autoc.size()).status == codec::Status::Unsupported);
    codec::Result b = codec::normalize_quest_reward_auto(autoc.data(), autoc.size());
    CHECK(b.status == codec::Status::Ok && b.out == a.out);
    CHECK(codec::quest_reward_is_auto(autoc.data(), autoc.size()));
    // no options
    std::vector<uint8_t> none = reward_body(0, 1);
    CHECK(codec::normalize_quest_reward_auto(none.data(), none.size()).status == codec::Status::Ok &&
          codec::quest_reward_is_auto(none.data(), none.size()));
    // malformed bodies: the same texts as the old normaliser, and never "auto"
    std::vector<uint8_t> shortb = seq(20, 1);
    codec::Result e1 = codec::normalize_quest_reward_auto(shortb.data(), shortb.size());
    CHECK(e1.status == codec::Status::Error &&
          e1.message == codec::normalize_quest_reward(shortb.data(), shortb.size()).message);
    std::vector<uint8_t> miscount = reward_body(2, 1);
    miscount.push_back(1);
    codec::Result e2 = codec::normalize_quest_reward_auto(miscount.data(), miscount.size());
    CHECK(e2.status == codec::Status::Error &&
          e2.message == codec::normalize_quest_reward(miscount.data(), miscount.size()).message);
    CHECK(!codec::quest_reward_is_auto(miscount.data(), miscount.size()) &&
          !codec::quest_reward_is_auto(shortb.data(), shortb.size()));
    std::vector<uint8_t> flag2 = reward_body(1, 2);
    CHECK(codec::normalize_quest_reward_auto(flag2.data(), flag2.size()).status == codec::Status::Error &&
          !codec::quest_reward_is_auto(flag2.data(), flag2.size()));
}

RC627_TEST(questauto_balance_rule) {
    int32_t b = 0;
    CHECK(!codec::quest_auto_add(b, -1) && b == 0);
    CHECK(codec::quest_auto_add(b, codec::kQuestAutoChargePerItem) && b == 5);
    CHECK(codec::quest_auto_add(b, -codec::kQuestAutoCost) && b == 4);
    CHECK(!codec::quest_auto_add(b, -5) && b == 4);
    CHECK(codec::quest_auto_add(b, 20000) && b == codec::kQuestAutoMaxBalance);
    CHECK(codec::quest_auto_add(b, 0x7FFFFFFF) && b == codec::kQuestAutoMaxBalance);
}

RC627_TEST(questauto_bodies) {
    // PqQuestAutoCompletePointAdd, 627 writer 0x43E303: u32, 8 bytes, 8 bytes, u32
    std::vector<uint8_t> body;
    u32le(body, 20001);
    for (int i = 0; i < 8; i++) body.push_back((uint8_t)(0xB0 + i));
    for (int i = 0; i < 8; i++) body.push_back((uint8_t)(0xC0 + i));
    u32le(body, 77);
    body.push_back(0xEE);
    RayReader reader = {ray_reader_vtable(), body.data()};
    FakeSerializer in = {{}, &reader};
    RayPacket add;
    qa_point_add_read(add.p(), &in);
    CHECK(reader.cursor == body.data() + 24);
    CHECK(add.u32(20) == 20001 && add.u8(24) == 0xB0 && add.u8(31) == 0xB7 && add.u8(32) == 0xC0 && add.u8(39) == 0xC7 &&
          add.u32(40) == 77);

    FakeWriter w = {g_vt};
    FakeSerializer out = {{}, &w};
    reset();
    qa_point_add_write(add.p(), &out);
    CHECK(g_bytes.size() == 24 && memcmp(g_bytes.data(), body.data(), 24) == 0);

    // PcQuestAutoCompletePoint, 627 reader 0x4163A3: u8 kind, u32 points
    RayPacket point;
    point.u8(20) = codec::kQuestAutoKindUse;
    point.u32(24) = 4;
    reset();
    qa_point_write(point.p(), &out);
    static const uint8_t point_wire[] = {0x02, 0x04, 0x00, 0x00, 0x00};
    CHECK(g_bytes.size() == 5 && memcmp(g_bytes.data(), point_wire, 5) == 0 && g_widths.size() == 2 && g_widths[0] == 1);

    // QqTalkNpcAutoComplete, 627 writer 0x4677C2: u32, u32
    static const uint8_t talk_body[] = {0x05, 0, 0, 0, 0x39, 0x30, 0, 0};
    RayReader talk_reader = {ray_reader_vtable(), talk_body};
    FakeSerializer talk_in = {{}, &talk_reader};
    RayPacket talk;
    qa_two_u32_read(talk.p(), &talk_in);
    CHECK(talk.u32(20) == 5 && talk.u32(24) == 12345 && talk_reader.cursor == talk_body + 8);

    // QrTalkNpcAutoComplete, 627 reader 0x42A601: 3 strings (u32 length each), 3 object lists (u32 count each), u32, u32
    RayPacket reply;
    reply.u32(20) = 12345;
    reply.u32(24) = 0;
    reset();
    qa_talk_reply_write(reply.p(), &out);
    std::vector<uint8_t> want;
    for (int i = 0; i < 6; i++) u32le(want, 0);
    u32le(want, 12345);
    u32le(want, 0);
    CHECK(g_bytes == want && g_widths.size() == 8);
}

namespace {
struct QaEnv {
    bool has_character = true;
    uint32_t inventory_index = 500, inventory_item = 20001;
    bool defined = true, deletable = true, quest_ok = true, is_charge_item = true;
    int32_t points_now = 0;
    int released = 0, consumed = 0, point_packets = 0, talk_replies = 0, originals = 0, drops = 0;
    uint32_t consumed_index = 0, talk_a = 99, talk_b = 99;
    uint8_t point_kind = 0xFF;
    int32_t point_balance = -1;
    uint8_t* quest_state = nullptr;
    uint8_t state_seen_by_original = 0xFF, state_left_by_original = 2;
    bool selected(void*) { return has_character; }
    bool find_item(void*, uint32_t index, uint32_t* id) {
        if (index != inventory_index) return false;
        *id = inventory_item;
        return true;
    }
    bool known_item(uint32_t) { return defined; }
    bool charge_item(uint32_t) { return is_charge_item; }
    bool consume(void*, uint32_t index) {
        if (!deletable) return false;
        consumed++;
        consumed_index = index;
        return true;
    }
    int32_t add(void*, int32_t delta) {
        codec::quest_auto_add(points_now, delta);
        return points_now;
    }
    int32_t balance(void*) { return points_now; }
    void points(void*, uint8_t kind, int32_t balance) { point_packets++; point_kind = kind; point_balance = balance; }
    bool quest_defined(uint32_t) { return quest_ok; }
    void talk_reply(void*, uint32_t a, uint32_t b) { talk_replies++; talk_a = a; talk_b = b; }
    void release(void*) { released++; }
    int original() {
        originals++;
        state_seen_by_original = *quest_state;
        *quest_state = state_left_by_original;
        return 7;
    }
    void drop() { drops++; }
};
RayPacket add_request(uint32_t item, uint32_t b_low, uint32_t c_low, uint32_t c_high = 0) {
    RayPacket p;
    p.u32(20) = item;
    p.u32(24) = b_low;
    p.u32(32) = c_low;
    p.u32(36) = c_high;
    return p;
}
}  // namespace

RC627_TEST(questauto_charge_paths) {
    int conn = 0;
    {   // the item is found by c (record +0): deleted, +5, kind 1
        QaEnv env;
        RayPacket rq = add_request(20001, 0, 500);
        CHECK(qa_handle_point_add(env, &conn, rq.p()) == kQaCharged);
        CHECK(env.released == 1 && env.consumed == 1 && env.consumed_index == 500);
        CHECK(env.point_packets == 1 && env.point_kind == codec::kQuestAutoKindCharge && env.point_balance == 5);
    }
    {   // found by b when c is not an item of the inventory
        QaEnv env;
        RayPacket rq = add_request(20001, 500, 9);
        CHECK(qa_handle_point_add(env, &conn, rq.p()) == kQaCharged && env.consumed_index == 500 && env.released == 1);
    }
    {   // an index above 32 bits cannot be looked up
        QaEnv env;
        RayPacket rq = add_request(20001, 0, 500, 1);
        CHECK(qa_handle_point_add(env, &conn, rq.p()) == kQaNoSuchItem);
        CHECK(env.consumed == 0 && env.point_kind == codec::kQuestAutoKindSync && env.point_balance == 0 && env.released == 1);
    }
    {   // the request names another item id than the inventory record has
        QaEnv env;
        RayPacket rq = add_request(20002, 0, 500);
        CHECK(qa_handle_point_add(env, &conn, rq.p()) == kQaItemMismatch && env.consumed == 0 && env.released == 1);
        CHECK(env.point_packets == 1 && env.point_kind == codec::kQuestAutoKindSync);
    }
    {   // no definition / delete refused
        QaEnv env;
        env.defined = false;
        RayPacket rq = add_request(20001, 0, 500);
        CHECK(qa_handle_point_add(env, &conn, rq.p()) == kQaUnknownItem && env.consumed == 0 && env.released == 1);
        QaEnv env2;
        env2.deletable = false;
        RayPacket rq2 = add_request(20001, 0, 500);
        CHECK(qa_handle_point_add(env2, &conn, rq2.p()) == kQaNotConsumed && env2.points_now == 0 && env2.released == 1);
    }
    {   // an item with a definition that is not the charge item: kept, the balance is sent as it is
        QaEnv env;
        env.is_charge_item = false;
        env.points_now = 7;
        RayPacket rq = add_request(20001, 0, 500);
        CHECK(qa_handle_point_add(env, &conn, rq.p()) == kQaNotChargeItem && env.consumed == 0 && env.released == 1);
        CHECK(env.point_packets == 1 && env.point_kind == codec::kQuestAutoKindSync && env.point_balance == 7);
        // the rule itself: category 1 and value 13 (client 0x7F5525); 99 in the same category is the upgrade ticket
        CHECK(qa_is_charge_item(1, 13) && !qa_is_charge_item(1, 99) && !qa_is_charge_item(115, 0));
        CHECK(!qa_is_charge_item(13, 1) && !qa_is_charge_item(1, 0) && !qa_is_charge_item(18, 13));
    }
    {   // no character: consumed without an answer
        QaEnv env;
        env.has_character = false;
        RayPacket rq = add_request(20001, 0, 500);
        CHECK(qa_handle_point_add(env, &conn, rq.p()) == kQaNoCharacter && env.released == 1 && env.point_packets == 0);
    }
    {   // the balance stops at the limit
        QaEnv env;
        env.points_now = codec::kQuestAutoMaxBalance - 2;
        RayPacket rq = add_request(0, 0, 500);  // item id 0 in the request: not compared
        CHECK(qa_handle_point_add(env, &conn, rq.p()) == kQaCharged && env.point_balance == codec::kQuestAutoMaxBalance);
    }
}

RC627_TEST(questauto_talk_paths) {
    int conn = 0;
    RayPacket rq;
    rq.u32(20) = 5;
    rq.u32(24) = 12345;
    {   // defined quest and a point: a = the quest, b = 0 (b comes back as QqReward's next quest id: never invented)
        QaEnv env;
        env.points_now = 1;
        CHECK(qa_handle_talk(env, &conn, rq.p()));
        CHECK(env.released == 1 && env.talk_replies == 1 && env.talk_a == 12345 && env.talk_b == 0 && env.point_packets == 0);
    }
    {   // no points
        QaEnv env;
        CHECK(!qa_handle_talk(env, &conn, rq.p()));
        CHECK(env.released == 1 && env.talk_replies == 1 && env.talk_a == 0 && env.talk_b == 0);
        CHECK(env.point_packets == 1 && env.point_kind == codec::kQuestAutoKindSync && env.point_balance == 0);
    }
    {   // unknown quest
        QaEnv env;
        env.points_now = 3;
        env.quest_ok = false;
        CHECK(!qa_handle_talk(env, &conn, rq.p()) && env.talk_a == 0 && env.released == 1);
    }
    {   // no character
        QaEnv env;
        env.has_character = false;
        CHECK(!qa_handle_talk(env, &conn, rq.p()) && env.released == 1 && env.talk_replies == 0);
    }
}

RC627_TEST(questauto_reward_gate) {
    int conn = 0, result = -1;
    {   // objectives open (state 0): the 580 handler sees state 1, pays (state 2), one point is taken, kind 2
        QaEnv env;
        env.points_now = 3;
        uint8_t state = 0;
        env.quest_state = &state;
        CHECK(qa_gate_reward(env, &conn, &state, &result) == kQaRewardPaid);
        CHECK(env.originals == 1 && env.state_seen_by_original == 1 && state == 2 && result == 7 && env.drops == 0);
        CHECK(env.points_now == 2 && env.point_kind == codec::kQuestAutoKindUse && env.point_balance == 2);
    }
    {   // objectives already done (state 1): same
        QaEnv env;
        env.points_now = 1;
        uint8_t state = 1;
        env.quest_state = &state;
        CHECK(qa_gate_reward(env, &conn, &state, &result) == kQaRewardPaid && env.points_now == 0 && state == 2);
    }
    {   // no points: the request is dropped (released without the 580 handler), the quest is untouched
        QaEnv env;
        uint8_t state = 0;
        env.quest_state = &state;
        CHECK(qa_gate_reward(env, &conn, &state, &result) == kQaRewardNoPoints);
        CHECK(env.originals == 0 && env.drops == 1 && state == 0 && result == 0);
        CHECK(env.point_packets == 1 && env.point_kind == codec::kQuestAutoKindSync && env.point_balance == 0);
    }
    {   // the 580 handler did not pay (reward or SetQuestState failed: state stays 1): no point taken, state back to 0
        QaEnv env;
        env.points_now = 2;
        env.state_left_by_original = 1;
        uint8_t state = 0;
        env.quest_state = &state;
        CHECK(qa_gate_reward(env, &conn, &state, &result) == kQaRewardRefused);
        CHECK(env.originals == 1 && state == 0 && env.points_now == 2 && env.point_kind == codec::kQuestAutoKindSync);
    }
    {   // a quest that is already rewarded / abandoned is left to the 580 handler (it answers result 2)
        QaEnv env;
        env.points_now = 2;
        env.state_left_by_original = 3;
        uint8_t state = 3;
        env.quest_state = &state;
        CHECK(qa_gate_reward(env, &conn, &state, &result) == kQaRewardRefused);
        CHECK(env.state_seen_by_original == 3 && state == 3 && env.points_now == 2);
    }
}

// Every function the area calls or detours: prologue, `retn N` (number of stack arguments) and one caller of the
// original that shows what goes into ecx and onto the stack.
RC627_TEST(questauto_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, questauto EXE byte test skipped\n"); return; }
    std::vector<uint8_t> b;
    for (const Site* s : {&kQuestRewardHandler, &kQuestRewardHandlerRet, &kQuestRewardStateCheck, &kQuestDefLookupCall,
                          &kQuestDefLookup, &kQuestDefLookupRet, &kInventoryFind, &kInventoryFindRet, &kInventoryFindCall,
                          &kItemDefinition, &kItemDefinitionRet, &kItemDefinitionArgs, &kItemDelete, &kItemDeleteRet,
                          &kInventoryRemove, &kInventoryRemoveRet, &kQqReward})
        CHECK(ray_site_in_exe(*s));
    // the quest group registers 0x698070 for QqReward:  push 0x698070 / push <type> / mov ecx,0x96CBA0 / call 0x6FABB0
    CHECK(rc627_test_exe_bytes(0x695F30, 0x50, b));
    bool registered = false;
    for (size_t i = 0; i + 5 <= b.size(); i++)
        if (b[i] == 0x68 && b[i + 1] == 0x70 && b[i + 2] == 0x80 && b[i + 3] == 0x69 && b[i + 4] == 0x00) registered = true;
    CHECK(registered);
    // call sites: mov ecx,0x96C8E8 / call 0x6A03B0 ; mov ecx,0x9649A8 / call 0x483610
    int32_t rel;
    memcpy(&rel, kQuestDefLookupCall.bytes + 6, 4);
    CHECK((int32_t)kQuestDefLookupCall.addr + 10 + rel == (int32_t)kQuestDefLookup.addr);
    CHECK(rc627_test_exe_bytes(0x58774C, 5, b) && b[0] == 0xE8);
    memcpy(&rel, b.data() + 1, 4);
    CHECK(0x58774C + 5 + rel == (int32_t)kItemDefinition.addr);
    memcpy(&rel, kInventoryFindCall.bytes + 13, 4);
    CHECK((int32_t)kInventoryFindCall.addr + 17 + rel == (int32_t)kInventoryFind.addr);
    // the inventory index pushed for the lookup is connection +0xAE4:  mov edx,[ecx+0AE4h]
    static const uint8_t inventory[] = {0x8B, 0x91, 0xE4, 0x0A, 0x00, 0x00};
    CHECK(rc627_test_exe_bytes(0x58767C, sizeof(inventory), b) && memcmp(b.data(), inventory, sizeof(inventory)) == 0);
    // delete + remove as the item-use handler does:  push 2 / push high / push low / mov ecx,conn / call 0x55EB60
    static const uint8_t del[] = {0x6A, 0x02, 0x8B, 0x45, 0xAC, 0x50, 0x8B, 0x4D, 0xA8, 0x51, 0x8B, 0x8D, 0xAC, 0xF8, 0xFF, 0xFF, 0xE8};
    CHECK(rc627_test_exe_bytes(0x587C98, sizeof(del), b) && memcmp(b.data(), del, sizeof(del)) == 0);
    CHECK(rc627_test_exe_bytes(0x587CA9, 4, b));
    memcpy(&rel, b.data(), 4);
    CHECK(0x587CA8 + 5 + rel == (int32_t)kItemDelete.addr);
    //   push high / push low / push inventory / push conn / mov ecx,conn / add ecx,0AE0h / call 0x5396C0
    static const uint8_t rem[] = {0x8B, 0x55, 0xAC, 0x52, 0x8B, 0x45, 0xA8, 0x50, 0x8B, 0x8D, 0xB4, 0xF9, 0xFF, 0xFF, 0x51,
                                  0x8B, 0x95, 0xAC, 0xF8, 0xFF, 0xFF, 0x52, 0x8B, 0x8D, 0xAC, 0xF8, 0xFF, 0xFF,
                                  0x81, 0xC1, 0xE0, 0x0A, 0x00, 0x00, 0xE8};
    CHECK(rc627_test_exe_bytes(0x587CC6, sizeof(rem), b) && memcmp(b.data(), rem, sizeof(rem)) == 0);
    CHECK(rc627_test_exe_bytes(0x587CE9, 4, b));
    memcpy(&rel, b.data(), 4);
    CHECK(0x587CE8 + 5 + rel == (int32_t)kInventoryRemove.addr);
}
