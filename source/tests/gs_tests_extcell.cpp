// Area "extcell" (round 19): the rule of wire_extcell.h and the bytes of the original EXE the detour relies on.
#include "../src/gs/hook_table_extcell.h"
#include "../src/gs/hook_table_invmove.h"
#include "../src/gs/wire_extcell.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

RC627_TEST(extcell_rule) {
    for (unsigned cell = 0; cell < 256; cell++) {
        const uint8_t old_bit = ext_cell_bit_580((uint8_t)cell), bit = ext_cell_bit_627((uint8_t)cell);
        if (cell == 36) CHECK(old_bit == 1 && bit == 1);
        else if (cell == 37) CHECK(old_bit == 2 && bit == 2);
        else if (cell == 38) CHECK(old_bit == 4 && bit == 4);
        else if (cell == 44) CHECK(old_bit == 0 && bit == 8);
        else CHECK(old_bit == 0 && bit == 0);
    }
    CHECK((ext_cell_bit_627(36) | ext_cell_bit_627(37) | ext_cell_bit_627(38)) == kExtStateAll580);
    CHECK((kExtStateAll580 | ext_cell_bit_627(kExtCellGlass2)) == kExtStateAll627 && kExtStateAll627 == 15);

    // the key: 21st live run, car 34079 with state 7 and the glass2 cell
    CHECK(ext_open_result(ext_cell_bit_580(44), 7) == kExtBadCell);  // 580: result 2, no message in the client
    CHECK(ext_open_result(ext_cell_bit_627(44), 7) == kExtOpened && (7 | ext_cell_bit_627(44)) == 15);
    CHECK(ext_open_result(ext_cell_bit_627(44), 0) == kExtOpened && (0 | ext_cell_bit_627(44)) == 8);
    CHECK(ext_open_result(ext_cell_bit_627(44), 15) == kExtAlreadyOpen && ext_open_result(ext_cell_bit_627(44), 8) == kExtAlreadyOpen);
    CHECK(ext_open_result(ext_cell_bit_627(36), 8) == kExtOpened && ext_open_result(ext_cell_bit_627(38), 15) == kExtAlreadyOpen);
    CHECK(ext_open_result(ext_cell_bit_627(43), 15) == kExtBadCell && ext_open_result(ext_cell_bit_627(45), 0) == kExtBadCell);
    // the move validator: a cell without a lock bit is always usable, a locked one needs its bit
    CHECK(ext_cell_usable(ext_cell_bit_580(44), 0) && ext_cell_usable(ext_cell_bit_580(44), 7));  // 580: never locked
    CHECK(!ext_cell_usable(ext_cell_bit_627(44), 0) && !ext_cell_usable(ext_cell_bit_627(44), 7));
    CHECK(ext_cell_usable(ext_cell_bit_627(44), 8) && ext_cell_usable(ext_cell_bit_627(44), 15));
    CHECK(ext_cell_usable(ext_cell_bit_627(37), 7) && !ext_cell_usable(ext_cell_bit_627(37), 8 | 4 | 1));
    CHECK(ext_cell_usable(ext_cell_bit_627(1), 0) && ext_cell_usable(ext_cell_bit_627(45), 0));
}

