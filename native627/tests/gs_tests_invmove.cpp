// Area "invmove" (round 17): the rules of wire_invmove.h and the bytes of the original EXE the three patches rely on.
#include "../src/gs/hook_table_core.h"
#include "../src/gs/hook_table_invmove.h"
#include "../src/gs/hook_table_rune.h"
#include "../src/gs/hook_table_slot48.h"
#include "../src/gs/wire_invmove.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

namespace {
const MoveInventories kInv = {100001992, 36679, 36680, 500, {700, 701, 702, 703, 704, 705}};
struct Codes { uint8_t from, to; };
Codes codes(uint32_t from, uint32_t to) {
    Codes c;
    move_codes(kInv, from, to, &c.from, &c.to);
    return c;
}
}  // namespace

RC627_TEST(invmove_codes) {
    CHECK(kMoveInvBase + 4 * kMoveInvEquipped == 0xB24 && kMoveInvBase + 4 * kMoveInvTrunk == 0xB28);
    CHECK(kMoveInvBase + 4 * kMoveInvGarage == 2788 && kMoveInvBase + 4 * kMoveInvBox5 == 2804);
    uint32_t raw[19] = {0};
    raw[1] = 11; raw[5] = 55; raw[17] = 17; raw[18] = 18;
    for (uint32_t i = 0; i < 6; i++) raw[6 + i] = 60 + i;
    MoveInventories m;
    move_inventories_read(raw, &m);
    CHECK(m.garage == 11 && m.box5 == 55 && m.equipped == 17 && m.trunk == 18 && m.storage[0] == 60 && m.storage[5] == 65);

    Codes c = codes(100001992, 36679);
    CHECK(c.from == kMvGarage && c.to == kMvEquipped);
    c = codes(36679, 100001992);
    CHECK(c.from == kMvEquipped && c.to == kMvGarage);
    c = codes(36680, 36680);
    CHECK(c.from == kMvTrunk && c.to == kMvTrunk);
    for (uint32_t s = 700; s <= 705; s++) {
        c = codes(s, 100001992);
        CHECK(c.from == kMvStorage && c.to == kMvGarage);
        c = codes(100001992, s);
        CHECK(c.from == kMvGarage && c.to == kMvStorage);
    }
    c = codes(500, 100001992);
    CHECK(c.from == kMvBox5 && c.to == kMvGarage);
    // the server's slip: a destination "box 5" overwrites the SOURCE code and leaves the destination 0
    c = codes(100001992, 500);
    CHECK(c.from == kMvBox5 && c.to == kMvNone);
    c = codes(12345, 100001992);
    CHECK(c.from == kMvNone && c.to == kMvGarage);
    c = codes(100001992, 12345);
    CHECK(c.from == kMvGarage && c.to == kMvNone);
    // an inventory id that is in two places: the first of the chain wins, a storage never overrides
    const MoveInventories twice = {9, 9, 9, 9, {9, 0, 0, 0, 0, 0}};
    uint8_t f, t;
    move_codes(twice, 9, 9, &f, &t);
    CHECK(f == kMvGarage && t == kMvGarage);
}

