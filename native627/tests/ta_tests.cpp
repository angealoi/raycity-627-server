// Unit tests of the agent DLLs' Win32-free parts (no server process, no EXE file):
//   src\codec\traffic_codec.*   byte rules: NPC entry state, DestinationItem tail, decode bounds
//   src\ta\agent_wire.h         the hook bodies of rc627ta / rc627ma / rc627ca on a fake archive
// The hook bodies must produce exactly the bytes the codec states. The real 580 writers and the built DLLs are
// exercised by tests\agent_image_test.cpp; addresses and expected bytes by tools\check_hooks_agents.py.
#include <cstdio>
#include <cstring>
#include <vector>

#include "../src/codec/traffic_codec.h"
#include "../src/gs/wire_skillresult.h"
#include "../src/ma/guild_keys.h"
#include "../src/ma/guild_login.h"
#include "../src/ta/agent_wire.h"

using namespace rc627;
using namespace rc627::codec::traffic;

static int g_fail = 0, g_checks = 0;
#define CHECK(cond)                                                                   \
    do {                                                                              \
        g_checks++;                                                                   \
        if (!(cond)) { g_fail++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

// ---- fake archive: archive+16 -> writer { vtable: slot 7 u8, 8 u16, 9 u32 } ------------------------------------------
static std::vector<uint8_t> g_wire;
static void out(const void* p, size_t n) { g_wire.insert(g_wire.end(), (const uint8_t*)p, (const uint8_t*)p + n); }
static int __fastcall w8(void*, void*, uint32_t v) { out(&v, 1); return 0; }
static int __fastcall w16(void*, void*, uint32_t v) { out(&v, 2); return 0; }
static int __fastcall w32(void*, void*, uint32_t v) { out(&v, 4); return 0; }
static void* g_vt[10] = {0, 0, 0, 0, 0, 0, 0, (void*)w8, (void*)w16, (void*)w32};
struct FakeWriter { void** vt; };
struct FakeArchive { void* pad[4]; void* writer; };
static FakeWriter g_writer = {g_vt};
static FakeArchive g_archive = {{}, &g_writer};

// ---- 580 byte builders -----------------------------------------------------------------------------------------------
static void b8(std::vector<uint8_t>& v, uint32_t x) { v.push_back((uint8_t)x); }
static void b16(std::vector<uint8_t>& v, uint32_t x) { v.push_back((uint8_t)x); v.push_back((uint8_t)(x >> 8)); }
static void b32(std::vector<uint8_t>& v, uint32_t x) { b16(v, x); b16(v, x >> 16); }
static void bwstr(std::vector<uint8_t>& v, const wchar_t* s) {
    b32(v, (uint32_t)wcslen(s));
    for (; *s; s++) b16(v, (uint32_t)*s);
}

// One NPC entry in the 580 format; *insert receives the offset of the bar (after the u16 that follows the kind).
static std::vector<uint8_t> npc_entry_580(uint8_t kind, const wchar_t* name, size_t* insert) {
    std::vector<uint8_t> v;
    for (int i = 0; i < 8; i++) b8(v, 0x10u + (uint32_t)i);
    b32(v, 0x08080808);
    b16(v, 0x1212);
    for (int i = 0; i < 6; i++) b32(v, 0x40000000u + (uint32_t)i);
    bwstr(v, name);
    b32(v, 0x40700000);
    b8(v, kind);
    b16(v, 0x5050);
    *insert = v.size();
    b32(v, 0);  // empty job list
    b8(v, 0x64);
    b32(v, 0x68686868);
    for (int i = 0; i < 8; i++) b8(v, 0x70u + (uint32_t)i);
    return v;
}

static std::vector<uint8_t> destination_580(const wchar_t* name, int points, int values) {
    std::vector<uint8_t> v;
    b32(v, 4321);
    for (int i = 0; i < 6; i++) b32(v, 0x3FC00000u + (uint32_t)i);
    bwstr(v, name);
    b8(v, 0x44);
    b16(v, 0x4646);
    b8(v, (uint32_t)points);
    for (int i = 0; i < points * 12; i++) b8(v, 0x80u + (uint32_t)i);
    b32(v, 0x41140000);
    b32(v, (uint32_t)values);
    for (int i = 0; i < values; i++) b32(v, 7u + (uint32_t)i);
    return v;
}

static void test_npc_state() {
    uint8_t s[kNpcStateSize];
    const uint8_t legacy[6] = {0, 0, 1, 0, 255, 0}, zeros[6] = {0, 0, 0, 0, 0, 0};
    for (int kind = 0; kind < 256; kind++) {
        memset(s, 0xEE, sizeof(s));
        npc_state((uint8_t)kind, s);
        CHECK(!memcmp(s, kind >= 1 && kind <= 13 ? legacy : zeros, 6));
    }
}

static void test_npc_entry() {
    for (int kind : {0, 1, 2, 13, 14, 200}) {
        for (const wchar_t* name : {L"", L"npc", L"\xD14C\xC2A4\xD2B8 name"}) {
            size_t bar = 0;
            const std::vector<uint8_t> e580 = npc_entry_580((uint8_t)kind, name, &bar);
            CHECK(npc_insert_offset_580(e580.data(), e580.size()) == bar);
            const std::vector<uint8_t> e627 = npc_entry_to_627(e580.data(), e580.size());
            CHECK(e627.size() == e580.size() + 6);
            CHECK(!memcmp(e627.data(), e580.data(), bar));
            CHECK(!memcmp(e627.data() + bar + 6, e580.data() + bar, e580.size() - bar));
            uint8_t s[kNpcStateSize];
            npc_state((uint8_t)kind, s);
            CHECK(!memcmp(e627.data() + bar, s, 6));

            // the hook body: the six bytes come BEFORE what the original job list writer emits, and only for a client
            unsigned char entry[80];
            memset(entry, 0xEE, sizeof(entry));
            entry[agent::kNpcEntryKind] = (unsigned char)kind;
            void* list = entry + agent::kNpcEntryJobList;
            for (int to_client = 0; to_client < 2; to_client++) {
                g_wire.clear();
                bool converted = !to_client;
                int calls = 0;
                void* result = agent::npc_joblist_write(&g_archive, list, to_client != 0, &converted, [&]() {
                    calls++;
                    out("\xAA\xBB\xCC\xDD", 4);  // stands for the job list
                    return (void*)&g_archive;
                });
                CHECK(result == &g_archive && calls == 1 && converted == (to_client != 0));
                if (to_client) {
                    CHECK(g_wire.size() == 10 && !memcmp(g_wire.data(), s, 6) && !memcmp(g_wire.data() + 6, "\xAA\xBB\xCC\xDD", 4));
                } else {
                    CHECK(g_wire.size() == 4 && !memcmp(g_wire.data(), "\xAA\xBB\xCC\xDD", 4));
                }
            }
        }
    }
    // truncated entries are refused (no out-of-range read)
    size_t bar = 0;
    const std::vector<uint8_t> e580 = npc_entry_580(2, L"npc", &bar);
    for (size_t n = 0; n < bar; n++) {
        CHECK(npc_insert_offset_580(e580.data(), n) == 0);
        CHECK(npc_entry_to_627(e580.data(), n).empty());
    }
    CHECK(npc_insert_offset_580(e580.data(), bar) == bar);
    // a string length that claims more than the buffer holds
    std::vector<uint8_t> bad = e580;
    bad[38] = 0xFF; bad[39] = 0xFF; bad[40] = 0xFF; bad[41] = 0x7F;
    CHECK(npc_insert_offset_580(bad.data(), bad.size()) == 0);
}

static void test_destination() {
    for (int points : {0, 1, 5}) {
        for (int values : {0, 2, 9}) {
            const std::vector<uint8_t> d580 = destination_580(L"guild", points, values);
            CHECK(destination_size_580(d580.data(), d580.size()) == d580.size());
            const std::vector<uint8_t> d627 = destination_to_627(d580.data(), d580.size());
            CHECK(d627.size() == d580.size() + 2 && !memcmp(d627.data(), d580.data(), d580.size()));
            CHECK(d627[d580.size()] == 0 && d627[d580.size() + 1] == 0);
            for (size_t n = 0; n < d580.size(); n++) CHECK(destination_size_580(d580.data(), n) == 0);
            // exactly one item: trailing bytes are refused
            std::vector<uint8_t> longer = d580;
            longer.push_back(0);
            CHECK(destination_size_580(longer.data(), longer.size()) == d580.size());
            CHECK(destination_to_627(longer.data(), longer.size()).empty());
        }
    }
    // the hook body: u16 0 after the original bytes, only for a client and only for the class's own vtable
    const uintptr_t kVtbl = 0x6A7EF4;
    struct Object { uintptr_t vtbl; uint32_t pad[3]; } own = {kVtbl, {}}, derived = {kVtbl + 0x40, {}};
    struct Case { const Object* object; bool to_client, expect; } cases[] = {
        {&own, true, true}, {&own, false, false}, {&derived, true, false}, {&derived, false, false}};
    for (const Case& c : cases) {
        g_wire.clear();
        bool converted = !c.expect;
        const int result = agent::destination_write(c.object, &g_archive, c.to_client, kVtbl, &converted, [&]() {
            out("\x01\x02\x03", 3);
            return 77;
        });
        CHECK(result == 77 && converted == c.expect);
        CHECK(g_wire.size() == (c.expect ? 5u : 3u) && !memcmp(g_wire.data(), "\x01\x02\x03", 3));
        if (c.expect) CHECK(g_wire[3] == 0 && g_wire[4] == 0);
    }
    CHECK(agent::is_client(&own, kVtbl) && !agent::is_client(&derived, kVtbl) && !agent::is_client(nullptr, kVtbl));
}

static void test_bounds() {
    // G08: record byte b selects slot (b & 0x7F) - 1; the 580 object has 42 slots
    CHECK(movcar_slot_index(0x01) == 0 && movcar_slot_index(0x2A) == 41 && movcar_slot_index(0xAA) == 41);
    CHECK(movcar_slot_allowed(movcar_slot_index(0x2A)) && !movcar_slot_allowed(movcar_slot_index(0x2B)));
    CHECK(!movcar_slot_allowed(movcar_slot_index(0x7F)) && !movcar_slot_allowed(movcar_slot_index(0xFF)));
    // b = 0x80 / 0x00 would give index -1: the reader treats b == 0 as the end marker and 0x80 wraps to 0xFFFFFFFF
    CHECK(!movcar_slot_allowed(movcar_slot_index(0x80)));
    // G07: dwords +200 .. +704 of the 580 object
    static_assert(kCarRunRoom == (704 - 200) / 4, "OcParamCar run room");
    static_assert(kMovCarSlots == (244 - 76) / 4, "OcParamMovCar slots");
    CHECK(car_run_allowed(125) && !car_run_allowed(126));
}

static void test_ma_guild_login() {
    // rc627ma round 18: the guild state is pushed only by the call that turned "logged in" from 0 to 1
    CHECK(ma::login_notify_due(0, 1));
    CHECK(!ma::login_notify_due(0, 0));  // failed login (PrLoginAgent with an error, connection closed)
    CHECK(!ma::login_notify_due(1, 1));  // job result for a session that already was logged in
    CHECK(!ma::login_notify_due(1, 0));
    CHECK(ma::login_notify_due(0, 0xFF));
    // session fields: bytes 2312 / dwords 581 and 582 of the 580 pseudocode
    static_assert(ma::kSessionLoggedIn == 2312 && ma::kSessionCharacter == 581 * 4 && ma::kSessionGuild == 582 * 4,
                  "MessengerAgent session fields");
}

static void test_ma_guild_keys() {
    // rc627ma round 20: exactly the two keys the MessengerAgent reads are forced; the match is exact (the server's map
    // compares with wcscmp)
    CHECK(ma::forced_content_key(L"hasNewGuild2010") == 1);
    CHECK(ma::forced_content_key(L"hasNewGuild2011") == 2);
    CHECK(ma::forced_content_key(L"hasNewGuild2012") == 0);
    CHECK(ma::forced_content_key(L"hasNewGuild201") == 0);
    CHECK(ma::forced_content_key(L"hasNewGuild20100") == 0);
    CHECK(ma::forced_content_key(L"HasNewGuild2010") == 0);
    CHECK(ma::forced_content_key(L"hasnewguild2011") == 0);
    CHECK(ma::forced_content_key(L" hasNewGuild2010") == 0);
    CHECK(ma::forced_content_key(L"VIPSystem") == 0);  // a key of GetContentRelease the MessengerAgent never reads
    CHECK(ma::forced_content_key(L"") == 0);
    CHECK(ma::forced_content_key(nullptr) == 0);
}

static void test_ma_skill_result() {
    using namespace rc627::gs;
    // 580 -> 627: only the four values behind the one 627 inserted (6 = stLearnedSkill) move
    for (unsigned value = 0; value < 256; value++)
        CHECK(improve_result_627((uint8_t)value) == ((value >= 6 && value <= 9) ? value + 1 : value));
    // what the 580 MessengerAgent answers (handler 0x481D20, 0x495A80) and what the 627 client reads
    CHECK(improve_result_627(4) == 4);   // no such guild skill: stSkillAcquireInvalidSkill in both
    CHECK(improve_result_627(6) == 7);   // done: stSucceedToImproveSkill, the client's `cmp eax,7`
    CHECK(improve_result_627(7) == 8);   // failed: stFailToImproveSkill
    CHECK(improve_result_627(8) == 9);   // rank below 0xFE: stNoPower
    CHECK(improve_result_627(9) == 10);  // guild points short: stShowMeTheGP
    uint8_t object[kImproveReplySize] = {}, copy[kImproveReplySize];
    object[kImproveReplyValue] = 2;
    object[kImproveReplyResult] = 6;  // the 25th live run: level 2, result 6
    CHECK(improve_reply_627(object, copy) && copy[kImproveReplyResult] == 7 && copy[kImproveReplyValue] == 2);
    CHECK(object[kImproveReplyResult] == 6);
    object[kImproveReplyResult] = 4;
    CHECK(!improve_reply_627(object, copy) && !memcmp(object, copy, sizeof(object)));
}

int main() {
    test_npc_state();
    test_npc_entry();
    test_destination();
    test_bounds();
    test_ma_guild_login();
    test_ma_guild_keys();
    test_ma_skill_result();
    printf("ta_tests: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
