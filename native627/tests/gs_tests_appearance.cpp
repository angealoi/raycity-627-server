// Areas "appearance" and "play": the equipment cell rule, and the bytes of the original EXE that fix the calling
// conventions the DLL must use (a wrong argument count crashed 0.2.1 at 0x4024FE).
#include "../src/gs/hook_table_appearance.h"
#include "../src/gs/hook_table_play.h"
#include "../src/gs/wire_appearance.h"
#include "gs_test.h"

using namespace rc627::gs;

RC627_TEST(equip_cell_type_rule) {
    uint8_t table[2 * 42 + 12];
    for (int i = 0; i < 42; i++) { table[2 * i] = (uint8_t)(100 + i); table[2 * i + 1] = 0; }
    memcpy(table + 84, "s\0a\0v\0e\0r\0\0", 12);  // what follows the real table
    for (int cell = 0; cell < 42; cell++) CHECK(equip_cell_type((uint8_t)cell, table) == 100 + cell);
    CHECK(equip_cell_type(42, table) == 126);
    CHECK(equip_cell_type(43, table) == 127);
    // cells 44..47 of the 627 client's table (glass2 102, driver 128, 129, 130), nothing above
    CHECK(equip_cell_type(44, table) == 102 && equip_cell_type(45, table) == 128);
    CHECK(equip_cell_type(46, table) == 129 && equip_cell_type(47, table) == 130);
    for (int cell = 48; cell < 256; cell++) CHECK(equip_cell_type((uint8_t)cell, table) == 0);
}

RC627_TEST(appearance_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, appearance EXE byte test skipped\n"); return; }
    std::vector<uint8_t> b;
    // the real table through the same rule: prototype's check values [41,42,43] -> [125,126,127]; 44 and 48
    CHECK(rc627_test_exe_bytes(0x8DE240, 96, b));
    if (b.size() == 96) {
        CHECK(equip_cell_type(41, b.data()) == 125 && equip_cell_type(42, b.data()) == 126 &&
              equip_cell_type(43, b.data()) == 127 && equip_cell_type(44, b.data()) == 102 &&
              equip_cell_type(48, b.data()) == 0);
        CHECK(equip_cell_type(0, b.data()) == 0x68);
    }
    // the replaced function is exactly: push ebp / mov ebp,esp / movzx eax,byte [ebp+8] / mov ax,[eax*2+8DE240h] /
    // pop ebp / ret
    static const uint8_t fn[] = {0x55, 0x8B, 0xEC, 0x0F, 0xB6, 0x45, 0x08, 0x66, 0x8B, 0x04, 0x45,
                                 0x40, 0xE2, 0x8D, 0x00, 0x5D, 0xC3};
    CHECK(rc627_test_exe_bytes((uint32_t)kEquipCellType.addr, sizeof(fn), b) && memcmp(b.data(), fn, sizeof(fn)) == 0);
    // dispatch table 0x4D5C10: type 125 (index 124) is case 5, the types 126 / 127 are the default case 7
    CHECK(kItemTypeDispatch.addr == 0x4D5C10 + 124);
    CHECK(kItemTypeDispatch.len == 3);
    CHECK(rc627_test_exe_bytes(0x4D5C10 + 124, 3, b) && memcmp(b.data(), kItemTypeDispatch.bytes, 3) == 0);
}

// kFrameDecode 0x4024D0 takes TWO stack arguments (serializer, packet** out) and is cdecl.
RC627_TEST(frame_decode_convention_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, frame decode EXE byte test skipped\n"); return; }
    std::vector<uint8_t> b;
    // caller: mov ecx,[ebp+0Ch] / push ecx / mov edx,[ebp+8] / push edx / call 0x4024D0 / add esp,8
    static const uint8_t caller[] = {0x8B, 0x4D, 0x0C, 0x51, 0x8B, 0x55, 0x08, 0x52, 0xE8, 0x11, 0x02, 0x00, 0x00, 0x83, 0xC4, 0x08};
    CHECK(rc627_test_exe_bytes(0x4022B2, sizeof(caller), b) && memcmp(b.data(), caller, sizeof(caller)) == 0);
    CHECK(0x4022BA + 5 + 0x211 == (int)kFrameDecode.addr);
    // callee: call 0x739560 / mov edx,[ebp+0Ch] / mov [edx],eax   and the end: mov eax,[ebp+8] / mov esp,ebp / pop ebp / ret
    static const uint8_t store[] = {0x8B, 0x55, 0x0C, 0x89, 0x02};
    static const uint8_t end[] = {0x8B, 0x45, 0x08, 0x8B, 0xE5, 0x5D, 0xC3};
    CHECK(rc627_test_exe_bytes(0x4024FB, sizeof(store), b) && memcmp(b.data(), store, sizeof(store)) == 0);
    CHECK(rc627_test_exe_bytes(0x40252E, sizeof(end), b) && memcmp(b.data(), end, sizeof(end)) == 0);
    // the factory call whose return address h_play.cpp compares with 0x4024FB
    int32_t rel = 0;
    CHECK(rc627_test_exe_bytes(0x4024F7, 4, b));
    if (b.size() == 4) memcpy(&rel, b.data(), 4);
    CHECK(0x4024F6 + 5 + rel == (int)kPacketByStamp.addr);
}
