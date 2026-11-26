// Area "itemkinds": the census of the KR item cache's kinds, the loader's dispatch as a rule, and the bytes of
// GameServer.exe and AuctionAgent.exe that the four table patches rely on (every site of hook_table_itemkinds.h, the
// targets of the dispatch's branches, AuctionAgent's copy of the same code).
#include <fstream>
#include <iterator>
#include <string>

#include "../src/gs/hook_table_appearance.h"
#include "../src/gs/hook_table_itemkinds.h"
#include "../src/gs/wire_itemkinds.h"
#include "gs_test.h"

using namespace rc627::gs;

namespace {

// the index table of the 580 loader, written out from the switch of the decompiled function
void table_580(uint8_t* t) {
    memset(t, kKindUnhandled, kItemKindTableSize);
    static const uint8_t items[] = {1, 2, 3, 4, 6, 7, 8, 9, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
                                    25, 26, 27, 28, 29, 31, 32, 33, 34, 35, 37, 38};
    for (uint8_t k : items) t[k - 1] = kKindItem;
    t[5 - 1] = kKindQuestStart;
    t[10 - 1] = t[30 - 1] = kKindCharm;
    t[11 - 1] = kKindEnchant;
    t[36 - 1] = kKindSaverRune;
    for (int k = 101; k <= 125; k++)
        if (k != 119 && k != 120) t[k - 1] = kKindEquip;
    t[201 - 1] = kKindBingo;
}

bool file_bytes(const std::vector<uint8_t>& file, uint32_t va, size_t n, std::vector<uint8_t>& out) {
    auto u32 = [&](size_t o) { uint32_t v = 0; if (o + 4 <= file.size()) memcpy(&v, file.data() + o, 4); return v; };
    auto u16 = [&](size_t o) { uint16_t v = 0; if (o + 2 <= file.size()) memcpy(&v, file.data() + o, 2); return v; };
    const size_t pe = u32(0x3C);
    const uint32_t base = u32(pe + 24 + 28);
    const size_t first = pe + 24 + u16(pe + 20);
    for (unsigned i = 0; i < u16(pe + 6); i++) {
        const size_t h = first + 40 * (size_t)i;
        const uint32_t rva = u32(h + 12), raw_size = u32(h + 16), raw = u32(h + 20);
        if (va >= base + rva && va + n <= base + rva + raw_size && (size_t)raw + (va - base - rva) + n <= file.size()) {
            out.assign(file.begin() + raw + (va - base - rva), file.begin() + raw + (va - base - rva) + n);
            return true;
        }
    }
    return false;
}

uint32_t rel_target(const Site& s, size_t rel_at) {  // target of the rel32 whose 4 bytes start at s.bytes[rel_at]
    int32_t rel;
    memcpy(&rel, s.bytes + rel_at, 4);
    return (uint32_t)(s.addr + rel_at + 4 + rel);
}
uint32_t le32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }

}  // namespace

RC627_TEST(itemkinds_kr_census) {
    uint32_t total = 0;
    for (size_t i = 0; i < kKrItemKindCount; i++) {
        total += kKrItemKinds[i].count;
        if (i) CHECK(kKrItemKinds[i - 1].kind < kKrItemKinds[i].kind);
        CHECK(kKrItemKinds[i].cls < kKindUnhandled);
    }
    const size_t kinds = kKrItemKindCount;
    CHECK(kinds == 77 && total == 15015);  // the 15,015 definitions of data04
}