RC627_TEST(invmove_combinations) {
    static const struct { uint8_t from, to; bool ok; } table[] = {
        {1, 1, true},  {2, 1, true},  {3, 1, false}, {4, 1, false}, {5, 1, false}, {0, 1, false},
        {1, 2, true},  {2, 2, true},  {3, 2, false}, {4, 2, false}, {5, 2, true},  {0, 2, false},
        {1, 3, false}, {2, 3, false}, {3, 3, true},  {4, 3, false}, {5, 3, false}, {0, 3, false},
        {1, 4, false}, {2, 4, true},  {3, 4, false}, {4, 4, true},  {5, 4, false}, {0, 4, false},
        {1, 5, false}, {2, 5, false}, {3, 5, false}, {4, 5, false}, {5, 5, false}, {0, 5, false},
        {1, 0, false}, {2, 0, false}, {3, 0, false}, {4, 0, false}, {5, 0, false}, {0, 0, false},
    };
    for (const auto& row : table) CHECK(move_combo_allowed(row.from, row.to) == row.ok);

    // the gate: the table first; the validator is asked only for an allowed pair that is not the paint overwrite
    int asked = 0;
    auto yes = [&]() { asked++; return true; };
    auto no = [&]() { asked++; return false; };
    CHECK(move_serial_gate_rule(kMvGarage, kMvTrunk, false, yes) == kMoveGateCombination && asked == 0);   // the hole
    CHECK(move_serial_gate_rule(kMvEquipped, kMvTrunk, false, yes) == kMoveGateCombination && asked == 0);
    CHECK(move_serial_gate_rule(kMvStorage, kMvTrunk, true, yes) == kMoveGateCombination && asked == 0);
    CHECK(move_serial_gate_rule(kMvTrunk, kMvGarage, false, yes) == kMoveGateCombination && asked == 0);
    CHECK(move_serial_gate_rule(kMvNone, kMvGarage, false, yes) == kMoveGateCombination && asked == 0);
    CHECK(move_serial_gate_rule(kMvGarage, kMvNone, false, yes) == kMoveGateCombination && asked == 0);
    CHECK(move_serial_gate_rule(kMvEquipped, kMvGarage, false, yes) == kMoveGatePass && asked == 1);       // Shift drag
    CHECK(move_serial_gate_rule(kMvGarage, kMvGarage, false, yes) == kMoveGatePass && asked == 2);         // stack / split
    CHECK(move_serial_gate_rule(kMvGarage, kMvStorage, false, yes) == kMoveGatePass && asked == 3);
    CHECK(move_serial_gate_rule(kMvStorage, kMvStorage, false, yes) == kMoveGatePass && asked == 4);
    // out of a storage is not a move: the client sends PqDrawStorageItem (handler 0x561BB0, with the fee)
    CHECK(move_serial_gate_rule(kMvStorage, kMvGarage, false, yes) == kMoveGateCombination && asked == 4);
    CHECK(move_serial_gate_rule(kMvBox5, kMvGarage, false, yes) == kMoveGatePass && asked == 5);
    CHECK(move_serial_gate_rule(kMvTrunk, kMvTrunk, false, yes) == kMoveGatePass && asked == 6);           // deal goods
    CHECK(move_serial_gate_rule(kMvGarage, kMvEquipped, false, no) == kMoveGateValidator && asked == 7);   // wrong cell
    CHECK(move_serial_gate_rule(kMvGarage, kMvEquipped, true, no) == kMoveGatePass && asked == 7);         // paint
    CHECK(move_serial_gate_rule(kMvStorage, kMvEquipped, true, yes) == kMoveGateCombination && asked == 7);

    CHECK(move_is_paint_overwrite(101, 100001992, 36679, 36679));
    CHECK(!move_is_paint_overwrite(101, 36679, 36679, 36679) && !move_is_paint_overwrite(101, 100001992, 700, 36679));
    CHECK(!move_is_paint_overwrite(100, 100001992, 36679, 36679) && !move_is_paint_overwrite(125, 100001992, 36679, 36679));
    CHECK(kSaberCell == 41 && kItemKindPaint == 0x65 && kItemKindDealGoods == 3);
}

RC627_TEST(invmove_trunk_partition) {
    // rows stand for themselves: the "kind" of a row is the value it points to
    uint32_t kinds[8] = {3, 105, 3, 0xFFFFFFFFu, 3, 126, 7, 3};
    void* rows[8];
    void* scratch[8];
    for (int i = 0; i < 8; i++) rows[i] = &kinds[i];
    auto kind_of = [](const void* row) { return *(const uint32_t*)row; };
    CHECK(trunk_rows_partition(rows, 8, kind_of, scratch) == 4);
    CHECK(rows[0] == &kinds[0] && rows[1] == &kinds[2] && rows[2] == &kinds[4] && rows[3] == &kinds[7]);
    CHECK(rows[4] == &kinds[1] && rows[5] == &kinds[3] && rows[6] == &kinds[5] && rows[7] == &kinds[6]);
    // all deal goods: untouched; none: count 0, order kept; empty
    uint32_t all[3] = {3, 3, 3};
    void* r3[3] = {&all[0], &all[1], &all[2]};
    CHECK(trunk_rows_partition(r3, 3, kind_of, scratch) == 3 && r3[0] == &all[0] && r3[1] == &all[1] && r3[2] == &all[2]);
    uint32_t none[3] = {105, 126, 127};
    void* n3[3] = {&none[0], &none[1], &none[2]};
    CHECK(trunk_rows_partition(n3, 3, kind_of, scratch) == 0 && n3[0] == &none[0] && n3[1] == &none[1] && n3[2] == &none[2]);
    CHECK(trunk_rows_partition(n3, 0, kind_of, scratch) == 0);
    CHECK(kTrunkRowItem == 0x2C && kTrunkRowCell == 0x24 && kTrunkRowSerial == 0x18);
}

