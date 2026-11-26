// rc627gs area "invmove" (round 17): the rules of h_invmove.cpp that can be tested without the server
// (tests\gs_tests_invmove.cpp). Win32-free.
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace gs {

// ---- the inventories of a session, as the move validator 0x535D70 knows them -------------------------------------------
// `this` of the validator = session + 0xAE0, an array of dwords: [1] garage, [5] an inventory of unknown purpose
// ("box 5"), [6..11] the six storages, [16] the car (pointer), [17] the equipped inventory, [18] the trunk.
const size_t kMoveInvBase = 0xAE0;  // session offset
const size_t kMoveInvGarage = 1, kMoveInvBox5 = 5, kMoveInvStorage = 6, kMoveInvCar = 16, kMoveInvEquipped = 17,
             kMoveInvTrunk = 18;
const size_t kMoveStorageCount = 6;

// Inventory codes of 0x535D70 (its own numbering, not the InventoryType of the database).
enum : uint8_t { kMvNone = 0, kMvEquipped = 1, kMvGarage = 2, kMvTrunk = 3, kMvStorage = 4, kMvBox5 = 5 };

struct MoveInventories {
    uint32_t garage, equipped, trunk, box5;
    uint32_t storage[kMoveStorageCount];
};

inline void move_inventories_read(const uint32_t* inv, MoveInventories* out) {
    out->garage = inv[kMoveInvGarage];
    out->equipped = inv[kMoveInvEquipped];
    out->trunk = inv[kMoveInvTrunk];
    out->box5 = inv[kMoveInvBox5];
    for (size_t i = 0; i < kMoveStorageCount; i++) out->storage[i] = inv[kMoveInvStorage + i];
}

// The two if-chains of 0x535D70 (0x535DA8 source, 0x535E19 destination), in the server's order: garage, equipped,
// trunk, box 5, then the storages. The destination chain writes the code 5 to the SOURCE variable (0x535E57
// `mov byte [ebp-5],5`, [ebp-1Dh] is the destination), so a move into box 5 has destination code 0 and is refused:
// kept as it is (580 behaviour of the path without serials).
inline void move_codes(const MoveInventories& m, uint32_t from, uint32_t to, uint8_t* from_code, uint8_t* to_code) {
    uint8_t f = kMvNone, t = kMvNone;
    if (from == m.garage) f = kMvGarage;
    else if (from == m.equipped) f = kMvEquipped;
    else if (from == m.trunk) f = kMvTrunk;
    else if (from == m.box5) f = kMvBox5;
    else
        for (size_t i = 0; i < kMoveStorageCount; i++)
            if (m.storage[i] == from) f = kMvStorage;
    if (to == m.garage) t = kMvGarage;
    else if (to == m.equipped) t = kMvEquipped;
    else if (to == m.trunk) t = kMvTrunk;
    else if (to == m.box5) f = kMvBox5;
    else
        for (size_t i = 0; i < kMoveStorageCount; i++)
            if (m.storage[i] == to) t = kMvStorage;
    *from_code = f;
    *to_code = t;
}

// The source / destination table of 0x535D70 (jump table 0x536118 on the destination code):
//   equipped <- equipped, garage      garage <- equipped, garage, box 5      trunk <- trunk      storage <- garage, storage
inline bool move_combo_allowed(uint8_t from_code, uint8_t to_code) {
    switch (to_code) {
        case kMvEquipped: return from_code == kMvEquipped || from_code == kMvGarage;
        case kMvGarage: return from_code == kMvEquipped || from_code == kMvGarage || from_code == kMvBox5;
        case kMvTrunk: return from_code == kMvTrunk;
        case kMvStorage: return from_code == kMvGarage || from_code == kMvStorage;
        default: return false;
    }
}

// ---- the request PqMoveInventoryItem as the handler 0x55EC20 reads it ------------------------------------------------------
const size_t kMoveReqSerialsBegin = 0x14, kMoveReqSerialsEnd = 0x18;  // vector<u64>
const size_t kMoveReqFrom = 0x20, kMoveReqFromCell = 0x24, kMoveReqItem = 0x28, kMoveReqTo = 0x38, kMoveReqToCell = 0x3C,
             kMoveReqTarget = 0x40;
const size_t kItemDefKindOffset = 0x16;  // u16
const uint32_t kItemKindPaint = 101;     // 65h: the handler's "overwrite" path (OverwriteCarInventoryItem)
const uint32_t kItemKindDealGoods = 3;   // the only kind the trunk loader 0x531D90 accepts
const uint8_t kSaberCell = 41;           // 29h

// What the handler's serial path does with a request (0x55FDE3): kind 101 from another inventory onto the equipped
// one is the paint overwrite, everything else is the merge by serial.
inline bool move_is_paint_overwrite(uint32_t item_kind, uint32_t from, uint32_t to, uint32_t equipped) {
    return item_kind == kItemKindPaint && from != equipped && to == equipped;
}

// The gate of the serial path. `validator` is the answer of the server's 0x535D70 for the same six values (asked
// only when it is needed: pass a callable).
//   1. the source / destination table above, for every request;
//   2. the whole validator (item kind against the cell, cells 36..38, rental car, cell of the replaced item) for
//      every request but the paint overwrite, whose cell rules the handler never applied to this path (the 627
//      client's paint requests have not been read: only the table is asked of them).
enum MoveGate : uint8_t { kMoveGatePass = 0, kMoveGateCombination = 1, kMoveGateValidator = 2 };
template <class Validator>
inline MoveGate move_serial_gate_rule(uint8_t from_code, uint8_t to_code, bool paint_overwrite, Validator validator) {
    if (!move_combo_allowed(from_code, to_code)) return kMoveGateCombination;
    if (paint_overwrite) return kMoveGatePass;
    return validator() ? kMoveGatePass : kMoveGateValidator;
}

// Round 22 (specs-20261125\round29-defects.md section 3): the target the validator is asked with.
// The tail of 0x535D70 (0x536093) answers 1 for target == 0 and otherwise switches on the SOURCE code - 1 with
// `cmp 3 / ja 53610C`: the box (5) has no case, so every box source with a target is refused. The "receive" button
// of the conversion window is exactly that request: the result box onto a garage cell that already holds the same
// item (target = that item). 580 never asked the validator on the serial path, so the request went through; the
// gate of round 17 asked it and refused every one (29th live run: 100001993 cell 0 -> garage cell 18, target 11838).
// For box -> garage the validator is asked WITHOUT the target: the source / destination table and everything the
// validator checks for a move onto a free cell stay. Whether the stack may take the rows (same item, binding, stack
// limit) is decided where 580 decided it: the handler's serial path and MergeCarInventoryItem.
// Every other pair keeps its target (the validator's own cases: equipped -> cell of the replaced item, garage /
// trunk / storage -> 1).
inline uint32_t move_validator_target(uint8_t from_code, uint8_t to_code, uint32_t target, bool box_stack_rule) {
    return box_stack_rule && from_code == kMvBox5 && to_code == kMvGarage ? 0 : target;
}

// ---- trunk loader 0x531D90: rows that are not deal goods are left out ------------------------------------------------------
// `rows` are the row objects of GetTrunkItem (4 byte pointers, in result order). The rows whose kind (asked through
// `kind_of(row)`, 0xFFFFFFFF = no definition) is 3 are moved to the front in their order, the others behind them in
// their order; the answer is the number of rows in front. Nothing is removed: the vector still owns every row.
template <class KindOf>
inline uint32_t trunk_rows_partition(void** rows, uint32_t count, KindOf kind_of, void** scratch) {
    uint32_t good = 0, bad = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (kind_of(rows[i]) == kItemKindDealGoods) rows[good++] = rows[i];
        else scratch[bad++] = rows[i];
    }
    for (uint32_t i = 0; i < bad; i++) rows[good + i] = scratch[i];
    return good;
}
const size_t kTrunkRowSerial = 0x18, kTrunkRowCell = 0x24, kTrunkRowItem = 0x2C;
const uint32_t kTrunkRowsMax = 256;  // the cell number is a byte; more rows than this are passed on unfiltered

}  // namespace gs
}  // namespace rc627