RC627_TEST(itemkinds_rule) {
    uint8_t t[kItemKindTableSize], before[kItemKindTableSize];
    table_580(t);
    memcpy(before, t, sizeof(t));
    // 580: exactly the kinds 39 and 126..130 of the KR cache are dropped: 4 + 121 + 2 + 1 + 3 + 36 = 167 definitions
    uint32_t rows = 0;
    CHECK(kr_item_kinds_missing(t, &rows) == 6 && rows == 167);
    for (size_t i = 0; i < kKrItemKindCount; i++) {
        const uint16_t k = kKrItemKinds[i].kind;
        const bool dropped = k == 39 || (k >= 126 && k <= 130);
        CHECK((item_kind_class(t, k) == kKindUnhandled) == dropped);
        if (!dropped) CHECK(item_kind_class(t, k) == kKrItemKinds[i].cls);  // 580 and KR agree on every other class
    }
    // this area alone: 126 / 127 remain (area "appearance")
    CHECK(apply_item_kind_patches(t, kItemKindPatches, kItemKindPatchCount));
    CHECK(kr_item_kinds_missing(t, &rows) == 2 && rows == 123);
    CHECK(item_kind_class(t, 39) == kKindItem);
    CHECK(item_kind_class(t, 128) == kKindEquip && item_kind_class(t, 129) == kKindEquip && item_kind_class(t, 130) == kKindEquip);
    // a second application finds the entries changed and refuses, leaving the table alone
    uint8_t once[kItemKindTableSize];
    memcpy(once, t, sizeof(t));
    CHECK(!apply_item_kind_patches(t, kItemKindPatches, kItemKindPatchCount) && memcmp(once, t, sizeof(t)) == 0);
    // with the appearance entries: nothing of the KR cache is dropped, and only these six bytes differ from 580
    CHECK(apply_item_kind_patches(t, kAppearanceKindPatches, 2));
    CHECK(kr_item_kinds_missing(t, &rows) == 0 && rows == 0);
    int changed = 0;
    for (size_t i = 0; i < kItemKindTableSize; i++) changed += t[i] != before[i];
    CHECK(changed == 6);
    // kinds the KR cache does not use stay unhandled
    static const uint16_t unused[] = {0, 40, 41, 100, 119, 120, 131, 200, 202, 300, 306, 309, 316, 320, 322, 65535};
    for (uint16_t k : unused) CHECK(item_kind_class(t, k) == kKindUnhandled);
    static const uint16_t high[] = {301, 305, 310, 315, 321};
    for (uint16_t k : high) CHECK(item_kind_class(t, k) == kKindItem);
}

RC627_TEST(itemkinds_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, item kind EXE byte test skipped\n"); return; }
    std::vector<uint8_t> b;
    const Site* const sites[] = {&kItemKindRange,     &kItemKindSwitch,    &kItemKindHigh,     &kItemKindJumpTable,
                                 &kItemKindCaseItem,  &kItemKindItemClass, &kItemKindItemFields, &kItemKindItemIcon,
                                 &kItemKindCaseEquip, &kItemKindEquipCtor, &kItemKindDefault,  &kItemKindRowValue,
                                 &kItemKindCommon,    &kItemKindIndex39,   &kItemKindIndex128};
    for (const Site* s : sites)
        CHECK(rc627_test_exe_bytes((uint32_t)s->addr, s->len, b) && memcmp(b.data(), s->bytes, s->len) == 0);
    // the three pieces of the dispatch are contiguous and end where case 0 starts
    CHECK(kItemKindRange.addr + kItemKindRange.len == kItemKindSwitch.addr);
    CHECK(kItemKindSwitch.addr + kItemKindSwitch.len == kItemKindHigh.addr);
    CHECK(kItemKindHigh.addr + kItemKindHigh.len == kItemKindCaseItem.addr);
    // the file's index table is the table of the decompiled switch
    uint8_t t[kItemKindTableSize];
    table_580(t);
    CHECK(rc627_test_exe_bytes(0x4D5C10, kItemKindTableSize, b) && memcmp(b.data(), t, sizeof(t)) == 0);
    CHECK(kItemKindIndex39.addr == 0x4D5C10 + 37 && kItemKindIndex128.addr == 0x4D5C10 + 127);
    CHECK(kItemTypeDispatch.addr + kItemTypeDispatch.len == kItemKindIndex128.addr);  // no byte claimed by two areas
    // operands: the table and jump table addresses inside the switch, and where its branches go
    CHECK(le32(kItemKindSwitch.bytes + 40) == 0x4D5C10 && le32(kItemKindSwitch.bytes + 47) == kItemKindJumpTable.addr);
    CHECK(rel_target(kItemKindSwitch, 27) == kItemKindDefault.addr);           // ja: kind - 1 > 200
    CHECK(kItemKindRange.addr + 25 + (int8_t)kItemKindRange.bytes[24] == kItemKindHigh.addr);  // jg: kind > 305
    CHECK(rel_target(kItemKindHigh, 12) == kItemKindDefault.addr);             // jl: 306..309
    CHECK(rel_target(kItemKindHigh, 49) == kItemKindDefault.addr);             // jmp: 316..320, > 321
    const uint32_t high[3] = {rel_target(kItemKindRange, 37), rel_target(kItemKindHigh, 28), rel_target(kItemKindHigh, 44)};
    CHECK(high[0] == 0x4D55AB && high[1] == 0x4D565C && high[2] == 0x4D570D);
    for (uint32_t va : high)  // each builds an ItemDefItem: push 3Ch
        CHECK(rc627_test_exe_bytes(va, 2, b) && b[0] == 0x6A && b[1] == 0x3C);
    // jump table: case 0 = the ItemDefItem body, 5 = the ItemDefEquip body, 7 = the default
    CHECK(le32(kItemKindJumpTable.bytes + 0) == kItemKindCaseItem.addr);
    CHECK(le32(kItemKindJumpTable.bytes + 20) == kItemKindCaseEquip.addr);
    CHECK(le32(kItemKindJumpTable.bytes + 28) == kItemKindDefault.addr);
    CHECK(rel_target(kItemKindEquipCtor, 7) == 0x48B2D0);
    // case 0 and the default both continue at the common tail 0x4D57FD
    CHECK(rel_target(kItemKindItemIcon, 4) == 0x4D57FD);
    CHECK(kItemKindDefault.addr + 17 + (int8_t)kItemKindDefault.bytes[16] == 0x4D57FD);
}