RC627_TEST(invmove_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, invmove EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kMvValidate,   &kMvValidateRet,   &kMvSaberCell,   &kMvFrame,      &kMvResultInit,
                           &kMvSerialTest, &kMvSerialBranch,  &kMvPathA,       &kMvValidateCallA, &kMvRefuse,
                           &kMvSerialPath, &kTrunkArgs,       &kTrunkCount,    &kTrunkResume,  &kTrunkRowLoad,
                           &kTrunkRowItemRead, &kTrunkKindTest, &kTrunkAssert, &kTrunkRet,     &kItemDefFind,
                           &kReleasePacket, &kSlot48Recalc};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));

    std::vector<uint8_t> text;
    const uint32_t first = 0x401000, last = 0x8D1000;
    CHECK(rc627_test_exe_bytes(first, last - first, text) && text.size() == last - first);
    if (text.size() != last - first) return;
    auto at = [&](uint32_t va) { return &text[va - first]; };
    auto rel32_target = [&](uint32_t va) { int32_t r; memcpy(&r, at(va + 1), 4); return va + 5 + (uint32_t)r; };
    // branches (rel8 and rel32) of [from, to) that end inside [lo, hi]
    auto branches_into = [&](uint32_t from, uint32_t to, uint32_t lo, uint32_t hi) {
        int n = 0;
        for (uint32_t va = from; va + 6 <= to; va++) {
            const uint8_t* p = at(va);
            uint32_t target = 0;
            if (p[0] == 0xE9 || p[0] == 0xE8) target = rel32_target(va);
            else if (p[0] == 0x0F && (p[1] & 0xF0) == 0x80) { int32_t r; memcpy(&r, p + 2, 4); target = va + 6 + (uint32_t)r; }
            else if (p[0] == 0xEB || (p[0] & 0xF0) == 0x70) target = va + 2 + (uint32_t)(int32_t)(int8_t)p[1];
            else continue;
            if (target >= lo && target <= hi) n++;
        }
        return n;
    };

    // ---- validator: six stack arguments, one caller, the codes and the table wire_invmove.h copies -----------------------
    CHECK(exe_ret(0x536115, 0x18) && kMvValidateRet.addr + 3 == 0x536115);
    int callers = 0;
    for (uint32_t va = first; va + 5 <= last; va++)
        if (*at(va) == 0xE8 && rel32_target(va) == kMvValidate.addr) { callers++; CHECK(va == 0x55F065); }
    CHECK(callers == 1 && kMvValidateCallA.addr + 12 == 0x55F065);
    // source chain: cmp ecx,[eax+4] -> 2, [edx+44h] -> 1, [ecx+48h] -> 3, [eax+14h] -> 5, loop over [ecx+eax*4+18h] x 6 -> 4
    static const uint8_t src_garage[] = {0x3B, 0x48, 0x04, 0x75, 0x06, 0xC6, 0x45, 0xFB, 0x02};
    static const uint8_t src_equipped[] = {0x3B, 0x42, 0x44, 0x75, 0x06, 0xC6, 0x45, 0xFB, 0x01};
    static const uint8_t src_trunk[] = {0x3B, 0x51, 0x48, 0x75, 0x06, 0xC6, 0x45, 0xFB, 0x03};
    static const uint8_t src_box5[] = {0x3B, 0x48, 0x14, 0x75, 0x06, 0xC6, 0x45, 0xFB, 0x05};
    static const uint8_t src_storage[] = {0x83, 0x7D, 0xDC, 0x06, 0x73, 0x15, 0x8B, 0x45, 0xDC, 0x8B, 0x4D, 0x90, 0x8B, 0x54,
                                          0x81, 0x18, 0x3B, 0x55, 0x08, 0x75, 0x04, 0xC6, 0x45, 0xFB, 0x04};
    CHECK(exe_is(0x535DAE, src_garage) && exe_is(0x535DBF, src_equipped) && exe_is(0x535DD0, src_trunk) &&
          exe_is(0x535DE1, src_box5) && exe_is(0x535DFE, src_storage));
    // destination chain: the same with [ebp+14h] and [ebp-1Dh] - but box 5 writes [ebp-5] (the source)
    static const uint8_t dst_garage[] = {0x3B, 0x48, 0x04, 0x75, 0x06, 0xC6, 0x45, 0xE3, 0x02};
    static const uint8_t dst_equipped[] = {0x3B, 0x42, 0x44, 0x75, 0x06, 0xC6, 0x45, 0xE3, 0x01};
    static const uint8_t dst_trunk[] = {0x3B, 0x51, 0x48, 0x75, 0x06, 0xC6, 0x45, 0xE3, 0x03};
    static const uint8_t dst_box5[] = {0x3B, 0x48, 0x14, 0x75, 0x06, 0xC6, 0x45, 0xFB, 0x05};
    static const uint8_t dst_storage[] = {0x3B, 0x55, 0x14, 0x75, 0x04, 0xC6, 0x45, 0xE3, 0x04};
    CHECK(exe_is(0x535E1F, dst_garage) && exe_is(0x535E30, dst_equipped) && exe_is(0x535E41, dst_trunk) &&
          exe_is(0x535E52, dst_box5) && exe_is(0x535E7F, dst_storage));
    // the jump table on the destination code - 1 and what each case accepts as a source
    static const uint8_t dest_table[] = {0x8D, 0x5F, 0x53, 0x00, 0x3E, 0x60, 0x53, 0x00, 0x62, 0x60, 0x53, 0x00, 0x74, 0x60, 0x53, 0x00};
    CHECK(exe_is(0x536118, dest_table));
    static const uint8_t to_equipped[] = {0x0F, 0xB6, 0x45, 0xFB, 0x83, 0xF8, 0x01, 0x74, 0x10, 0x0F, 0xB6, 0x4D, 0xFB, 0x83, 0xF9, 0x02, 0x74, 0x07};
    static const uint8_t to_garage[] = {0x0F, 0xB6, 0x55, 0xFB, 0x83, 0xFA, 0x01, 0x74, 0x19, 0x0F, 0xB6, 0x45, 0xFB, 0x83, 0xF8, 0x02, 0x74, 0x10,
                                        0x0F, 0xB6, 0x4D, 0xFB, 0x83, 0xF9, 0x05, 0x74, 0x07};
    static const uint8_t to_trunk[] = {0x0F, 0xB6, 0x55, 0xFB, 0x83, 0xFA, 0x03, 0x74, 0x07};
    static const uint8_t to_storage[] = {0x0F, 0xB6, 0x45, 0xFB, 0x83, 0xF8, 0x02, 0x74, 0x10, 0x0F, 0xB6, 0x4D, 0xFB, 0x83, 0xF9, 0x04, 0x74, 0x07};
    CHECK(exe_is(0x535F8D, to_equipped) && exe_is(0x53603E, to_garage) && exe_is(0x536062, to_trunk) && exe_is(0x536074, to_storage));

    // ---- M1: the patched byte is the `jnz` of the cell 41 test; its target is where the validator goes on ------------------
    CHECK(kMvSaberCell.addr + 16 == 0x535EB1 && kMvSaberCell.bytes[16] == 0x75 && kMvSaberCell.bytes[15] == kSaberCell);
    CHECK(0x535EB1 + 2 + kMvSaberCell.bytes[17] == 0x535EBA && kMvSaberCell.addr + 7 + 2 + kMvSaberCell.bytes[8] == 0x535EBA);
    // after the move: both inventories are loaded again and the abilities are computed from the loaded equipped one
    //   5611A2 mov ecx,[ebp-0FD8h] / add ecx,0AE0h / call 5C0530 / mov ecx,[ebp-10h] / cmp [ecx+20h],eax / jne +22h /
    //          lea ecx,[ebp-7E8h] / call 5DFCE0 / add eax,14h / push ecx / mov ecx,esp / push eax / call 6D4680 /
    //          mov ecx,[ebp-0FD8h] / call 5A80E0
    static const uint8_t recalc_from[] = {0x8B, 0x8D, 0x28, 0xF0, 0xFF, 0xFF, 0x81, 0xC1, 0xE0, 0x0A, 0x00, 0x00, 0xE8, 0x7D, 0xF3, 0x05, 0x00,
                                          0x8B, 0x4D, 0xF0, 0x39, 0x41, 0x20, 0x75, 0x22, 0x8D, 0x8D, 0x18, 0xF8, 0xFF, 0xFF, 0xE8, 0x1A, 0xEB,
                                          0x07, 0x00, 0x83, 0xC0, 0x14, 0x51, 0x8B, 0xCC, 0x50, 0xE8, 0xAE, 0x34, 0x17, 0x00, 0x8B, 0x8D, 0x28,
                                          0xF0, 0xFF, 0xFF, 0xE8, 0x03, 0x6F, 0x04, 0x00};
    static const uint8_t recalc_to[] = {0x8B, 0x8D, 0x28, 0xF0, 0xFF, 0xFF, 0x81, 0xC1, 0xE0, 0x0A, 0x00, 0x00, 0xE8, 0x48, 0xF1, 0x05, 0x00,
                                        0x8B, 0x4D, 0xF0, 0x39, 0x41, 0x38, 0x75, 0x48, 0x8D, 0x8D, 0x14, 0xF8, 0xFF, 0xFF, 0xE8, 0xE5, 0xE8,
                                        0x07, 0x00, 0x83, 0xC0, 0x14, 0x51, 0x8B, 0xCC, 0x50, 0xE8, 0x79, 0x32, 0x17, 0x00, 0x8B, 0x8D, 0x28,
                                        0xF0, 0xFF, 0xFF, 0xE8, 0xCE, 0x6C, 0x04, 0x00};
    CHECK(exe_is(0x5611A2, recalc_from) && exe_is(0x5613D7, recalc_to));
    CHECK(rel32_target(0x5611AE) == 0x5C0530 && rel32_target(0x5613E3) == 0x5C0530);
    CHECK(rel32_target(0x5611D8) == kSlot48Recalc.addr && rel32_target(0x56140D) == kSlot48Recalc.addr);
    static const uint8_t equipped_id[] = {0x8B, 0x45, 0xFC, 0x8B, 0x40, 0x44, 0x8B, 0xE5, 0x5D, 0xC3};  // 5C0537: mov eax,[this+44h]
    CHECK(exe_is(0x5C0537, equipped_id));
    // the source is loaded again by 0x531C10 (0x531D90 for the trunk) with the request's inventory id
    CHECK(rel32_target(0x561061) == 0x531C10 && rel32_target(0x56100A) == 0x531D90);

    // ---- M2: the replaced branch, the handler's frame and its three continuations -----------------------------------------
    CHECK(exe_ret(0x56147E, 4));
    int32_t rel;
    memcpy(&rel, kMvSerialBranch.bytes + 2, 4);
    CHECK(kMvSerialBranch.bytes[0] == 0x0F && kMvSerialBranch.bytes[1] == 0x84 && kMvSerialBranch.addr + 6 + rel == kMvSerialPath.addr);
    CHECK(kMvSerialTest.addr + kMvSerialTest.len == kMvSerialBranch.addr && kMvSerialBranch.addr + 6 == kMvPathA.addr);
    // nothing of the handler jumps into the 5 bytes behind the patched opcode, to the fall-through or to the refusal
    CHECK(branches_into(0x55EC20, 0x561481, 0x55F02A, 0x55F02F) == 0);
    CHECK(branches_into(0x55EC20, 0x561481, kMvRefuse.addr, kMvRefuse.addr) == 0);
    CHECK(branches_into(0x55EC20, 0x561481, kMvSerialPath.addr, kMvSerialPath.addr) == 1);
    // the refusal path ends where the no-serial refusal ends: the `jne 55F128` in front of it skips exactly to its end
    memcpy(&rel, kMvValidateCallA.bytes + 24, 4);
    CHECK(kMvValidateCallA.addr + kMvValidateCallA.len == kMvRefuse.addr && kMvRefuse.addr + rel == 0x55F128);
    static const uint8_t refuse_send[] = {0x8B, 0x8D, 0x28, 0xF0, 0xFF, 0xFF, 0xE8, 0xE5, 0x34, 0x20, 0x00};  // enqueue 0x7625A0
    static const uint8_t refuse_end[] = {0xE9, 0x52, 0x23, 0x00, 0x00};                                         // jmp 56147A
    CHECK(exe_is(0x55F0B0, refuse_send) && rel32_target(0x55F0B6) == 0x7625A0 && exe_is(0x55F123, refuse_end) &&
          rel32_target(0x55F123) == 0x56147A);
    // the reply's result byte is 0 from the start and nothing between 55ECE6 and the branch writes it
    CHECK(kMvResultInit.bytes[4] == 0x41 && kMvResultInit.bytes[5] == 0x24 && kMvResultInit.bytes[6] == 0);
    static const uint8_t set_result[] = {0x24, 0x01};  // mov byte [reg+24h],1
    for (uint32_t va = 0x55ECE6; va < 0x55F029; va++)
        CHECK(!(*at(va) == 0xC6 && (at(va)[1] & 0xF8) == 0x40 && memcmp(at(va + 2), set_result, 2) == 0));
    // the definition of the moved item: [ebp-14h], tested for null before the branch
    static const uint8_t def_store[] = {0x8B, 0x02, 0x89, 0x45, 0xEC};
    static const uint8_t def_test[] = {0x83, 0x7D, 0xEC, 0x00, 0x0F, 0x85, 0xB3, 0x00, 0x00, 0x00};
    CHECK(exe_is(0x55EDEA, def_store) && exe_is(0x55EE0F, def_test));
    // request offsets as the path without serials pushes them (target, toCell, to, item, fromCell, from)
    static const uint8_t pushes[] = {0x8B, 0x45, 0xF0, 0x8B, 0x48, 0x40, 0x51, 0x8B, 0x55, 0xF0, 0x8A, 0x42, 0x3C, 0x50, 0x8B, 0x4D, 0xF0,
                                     0x8B, 0x51, 0x38, 0x52, 0x8B, 0x45, 0xF0, 0x8B, 0x48, 0x28, 0x51, 0x8B, 0x55, 0xF0, 0x8A, 0x42, 0x24,
                                     0x50, 0x8B, 0x4D, 0xF0, 0x8B, 0x51, 0x20, 0x52};
    CHECK(exe_is(0x55F02F, pushes) && 0x55F02F + sizeof(pushes) == kMvValidateCallA.addr);
    CHECK(kMoveReqTarget == 0x40 && kMoveReqToCell == 0x3C && kMoveReqTo == 0x38 && kMoveReqItem == 0x28 &&
          kMoveReqFromCell == 0x24 && kMoveReqFrom == 0x20);
    // the paint overwrite test of the serial path: kind 101, from != equipped (+0B24h), to == equipped
    static const uint8_t paint_from[] = {0x8B, 0x82, 0x24, 0x0B, 0x00, 0x00};
    CHECK(kMvSerialPath.bytes[9] == kItemKindPaint && exe_is(0x55FDF9, paint_from));

    // ---- M3: the trunk loader ------------------------------------------------------------------------------------------------
    CHECK(exe_ret(0x53221A, 12) && kTrunkRet.addr + 3 == 0x53221A);
    CHECK(kTrunkCount.addr + kTrunkCount.len == kTrunkResume.addr && kTrunkCount.len == 38);
    CHECK(branches_into(0x531D90, 0x53221D, kTrunkCount.addr + 1, kTrunkResume.addr - 1) == 0);
    // the count is used by the resize and the loop bound only
    static const uint8_t count_use1[] = {0x8B, 0x95, 0x0C, 0xFF, 0xFF, 0xFF, 0x52};                      // 531EEF push count
    static const uint8_t count_use2[] = {0x3B, 0x8D, 0x0C, 0xFF, 0xFF, 0xFF, 0x0F, 0x83, 0x45, 0x02, 0x00, 0x00};  // 531F25 cmp / jae 532176
    CHECK(exe_is(0x531EEF, count_use1) && exe_is(0x531F25, count_use2));
    int count_refs = 0;
    static const uint8_t count_slot[] = {0x0C, 0xFF, 0xFF, 0xFF};
    for (uint32_t va = 0x531D90; va + 4 <= 0x53221D; va++)
        if (memcmp(at(va), count_slot, 4) == 0 && (at(va)[-1] & 0xC7) == 0x85) count_refs++;
    CHECK(count_refs == 3);  // the store at 531ED1 (now dead) and the two reads
    // kind 3 or the assert; the `int 3` is followed by the loop's row release
    CHECK(kTrunkKindTest.addr + kTrunkKindTest.len + kTrunkKindTest.bytes[14] == kTrunkAssert.addr && kTrunkAssert.bytes[9] == 0xCC);
    CHECK(rel32_target(0x5320C9) == kItemDefFind.addr);
    // the callers of the loader (all pass character and inventory): 7
    int loaders = 0;
    for (uint32_t va = first; va + 5 <= last; va++)
        if (*at(va) == 0xE8 && rel32_target(va) == 0x531D90) loaders++;
    CHECK(loaders == 7);
}

