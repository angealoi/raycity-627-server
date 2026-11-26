// Part of gs_image_test.cpp (included there): round 19, area "extcell", on the mapped GameServer image with the
// patches of the DLL applied (specs-20261125\native-round19-ext2-key.md).
//   bit        the detoured 0x480500 is called like its callers call it, for every cell value.
//   key        the fragment 0x5ABD84 of the PqOpenExteriorCell handler 0x5AB7A0 (cell of the request -> bit -> "bad
//              cell" or go on) is EXECUTED with the handler's frame; its two continuations (0x5ABDAB result 2,
//              0x5ABE68 go on) are `mov eax,N / ret` meanwhile.
//   move       the server's move validator 0x535D70 is EXECUTED on the fake session of round 17: an item goes into
//              the equipped cell 44 only when the car's state byte (+54h) has bit 8.
// Not run here: the rest of the key handler (database: SetCarExtState, GetCarExtState, the inventory).
// Uses r17:: (gs_image_round17.inc: fake session, definitions, validate), cm::, r12::read_log / log_has.
#include "../src/gs/hook_table_extcell.h"
#include "../src/gs/wire_extcell.h"

namespace r19 {

namespace ex = rc627::gs;

typedef char(__cdecl * CellBitFn)(uint32_t);

static void test_bit() {
    CHECK(*(unsigned char*)0x480500 == 0xE9 && in_dll(call_target(0x480500)));
    CHECK(memcmp((void*)ex::kExtCellBitBody.addr, ex::kExtCellBitBody.bytes, ex::kExtCellBitBody.len) == 0);  // behind the detour: the server's
    CHECK(call_target(0x5ABD8E) == (void*)0x480500 && call_target(0x535FDB) == (void*)0x480500);
    const CellBitFn bit = (CellBitFn)0x480500;
    for (uint32_t cell = 0; cell < 256; cell++) {
        CHECK((unsigned char)bit(cell) == ex::ext_cell_bit_627((unsigned char)cell));
        CHECK((unsigned char)bit(0xABCDEF00u | cell) == ex::ext_cell_bit_627((unsigned char)cell));  // only the byte is read
    }
    CHECK(bit(36) == 1 && bit(37) == 2 && bit(38) == 4 && bit(44) == 8 && bit(43) == 0 && bit(45) == 0 && bit(41) == 0);
}

// ---- key ---------------------------------------------------------------------------------------------------------------
static volatile uint32_t g_esp_before = 0, g_esp_delta = 0x7FFFFFFF, g_bit = 0;
static volatile uint32_t g_regs[3];

// Frame of 0x5AB7A0: [ebp-268h] request. Runs 0x5ABD84 and returns the marker of the continuation taken; g_bit =
// [ebp-3E1h].
__declspec(naked) static uint32_t __cdecl run_key(void* /*request*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        sub esp, 0x700
        mov eax, [ebp + 8]
        mov dword ptr [ebp - 0x268], eax
        mov byte ptr [ebp - 0x3E1], 0xEE
        mov ebx, 0x0B0B0B0B
        mov esi, 0x0E0E0E0E
        mov edi, 0x0D0D0D0D
        mov g_esp_before, esp
        mov ecx, 0x5ABD84
        call ecx
        mov ecx, g_esp_before
        sub ecx, esp
        mov g_esp_delta, ecx
        mov dword ptr [g_regs], ebx
        mov dword ptr [g_regs + 4], esi
        mov dword ptr [g_regs + 8], edi
        movzx ecx, byte ptr [ebp - 0x3E1]
        mov g_bit, ecx
        lea esp, [ebp - 12]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

enum { kBadCell = 1, kGoOn = 2 };

static uint32_t key(unsigned char cell) {
    unsigned char request[0x40];
    memset(request, 0, sizeof(request));
    request[0x2C] = cell;
    g_esp_delta = 0x7FFFFFFF;
    g_bit = 0xFFFF;
    const uint32_t taken = run_key(request);
    CHECK(g_esp_delta == 0 && g_regs[0] == 0x0B0B0B0B && g_regs[1] == 0x0E0E0E0E && g_regs[2] == 0x0D0D0D0D);
    return taken;
}

static void test_key() {
    CHECK(memcmp((void*)ex::kExtKeyCall.addr, ex::kExtKeyCall.bytes, ex::kExtKeyCall.len) == 0);  // the handler is the server's
    CHECK(memcmp((void*)ex::kExtKeyAlready.addr, ex::kExtKeyAlready.bytes, ex::kExtKeyAlready.len) == 0);
    CHECK(memcmp((void*)ex::kExtKeyNewState.addr, ex::kExtKeyNewState.bytes, ex::kExtKeyNewState.len) == 0);

    static const unsigned char bad_cell[] = {0xB8, kBadCell, 0, 0, 0, 0xC3};
    static const unsigned char go_on[] = {0xB8, kGoOn, 0, 0, 0, 0xC3};
    cm::Saved s_bad, s_go;
    cm::stub(&s_bad, 0x5ABDAB, bad_cell, sizeof(bad_cell));
    cm::stub(&s_go, 0x5ABE68, go_on, sizeof(go_on));

    // the 21st live run: the key on the glass2 cell (580: result 2)
    CHECK(key(44) == kGoOn && g_bit == 8);
    CHECK(key(36) == kGoOn && g_bit == 1);
    CHECK(key(37) == kGoOn && g_bit == 2);
    CHECK(key(38) == kGoOn && g_bit == 4);
    // every other cell is still "bad cell"
    static const unsigned char others[] = {0, 1, 35, 39, 40, 41, 42, 43, 45, 46, 47, 48, 255};
    for (unsigned char cell : others) CHECK(key(cell) == kBadCell && g_bit == 0);

    cm::restore(&s_bad);
    cm::restore(&s_go);
    CHECK(memcmp((void*)ex::kExtKeyBadCell.addr, ex::kExtKeyBadCell.bytes, ex::kExtKeyBadCell.len) == 0);
    // what the handler then does with bit 8 and the car's byte (the server's `and` / `or`, wire_extcell.h copies them)
    CHECK(ex::ext_open_result(0, 7) == ex::kExtBadCell);
    CHECK(ex::ext_open_result(8, 7) == ex::kExtOpened && ex::ext_open_result(8, 15) == ex::kExtAlreadyOpen);
}

// ---- move ----------------------------------------------------------------------------------------------------------------
static void test_move() {
    r17::make_session();
    cm::Saved s_lookup, s_release, s_class;
    cm::jump_stub(&s_lookup, 0x483610, (void*)r17::fake_lookup);
    cm::stub(&s_release, 0x401CE0, cm::kRet, 1);
    cm::stub(&s_class, 0x6BF980, r17::kCarClass, sizeof(r17::kCarClass));

    const uint32_t glass2 = 13990, ext1 = 13991;
    const uint16_t glass2_kind = (uint16_t)((r17::CellKindFn)0x47F990)(44), ext1_kind = (uint16_t)((r17::CellKindFn)0x47F990)(36);
    CHECK(glass2_kind != 0 && ext1_kind != 0);
    r17::add_def(glass2, glass2_kind);
    r17::add_def(ext1, ext1_kind);
    using r17::kEquipped;
    using r17::kGarage;
    using r17::validate;

    static const struct { unsigned char state; bool cell44, cell36; } rows[] = {
        {0, false, false}, {7, false, true}, {8, true, false}, {15, true, true}, {1, false, true}, {14, true, false}};
    for (const auto& row : rows) {
        r17::g_car[0x54] = row.state;
        CHECK(validate(kGarage, 3, glass2, kEquipped, 44, 0) == row.cell44);  // 580: accepted with any state
        CHECK(validate(kGarage, 3, ext1, kEquipped, 36, 0) == row.cell36);    // as before
        // taking an item off is not a question of the lock
        CHECK(validate(kEquipped, 44, glass2, kGarage, 3, 0));
        CHECK(validate(kEquipped, 36, ext1, kGarage, 3, 0));
    }
    // the item must still fit the cell
    r17::g_car[0x54] = 15;
    CHECK(!validate(kGarage, 3, ext1, kEquipped, 44, 0) || glass2_kind == ext1_kind);
    // a cell without a lock bit does not ask the car's byte
    r17::g_car[0x54] = 0;
    const uint32_t part = 13992;
    r17::add_def(part, (uint16_t)((r17::CellKindFn)0x47F990)(1));
    CHECK(validate(kGarage, 3, part, kEquipped, 1, 0));

    cm::restore(&s_lookup);
    cm::restore(&s_release);
    cm::restore(&s_class);
    free(r17::g_session);
}

static void test_extcell(size_t log_start) {
    test_bit();
    test_key();
    test_move();

    char* log = r12::read_log(log_start);
    CHECK(log != nullptr);
    CHECK(r12::log_has(log, "extcell: ext2_key_slot44=1: cell -> lock bit 0x480500 answers 8 for the equipped cell 44 (glass2"));
    CHECK(r12::log_has(log, "extcell: PqOpenExteriorCell names cell 44 (glass2) #1: lock bit 8 (580: 0 = result 2)"));
    CHECK(r12::log_has(log, "extcell: move onto the equipped cell 44 (glass2) #1: the validator 0x535D70 asks for lock bit 8"));
    CHECK(r12::log_has(log, "extcell: lock bit of cell 44 asked from an unknown place"));  // this test's direct calls
    CHECK(!r12::log_has(log, "area extcell: FAILED"));
    free(log);
}

}  // namespace r19
