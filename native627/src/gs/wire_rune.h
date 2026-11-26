// rc627gs area "rune": the rule for removing a rune from a socket (Win32-free, unit tested in
// tests\gs_tests_rune.cpp). Feature 07, patch list E11.
//
// What the 580 handler 0x5F0D30 (PqRemoveJewelItem) checks with 0x486550(item table, target item, socket, out[3]):
//   - the target's definition kind (definition +22) is one of 104, 105, 106, 108, 109, 110, 112, 114 (0x486F90)
//   - the item's three option dwords (+40, +44, +48) hold five u16 jewel sockets: 0 = high word of [0], 1 = low
//     word of [0], 2 = high of [1], 3 = low of [1], 4 = high of [2]; the socket must hold a jewel 0x15C..0x1BB
//     (0x15B = empty socket), which is then replaced by 0x15B
// So a rune item is always refused by it (kind 125), and socket numbering differs.
// 627 client, rune side (static, read in IDA: 0x93263E, 0x9346DF, 0x48F76C):
//   - the socket window is in rune mode when the target's definition kind is 125
//   - a rune item has three sockets, one per option dword; a dword holds a rune when bits 20..29 are not 0
//     (0x48F76C: group = bits 20..29, then bits 10..19 and 0..9)
//   - the client's preview of the result writes the value 1 into the removed socket
// Rule of this server (ARBITRARY where the 627 server is not known; arbitrary-rules.csv 07-rune): always succeeds
// when the socket holds a rune; the rune is destroyed (socket becomes 1, the client's own preview value), the tool
// is used up by the same SetItemConversion call as for a jewel.
#pragma once
#include <cstdint>

namespace rc627 {
namespace gs {

const uint16_t kItemKindRune = 125;
const uint32_t kRuneSockets = 3;
const uint32_t kRuneSocketEmpty = 1;

inline bool rune_socket_holds_rune(uint32_t value) { return ((value >> 20) & 0x3FF) != 0; }

// `options` = the target item's three option dwords. True: `out` = the options after the removal.
inline bool rune_remove(uint16_t target_kind, const uint32_t options[3], uint32_t socket, uint32_t out[3]) {
    out[0] = options[0];
    out[1] = options[1];
    out[2] = options[2];
    if (target_kind != kItemKindRune || socket >= kRuneSockets || !rune_socket_holds_rune(options[socket]))
        return false;
    out[socket] = kRuneSocketEmpty;
    return true;
}

// inventory item record of the 580 server (64 bytes): +24 item id, +40 / +44 / +48 option dwords
const int kItemRecordId = 24, kItemRecordOptions = 40;
// item definition: +22 u16 kind
const int kItemDefKind = 22;

}  // namespace gs
}  // namespace rc627
