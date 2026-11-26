// Area "mission" (stage 3): MqAccept normaliser against the JS prototype (golden), the MrAccept and team member
// writers, the appended tails, the McEvent type 4 tail, and the bytes of the original EXE the hooks rely on.
// (The PcPartyMissionNpcState tail of stage 2 is tested in gs_tests_quest.cpp.)
#include "../src/codec/mission_codec.h"
#include "../src/gs/hook_table_car.h"
#include "../src/gs/hook_table_mission.h"
#include "../src/gs/wire_mission.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;
namespace codec = rc627::codec;

RC627_TEST(mission_golden_accept) {
    const int n = stage3::run_golden("mission_accept", codec::normalize_mission_accept);
    printf("gs_tests: mission golden: %d MqAccept cases against packets627-wire.js\n", n);
}

// The converted MqAccept body read the way the 580 reader 0x429030 reads it: u32 +20, u8 +24, 8 bytes +32, u32 +40.
RC627_TEST(mission_accept_fields) {
    std::vector<uint8_t> body;  // 627 writer 0x41FAFB: u32 +20, u32 +40, 8 bytes +32, u8 +24, wstring
    u32le(body, 0x00C0FFEE);
    u32le(body, 0x41200000);
    for (int i = 0; i < 8; i++) body.push_back((uint8_t)(0x30 + i));
    body.push_back(1);
    u32le(body, 2);
    body.push_back('a'); body.push_back(0); body.push_back('b'); body.push_back(0);
    const codec::Result r = codec::normalize_mission_accept(body.data(), body.size());
    CHECK(r.status == codec::Status::Ok && r.out.size() == codec::kMissionAcceptLegacyBytes);
    uint8_t packet[0x30] = {};
    stage3::Reader rd = {stage3::reader_vtable(), r.out.data(), r.out.data() + r.out.size()};
    get32(&rd, (uint32_t*)(packet + 20));
    get8(&rd, packet + 24);
    get_bytes(&rd, packet + 32, 8);
    get32(&rd, (uint32_t*)(packet + 40));
    CHECK(rd.cursor == rd.end);
    CHECK(*(uint32_t*)(packet + 20) == 0x00C0FFEE && packet[24] == 1 && *(uint32_t*)(packet + 40) == 0x41200000);
    CHECK(packet[32] == 0x30 && packet[39] == 0x37);
}

RC627_TEST(mission_mr_accept_order) {
    uint8_t packet[0x2C] = {};
    *(uint32_t*)(packet + 20) = 0x20202020;
    packet[24] = 0x24;
    *(uint32_t*)(packet + 28) = 0x28282828;
    packet[32] = 0x32;
    *(uint32_t*)(packet + 36) = 0x36363636;
    *(uint32_t*)(packet + 40) = 0x40404040;
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    reset();
    CHECK(mr_accept_write(packet, &ser) == 8);
    // 627 reader 0x41FC44 after the mission id: u32 +40, u8 +32, u32 +36, u32 +28, u8 +24
    static const uint8_t expected[18] = {0x20, 0x20, 0x20, 0x20, 0x40, 0x40, 0x40, 0x40, 0x32,
                                         0x36, 0x36, 0x36, 0x36, 0x28, 0x28, 0x28, 0x28, 0x24};
    CHECK(g_bytes.size() == 18 && memcmp(g_bytes.data(), expected, 18) == 0);
    static const int widths[] = {4, 4, 1, 4, 4, 1};
    CHECK(g_widths.size() == 6 && memcmp(g_widths.data(), widths, sizeof(widths)) == 0);
}

namespace {
void* __cdecl fake_wide(void* serializer, const void*) {  // 0x4028E0: an empty name = u32 0
    put32(((FakeSerializer*)serializer)->writer, 0);
    return serializer;
}
}  // namespace

