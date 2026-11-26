// Areas "quest" and "mission": the 627 tails of DestinationItem (D03) and of the PcPartyMissionNpcState element
// (C18), and the shape of the two 580 writers in the original EXE that the detours rely on.
#include "../src/gs/hook_table_mission.h"
#include "../src/gs/hook_table_quest.h"
#include "../src/gs/wire_mission.h"
#include "../src/gs/wire_quest.h"
#include "gs_test.h"

using namespace rc627::gs;

RC627_TEST(destination_item_tail) {
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    reset();
    append_destination_item(&ser);
    CHECK(g_bytes.size() == (size_t)kDestinationItemKrTail && g_bytes[0] == 0 && g_bytes[1] == 0);
    CHECK(g_widths.size() == 1 && g_widths[0] == 2);  // one u16 write, as the 627 reader's single u16 read
}

RC627_TEST(party_npc_element_tail) {
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    reset();
    append_party_npc_element(&ser);
    CHECK(g_bytes.size() == (size_t)kPartyNpcElementKrTail);
    for (uint8_t b : g_bytes) CHECK(b == 0);
    // 627 reader 0x419D9E: u32, then helper 0x49A2A3: u8, u8, u16, u16
    static const int widths[] = {4, 1, 1, 2, 2};
    CHECK(g_widths.size() == 5 && memcmp(g_widths.data(), widths, sizeof(widths)) == 0);
}

RC627_TEST(quest_mission_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, quest/mission EXE byte test skipped\n"); return; }
    std::vector<uint8_t> b;
    // DestinationItem writer: prologue, and its end `call 0x410C60 / add esp,8 / mov esp,ebp / pop ebp / ret 4`
    CHECK(rc627_test_exe_bytes((uint32_t)kDestinationItemWrite.addr, kDestinationItemWrite.len, b) &&
          memcmp(b.data(), kDestinationItemWrite.bytes, kDestinationItemWrite.len) == 0);
    static const uint8_t dest_end[] = {0x83, 0xC4, 0x08, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00};
    CHECK(rc627_test_exe_bytes(0x775B57, sizeof(dest_end), b) && memcmp(b.data(), dest_end, sizeof(dest_end)) == 0);
    // element writer: prologue, and its end `mov eax,[ebp+8] / mov esp,ebp / pop ebp / ret` (cdecl, returns arg 1)
    CHECK(rc627_test_exe_bytes((uint32_t)kPartyNpcElementWrite.addr, kPartyNpcElementWrite.len, b) &&
          memcmp(b.data(), kPartyNpcElementWrite.bytes, kPartyNpcElementWrite.len) == 0);
    static const uint8_t elem_end[] = {0x8B, 0x45, 0x08, 0x8B, 0xE5, 0x5D, 0xC3};
    CHECK(rc627_test_exe_bytes(0x422F4F, sizeof(elem_end), b) && memcmp(b.data(), elem_end, sizeof(elem_end)) == 0);
    // the list writer steps 28 bytes per element: add ecx/edx/eax,1Ch somewhere in 0x427DF0..0x427E62
    CHECK(rc627_test_exe_bytes(0x427DF0, 0x72, b));
    bool step28 = false;
    for (size_t i = 0; i + 2 < b.size(); i++)
        if (b[i] == 0x83 && (b[i + 1] & 0xF8) == 0xC0 && b[i + 2] == 0x1C) step28 = true;
    CHECK(step28);
}

// ---- QqReward for a quest whose objectives are open (found live 2026-11-25: the client died 2.4 s after the reply) ---
// What the 580 handler 0x698070 does is pinned here because nothing of it is patched: a quest object whose state byte
// (+0Ch) is not 1 (objectives done; set by 0x697F80 together with QcComplete) is answered with QrReward{quest, result 2,
// no QuestInfo, empty list} and the reward function 0x569B90 is not reached. The 627 reader 0x42957F reads exactly that
// body (u32, u8, u8 flag, [object], u32 count + 20 byte elements), so the reply is well formed for the client.
#include "gs_tests_stage3.h"

RC627_TEST(quest_reward_refusal_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, QqReward EXE byte test skipped\n"); return; }
    using namespace stage3;
    // movzx ecx, byte [eax+0Ch] / cmp ecx, 1 / je 0x6981DB (the paying branch)
    static const uint8_t state_test[] = {0x0F, 0xB6, 0x48, 0x0C, 0x83, 0xF9, 0x01, 0x0F, 0x84, 0x49, 0x01, 0x00, 0x00};
    CHECK(exe_is(0x698085, state_test) && 0x69808C + 6 + 0x149 == 0x6981DB);
    // the fall-through branch: result byte (+18h) = 2, enqueue; both before the paying branch starts
    static const uint8_t result2[] = {0xC6, 0x42, 0x18, 0x02}, enqueue[] = {0xE8, 0xFE, 0xA3, 0x0C, 0x00};
    CHECK(exe_is(0x69815B, result2) && exe_is(0x69819D, enqueue) && 0x69819D + 5 + 0x0CA3FE == 0x7625A0);
    CHECK(0x69819D < 0x6981DB);
    // the reward function is called only behind the je target
    static const uint8_t pay[] = {0xE8, 0x56, 0x18, 0xED, 0xFF};
    CHECK(exe_is(0x698335, pay) && (uint32_t)(0x698335 + 5 + (int32_t)0xFFED1856) == 0x569B90 && 0x698335 > 0x6981DB);
    // QrReward: read 0x4334D0, write 0x4335A0 (vtable 0x8D8F14 slots 1 / 2); its list has 20 byte elements
    CHECK(exe_rtti_name(0x8D8F14) == "QrReward");
    CHECK(exe_slot(0x8D8F14 + 4, 0x4334D0) && exe_slot(0x8D8F14 + 8, 0x4335A0));
    static const uint8_t stride[] = {0xB9, 0x14, 0x00, 0x00, 0x00, 0xF7, 0xF9};  // mov ecx, 14h / idiv ecx
    CHECK(exe_is(0x433762, stride));
}
