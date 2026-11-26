// Area "appearance", level limits of the bind-recipe items (kr-appearance-loader.py enableranges): the generated
// table, the rule applied at the item map insert, and the bytes of GameServer.exe and AuctionAgent.exe that fix the
// call being replaced (thiscall, two stack arguments).
#include <fstream>
#include <iterator>
#include <string>

#include "../src/gs/hook_table_appearance_ranges.h"
#include "../src/gs/wire_appearance_ranges.h"
#include "gs_test.h"

using namespace rc627;
using namespace rc627::gs;

namespace {

// bytes of a 32-bit PE file at a virtual address (for AuctionAgent.exe, which gs_test.h has no reader for)
bool pe_bytes(const std::vector<uint8_t>& file, uint32_t va, size_t n, std::vector<uint8_t>& out) {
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

struct FakeDefinition {
    uint8_t bytes[64];
    FakeDefinition(uint32_t id, uint16_t type) {
        memset(bytes, 0xEE, sizeof(bytes));
        memcpy(bytes + 12, &id, 4);
        memcpy(bytes + 22, &type, 2);
        static const int16_t restored[4] = {0, -1, 0, -1};  // what the restored database holds
        memcpy(bytes + 44, restored, 8);
    }
    int16_t limit(int i) const { int16_t v; memcpy(&v, bytes + 44 + 2 * i, 2); return v; }
};
struct Pair { uint32_t item; uint8_t* definition; };

}  // namespace

RC627_TEST(item_level_range_table) {
    static_assert(kItemLevelRangeCount == 26, "the prototype's live logs list 26 applied items, none missing");
    bool sorted = true, sane = true;
    for (size_t i = 0; i < kItemLevelRangeCount; i++) {
        const ItemLevelRange& r = kItemLevelRanges[i];
        if (i && kItemLevelRanges[i - 1].item >= r.item) sorted = false;
        // a row exists only where the limits differ from the restored database's (0, -1, 0, -1)
        if (r.limits[0] == 0 && r.limits[1] == -1 && r.limits[2] == 0 && r.limits[3] == -1) sane = false;
        if (r.item == 0 || r.type == 0) sane = false;
        CHECK(find_item_level_range(r.item) == &r);
    }
    CHECK(sorted && sane);
    CHECK(find_item_level_range(0) == nullptr && find_item_level_range(0xFFFFFFFFu) == nullptr);
    CHECK(find_item_level_range(kItemLevelRanges[0].item - 1) == nullptr);
    // first row as the prototype's live log has it: item 18514 -> 30, 255, 0, 255
    const ItemLevelRange* first = find_item_level_range(18514);
    CHECK(first && first->type == 15 && first->limits[0] == 30 && first->limits[1] == 255 && first->limits[2] == 0 &&
          first->limits[3] == 255);
}

RC627_TEST(item_level_range_apply) {
    const ItemLevelRange& row = kItemLevelRanges[kItemLevelRangeCount / 2];
    {
        FakeDefinition def(row.item, row.type);
        Pair pair = {row.item, def.bytes};
        CHECK(apply_item_level_range(&pair) == &row);
        for (int i = 0; i < 4; i++) CHECK(def.limit(i) == row.limits[i]);
        CHECK(def.bytes[43] == 0xEE && def.bytes[52] == 0xEE);  // exactly the four s16 at +44
        uint32_t id;
        memcpy(&id, def.bytes + 12, 4);
        CHECK(id == row.item);
    }
    {   // the definition is of another type than the row was made for: left alone
        FakeDefinition def(row.item, (uint16_t)(row.type + 1));
        Pair pair = {row.item, def.bytes};
        CHECK(apply_item_level_range(&pair) == nullptr && def.limit(0) == 0 && def.limit(1) == -1);
    }
    {   // the pair's key and the definition's id differ: left alone
        FakeDefinition def(row.item + 100000, row.type);
        Pair pair = {row.item, def.bytes};
        CHECK(apply_item_level_range(&pair) == nullptr && def.limit(1) == -1);
    }
    {   // an item that has no row
        FakeDefinition def(7, 15);
        Pair pair = {7, def.bytes};
        CHECK(apply_item_level_range(&pair) == nullptr && def.limit(1) == -1);
    }
    {   // null definition
        Pair pair = {row.item, nullptr};
        CHECK(apply_item_level_range(&pair) == nullptr);
    }
}

RC627_TEST(item_level_range_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, item level range EXE byte test skipped\n"); return; }
    std::vector<uint8_t> b;
    // GameServer: lea edx,[ebp-2ECh] / push edx / lea eax,[ebp-2F4h] / push eax / mov ecx,[ebp+10h] / call 0x6B5F50,
    // then the code the prototype compared the return address with (0x4D5B24)
    static const uint8_t call_site[] = {0x8D, 0x95, 0x14, 0xFD, 0xFF, 0xFF, 0x52, 0x8D, 0x85, 0x0C, 0xFD, 0xFF, 0xFF,
                                        0x50, 0x8B, 0x4D, 0x10, 0xE8, 0x2C, 0x04, 0x1E, 0x00, 0x8D, 0x8D, 0x18, 0xFD,
                                        0xFF, 0xFF};
    CHECK(rc627_test_exe_bytes(0x4D5B0E, sizeof(call_site), b) && memcmp(b.data(), call_site, sizeof(call_site)) == 0);
    CHECK(0x4D5B1F + 5 + 0x1E042C == (int)kItemDefInsert.addr && kItemDefInsertCall.addr == 0x4D5B1F);
    // the pair: item id stored at [ebp-2ECh], definition pointer at [ebp-2E8h] (the next dword)
    static const uint8_t pair_fill[] = {0x89, 0x8D, 0x14, 0xFD, 0xFF, 0xFF, 0x8D, 0x95, 0x18, 0xFD, 0xFF, 0xFF};
    CHECK(rc627_test_exe_bytes(0x4D5AB3, sizeof(pair_fill), b) && memcmp(b.data(), pair_fill, sizeof(pair_fill)) == 0);
    // the insert: thiscall with two stack arguments: mov eax,[ebp+8] / mov esp,ebp / pop ebp / ret 8
    static const uint8_t insert_end[] = {0x8B, 0x45, 0x08, 0x8B, 0xE5, 0x5D, 0xC2, 0x08, 0x00};
    CHECK(rc627_test_exe_bytes(0x6B61F9, sizeof(insert_end), b) && memcmp(b.data(), insert_end, sizeof(insert_end)) == 0);

    // AuctionAgent.exe (same source code, other addresses): ...\GameServer\GameServer.exe -> ...\Agent\Auction\...
    std::string path = rc627_test_exe();
    const size_t cut = path.rfind("GameServer");
    const size_t cut2 = cut == std::string::npos || cut == 0 ? std::string::npos : path.rfind("GameServer", cut - 1);
    if (cut2 == std::string::npos) { printf("gs_tests: AuctionAgent.exe not located, its byte test skipped\n"); return; }
    path = path.substr(0, cut2) + "Agent\\Auction\\AuctionAgent.exe";
    std::ifstream in(path, std::ios::binary);
    if (!in) { printf("gs_tests: %s not found, AuctionAgent byte test skipped\n", path.c_str()); return; }
    std::vector<uint8_t> aa((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    static const uint8_t aa_call_site[] = {0x8D, 0x95, 0x14, 0xFD, 0xFF, 0xFF, 0x52, 0x8D, 0x85, 0x0C, 0xFD, 0xFF, 0xFF,
                                           0x50, 0x8B, 0x4D, 0x10, 0xE8, 0xCC, 0xCF, 0xFA, 0xFF, 0x8D, 0x8D, 0x18, 0xFD,
                                           0xFF, 0xFF};
    CHECK(pe_bytes(aa, 0x47259E, sizeof(aa_call_site), b) && memcmp(b.data(), aa_call_site, sizeof(aa_call_site)) == 0);
    static_assert(0x4725AF + 5 + (int32_t)0xFFFACFCC == 0x41F580, "AuctionAgent call target");
    static const uint8_t aa_insert[] = {0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xB4, 0x00, 0x00, 0x00};
    CHECK(pe_bytes(aa, 0x41F580, sizeof(aa_insert), b) && memcmp(b.data(), aa_insert, sizeof(aa_insert)) == 0);
    CHECK(pe_bytes(aa, 0x41F829, sizeof(insert_end), b) && memcmp(b.data(), insert_end, sizeof(insert_end)) == 0);
    // AuctionAgent's item type dispatch table entries 125..128 (rc627aa item_type_dispatch)
    static const uint8_t aa_dispatch[] = {0x05, 0x07, 0x07, 0x07};
    CHECK(pe_bytes(aa, 0x4726A0 + 124, 4, b) && memcmp(b.data(), aa_dispatch, 4) == 0);
}