RC627_TEST(extcell_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, extcell EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kExtCellBit,    &kExtCellBitBody, &kExtKeyKind,     &kExtKeyCall,     &kExtKeyBadCell,
                           &kExtKeyAlready, &kExtKeyNewState, &kExtKeyRet,      &kExtReloadRead,  &kExtReloadStore,
                           &kExtReloadNotice, &kExtLoadStore, &kExtMoveCall,    &kExtMoveTest,    &kMvValidate,
                           &kMvValidateRet};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));

    std::vector<uint8_t> text;
    const uint32_t first = 0x401000, last = 0x8D1000;
    CHECK(rc627_test_exe_bytes(first, last - first, text) && text.size() == last - first);
    if (text.size() != last - first) return;
    auto at = [&](uint32_t va) { return &text[va - first]; };
    auto rel32_target = [&](uint32_t va) { int32_t r; memcpy(&r, at(va + 1), 4); return va + 5 + (uint32_t)r; };

    // ---- the function: 48 bytes, one stack argument read as a byte, plain ret, the next function follows at once ----------
    CHECK(kExtCellBit.addr == 0x480500 && kExtCellBit.len == 7 && kExtCellBit.addr + kExtCellBit.len == kExtCellBitBody.addr);
    CHECK(kExtCellBitBody.addr + kExtCellBitBody.len == 0x480530 && exe_ret(0x48052F, 0));
    static const uint8_t next_function[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x20};
    CHECK(exe_is(0x480530, next_function));
    CHECK(kExtCellBit.bytes[4] == 0x8A && kExtCellBit.bytes[5] == 0x45 && kExtCellBit.bytes[6] == 0x08);  // mov al,[ebp+8]
    // the three cells and their bits as wire_extcell.h copies them: cmp byte [ebp-4],cell / je -> mov al,bit
    const uint8_t* body = kExtCellBitBody.bytes;
    static const struct { size_t cmp, mov; } cases[3] = {{3, 23}, {9, 27}, {15, 31}};
    for (int i = 0; i < 3; i++) {
        const uint8_t* cmp = body + cases[i].cmp;
        CHECK(cmp[0] == 0x80 && cmp[1] == 0x7D && cmp[2] == 0xFC && cmp[4] == 0x74);
        const uint32_t target = (uint32_t)kExtCellBitBody.addr + (uint32_t)cases[i].cmp + 6 + cmp[5];
        CHECK(target == kExtCellBitBody.addr + cases[i].mov && body[cases[i].mov] == 0xB0);
        CHECK(body[cases[i].mov + 1] == ext_cell_bit_580(cmp[3]) && ext_cell_bit_580(cmp[3]) == (1u << i));
        CHECK(cmp[3] == 36 + i);
    }
    CHECK(body[35] == 0x32 && body[36] == 0xC0);  // everything else: xor al,al
    // no comparison with 2Ch in the function: 580 does not know cell 44
    for (size_t i = 0; i + 4 <= kExtCellBitBody.len; i++)
        CHECK(!(body[i] == 0x80 && body[i + 1] == 0x7D && body[i + 2] == 0xFC && body[i + 3] == kExtCellGlass2));

    // ---- its callers: exactly two, both cdecl with one pushed byte (`add esp,4`), both keep al only -----------------------
    int callers = 0;
    for (uint32_t va = first; va + 5 <= last; va++)
        if ((*at(va) == 0xE8 || *at(va) == 0xE9) && rel32_target(va) == kExtCellBit.addr) {
            callers++;
            CHECK(va == 0x535FDB || va == 0x5ABD8E);
            CHECK(*at(va) == 0xE8 && at(va)[5] == 0x83 && at(va)[6] == 0xC4 && at(va)[7] == 0x04 && at(va)[8] == 0x88);
        }
    CHECK(callers == 2);
    CHECK(kExtKeyCall.addr + 10 == 0x5ABD8E && kExtMoveCall.addr + 4 == 0x535FDB);
    CHECK(0x535FDB > kMvValidate.addr && 0x535FDB < kMvValidateRet.addr);  // inside the move validator
    // no pointer to the function in the file (it is not called through a table)
    CHECK(exe_dword_count((uint32_t)kExtCellBit.addr) == 0);

    // ---- the key handler: request cell +2Ch, result 2 for bit 0, `and` / `or` of whole bytes, retn 4 -----------------------
    CHECK(exe_ret(0x5AC2F8, 4) && kExtKeyRet.addr + 3 == 0x5AC2F8);
    CHECK(kExtKeyCall.bytes[8] == kOpenExtReqCell && kExtKeyKind.bytes[12] == kItemKindExteriorKey);
    int32_t rel;
    memcpy(&rel, kExtKeyCall.bytes + 35, 4);
    CHECK(kExtKeyCall.addr + kExtKeyCall.len == kExtKeyBadCell.addr && kExtKeyBadCell.addr + rel == 0x5ABE68);
    CHECK(kExtKeyBadCell.bytes[8] == kOpenExtReplyResult && kExtKeyBadCell.bytes[9] == kExtBadCell);
    CHECK(kExtKeyAlready.bytes[5] == kCarExtStateOffset && kExtKeyAlready.bytes[26] == 0x23 && kExtKeyAlready.bytes[27] == 0xCA);
    memcpy(&rel, kExtKeyAlready.bytes + 30, 4);
    CHECK(kExtKeyAlready.addr + kExtKeyAlready.len + rel == 0x5AC060);
    static const uint8_t already[] = {0x8B, 0x85, 0x9C, 0xFD, 0xFF, 0xFF, 0xC6, 0x40, 0x15, 0x01};  // result 1
    static const uint8_t done[] = {0x8B, 0x85, 0x9C, 0xFD, 0xFF, 0xFF, 0xC6, 0x40, 0x15, 0x00};     // result 0
    CHECK(exe_is(0x5ABF89, already) && exe_is(0x5AC22B, done));
    CHECK(kExtKeyNewState.bytes[26] == 0x0B && kExtKeyNewState.bytes[27] == 0xCA);  // or ecx,edx
    // SetCarExtState job 0x5DCED0 at [ebp-3E0h]: the two state bytes are its tinyint parameters +128h / +150h (+24h value)
    CHECK(-0x3E0 + 0x128 + 0x24 == -0x294 && -0x3E0 + 0x150 + 0x24 == -0x26C);
    CHECK(rel32_target(0x5AC066) == 0x5DCED0 && rel32_target(0x5AC111) == 0x551300);
    // success: 0x52F9D0 (its only caller), then the key is removed (0x5396C0)
    CHECK(rel32_target(0x5AC1E7) == 0x52F9D0 && rel32_target(0x5AC226) == 0x5396C0);
    int reloads = 0;
    for (uint32_t va = first; va + 5 <= last; va++)
        if (*at(va) == 0xE8 && rel32_target(va) == 0x52F9D0) reloads++;
    CHECK(reloads == 1);
    CHECK(exe_ret(0x52FBE7, 4) && rel32_target(0x52FA02) == 0x540800 && rel32_target(0x53043E) == 0x540800);
    CHECK(kExtReloadStore.bytes[8] == kCarExtStateOffset && kExtLoadStore.bytes[8] == kCarExtStateOffset &&
          kExtReloadNotice.bytes[2] == kCarExtStateOffset && kExtReloadNotice.bytes[5] == 0x18);
    // nothing in the handler, the reload or the validator's lock test masks a register with 7 or 0Fh
    // (and r32,imm8 = 83 E0+r ib; and r8,imm8 = 80 E0+r ib)
    auto masks = [&](uint32_t from, uint32_t to) {
        int n = 0;
        for (uint32_t va = from; va + 3 <= to; va++) {
            const uint8_t* p = at(va);
            if ((p[0] == 0x83 || p[0] == 0x80) && (p[1] & 0xF8) == 0xE0 && (p[2] == 0x07 || p[2] == 0x0F)) n++;
        }
        return n;
    };
    CHECK(masks(0x5ABD84, 0x5AC2FB) == 0 && masks(0x52F9D0, 0x52FBEA) == 0 && masks(0x535FD7, 0x536020) == 0);

    // ---- the move validator: bit 0 = no lock; otherwise the car's byte +54h must have the bit ------------------------------
    static const uint8_t bit_zero[] = {0x0F, 0xB6, 0x4D, 0xD7, 0x85, 0xC9, 0x74, 0x1F};  // 535FF9 ... je 536020
    CHECK(exe_is(0x535FF9, bit_zero) && 0x535FF9 + 8 + 0x1F == 0x536020);
    CHECK(kExtMoveTest.bytes[3] == kCarExtStateOffset && kExtMoveTest.addr + 12 + kExtMoveTest.bytes[11] == 0x536020);
    memcpy(&rel, kExtMoveTest.bytes + 15, 4);
    CHECK(kExtMoveTest.addr + kExtMoveTest.len + rel == 0x536112 && kMvValidateRet.addr == 0x536112);
}
