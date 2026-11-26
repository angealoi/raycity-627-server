// rc627aa: the CarEquip reader of AuctionAgent for the 627 client (patch list B15, first step). Win32-free; unit tested
// in tests\gs_tests_aa.cpp with a fake stream.
//
// AuctionAgent 0x467C50, cdecl(serializer, CarEquip*) -> serializer, called by the body readers of PqMotorShowQueryExt
// (0x442850, call at 0x4428A2) and PqMotorShowRegister (0x442E50, call at 0x442F22), both sent by the client:
//   init (0x467560): [0] = 0, [1] = 0, 168 bytes at +4 and 504 bytes at +172 zeroed    (the structure is 676 bytes:
//                    two bytes, 42 item ids at +4, 42 x 3 option dwords at +172)
//   u8 -> [0], u8 -> [1]
//   loop: u8 cell; cell >= 42 ends the list; u32 -> id[cell]; u8 n; n x u32 -> option[cell][i] (n is not checked)
// The 627 client has 48 equipment cells and writes every non-empty one, then a terminator (the 580 writer 0x467D60
// ends with 255). A filled cell 42..47 is taken for the terminator by the 580 reader, the rest of the body stays
// unread and the receive loop of the connection stops ("length mismatch").
//
// This reader accepts the cells 0..47. The cells 0..41 are stored as before; the cells 42..47 are read and NOT stored:
// the 676 byte structure has no room for them and nothing in AuctionAgent reads past cell 41 (full support needs the
// structure widened to 772 bytes in every holder, the writer 0x467D60 and the display XML loop 0x42FB60; see
// specs-20261125\native-round5-fixes.md). Deliberate difference from the 580 reader: an option index >= 3 is read
// and dropped (the original stores it into the options of the next cell, past the array for cell 41).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace rc627 {
namespace aa {

const size_t kCarEquipSize = 676;
const size_t kCarEquipIds = 4;        // 42 x u32
const size_t kCarEquipOptions = 172;  // 42 x 3 x u32
const unsigned kCarEquipCells = 42;
const unsigned kCarEquipKrCells = 48;
const unsigned kCarEquipOptionCount = 3;
// More list entries than a body can hold (48 cells): the loop stops there, the transport then sees unread bytes.
const unsigned kCarEquipMaxEntries = 96;

struct CarEquipReport {
    unsigned entries = 0;        // list entries read
    unsigned kr_cells = 0;       // entries of the cells 42..47 (read, not stored)
    uint32_t kr_ids[6] = {0, 0, 0, 0, 0, 0};
    unsigned dropped_options = 0;  // option values with index >= 3, or of a cell 42..47
    uint8_t terminator = 0;      // the cell byte that ended the list
    bool runaway = false;        // stopped by kCarEquipMaxEntries
};

// the::RawBufferSSP read methods: vtable +8 u8, +16 u32, thiscall(ecx=stream, destination*)
typedef void*(__fastcall* CarEquipGetFn)(void* stream, void* edx_unused, void* destination);
inline void car_equip_get8(void* stream, void* out) { ((CarEquipGetFn)(*(void***)stream)[2])(stream, nullptr, out); }
inline void car_equip_get32(void* stream, void* out) { ((CarEquipGetFn)(*(void***)stream)[4])(stream, nullptr, out); }

inline void* car_equip_read(void* serializer, uint8_t* out, CarEquipReport* report) {
    CarEquipReport local;
    CarEquipReport& rep = report ? *report : local;
    rep = CarEquipReport();
    out[0] = 0;
    out[1] = 0;
    memset(out + kCarEquipIds, 0, kCarEquipCells * 4);
    memset(out + kCarEquipOptions, 0, kCarEquipCells * kCarEquipOptionCount * 4);
    void* stream = *(void**)((uint8_t*)serializer + 16);
    car_equip_get8(stream, out);
    car_equip_get8(stream, out + 1);
    for (;;) {
        uint8_t cell = 0xFF;
        car_equip_get8(stream, &cell);
        if (cell >= kCarEquipKrCells) {
            rep.terminator = cell;
            break;
        }
        uint32_t id = 0;
        uint8_t count = 0;
        car_equip_get32(stream, &id);
        car_equip_get8(stream, &count);
        const bool stored = cell < kCarEquipCells;
        if (stored) {
            memcpy(out + kCarEquipIds + 4 * cell, &id, 4);
        } else {
            rep.kr_ids[cell - kCarEquipCells] = id;
            rep.kr_cells++;
        }
        for (unsigned i = 0; i < count; i++) {
            uint32_t value = 0;
            car_equip_get32(stream, &value);
            if (stored && i < kCarEquipOptionCount)
                memcpy(out + kCarEquipOptions + 12 * cell + 4 * i, &value, 4);
            else
                rep.dropped_options++;
        }
        if (++rep.entries >= kCarEquipMaxEntries) {
            rep.runaway = true;
            break;
        }
    }
    return serializer;
}

}  // namespace aa
}  // namespace rc627
