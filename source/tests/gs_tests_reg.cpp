// Area "reg": class opcodes and the RTTI records the DLL builds for added packet classes (src\gs\wire_reg.h),
// plus the game clock defaults (area "core").
#include "../src/codec/clock_codec.h"
#include "../src/gs/hook_table_reg.h"
#include "../src/gs/hook_table_rune.h"
#include "../src/gs/wire_reg.h"
#include "gs_test.h"

using namespace rc627::gs;

RC627_TEST(class_opcodes) {
    // 627 opcodes of classes the DLL registers or renames, and two 580 classes as a cross-check of the function
    CHECK(class_opcode("PqRemoveRuneItem") == 0x354D0658);
    CHECK(class_opcode("PrResetSocket") == 0x2367052E);
    CHECK(class_opcode("PrRemoveJewelItem") == 0x3BB906B6);
    CHECK(class_opcode("PqRemoveJewelItem") == 0x3BA906B5);
    CHECK(class_opcode("") == 1);  // 0 is never an opcode
}

RC627_TEST(type_descriptor_layout) {
    TypeDescriptor td;
    int vft = 0;
    CHECK(make_type_descriptor(td, &vft, "PqRemoveRuneItem"));
    CHECK(td.type_info_vftable == &vft && td.undecorated == nullptr);
    CHECK(strcmp(td.name, ".?AUPqRemoveRuneItem@@") == 0);
    CHECK((const char*)&td + 8 == td.name);  // vftable, cached name pointer, then the decorated name
    char longname[80];
    memset(longname, 'x', sizeof(longname) - 1);
    longname[sizeof(longname) - 1] = 0;
    CHECK(!make_type_descriptor(td, &vft, longname));
    CHECK(!make_type_descriptor(td, &vft, ""));
}

namespace {
#pragma pack(push, 4)
struct FakeBase { const void* type; uint32_t contained; int32_t m, p, v; uint32_t attr; const void* chd; };
struct FakeChd { uint32_t sig, attr, count; const void* bases; };
struct FakeLoc { uint32_t sig, off, cd; const void* type; const void* chd; };
#pragma pack(pop)
void slot0() {}
void slot1() {}
void slot2() {}
}  // namespace

RC627_TEST(derive_class_records) {
    // model: Jewel : Packet : Object, the way the EXE lays its RTTI out
    int vft = 0;
    TypeDescriptor t_model, t_packet, t_object;
    make_type_descriptor(t_model, &vft, "PqRemoveJewelItem");
    make_type_descriptor(t_packet, &vft, "Packet");
    make_type_descriptor(t_object, &vft, "Object");
    FakeChd chd;
    FakeBase b_model = {&t_model, 2, 0, -1, 0, 0x40, &chd};
    FakeBase b_packet = {&t_packet, 1, 0, -1, 0, 0x40, nullptr};
    FakeBase b_object = {&t_object, 0, 0, -1, 0, 0x40, nullptr};
    const void* bases[3] = {&b_model, &b_packet, &b_object};
    chd = FakeChd{0, 0, 3, bases};
    FakeLoc loc = {0, 0, 0, &t_model, &chd};
    const void* block[6] = {&loc, (void*)slot0, (void*)slot1, (void*)slot2, (void*)slot0, (void*)slot1};
    const void* model_vftable = &block[1];

    DerivedClass d;
    CHECK(derive_class(d, model_vftable, 5, "PqRemoveRuneItem"));
    // what __RTtypeid does: vftable[-1] -> locator -> type descriptor
    const FakeLoc* dl = (const FakeLoc*)d.vftable()[-1];
    CHECK((const void*)dl == (const void*)&d.locator && dl->sig == 0 && dl->off == 0 && dl->cd == 0);
    CHECK(dl->type == &d.type && strcmp(d.type.name, ".?AUPqRemoveRuneItem@@") == 0);
    CHECK(d.type.type_info_vftable == &vft);
    // hierarchy: itself first, then the model's list unchanged
    const FakeChd* dc = (const FakeChd*)dl->chd;
    CHECK(dc->sig == 0 && dc->attr == 0 && dc->count == 4);
    const void* const* db = (const void* const*)dc->bases;
    const FakeBase* self = (const FakeBase*)db[0];
    CHECK(self->type == &d.type && self->contained == 3 && self->m == 0 && self->p == -1 && self->attr == 0x40 &&
          self->chd == dc);
    CHECK(db[1] == &b_model && db[2] == &b_packet && db[3] == &b_object);
    // slots copied, nothing of the model modified
    for (int i = 0; i < 5; i++) CHECK(d.vftable()[i] == block[1 + i]);
    CHECK(chd.count == 3 && loc.type == &t_model);
    // layout the EXE reads with fixed offsets
    static_assert(sizeof(d.locator) == 20 && sizeof(d.hierarchy) == 16 && sizeof(d.self_base) == 28, "RTTI records");

    // refused: virtual-table offset, multiple inheritance attributes, limits
    FakeLoc bad_loc = loc; bad_loc.off = 4;
    const void* bad_block[2] = {&bad_loc, (void*)slot0};
    CHECK(!derive_class(d, &bad_block[1], 1, "X"));
    FakeChd bad_chd = chd; bad_chd.attr = 1;
    bad_loc = loc; bad_loc.chd = &bad_chd;
    CHECK(!derive_class(d, &bad_block[1], 1, "X"));
    CHECK(!derive_class(d, model_vftable, 0, "X"));
    CHECK(!derive_class(d, model_vftable, kMaxVtableSlots + 1, "X"));
    CHECK(!derive_class(d, nullptr, 5, "X"));
}