RC627_TEST(mission_member_element) {
    uint8_t element[16] = {};
    *(uint32_t*)element = 0x11111111;  // character id
    element[8] = 0x08;
    *(uint16_t*)(element + 10) = 0x1010;
    element[12] = 0x0C;
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    reset();
    CHECK(mission_member_write(&ser, element, fake_wide) == &ser);
    // 627 reader 0x499662: u32 +0, wstring +4, u8 +8, u16 +10, u16 +12, {u32 x3, u16 x2} +16, u8 +32
    static const int widths[] = {4, 4, 1, 2, 2, 4, 4, 4, 2, 2, 1};
    CHECK(g_widths.size() == 11 && memcmp(g_widths.data(), widths, sizeof(widths)) == 0);
    static const uint8_t expected[30] = {0x11, 0x11, 0x11, 0x11, 0, 0, 0, 0, 0x08, 0x10, 0x10, 0x0C, 0x00,
                                         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(g_bytes.size() == 30 && memcmp(g_bytes.data(), expected, 30) == 0);
    CHECK(g_bytes.size() == 12 + (size_t)kMissionMemberKrExtra);  // 580 element with an empty name is 12 bytes
}

RC627_TEST(mission_tails) {
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    auto zeros = [&](size_t n) {
        if (g_bytes.size() != n) return false;
        for (uint8_t b : g_bytes) if (b) return false;
        return true;
    };
    reset();
    append_make_mission(&ser);
    CHECK(zeros(12) && g_widths.size() == 3 && g_widths[0] == 4);  // 627 reader 0x419F23: u32 +180, +184, +188
    reset();
    append_make_mission_fail(&ser);
    CHECK(zeros(12) && g_widths.size() == 3);  // 627 reader 0x41F843: u32 +28, u32 +32, wstring +36 (length 0)
    reset();
    append_mission_success(&ser);
    CHECK(zeros(16) && g_widths.size() == 4);  // four list counts
    reset();
    append_objective_success(&ser, 3);
    CHECK(g_bytes.size() == 4 && g_bytes[0] == 3 && g_bytes[1] == 0 && g_widths.size() == 1 && g_widths[0] == 4);
}

RC627_TEST(mission_event_type4) {
    // 627 McEvent type 4 body: u32 mission, 8 bytes, u8 type, u32 objective, 8 bytes, then the 8 bytes of type 4
    std::vector<uint8_t> body;
    u32le(body, 77);
    for (int i = 0; i < 8; i++) body.push_back((uint8_t)(0xA0 + i));
    body.push_back(4);
    u32le(body, 5);
    for (int i = 0; i < 8; i++) body.push_back((uint8_t)(0xB0 + i));
    CHECK(body.size() == 25);
    u32le(body, 0x11223344);
    u32le(body, 0x55667788);
    CHECK(body.size() == 33);  // the length the specification gives for type 4

    for (int type = 0; type <= 5; type++) {
        uint8_t packet[0x48] = {};
        stage3::Reader rd = {stage3::reader_vtable(), body.data(), body.data() + body.size()};
        FakeSerializer ser = {{}, &rd};
        // what the 580 reader 0x42A5F0 consumes for a type without a branch: the 25 common bytes
        get32(&rd, (uint32_t*)(packet + 20));
        get_bytes(&rd, packet + 32, 8);
        get8(&rd, packet + 24);
        get32(&rd, (uint32_t*)(packet + 28));
        get_bytes(&rd, packet + 40, 8);
        packet[24] = (uint8_t)type;
        uint64_t item = 0;
        const bool took = mc_event_read_tail(&ser, packet, &item);
        CHECK(took == (type == 4));
        if (type == 4) {
            CHECK(rd.cursor == rd.end && item == 0x5566778811223344ull);
        } else {
            CHECK(rd.cursor == body.data() + 25);
        }
        // writer side: the same 8 bytes go back out for type 4 only
        FakeWriter w = {g_vt};
        FakeSerializer out = {{}, &w};
        reset();
        CHECK(mc_event_write_tail(&out, packet, 0x5566778811223344ull) == (type == 4));
        if (type == 4)
            CHECK(g_bytes.size() == 8 && memcmp(g_bytes.data(), body.data() + 25, 8) == 0);
        else
            CHECK(g_bytes.empty());
    }
}

RC627_TEST(mission_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, mission EXE byte test skipped\n"); return; }
    using namespace stage3;
    struct Fn { const Site* site; uint32_t ret_va; int ret_n; uint32_t slot; };
    static const Fn fns[] = {
        {&kMqAcceptRead, 0x4290B0, 4, 0x8D7C0C},           {&kMrAcceptWrite, 0x42937A, 4, 0x8D7C34},
        {&kMrMakeMissionWrite, 0x42369E, 4, 0x8D7B6C},      {&kMcObjectiveSuccessWrite, 0x4297BA, 4, 0x8D7CC8},
        {&kMrSuccessWrite, 0x42A192, 4, 0x8D7D38},          {&kMcEventRead, 0x42A7CB, 4, 0x8D7D9C},
        {&kMcEventWrite, 0x42AA17, 4, 0x8D7DA0},
    };
    for (const Fn& f : fns) {
        CHECK(exe_is((uint32_t)f.site->addr, f.site->bytes, f.site->len));
        CHECK(exe_ret(f.ret_va, f.ret_n));                                // thiscall, one stack argument
        CHECK(exe_slot(f.slot, (uint32_t)f.site->addr));                  // the vtable slot that holds it
        CHECK(exe_dword_count((uint32_t)f.site->addr) == 1);              // and no other class shares it
    }
    // member element writer: cdecl (plain ret, returns argument 1), one caller
    CHECK(exe_is((uint32_t)kMissionMemberWrite.addr, kMissionMemberWrite.bytes, kMissionMemberWrite.len));
    static const uint8_t member_end[] = {0x8B, 0x45, 0x08, 0x8B, 0xE5, 0x5D, 0xC3};  // mov eax,[ebp+8] / leave / ret
    CHECK(exe_is(0x494632, member_end));
    CHECK(exe_is((uint32_t)kMissionMemberCall.addr, kMissionMemberCall.bytes, kMissionMemberCall.len));
    static const uint8_t caller_cleans[] = {0x83, 0xC4, 0x08};  // add esp,8 after the call: two stack arguments
    CHECK(exe_is(0x424D5F, caller_cleans));
    CHECK(exe_dword_count(0x494590) == 0);
    // team sender: thiscall with TWO stack arguments (ret 8); its first test is on the second one: cmp [ebp+0Ch],1
    CHECK(exe_is((uint32_t)kMissionTeamSend.addr, kMissionTeamSend.bytes, kMissionTeamSend.len) && exe_ret(0x66DED2, 8));
    static const uint8_t team_test[] = {0x89, 0x4D, 0xAC, 0x83, 0x7D, 0x0C, 0x01};
    CHECK(exe_is(0x66DD86, team_test));
    // MrMakeMissionFail slot 2 holds the shared writer (hook_table_car.h)
    CHECK(exe_slot((uint32_t)kMrMakeMissionFailSlot.addr, (uint32_t)kSharedResultWrite.addr));
    // the vtable the team sender hook recognises a McObjectiveSuccess by
    CHECK(exe_rtti_name(0x8D7CC0) == "McObjectiveSuccess" && exe_rtti_name(0x8D7B90) == "MrMakeMissionFail");
}
