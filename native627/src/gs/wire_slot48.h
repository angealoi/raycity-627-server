// rc627gs area "slot48": the parts that need no server process (unit tested in tests\gs_tests_slot48.cpp).
//
// How the 580 server holds a car's equipment (static, GameServer 0x5A80E0 / 0x530F80): there is no per-car 42 entry
// structure. Equipped parts are rows of the car's equipment inventory (inventory type 1): the inventory object keeps
// a vector of 64 byte entries at +24 / +28, entry +8 = cell (u8), +24 = item id, +29 = 1 for an equipment
// definition, +40 / +44 / +48 = the three option values. The cell number travels to the database unchanged
// (RC_GetInventoryItem.InventoryCellNo, tinyint). The 42 wide arrays exist only as locals of the ability
// recalculation and inside the objects that are serialized with a fixed cell count (OcParamCar, StockCarDef,
// PqNewCharacter). So cells 42..47 need: the move check (area "appearance"), the recalculation, and those objects.
#pragma once
#include <intrin.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "../codec/slot48_codec.h"
#include "wire_car.h"

namespace rc627 {
namespace gs {

const int kSlot48Legacy = codec::kEquipCellsLegacy;  // 42
const int kSlot48Kr = codec::kEquipCellsKr;          // 48
const int kSlot48Ext = codec::kEquipCellsExt;        // 6
const int kSlot48Glass2 = 44;                        // the one cell the 627 client leaves out of the set bonuses

// ---- ability recalculation ------------------------------------------------------------------------------------------
// Inventory object layout used by 0x5A80E0.
const int kInvItemsBegin = 24;
const int kInvItemsEnd = 28;
const int kInvItemSize = 64;
const int kInvItemCell = 8;
const int kInvItemId = 24;
const int kInvItemClass = 29;
const int kInvItemOptions = 40;

// What 0x5A80E0 does for the cells 0..41, for the cells 42..47: ids[cell - 42] and options[3 * (cell - 42) + k].
// Returns the number of cells found.
inline int slot48_collect(const uint8_t* inventory, uint32_t ids[kSlot48Ext], uint32_t options[3 * kSlot48Ext]) {
    memset(ids, 0, 4 * kSlot48Ext);
    memset(options, 0, 4 * 3 * kSlot48Ext);
    if (!inventory) return 0;
    const uint8_t* begin;
    const uint8_t* end;
    memcpy(&begin, inventory + kInvItemsBegin, sizeof(begin));
    memcpy(&end, inventory + kInvItemsEnd, sizeof(end));
    if (!begin || end < begin) return 0;
    int found = 0;
    const size_t count = (size_t)(end - begin) / kInvItemSize;
    for (size_t i = 0; i < count; i++) {
        const uint8_t* item = begin + i * kInvItemSize;
        const uint8_t cell = item[kInvItemCell];
        if (item[kInvItemClass] != 1 || cell < kSlot48Legacy || cell >= kSlot48Kr) continue;
        memcpy(&ids[cell - kSlot48Legacy], item + kInvItemId, 4);
        memcpy(&options[3 * (cell - kSlot48Legacy)], item + kInvItemOptions, 12);
        found++;
    }
    return found;
}

// The 48 wide arguments for the widened 0x6C32B0: the caller's 42 ids / 126 options, then the cells 42..47.
// Rules of the 627 client (static, client 0x48BB5E set collector and 0xCBCFEA ability sum):
//   - set bonuses look at the cells 0..26 and 39..47 except 44 (glass2): the id of cell 44 is passed as 0, so the
//     cell has no definition for 0x6C32B0 and its options are skipped too (the client skips them by cell number).
//   - instance options: slot48_option_groups below (round 15; until then the server stopped at cell 27).
struct Slot48CalcArgs {
    uint32_t ids[kSlot48Kr];
    uint32_t options[3 * kSlot48Kr];
};
inline void slot48_calc_args(const uint32_t* ids42, const uint32_t* options126, const uint32_t ext_ids[kSlot48Ext],
                             const uint32_t ext_options[3 * kSlot48Ext], Slot48CalcArgs* out) {
    memset(out, 0, sizeof(*out));
    if (ids42) memcpy(out->ids, ids42, 4 * kSlot48Legacy);
    if (options126) memcpy(out->options, options126, 4 * 3 * kSlot48Legacy);
    if (ext_ids) memcpy(out->ids + kSlot48Legacy, ext_ids, 4 * kSlot48Ext);
    if (ext_options) memcpy(out->options + 3 * kSlot48Legacy, ext_options, 4 * 3 * kSlot48Ext);
    out->ids[kSlot48Glass2] = 0;
}

// ---- instance options (round 15, defect D1) ---------------------------------------------------------------------------
// Which option groups one instance option value of an equipped cell contributes: the rule of the 627 client's
// ability sum 0xCBCFEA (static), which the server's 0x6C32B0 follows from now on. Returns the number of groups
// written to `out` (0..3); each is handed to 0x484700.
//   580 server:  (cell < 20 || cell > 23) && cell != 18 && cell < 27                -> the value is one group
//   627 client:  cells 20..23 never (the value is the decal's paint item)
//                cell 41 (saber): the value is one rune socket, 0 = no socket, 1 = empty socket; otherwise three
//                  10 bit groups, bits 20..29, 10..19, 0..9, each only if the one before is not 0 (client 0x48F76C)
//                cell < 27 (18 included), 39, 42, 43, 45, 46, 47                     -> the value is one group
//                27..38 (appearance 2), 40, 44                                       -> nothing
// Group ids are 1..973 in the definition data, so a paint item id (>= 3550) in a glass option finds no group on
// either side.
const uint32_t kSlot48Saber = 41;
inline bool slot48_option_cell(uint32_t cell) {
    return cell < 27 || cell == 39 || cell == 42 || cell == 43 || cell == 45 || cell == 46 || cell == 47;
}
inline int slot48_option_groups(uint32_t cell, uint32_t option, uint32_t out[3]) {
    out[0] = out[1] = out[2] = 0;
    if (option == 0 || (cell >= 20 && cell <= 23)) return 0;
    if (cell == kSlot48Saber) {
        if (option == 1) return 0;
        out[0] = (option >> 20) & 0x3FF;
        if (!out[0]) return 0;
        out[1] = (option >> 10) & 0x3FF;
        if (!out[1]) return 1;
        out[2] = option & 0x3FF;
        return out[2] ? 3 : 2;
    }
    if (!slot48_option_cell(cell)) return 0;
    out[0] = option;
    return 1;
}

// ---- PqNewCharacter --------------------------------------------------------------------------------------------------
// 580 object: 0xD4 bytes, u32 equipment[42] at +44 (the last member). With the factory patched to 0xEC bytes the
// handler's loop (bound 42 -> 48) reads equipment[42..47] at +212.
const int kNewCharEquip = 44;
const int kNewCharLegacySize = kNewCharEquip + 4 * kSlot48Legacy;  // 0xD4
const int kNewCharKrSize = kNewCharEquip + 4 * kSlot48Kr;          // 0xEC
inline void slot48_new_character_store(uint8_t* packet, const uint32_t ext[kSlot48Ext]) {
    if (ext) memcpy(packet + kNewCharLegacySize, ext, 4 * kSlot48Ext);
    else memset(packet + kNewCharLegacySize, 0, 4 * kSlot48Ext);
}
// The six ids of a 627 body that is still unconverted in the receive stream (cursor / end as in adapt_incoming).
inline bool slot48_new_character_peek(void* serializer, uint32_t out[kSlot48Ext]) {
    const uint8_t* stream = *(const uint8_t**)((const uint8_t*)serializer + 16);
    const uint8_t* cursor = *(const uint8_t* const*)(stream + 4);
    const uint8_t* end = *(const uint8_t* const*)(stream + 8);
    if (!cursor || end <= cursor || (size_t)(end - cursor) > 65531) return false;
    return codec::new_character_ext(cursor, (size_t)(end - cursor), out);
}

// ---- display cars (OcParamDisplayCar of the event XML) -------------------------------------------------------------
// The 580 object has ids[42] at +28, the packed option list at +196 (count) / +200, and one byte per cell at +704
// (never set by the XML loader). The items of the cells 42..47 are kept beside the object, keyed by its address;
// the fingerprint (car id + the 42 ids as they are when the loader finishes) tells an entry of an object that was
// freed and whose address is used again from the live one.
struct Slot48CarExt {
    uint32_t ids[kSlot48Ext];
    uint32_t options[3 * kSlot48Ext];
};
inline bool slot48_ext_empty(const Slot48CarExt& e) {
    for (int i = 0; i < kSlot48Ext; i++)
        if (e.ids[i]) return false;
    return true;
}
inline uint32_t slot48_car_fingerprint(const uint8_t* object) {
    uint32_t h = 2166136261u;
    for (int i = 24; i < 28 + 4 * kSlot48Legacy; i++) h = (h ^ object[i]) * 16777619u;
    return h ? h : 1;
}

template <int N = 64>
class Slot48CarTable {
    struct Entry {
        uintptr_t key;
        uint32_t fingerprint;
        Slot48CarExt ext;
    };
    Entry entries_[N];
    unsigned next_;
    volatile long lock_;
    void lock() {
        while (_InterlockedExchange(&lock_, 1) != 0) _mm_pause();
    }
    void unlock() { _InterlockedExchange(&lock_, 0); }

public:
    Slot48CarTable() : entries_(), next_(0), lock_(0) {}
    // Called when the loader has finished the object. An empty ext removes what the address held before.
    void put(const uint8_t* object, const Slot48CarExt& ext) {
        const uintptr_t key = (uintptr_t)object;
        lock();
        int at = -1;
        for (int i = 0; i < N; i++)
            if (entries_[i].key == key) at = i;
        if (slot48_ext_empty(ext)) {
            if (at >= 0) entries_[at].key = 0;
        } else {
            if (at < 0)
                for (int i = 0; i < N && at < 0; i++)
                    if (!entries_[i].key) at = i;
            if (at < 0) at = (int)(next_++ % (unsigned)N);
            entries_[at].key = key;
            entries_[at].fingerprint = slot48_car_fingerprint(object);
            entries_[at].ext = ext;
        }
        unlock();
    }
    bool get(const uint8_t* object, Slot48CarExt* out) {
        const uintptr_t key = (uintptr_t)object;
        bool found = false;
        lock();
        for (int i = 0; i < N; i++)
            if (entries_[i].key == key && entries_[i].fingerprint == slot48_car_fingerprint(object)) {
                *out = entries_[i].ext;
                found = true;
            }
        unlock();
        return found;
    }
};

// What the XML loader's item loop hands over for an <item no=...> it does not store itself (no >= 42).
struct Slot48Pending {
    const uint8_t* object;
    Slot48CarExt ext;
    int ignored;  // items with no >= 48
};
inline void slot48_pending_item(Slot48Pending* p, const uint8_t* object, uint32_t no, uint32_t id, uint32_t option1,
                                uint32_t option2, uint32_t option3) {
    if (p->object != object) {
        memset(p, 0, sizeof(*p));
        p->object = object;
    }
    if (no < (uint32_t)kSlot48Legacy || no >= (uint32_t)kSlot48Kr) {
        p->ignored++;
        return;
    }
    const int i = (int)no - kSlot48Legacy;
    p->ext.ids[i] = id;
    p->ext.options[3 * i] = option1;
    p->ext.options[3 * i + 1] = option2;
    p->ext.options[3 * i + 2] = option3;
}

// ---- OcParamCar::Write with the cells 42..47 ------------------------------------------------------------------------
// The 580 writer 0x456F30 for a 627 client (see ocparam_car_write in wire_car.h for the plain layout) with real
// values in the six new cells: ids after the 168 bytes at +28, and, when one of the new cells has an option, the
// option list expanded to 126 entries, extended to 144 and packed again. The per-cell bytes of 42..47 are 0 (the
// 580 server never sets that array for a display car). ext == null or empty: byte for byte ocparam_car_write(kr).
inline int ocparam_car_write48(const uint8_t* self, void* serializer, const OcParamCarFns& fns,
                               const Slot48CarExt* ext) {
    if (!ext || slot48_ext_empty(*ext)) return ocparam_car_write(self, serializer, fns, true);
    static const uint8_t zeros[kSlot48Ext] = {};
    auto u16at = [&](int off) { uint16_t v; memcpy(&v, self + off, 2); return (uint32_t)v; };
    auto u32at = [&](int off) { uint32_t v; memcpy(&v, self + off, 4); return v; };

    fns.base_write((void*)self, nullptr, serializer);
    void* w = writer_of(serializer);
    put8(w, self[24]);
    put16(w, u16at(26));
    put_bytes(w, self + 28, 4 * kSlot48Legacy);
    put_bytes(w, ext->ids, 4 * kSlot48Ext);

    const uint32_t count = u32at(196);
    bool any_option = false;
    for (int i = 0; i < 3 * kSlot48Ext; i++) any_option = any_option || (int32_t)ext->options[i] > 0;
    int32_t values[3 * kSlot48Kr];
    int32_t list[3 * kSlot48Kr + 1];
    int expanded = -1;
    if (any_option && count <= (uint32_t)(3 * kSlot48Legacy)) {
        int32_t packed[3 * kSlot48Legacy];
        memcpy(packed, self + 200, 4 * count);
        expanded = codec::rle_expand(packed, count, values, 3 * kSlot48Legacy);
    }
    if (expanded >= 0) {
        // a list that ends early leaves the rest empty, as the reader does
        for (int i = expanded; i < 3 * kSlot48Legacy; i++) values[i] = 0;
        memcpy(values + 3 * kSlot48Legacy, ext->options, 4 * 3 * kSlot48Ext);
        const uint32_t n = codec::rle_pack(values, 3 * kSlot48Kr, list);
        put32(w, n);
        put_bytes(w, list, (int)(4 * n));
    } else {
        put32(w, count);
        put_bytes(w, self + 200, (int)(4 * count));
    }
    put_bytes(w, self + 704, kSlot48Legacy);
    put_bytes(w, zeros, kSlot48Ext);
    put8(w, self[746]);
    void* s1 = fns.write_wide(serializer, self + 748);
    put16(writer_of(s1), u16at(752));
    put16(writer_of(s1), u16at(754));
    void* s2 = fns.write_wide(s1, self + 756);
    put16(writer_of(s2), u16at(760));
    put8(writer_of(s2), self[762]);
    put32(writer_of(s2), u32at(764));
    void* s3 = fns.write_wide(s2, self + 768);
    put8(writer_of(s3), self[772]);
    put8(writer_of(s3), self[773]);
    int floats = 7;
    for (int i = 6; i >= 0; --i) {
        float f;
        memcpy(&f, self + 776 + 4 * i, 4);
        if (!(f == 0.0f)) break;
        floats = i;
    }
    put8(writer_of(serializer), (uint32_t)floats);
    for (int j = 0; j < floats; j++) put32(writer_of(serializer), u32at(776 + 4 * j));
    void* s4 = fns.write_tail(serializer, self + 804);
    put32(writer_of(s4), u32at(832));
    put16(writer_of(s4), u16at(836));
    return put32(writer_of(s4), u32at(840));
}

}  // namespace gs
}  // namespace rc627