// The EXE's own registration of PqRemoveJewelItem (0x8C9020) uses the factory and type descriptor that h_rune.cpp
// pairs with the handler, and the init ring's call site calls startAcceptClient.
RC627_TEST(reg_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, reg EXE byte test skipped\n"); return; }
    std::vector<uint8_t> b;
    // push 0 / push 0x44A000 (factory) / push 0x950EE0 (type) / push 0x8DB124 (name) / mov ecx,0x9622E4 / call 0x739090
    static const uint8_t stub[] = {0x6A, 0x00, 0x68, 0x00, 0xA0, 0x44, 0x00, 0x68, 0xE0, 0x0E, 0x95, 0x00,
                                   0x68, 0x24, 0xB1, 0x8D, 0x00, 0xB9, 0xE4, 0x22, 0x96, 0x00, 0xE8};
    CHECK(rc627_test_exe_bytes(0x8C9023, sizeof(stub), b) && memcmp(b.data(), stub, sizeof(stub)) == 0);
    int32_t rel = 0;
    CHECK(rc627_test_exe_bytes(0x8C903A, 4, b));
    memcpy(&rel, b.data(), 4);
    CHECK(0x8C9039 + 5 + rel == (int32_t)kRegisterClass.addr);
    CHECK(rc627_test_exe_bytes(0x8DB124, 18, b) && memcmp(b.data(), "PqRemoveJewelItem", 18) == 0);
    CHECK(rc627_test_exe_bytes(0x950EE8, 24, b) && memcmp(b.data(), ".?AUPqRemoveJewelItem@@", 24) == 0);
    // handler registration: ... mov ecx,0x96C9CC / call 0x6FABB0
    CHECK(rc627_test_exe_bytes(kRemoveJewelHandlerReg.addr + 16, 4, b));
    memcpy(&rel, b.data(), 4);
    CHECK((int32_t)kRemoveJewelHandlerReg.addr + 15 + 5 + rel == (int32_t)kRegisterHandler.addr);
    // registrar and handler registration pop their arguments: ret 10h / ret 8
    static const uint8_t ret10[] = {0xC2, 0x10, 0x00}, ret8[] = {0xC2, 0x08, 0x00};
    CHECK(rc627_test_exe_bytes(0x7394A2, 3, b) && memcmp(b.data(), ret10, 3) == 0);
    CHECK(rc627_test_exe_bytes(0x6FACC3, 3, b) && memcmp(b.data(), ret8, 3) == 0);
    // init ring call site: mov ecx,eax / call 0x523E10 / movzx edx,al
    memcpy(&rel, kInitCall.bytes + 1, 4);
    CHECK(kInitCall.bytes[0] == 0xE8 && (int32_t)kInitCall.addr + 5 + rel == (int32_t)kAcceptStart.addr);
    static const uint8_t around[] = {0x8B, 0xC8, 0xE8, 0x82, 0x94, 0x03, 0x00, 0x0F, 0xB6, 0xD0};
    CHECK(rc627_test_exe_bytes(0x4EA987, sizeof(around), b) && memcmp(b.data(), around, sizeof(around)) == 0);
    // the type descriptors of the EXE share one type_info vftable (the one DLL-made descriptors reuse)
    std::vector<uint8_t> packet_td, jewel_td;
    CHECK(rc627_test_exe_bytes((uint32_t)kPacketTypeInfo.addr, 4, packet_td) && rc627_test_exe_bytes(0x950EE0, 4, jewel_td) &&
          packet_td == jewel_td);
}

RC627_TEST(clock_default_cycle) {
    using rc627::codec::game_time_phase;
    using rc627::codec::kDefaultCycleSeconds;
    // arbitrary-rules.csv 10-time-change: day 70 / sunset 10 / night 30 / sunrise 10 minutes, day starts at 00:00
    CHECK(kDefaultCycleSeconds[0] == 70 * 60 && kDefaultCycleSeconds[1] == 10 * 60 && kDefaultCycleSeconds[2] == 30 * 60 &&
          kDefaultCycleSeconds[3] == 10 * 60);
    const int64_t minute = 60 * 1000, day = 24 * 60 * minute;
    const int64_t midnight = 20000 * day;  // some local midnight (the clock fed is the local one)
    CHECK(game_time_phase(midnight, kDefaultCycleSeconds) == 1);
    CHECK(game_time_phase(midnight + 70 * minute - 1, kDefaultCycleSeconds) == 1);
    CHECK(game_time_phase(midnight + 70 * minute, kDefaultCycleSeconds) == 2);
    CHECK(game_time_phase(midnight + 80 * minute, kDefaultCycleSeconds) == 3);
    CHECK(game_time_phase(midnight + 110 * minute, kDefaultCycleSeconds) == 4);
    CHECK(game_time_phase(midnight + 120 * minute, kDefaultCycleSeconds) == 1);
    // 12 game days per real day: every local midnight starts a day phase
    CHECK(game_time_phase(midnight + day, kDefaultCycleSeconds) == 1 && (day % (120 * minute)) == 0);
}