// AuctionAgent's loader 0x4708D0: the same table, the same order of cases (src\aa\dllmain.cpp pins the code at load).
RC627_TEST(itemkinds_auction_agent_exe_bytes) {
    if (!rc627_test_exe()) return;
    std::string path = rc627_test_exe();
    const size_t cut = path.rfind("GameServer");
    const size_t cut2 = cut == std::string::npos || cut == 0 ? std::string::npos : path.rfind("GameServer", cut - 1);
    if (cut2 == std::string::npos) { printf("gs_tests: AuctionAgent.exe not located, its item kind test skipped\n"); return; }
    path = path.substr(0, cut2) + "Agent\\Auction\\AuctionAgent.exe";
    std::ifstream in(path, std::ios::binary);
    if (!in) { printf("gs_tests: %s not found, AuctionAgent item kind test skipped\n", path.c_str()); return; }
    const std::vector<uint8_t> aa((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<uint8_t> b, g;
    uint8_t t[kItemKindTableSize];
    table_580(t);
    CHECK(file_bytes(aa, 0x4726A0, kItemKindTableSize, b) && memcmp(b.data(), t, sizeof(t)) == 0);
    // dispatch code: identical to GameServer's except the two table addresses
    CHECK(file_bytes(aa, 0x4712BB, kItemKindRange.len, b) && memcmp(b.data(), kItemKindRange.bytes, kItemKindRange.len) == 0);
    CHECK(file_bytes(aa, 0x4712E4, kItemKindSwitch.len, b));
    if (b.size() == kItemKindSwitch.len) {
        CHECK(memcmp(b.data(), kItemKindSwitch.bytes, 40) == 0 && le32(b.data() + 40) == 0x4726A0);
        CHECK(memcmp(b.data() + 44, kItemKindSwitch.bytes + 44, 3) == 0 && le32(b.data() + 47) == 0x472680);
    }
    // jump table: every case at the same distance from case 0 as in GameServer (0 Item 0x47134C, 5 Equip 0x471A27)
    CHECK(file_bytes(aa, 0x472680, 32, b));
    if (b.size() == 32) {
        CHECK(le32(b.data()) == 0x47134C && le32(b.data() + 20) == 0x471A27 && le32(b.data() + 28) == 0x47224B);
        for (int i = 0; i < 8; i++)
            CHECK(le32(b.data() + 4 * i) - 0x47134C == le32(kItemKindJumpTable.bytes + 4 * i) - kItemKindCaseItem.addr);
    }
    CHECK(file_bytes(aa, 0x47134C, 2, b) && b[0] == 0x6A && b[1] == 0x3C);
    CHECK(file_bytes(aa, 0x471A27, 2, b) && b[0] == 0x6A && b[1] == 0x78);
    CHECK(file_bytes(aa, 0x47224B, kItemKindDefault.len, b) && memcmp(b.data(), kItemKindDefault.bytes, kItemKindDefault.len) == 0);
}
