// rc627gs area "invmove" (round 17, specs-20261125\inventory-move-failures.md sections 1, 2 and 6; result
// specs-20261125\native-round17-saber-unequip-gate.md). No JS prototype; nothing of this has been run against a live
// client.
//
// PqMoveInventoryItem (handler 0x55EC20) asks the validator 0x535D70 only when the request carries no serials.
//
//   saber_unequip       M1  0x535EB1 `jnz` -> `jmp`: the validator no longer refuses the equipped cell 41 (saber)
//                           as a source. The 627 client has no PqSaverRelease; it takes a saber off with a plain
//                           PqMoveInventoryItem to the first free garage cell. Taking it off is FREE (ARBITRARY /
//                           inferred: 580 consumed a saber remover in PqSaverRelease, the 627 client cannot name
//                           one). The destination rules stay: cell 41 can only go to the garage.
//                           The abilities follow by the handler's own code: after the move it loads both
//                           inventories again and, when the source (0x5611B6) or the destination (0x5613EB) is the
//                           equipped one, calls 0x5A80E0 with the loaded inventory - cell 41 is no longer in it.
//   move_serial_gate    M2  0x55F029 `je 55FDE3` -> `jmp stub`: a request WITH serials (580: no check at all, any
//                           item into any inventory and cell) is asked the same question first. Refused = the
//                           handler's own refusal 0x55F075 (PrMoveInventoryItem result 0, as the path without
//                           serials answers). Rule: wire_invmove.h move_serial_gate_rule. Not what 580 does.
//   move_box_stack      M2b (round 22, specs-20261125ound29-defects.md section 3; no patch of its own, a rule of
//                           the M2 gate) box -> garage is asked of the validator WITHOUT the target item. 0x535D70
//                           refuses every box source that has a target (0x5360AD: source code - 1 > 3), which is
//                           what the "receive" button of the conversion window sends: the result box onto the
//                           garage cell that already holds the same item. 580 did not ask the validator on this
//                           path; the stack rules are the handler's and MergeCarInventoryItem's as before.
//   trunk_nondeal_skip  M3  0x531EB1 (trunk loader 0x531D90, the row count) -> `jmp stub`: rows of GetTrunkItem
//                           whose item is not deal goods (kind 3) or has no definition are moved behind the others
//                           and left out of the count, so the loop never reaches its `int 3` (0x532165) or reads a
//                           null definition (0x532108). The rows stay in the database; the server and the client do
//                           not see them. 580: the process stops.
//
// M2 and M3 are entered by `jmp` with the frame of their function (ebp based, nothing pushed) and leave by
// `push address / ret`.
#include <cstdio>
#include <cstring>

#include "../common/log.h"
#include "gs.h"
#include "hook_table_core.h"
#include "hook_table_invmove.h"
#include "hook_table_rune.h"
#include "reg.h"
#include "wire_invmove.h"