// ---- round 22 (specs-20261125\round29-defects.md section 3): the result box onto a garage stack --------------------------
RC627_TEST(invmove_box_stack) {
    // the target the validator is asked with: 0 for box -> garage only, and only with the rule
    for (unsigned from = 0; from <= 5; from++)
        for (unsigned to = 0; to <= 5; to++)
            for (uint32_t target : {0u, 11838u, 0xFFFFFFFFu}) {
                const bool box = from == kMvBox5 && to == kMvGarage;
                CHECK(move_validator_target((uint8_t)from, (uint8_t)to, target, true) == (box ? 0u : target));
                CHECK(move_validator_target((uint8_t)from, (uint8_t)to, target, false) == target);
            }

    // A model of the validator's tail 0x536093 behind the table (pinned by invmove_box_stack_exe): no target ->
    // accepted; a target -> source 2 / 3 / 4 accepted, 1 = the cell rule (accepted here), the box refused.
    int asked = 0;
    uint32_t seen = 0xEEEEEEEE;
    auto gate = [&](uint8_t from, uint8_t to, uint32_t target, bool rule) {
        const uint32_t ask = move_validator_target(from, to, target, rule);
        return move_serial_gate_rule(from, to, false, [&]() {
            asked++;
            seen = ask;
            return ask == 0 || (from >= kMvEquipped && from <= kMvStorage);
        });
    };
    // the 29th live run: "receive" = result box 100001993 cell 0 -> garage cell 18 that holds item 11838
    CHECK(gate(kMvBox5, kMvGarage, 11838, false) == kMoveGateValidator && asked == 1 && seen == 11838);  // rounds 17..21
    CHECK(gate(kMvBox5, kMvGarage, 11838, true) == kMoveGatePass && asked == 2 && seen == 0);            // round 22
    // the drag onto a free cell (target 0) passed before and passes now, with the validator asked
    CHECK(gate(kMvBox5, kMvGarage, 0, false) == kMoveGatePass && gate(kMvBox5, kMvGarage, 0, true) == kMoveGatePass && asked == 4);
    // the box to anywhere else and anything into the box stay refused by the table (validator not asked)
    CHECK(gate(kMvBox5, kMvStorage, 11838, true) == kMoveGateCombination && gate(kMvBox5, kMvStorage, 0, true) == kMoveGateCombination);
    CHECK(gate(kMvBox5, kMvEquipped, 11838, true) == kMoveGateCombination && gate(kMvBox5, kMvTrunk, 11838, true) == kMoveGateCombination);
    CHECK(gate(kMvGarage, kMvBox5, 11838, true) == kMoveGateCombination && gate(kMvGarage, kMvNone, 11838, true) == kMoveGateCombination);
    CHECK(asked == 4);
    // every other pair with a target reaches the validator with that target, with and without the rule
    static const struct { uint8_t from, to; } others[] = {{kMvEquipped, kMvGarage}, {kMvGarage, kMvGarage}, {kMvGarage, kMvEquipped},
                                                          {kMvEquipped, kMvEquipped}, {kMvTrunk, kMvTrunk}, {kMvGarage, kMvStorage},
                                                          {kMvStorage, kMvStorage}};
    for (const auto& o : others)
        for (bool rule : {false, true}) {
            seen = 0xEEEEEEEE;
            CHECK(gate(o.from, o.to, 11154, rule) == kMoveGatePass && seen == 11154);
        }
    // the paint overwrite never asks the validator, rule or not
    asked = 0;
    CHECK(move_serial_gate_rule(kMvGarage, kMvEquipped, true, [&]() { asked++; return false; }) == kMoveGatePass && asked == 0);
}

