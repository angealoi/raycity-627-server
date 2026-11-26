// rc627gs area "extcell" (round 19, specs-20261125\round21-defects.md section 3; result
// specs-20261125\native-round19-ext2-key.md). No JS prototype; nothing of this has been run against a live client.
//
// An exterior key (item kind 23, e.g. 13961) opens one locked exterior cell of a car. 580 knows three such cells
// (36, 37, 38 = lock bits 1, 2, 4); the 627 client has a fourth, glass2 = equipped cell 44 = bit 8. The server's
// cell -> bit function 0x480500 answers 0 for 44, so PqOpenExteriorCell{cell 44} ends with result 2 (the client shows
// nothing, the key stays) and the fourth cell can never be opened.
//
//   ext2_key_slot44   0x480500 detoured: cell 44 -> bit 8, every other cell is answered by the server.
//                     Its two callers (the only `call 480500` of the EXE):
//                       0x5ABD8E  PqOpenExteriorCell 0x5AB7A0: the key now takes the server's own success path
//                                 (SetCarExtState with state | 8, GetCarExtState, car +54h, PcUpdateCarExtState, the
//                                 key removed, result 0; result 1 when bit 8 is already set). Bit and state are
//                                 whole bytes everywhere on that path: nothing masks them with 7.
//                       0x535FDB  move validator 0x535D70: an item can be put into the equipped cell 44 only when
//                                 the car's state has bit 8 (580: cell 44 was never locked). With move_serial_gate
//                                 (area "invmove") the same holds for requests with serials.
//                     The stored procedure SetCarExtState must accept a state above 7 (not this DLL): the installed
//                     one throws for it, which the handler answers with result 4.
#include <intrin.h>

#include "../common/log.h"
#include "gs.h"
#include "hook_table_extcell.h"
#include "hook_table_invmove.h"
#include "wire_extcell.h"

namespace rc627 {
namespace gs {
namespace {

const uintptr_t kReturnKeyHandler = 0x5ABD93, kReturnMoveValidator = 0x535FE0;

typedef uint32_t(__cdecl* CellBitFn)(uint32_t cell);  // cdecl, one stack argument (a pushed u8), answer in al
CellBitFn g_cell_bit_original = nullptr;
volatile LONG g_glass2_key = 0, g_glass2_move = 0, g_glass2_other = 0;

uint32_t __cdecl hook_cell_bit(uint32_t pushed) {
    const uint8_t cell = (uint8_t)pushed;  // the server reads `mov al, [ebp+8]`
    if (cell != kExtCellGlass2) return g_cell_bit_original(pushed);
    const uintptr_t from = (uintptr_t)_ReturnAddress();
    if (from == kReturnKeyHandler) {
        const LONG n = InterlockedIncrement(&g_glass2_key);
        if (n <= 20 || n % 1000 == 0)
            log_printf("extcell: PqOpenExteriorCell names cell %u (glass2) #%ld: lock bit %u (580: 0 = result 2)",
                       (unsigned)cell, n, (unsigned)kExtBitGlass2);
    } else if (from == kReturnMoveValidator) {
        const LONG n = InterlockedIncrement(&g_glass2_move);
        if (n <= 5)
            log_printf("extcell: move onto the equipped cell %u (glass2) #%ld: the validator 0x535D70 asks for lock bit "
                       "%u of the car (580: no lock on this cell) (first 5 logged)", (unsigned)cell, n,
                       (unsigned)kExtBitGlass2);
    } else {
        const LONG n = InterlockedIncrement(&g_glass2_other);
        if (n <= 5)
            log_printf("extcell: lock bit of cell %u asked from an unknown place 0x%08X #%ld", (unsigned)cell,
                       (unsigned)from, n);
    }
    return kExtBitGlass2;
}

bool install_slot44() {
    if (kExtKeyCall.addr + 10 + 5 != kReturnKeyHandler || kExtMoveCall.addr + 4 + 5 != kReturnMoveValidator ||
        kExtCellBit.addr + kExtCellBit.len != kExtCellBitBody.addr) {
        log_printf("extcell: the return addresses differ from the table");
        return false;
    }
    if (!expect(kExtCellBitBody) || !expect(kExtKeyKind) || !expect(kExtKeyCall) || !expect(kExtKeyBadCell) ||
        !expect(kExtKeyAlready) || !expect(kExtKeyNewState) || !expect(kExtKeyRet) || !expect(kExtReloadRead) ||
        !expect(kExtReloadStore) || !expect(kExtReloadNotice) || !expect(kExtLoadStore) || !expect(kExtMoveCall) ||
        !expect(kExtMoveTest) || !expect(kMvValidateRet))
        return false;
    if (kExtKeyCall.bytes[8] != kOpenExtReqCell || kExtKeyBadCell.bytes[8] != kOpenExtReplyResult ||
        kExtKeyBadCell.bytes[9] != kExtBadCell || kExtKeyAlready.bytes[5] != kCarExtStateOffset ||
        kExtKeyKind.bytes[12] != kItemKindExteriorKey || kExtMoveTest.bytes[3] != kCarExtStateOffset ||
        kExtCellBitBody.bytes[6] != kExtCellFirst || kExtCellBitBody.bytes[12] != kExtCellSecond ||
        kExtCellBitBody.bytes[18] != kExtCellThird) {
        log_printf("extcell: the table and wire_extcell.h disagree");
        return false;
    }
    if (!detour(kExtCellBit, hook_cell_bit, &g_cell_bit_original)) return false;
    log_printf("extcell: ext2_key_slot44=1: cell -> lock bit 0x480500 answers %u for the equipped cell %u (glass2, the "
               "fourth exterior cell of the 627 client); cells 36 / 37 / 38 = 1 / 2 / 4 are answered by the server. "
               "An exterior key opens it (PqOpenExteriorCell, state | %u) and the move validator 0x535D70 refuses an "
               "item for that cell while bit %u of the car is clear. SetCarExtState must accept a state above 7",
               (unsigned)kExtBitGlass2, (unsigned)kExtCellGlass2, (unsigned)kExtBitGlass2, (unsigned)kExtBitGlass2);
    return true;
}

}  // namespace

// Switch of this area (development only): ext2_key_slot44.
bool install_extcell() {
    bool ok = true;
    if (dev_switch(L"ext2_key_slot44")) ok = install_slot44() && ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