namespace rc627 {
namespace gs {
namespace {

const uintptr_t kItemManager = 0x9649A8;

// ---- M1 --------------------------------------------------------------------------------------------------------------------
bool install_saber_unequip() {
    if (!expect(kMvSaberCell) || !expect(kMvValidate) || !expect(kMvValidateRet)) return false;
    if (kMvSaberCell.bytes[15] != kSaberCell || kMvSaberCell.bytes[16] != 0x75 || kMvSaberCell.bytes[17] != 0x07) {
        log_printf("invmove: the table and wire_invmove.h disagree about the saber cell test");
        return false;
    }
    static const uint8_t jmp_short[] = {0xEB, 0x07};
    if (!patch_bytes("saber_unequip(0x535EB1)", kMvSaberCell.addr + 16, kMvSaberCell.bytes + 16, jmp_short, 2))
        return false;
    log_printf("invmove: saber_unequip=1: the move validator 0x535D70 accepts the equipped cell %u (saber) as a source; "
               "taking a saber off is a plain PqMoveInventoryItem to the garage and costs nothing (ARBITRARY: 580 "
               "consumed a saber remover in PqSaverRelease, which the 627 client does not have)", (unsigned)kSaberCell);
    return true;
}

// ---- M2 --------------------------------------------------------------------------------------------------------------------
// 0x535D70: thiscall(ecx = session + 0AE0h, from, fromCell, item, to, toCell, target) retn 18h -> al
typedef uint32_t(__fastcall* ValidateFn)(void* inventories, void* edx, uint32_t from, uint32_t from_cell, uint32_t item,
                                         uint32_t to, uint32_t to_cell, uint32_t target);
volatile LONG g_gate_refused = 0, g_gate_passed = 0, g_gate_box_stack = 0;
bool g_box_stack_rule = false;  // switch move_box_stack, set in DllMain only

// 1 = go on with the serial path (0x55FDE3), 0 = the handler's refusal (0x55F075).
int __cdecl move_serial_gate(uint8_t* conn, const uint8_t* request, const uint8_t* definition) {
    uint8_t* const inventories = conn + kMoveInvBase;
    MoveInventories m;
    move_inventories_read((const uint32_t*)inventories, &m);
    const uint32_t from = *(const uint32_t*)(request + kMoveReqFrom), to = *(const uint32_t*)(request + kMoveReqTo);
    const uint32_t from_cell = request[kMoveReqFromCell], to_cell = request[kMoveReqToCell];
    const uint32_t item = *(const uint32_t*)(request + kMoveReqItem), target = *(const uint32_t*)(request + kMoveReqTarget);
    const uint32_t serials = (uint32_t)((*(const uint32_t*)(request + kMoveReqSerialsEnd) -
                                         *(const uint32_t*)(request + kMoveReqSerialsBegin)) >> 3);
    const uint32_t kind = definition ? *(const uint16_t*)(definition + kItemDefKindOffset) : 0;
    uint8_t from_code, to_code;
    move_codes(m, from, to, &from_code, &to_code);
    const bool paint = move_is_paint_overwrite(kind, from, to, m.equipped);
    // round 22: the result box onto a garage stack is asked without its target (wire_invmove.h)
    const uint32_t asked_target = move_validator_target(from_code, to_code, target, g_box_stack_rule);
    const MoveGate gate = move_serial_gate_rule(from_code, to_code, paint, [&]() {
        return (((ValidateFn)kMvValidate.addr)(inventories, nullptr, from, from_cell, item, to, to_cell, asked_target) & 0xFF) != 0;
    });
    const uint32_t character = *(const uint32_t*)(conn + kConnCharacter);
    if (gate == kMoveGatePass && asked_target != target) {
        const LONG n = InterlockedIncrement(&g_gate_box_stack);
        if (n <= 20 || n % 1000 == 0)
            log_printf("invmove: box -> garage stack #%ld (character %u): item %u, %u serial(s) from inventory %u cell %u "
                       "onto garage %u cell %u, target item %u: the validator 0x535D70 was asked without the target and "
                       "accepts (it refuses every box source with a target); the stack is checked by the handler and "
                       "MergeCarInventoryItem", n, (unsigned)character, (unsigned)item, (unsigned)serials, (unsigned)from,
                       (unsigned)from_cell, (unsigned)to, (unsigned)to_cell, (unsigned)target);
    }
    if (gate == kMoveGatePass) {
        const LONG n = InterlockedIncrement(&g_gate_passed);
        if (n <= 5)
            log_printf("invmove: move with %u serial(s) passes the gate #%ld (character %u): item %u (kind %u) from "
                       "inventory %u (code %u) cell %u to %u (code %u) cell %u%s (first 5 logged)", (unsigned)serials, n,
                       (unsigned)character, (unsigned)item, (unsigned)kind, (unsigned)from, (unsigned)from_code,
                       (unsigned)from_cell, (unsigned)to, (unsigned)to_code, (unsigned)to_cell,
                       paint ? ", paint overwrite: source / destination table only" : "");
        return 1;
    }
    const LONG n = InterlockedIncrement(&g_gate_refused);
    if (n <= 20 || n % 1000 == 0)
        log_printf("invmove: move with %u serial(s) refused #%ld (character %u): item %u (kind %u) from inventory %u "
                   "(code %u) cell %u to %u (code %u) cell %u, target item %u: %s -> PrMoveInventoryItem result 0 "
                   "(580 would move it unchecked; codes: 1 equipped, 2 garage, 3 trunk, 4 storage, 5 box, 0 unknown)",
                   (unsigned)serials, n, (unsigned)character, (unsigned)item, (unsigned)kind, (unsigned)from,
                   (unsigned)from_code, (unsigned)from_cell, (unsigned)to, (unsigned)to_code, (unsigned)to_cell,
                   (unsigned)target,
                   gate == kMoveGateCombination ? "this source / destination pair is not allowed"
                                                : "the validator 0x535D70 refuses it (item against cell, cell lock, "
                                                  "rental car or replaced item)");
    return 0;
}

// At 0x55F029. Replaced: je 55FDE3 (taken when edx = 0: the request has serials; falls through to 55F02F).
__declspec(naked) void stub_move_gate() {
    __asm {
        test edx, edx
        jnz no_serials
        push dword ptr [ebp - 0x14]
        push dword ptr [ebp - 0x10]
        push dword ptr [ebp - 0xFD8]
        call move_serial_gate
        add esp, 12
        test eax, eax
        jz refused
        push 0x55FDE3
        ret
    refused:
        push 0x55F075
        ret
    no_serials:
        push 0x55F02F
        ret
    }
}

bool install_move_gate() {
    if (kMvPathA.addr != 0x55F02F || kMvRefuse.addr != 0x55F075 || kMvSerialPath.addr != 0x55FDE3 ||
        kMvSerialTest.addr + kMvSerialTest.len != kMvSerialBranch.addr ||
        kMvSerialBranch.addr + kMvSerialBranch.len != kMvPathA.addr || kMvSerialBranch.len != 6) {
        log_printf("invmove: the gate stub's addresses differ from the table");
        return false;
    }
    if (!expect(kMvValidate) || !expect(kMvValidateRet) || !expect(kMvFrame) || !expect(kMvResultInit) ||
        !expect(kMvSerialTest) || !expect(kMvPathA) || !expect(kMvValidateCallA) || !expect(kMvRefuse) ||
        !expect(kMvSerialPath))
        return false;
    int32_t rel;
    memcpy(&rel, kMvSerialBranch.bytes + 2, 4);
    if (kMvSerialBranch.addr + 6 + rel != kMvSerialPath.addr) {
        log_printf("invmove: the replaced branch does not go to the serial path of the table");
        return false;
    }
    uint8_t code[6] = {0xE9, 0, 0, 0, 0, 0x90};
    const int32_t jump = (int32_t)((uintptr_t)stub_move_gate - (kMvSerialBranch.addr + 5));
    memcpy(code + 1, &jump, 4);
    if (!patch_bytes("move_serial_gate(0x55F029)", kMvSerialBranch.addr, kMvSerialBranch.bytes, code, sizeof(code)))
        return false;
    log_printf("invmove: move_serial_gate=1: PqMoveInventoryItem with serials is checked before the database call: "
               "source / destination table of the validator 0x535D70 for every request, the whole validator for all "
               "but the paint overwrite (kind 101 onto the equipped inventory); refused = result 0 (580: no check on "
               "this path, equipment could be moved into the trunk and stop the server at the next trunk load)");
    return true;
}

// ---- M3 --------------------------------------------------------------------------------------------------------------------
typedef void**(__fastcall* ItemDefFn)(void* table, void* edx, void** out, uint32_t item_id);
volatile LONG g_trunk_skipped = 0;

uint32_t row_kind(const void* row) {
    void* def = nullptr;
    ((ItemDefFn)kItemDefFind.addr)((void*)kItemManager, nullptr, &def, *(const uint32_t*)((const uint8_t*)row + kTrunkRowItem));
    if (!def) return 0xFFFFFFFFu;
    const uint32_t kind = *(const uint16_t*)((const uint8_t*)def + kItemDefKindOffset);
    reg::release(def);
    return kind;
}

// `rows` = the vector at [ebp-0B0h] (begin, end). Returns the number of rows the loop may build items from.
uint32_t __cdecl trunk_rows_filter(void*** rows, uint32_t character, uint32_t inventory) {
    void** const begin = rows[0];
    const uint32_t count = (uint32_t)(rows[1] - begin);
    if (count == 0 || count > kTrunkRowsMax) return count;
    void* scratch[kTrunkRowsMax];
    const uint32_t good = trunk_rows_partition(begin, count, row_kind, scratch);
    for (uint32_t i = good; i < count; i++) {
        const LONG n = InterlockedIncrement(&g_trunk_skipped);
        if (n > 20 && n % 1000 != 0) continue;
        const uint8_t* row = (const uint8_t*)begin[i];
        const uint32_t kind = row_kind(row);
        char kind_text[32];
        if (kind == 0xFFFFFFFFu) strcpy(kind_text, "no definition");
        else sprintf(kind_text, "kind %u", (unsigned)kind);
        log_printf("invmove: trunk row skipped #%ld (character %u, trunk inventory %u): serial %u cell %u item %u (%s) is "
                   "not deal goods (kind 3); the row stays in the database and is not loaded (580: int 3 at 0x532165)",
                   n, (unsigned)character, (unsigned)inventory, (unsigned)*(const uint32_t*)(row + kTrunkRowSerial),
                   (unsigned)row[kTrunkRowCell], (unsigned)*(const uint32_t*)(row + kTrunkRowItem), kind_text);
    }
    return good;
}

// At 0x531EB1. Replaced: the count of the row vector -> [ebp-0F4h]; continues at 0x531ED7.
__declspec(naked) void stub_trunk_count() {
    __asm {
        push dword ptr [ebp + 0x10]
        push dword ptr [ebp + 0x0C]
        lea eax, [ebp - 0xB0]
        push eax
        call trunk_rows_filter
        add esp, 12
        mov dword ptr [ebp - 0xF4], eax
        push 0x531ED7
        ret
    }
}

bool install_trunk_skip() {
    if (kTrunkResume.addr != 0x531ED7 || kTrunkCount.addr + kTrunkCount.len != kTrunkResume.addr) {
        log_printf("invmove: the trunk stub's addresses differ from the table");
        return false;
    }
    if (!expect(kTrunkArgs) || !expect(kTrunkResume) || !expect(kTrunkRowLoad) || !expect(kTrunkRowItemRead) ||
        !expect(kTrunkKindTest) || !expect(kTrunkAssert) || !expect(kTrunkRet) || !expect(kItemDefFind) ||
        !expect(kReleasePacket))
        return false;
    if (kTrunkRowItemRead.bytes[2] != kTrunkRowItem || kTrunkKindTest.bytes[9] != kItemDefKindOffset ||
        kTrunkKindTest.bytes[12] != kItemKindDealGoods) {
        log_printf("invmove: the table and wire_invmove.h disagree about the trunk rows");
        return false;
    }
    if (!expect(kTrunkCount)) return false;
    uint8_t code[6] = {0xE9, 0, 0, 0, 0, 0x90};  // over `lea eax,[ebp-0B0h]`; the dead rest keeps its bytes
    const int32_t jump = (int32_t)((uintptr_t)stub_trunk_count - (kTrunkCount.addr + 5));
    memcpy(code + 1, &jump, 4);
    if (!patch_bytes("trunk_nondeal_skip(0x531EB1)", kTrunkCount.addr, kTrunkCount.bytes, code, sizeof(code)))
        return false;
    log_printf("invmove: trunk_nondeal_skip=1: the trunk loader 0x531D90 leaves out rows that are not deal goods (kind 3) "
               "or have no item definition instead of stopping the server (int 3 at 0x532165)");
    return true;
}

// Tail of the validator the box rule relies on: target == 0 -> 1; otherwise source code - 1 > 3 (the box, 5) -> 0.
bool install_box_stack() {
    if (!expect(kMvTargetTail) || !expect(kMvTargetRefuse) || !expect(kMvTargetTable)) return false;
    // cmp [ebp+1Ch],0 (the target) ... sub eax,1 / cmp [ebp-78h],3 / ja 53610C / jmp [ecx*4+536128h]
    uint32_t table;
    memcpy(&table, kMvTargetTail.bytes + 38, 4);
    if (kMvTargetTail.bytes[2] != 0x1C || kMvTargetTail.bytes[22] != 1 || kMvTargetTail.bytes[29] != kMvStorage - 1 ||
        kMvTargetTail.bytes[30] != 0x77 || kMvTargetTail.addr + 32 + kMvTargetTail.bytes[31] != kMvTargetRefuse.addr ||
        table != kMvTargetTable.addr || kMvBox5 - 1 <= kMvTargetTail.bytes[29]) {
        log_printf("invmove: the table and wire_invmove.h disagree about the validator's target switch");
        return false;
    }
    g_box_stack_rule = true;
    log_printf("invmove: move_box_stack=1: a move with serials from the result box onto a garage cell is asked of the "
               "validator 0x535D70 without its target item (the conversion window's \"receive\": the validator refuses "
               "every box source with a target, 580 did not ask it on this path); other pairs keep their target");
    return true;
}

}  // namespace

// Switches of this area (development only): saber_unequip, move_serial_gate, move_box_stack, trunk_nondeal_skip.
bool install_invmove() {
    bool ok = true;
    if (dev_switch(L"saber_unequip")) ok = install_saber_unequip() && ok;
    const bool gate = dev_switch(L"move_serial_gate");
    if (gate) ok = install_move_gate() && ok;
    // a rule of the gate: asked always (so the switch is listed), in effect only with the gate
    if (dev_switch(L"move_box_stack") && gate) ok = install_box_stack() && ok;
    if (dev_switch(L"trunk_nondeal_skip")) ok = install_trunk_skip() && ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