RC627_TEST(invmove_box_stack_exe) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, invmove box stack EXE byte test skipped\n"); return; }
    using namespace stage3;
    for (const Site* s : {&kMvTargetTail, &kMvTargetRefuse, &kMvTargetTable}) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));
    // every accepted pair of the destination switch jumps to the tail 0x536093
    static const uint8_t jmp_garage[] = {0xEB, 0x31}, jmp_trunk[] = {0xEB, 0x1F}, jmp_storage[] = {0xEB, 0x04};
    CHECK(exe_is(0x536060, jmp_garage) && 0x536060 + 2 + 0x31 == kMvTargetTail.addr);
    CHECK(exe_is(0x536072, jmp_trunk) && 0x536072 + 2 + 0x1F == kMvTargetTail.addr);
    CHECK(exe_is(0x53608D, jmp_storage) && 0x53608D + 2 + 0x04 == kMvTargetTail.addr);
    // the tail: target at [ebp+1Ch] (the sixth argument: ret 18h), 0 -> al = 1
    CHECK(kMvTargetTail.bytes[2] == 0x1C && kMvTargetTail.bytes[3] == 0 && kMvTargetTail.bytes[6] == 0xB0 && kMvTargetTail.bytes[7] == 1);
    CHECK(kMvTargetTail.addr + 8 + 2 + kMvTargetTail.bytes[9] == 0x536112 && kMvValidateRet.addr == 0x536112);
    // source code ([ebp-5]) - 1 above 3 -> 53610C `xor al,al`: the box (5) and "none" (0) have no case
    CHECK(kMvTargetTail.bytes[13] == 0xFB && kMvTargetTail.bytes[22] == 1 && kMvTargetTail.bytes[29] == 3 && kMvTargetTail.bytes[30] == 0x77);
    CHECK(kMvTargetTail.addr + 32 + kMvTargetTail.bytes[31] == kMvTargetRefuse.addr);
    CHECK(kMvTargetRefuse.bytes[0] == 0x32 && kMvTargetRefuse.bytes[1] == 0xC0 && kMvTargetRefuse.addr + 4 + kMvTargetRefuse.bytes[3] == 0x536112);
    CHECK(kMvBox5 - 1 > kMvTargetTail.bytes[29] && kMvStorage - 1 == kMvTargetTail.bytes[29]);
    // the four cases: equipped -> the cell test of the replaced item (0x47FC90), garage / trunk / storage -> `jmp 536110` (mov al,1)
    uint32_t cases[4], table;
    memcpy(cases, kMvTargetTable.bytes, 16);
    memcpy(&table, kMvTargetTail.bytes + 38, 4);
    CHECK(table == kMvTargetTable.addr && cases[0] == 0x5360BD && cases[1] == 0x536106 && cases[2] == 0x536108 && cases[3] == 0x53610A);
    static const uint8_t accept[] = {0xEB, 0x08, 0xEB, 0x06, 0xEB, 0x04, 0x32, 0xC0, 0xEB, 0x02, 0xB0, 0x01};
    CHECK(exe_is(0x536106, accept));
    // the validator still has its one caller (the path without serials): what the DLL asks changes nothing there
    CHECK(kMvValidateCallA.addr + 12 == 0x55F065);
}
