// Area "slot48": the equipment cells 42..47. The codec (PqNewCharacter tail, OcParamCar option list), the pieces of
// wire_slot48.h against fake objects, and the bytes of the original GameServer.exe every patch of
// hook_table_slot48.h relies on: calling conventions (`ret N`, the callers' pushes), loop bounds, and the
// "only caller" facts that make it safe to widen 0x6C32B0 / 0x484470 in place.
#include <fstream>
#include <iterator>

#include "../src/codec/login_codec.h"
#include "../src/codec/slot48_codec.h"
#include "../src/gs/hook_table_appearance.h"
#include "../src/gs/hook_table_car.h"
#include "../src/gs/hook_table_slot48.h"
#include "../src/gs/hook_table_wire.h"
#include "../src/gs/wire_appearance.h"
#include "../src/gs/wire_slot48.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;
namespace codec = rc627::codec;
using stage3::exe_is;
using stage3::exe_ret;

namespace {

void wide(std::vector<uint8_t>& v, const char* ascii) {
    u32le(v, (uint32_t)strlen(ascii));
    for (const char* p = ascii; *p; p++) { v.push_back((uint8_t)*p); v.push_back(0); }
}
// 627 PqNewCharacter body: wstr, wstr, 3 bytes, wstr, 5 bytes, u32 x 48
std::vector<uint8_t> newchar_body(const uint32_t ext[6], const char* name = "Racer") {
    std::vector<uint8_t> v;
    wide(v, name); wide(v, "Nick");
    v.push_back(10); v.push_back(11); v.push_back(12);
    wide(v, "Car");
    for (int i = 0; i < 5; i++) v.push_back((uint8_t)(20 + i));
    for (int cell = 0; cell < 42; cell++) u32le(v, 0x01000000u + (uint32_t)cell);
    for (int i = 0; i < 6; i++) u32le(v, ext[i]);
    return v;
}

// 0x455560 written out from its decompiled body (the list is built in a zeroed scratch array)
uint32_t pack_reference(const int32_t* values, int count, int32_t* out) {
    std::vector<int32_t> scratch((size_t)count + 1, 0);
    int n = 0;
    for (int i = 0; i < count; i++) {
        if (values[i] > 0) {
            if (scratch[n] < 0) ++n;
            scratch[n++] = values[i];
        } else {
            --scratch[n];
        }
    }
    if (scratch[n] < 0) ++n;
    memcpy(out, scratch.data(), 4 * (size_t)n);
    return (uint32_t)n;
}

void* __cdecl fake_wide(void* serializer, const void* field) {
    FakeWriter* w = (FakeWriter*)((FakeSerializer*)serializer)->writer;
    put32(w, 0xA5A50000u | (uint32_t)((uintptr_t)field & 0xFFFF));
    return serializer;
}
int __fastcall fake_base(void*, void*, void* serializer) {
    FakeWriter* w = (FakeWriter*)((FakeSerializer*)serializer)->writer;
    put8(w, 0xBA);
    static const uint8_t eight[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    return put_bytes(w, eight, 8);
}
void* __cdecl fake_tail(void* serializer, const void* block) {
    FakeWriter* w = (FakeWriter*)((FakeSerializer*)serializer)->writer;
    put_bytes(w, block, 28);
    return serializer;
}

// the .text section of the EXE file and its virtual address
const std::vector<uint8_t>& text(uint32_t* va) {
    static std::vector<uint8_t> bytes;
    static uint32_t start = 0;
    if (bytes.empty() && rc627_test_exe()) {
        std::ifstream in(rc627_test_exe(), std::ios::binary);
        std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        auto u32 = [&](size_t o) { uint32_t v = 0; if (o + 4 <= file.size()) memcpy(&v, &file[o], 4); return v; };
        auto u16 = [&](size_t o) { uint16_t v = 0; if (o + 2 <= file.size()) memcpy(&v, &file[o], 2); return v; };
        const size_t pe = u32(0x3C);
        const size_t first = pe + 24 + u16(pe + 20);
        const uint32_t base = u32(pe + 24 + 28);
        const uint32_t rva = u32(first + 12), raw_size = u32(first + 16), raw = u32(first + 20);
        if ((size_t)raw + raw_size <= file.size()) {
            bytes.assign(file.begin() + raw, file.begin() + raw + raw_size);
            start = base + rva;
        }
    }
    *va = start;
    return bytes;
}
// addresses of the `call rel32` instructions whose target is `target` (byte scan of .text)
std::vector<uint32_t> call_sites(uint32_t target) {
    uint32_t va = 0;
    const std::vector<uint8_t>& t = text(&va);
    std::vector<uint32_t> out;
    for (size_t i = 0; i + 5 <= t.size(); i++) {
        if (t[i] != 0xE8) continue;
        int32_t rel;
        memcpy(&rel, &t[i + 1], 4);
        if ((uint32_t)(va + i + 5 + rel) == target) out.push_back((uint32_t)(va + i));
    }
    return out;
}
uint32_t rel_target(const Site& s, size_t rel_at) {
    int32_t rel;
    memcpy(&rel, s.bytes + rel_at, 4);
    return (uint32_t)(s.addr + rel_at + 4 + rel);
}

}  // namespace

// ---- codec ----------------------------------------------------------------------------------------------------------
RC627_TEST(slot48_new_character_ext) {
    const uint32_t ext[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x80000066u};
    std::vector<uint8_t> body = newchar_body(ext);
    uint32_t got[6] = {};
    CHECK(codec::new_character_ext(body.data(), body.size(), got));
    CHECK(memcmp(got, ext, sizeof(ext)) == 0);
    // the same bodies normalize_new_character accepts, and only those
    CHECK(codec::normalize_new_character(body.data(), body.size()).status == codec::Status::Ok);
    for (int extra : {0, 20, 28}) {
        std::vector<uint8_t> bad = body;
        bad.resize(body.size() - 24 + (size_t)extra, 0);
        uint32_t unused[6];
        CHECK(!codec::new_character_ext(bad.data(), bad.size(), unused));
        CHECK(codec::normalize_new_character(bad.data(), bad.size()).status == codec::Status::Error);
    }
    // truncated strings, absurd lengths
    for (size_t cut = 0; cut < 40; cut++) {
        uint32_t unused[6];
        CHECK(!codec::new_character_ext(body.data(), cut, unused));
    }
    std::vector<uint8_t> huge = body;
    huge[0] = 0xFF; huge[1] = 0xFF; huge[2] = 0xFF; huge[3] = 0x7F;
    uint32_t unused[6];
    CHECK(!codec::new_character_ext(huge.data(), huge.size(), unused));
    CHECK(!codec::new_character_ext(nullptr, 0, unused));
    // a long name moves the block: still the last 24 bytes
    std::vector<uint8_t> moved = newchar_body(ext, "ALongerRacerName");
    CHECK(codec::new_character_ext(moved.data(), moved.size(), got) && got[5] == 0x80000066u);
}

RC627_TEST(slot48_option_list) {
    // pack == the 580 packer for every pattern of a small space and for random lists of the real sizes
    uint32_t seed = 12345;
    auto next = [&]() { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
    for (int count : {1, 2, 5, 126, 144}) {
        for (int round = 0; round < 400; round++) {
            std::vector<int32_t> values((size_t)count);
            const unsigned density = next() % 5;  // 0 = all empty ... 4 = dense
            for (int& v : values) v = (next() % 4 < density) ? (int32_t)(1 + next() % 100000) : (next() % 7 == 0 ? -3 : 0);
            std::vector<int32_t> a((size_t)count + 1), b((size_t)count + 1), back((size_t)count);
            const uint32_t na = codec::rle_pack(values.data(), count, a.data());
            const uint32_t nb = pack_reference(values.data(), count, b.data());
            CHECK(na == nb && memcmp(a.data(), b.data(), 4 * (size_t)na) == 0);
            CHECK(na <= (uint32_t)count);
            // expand gives the entries back (non-positive ones as 0)
            const int n = codec::rle_expand(a.data(), na, back.data(), count);
            CHECK(n == count);
            bool same = n == count;
            for (int i = 0; same && i < count; i++) same = back[(size_t)i] == (values[(size_t)i] > 0 ? values[(size_t)i] : 0);
            CHECK(same);
        }
    }
    // an empty list of 126 entries is the single value -126
    int32_t empty[126] = {};
    int32_t list[127];
    CHECK(codec::rle_pack(empty, 126, list) == 1 && list[0] == -126);
    // malformed lists
    int32_t out[126];
    const int32_t zero_in_list[] = {5, 0, 7};
    CHECK(codec::rle_expand(zero_in_list, 3, out, 126) == -1);
    const int32_t too_long[] = {-126, 1};
    CHECK(codec::rle_expand(too_long, 2, out, 126) == -1);
    const int32_t overflow[] = {(int32_t)0x80000000};
    CHECK(codec::rle_expand(overflow, 1, out, 126) == -1);
    const int32_t fits[] = {-125, 9};
    CHECK(codec::rle_expand(fits, 2, out, 126) == 126 && out[125] == 9 && out[0] == 0);
    CHECK(codec::rle_expand(fits, 0, out, 126) == 0);
}

// ---- ability recalculation ---------------------------------------------------------------------------------------------
RC627_TEST(slot48_collect_and_args) {
    // equipment inventory with entries in the cells 3, 41, 42, 45, 47, a non-equipment entry in 46 and a cell 48
    struct Row { uint8_t cell; uint32_t id; uint8_t cls; uint32_t opt[3]; };
    static const Row rows[] = {{3, 1003, 1, {31, 32, 33}},   {41, 1041, 1, {0, 0, 0}},  {42, 20042, 1, {421, 0, 423}},
                               {45, 20247, 1, {0, 0, 0}},    {46, 777, 0, {9, 9, 9}},   {47, 20508, 1, {471, 472, 473}},
                               {48, 999, 1, {1, 1, 1}}};
    std::vector<uint8_t> items(sizeof(rows) / sizeof(rows[0]) * 64, 0xEE);
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
        uint8_t* item = &items[i * 64];
        item[kInvItemCell] = rows[i].cell;
        memcpy(item + kInvItemId, &rows[i].id, 4);
        item[kInvItemClass] = rows[i].cls;
        memcpy(item + kInvItemOptions, rows[i].opt, 12);
    }
    uint8_t inventory[0x30] = {};
    const uint8_t* begin = items.data();
    const uint8_t* end = items.data() + items.size();
    memcpy(inventory + kInvItemsBegin, &begin, sizeof(begin));
    memcpy(inventory + kInvItemsEnd, &end, sizeof(end));

    uint32_t ids[6], options[18];
    CHECK(slot48_collect(inventory, ids, options) == 3);
    const uint32_t want_ids[6] = {20042, 0, 0, 20247, 0, 20508};
    CHECK(memcmp(ids, want_ids, sizeof(ids)) == 0);
    CHECK(options[0] == 421 && options[1] == 0 && options[2] == 423 && options[15] == 471 && options[17] == 473);
    CHECK(options[12] == 0 && options[9] == 0);  // 46 is not equipment, 45 has no options
    // no inventory, empty inventory
    CHECK(slot48_collect(nullptr, ids, options) == 0 && ids[0] == 0 && options[17] == 0);
    uint8_t none[0x30] = {};
    CHECK(slot48_collect(none, ids, options) == 0);

    // the 48 wide arguments: caller's arrays first, then the new cells; cell 44 never reaches the set collector
    uint32_t ids42[42], options126[126];
    for (int i = 0; i < 42; i++) ids42[i] = 100 + (uint32_t)i;
    for (int i = 0; i < 126; i++) options126[i] = 5000 + (uint32_t)i;
    const uint32_t ext_ids[6] = {4200, 4300, 4400, 4500, 4600, 4700};
    uint32_t ext_options[18];
    for (int i = 0; i < 18; i++) ext_options[i] = 9000 + (uint32_t)i;
    Slot48CalcArgs args;
    memset(&args, 0xCC, sizeof(args));
    slot48_calc_args(ids42, options126, ext_ids, ext_options, &args);
    CHECK(memcmp(args.ids, ids42, sizeof(ids42)) == 0 && memcmp(args.options, options126, sizeof(options126)) == 0);
    CHECK(args.ids[42] == 4200 && args.ids[43] == 4300 && args.ids[44] == 0 && args.ids[45] == 4500 &&
          args.ids[46] == 4600 && args.ids[47] == 4700);
    CHECK(memcmp(args.options + 126, ext_options, sizeof(ext_options)) == 0);
    CHECK(sizeof(args.ids) == 4 * 48 && sizeof(args.options) == 4 * 144);
    // the cells the move check accepts are the cells collected here (area "appearance": 42..47 have a type)
    for (int cell = 42; cell < 64; cell++) CHECK((equip_cell_type((uint8_t)cell, nullptr) != 0) == (cell < 48));
}

// ---- instance options (round 15) -----------------------------------------------------------------------------------------
RC627_TEST(slot48_option_groups) {
    uint32_t g[3];
    // every cell against the two conditions as they are written in the two binaries
    for (uint32_t cell = 0; cell < 64; cell++) {
        // 627 client 0xCBCFEA: (i < 0x14 || i > 0x17) && i != 41 && (i < 0x1B || i == 39 || 42 || 43 || 45 || 46 || 47)
        const bool client = (cell < 0x14 || cell > 0x17) && cell != 41 &&
                            (cell < 0x1B || cell == 39 || cell == 42 || cell == 43 || cell == 45 || cell == 46 ||
                             cell == 47);
        // 580 server 0x6C32B0: (i < 0x14 || i > 0x17) && i != 18 && i < 0x1B
        const bool legacy = (cell < 0x14 || cell > 0x17) && cell != 18 && cell < 0x1B;
        if (cell != 41) {
            const int n = slot48_option_groups(cell, 763, g);
            CHECK(n == (client ? 1 : 0));
            CHECK(g[0] == (client ? 763u : 0u) && g[1] == 0 && g[2] == 0);
        }
        // nothing the 580 server summed is lost; what is new is exactly 18, 39, 42, 43, 45, 46, 47 (and 41 below)
        if (legacy) CHECK(client);
        const bool added = client && !legacy;
        CHECK(added == (cell == 18 || cell == 39 || cell == 42 || cell == 43 || cell == 45 || cell == 46 || cell == 47));
        CHECK(slot48_option_groups(cell, 0, g) == 0 && g[0] == 0);  // an empty option never counts
    }
    // the appearance 2 cells, 40 and 44 stay out whatever the value is
    for (uint32_t cell : {27u, 30u, 38u, 40u, 44u, 48u, 255u})
        for (uint32_t value : {1u, 763u, 0x3FFFFFFFu, 0xFFFFFFFFu}) CHECK(slot48_option_groups(cell, value, g) == 0);
    // the emblem of the test character: cell 43, option group 763
    CHECK(slot48_option_groups(43, 763, g) == 1 && g[0] == 763);
    // decal cells: the value is a paint item id, never a group
    for (uint32_t cell = 20; cell <= 23; cell++) CHECK(slot48_option_groups(cell, 3550, g) == 0);

    // cell 41, the saber: one rune socket per value (client 0x48F661 / 0x48F726 / 0x48F76C)
    CHECK(slot48_option_groups(41, 1, g) == 0);    // empty socket
    CHECK(slot48_option_groups(41, 653, g) == 0);  // bits 20..29 empty: no rune
    CHECK(slot48_option_groups(41, 0x000FFFFF, g) == 0 && g[1] == 0 && g[2] == 0);
    CHECK(slot48_option_groups(41, (653u << 20) | (641u << 10) | 632u, g) == 3 && g[0] == 653 && g[1] == 641 && g[2] == 632);
    CHECK(slot48_option_groups(41, (653u << 20) | (641u << 10), g) == 2 && g[0] == 653 && g[1] == 641 && g[2] == 0);
    CHECK(slot48_option_groups(41, 653u << 20, g) == 1 && g[0] == 653 && g[1] == 0);
    // the third group needs the second (0x48F76C: a2[2] only when a2[0] and a2[1] are not 0)
    CHECK(slot48_option_groups(41, (653u << 20) | 632u, g) == 1 && g[2] == 0);
    // bits 30 and 31 are not part of a group
    CHECK(slot48_option_groups(41, 0xC0000000u | (5u << 20) | (6u << 10) | 7u, g) == 3 && g[0] == 5 && g[1] == 6 && g[2] == 7);
    CHECK(slot48_option_groups(41, 0xFFFFFFFFu, g) == 3 && g[0] == 0x3FF && g[1] == 0x3FF && g[2] == 0x3FF);
    // a rune socket agrees with the rune area's test for "holds a rune"
    for (uint32_t value : {0u, 1u, 653u, 653u << 20, (1u << 20) | 1u, 0x000FFFFFu})
        CHECK((slot48_option_groups(41, value, g) > 0) == (((value >> 20) & 0x3FF) != 0));
}

// ---- PqNewCharacter -----------------------------------------------------------------------------------------------------
RC627_TEST(slot48_new_character_object) {
    CHECK(kNewCharLegacySize == 0xD4 && kNewCharKrSize == 0xEC);
    const uint32_t ext[6] = {0, 19957, 0, 20247, 0, 20508};
    std::vector<uint8_t> body = newchar_body(ext);
    FakeStream st = {0, body.data(), body.data() + body.size()};
    FakeSerializer ser = {{}, &st};
    uint32_t got[6] = {};
    CHECK(slot48_new_character_peek(&ser, got) && memcmp(got, ext, sizeof(ext)) == 0);
    CHECK(st.cursor == body.data() && st.end == body.data() + body.size());  // only looked at
    // an empty stream / a 580 body (168 bytes of equipment) is not a 627 body
    FakeStream none = {0, body.data(), body.data()};
    FakeSerializer ser_none = {{}, &none};
    CHECK(!slot48_new_character_peek(&ser_none, got));
    FakeStream legacy = {0, body.data(), body.data() + body.size() - 24};
    FakeSerializer ser_legacy = {{}, &legacy};
    CHECK(!slot48_new_character_peek(&ser_legacy, got));

    // the object: what the handler's loop reads for i = 42..47 is +44 + 4 * i
    std::vector<uint8_t> object(0xEC + 8, 0xCD);
    slot48_new_character_store(object.data(), nullptr);
    for (int i = 0xD4; i < 0xEC; i++) CHECK(object[(size_t)i] == 0);
    CHECK(object[0xD3] == 0xCD && object[0xEC] == 0xCD);
    slot48_new_character_store(object.data(), ext);
    for (int cell = 42; cell < 48; cell++) {
        uint32_t v;
        memcpy(&v, &object[(size_t)(kNewCharEquip + 4 * cell)], 4);
        CHECK(v == ext[cell - 42]);
    }
    CHECK(object[0xD3] == 0xCD && object[0xEC] == 0xCD);
}

// ---- display cars ----------------------------------------------------------------------------------------------------
RC627_TEST(slot48_display_table) {
    static Slot48CarTable<4> table;
    std::vector<uint8_t> a = seq(848, 1), b = seq(848, 9);
    Slot48CarExt ext = {}, got = {};
    CHECK(!table.get(a.data(), &got));
    // the item loop: cells below 42 never arrive here, 42..47 are kept, >= 48 counted
    Slot48Pending pending = {};
    slot48_pending_item(&pending, a.data(), 42, 19957, 1, 2, 3);
    slot48_pending_item(&pending, a.data(), 47, 20508, 0, 0, 7);
    slot48_pending_item(&pending, a.data(), 48, 1, 1, 1, 1);
    slot48_pending_item(&pending, a.data(), 41, 1, 1, 1, 1);
    CHECK(pending.object == a.data() && pending.ignored == 2);
    CHECK(pending.ext.ids[0] == 19957 && pending.ext.ids[5] == 20508 && pending.ext.ids[1] == 0);
    CHECK(pending.ext.options[0] == 1 && pending.ext.options[2] == 3 && pending.ext.options[17] == 7);
    // another object starts from nothing
    slot48_pending_item(&pending, b.data(), 43, 19798, 0, 0, 0);
    CHECK(pending.object == b.data() && pending.ext.ids[0] == 0 && pending.ext.ids[1] == 19798 && pending.ignored == 0);

    ext.ids[0] = 19957;
    ext.options[1] = 77;
    table.put(a.data(), ext);
    CHECK(table.get(a.data(), &got) && got.ids[0] == 19957 && got.options[1] == 77);
    CHECK(!table.get(b.data(), &got));
    // the address is used again by another car (different ids): the entry no longer answers
    a[28 + 4 * 7] ^= 0x40;
    CHECK(!table.get(a.data(), &got));
    a[28 + 4 * 7] ^= 0x40;
    CHECK(table.get(a.data(), &got));
    // loading the same address again without new-cell items forgets the entry
    table.put(a.data(), Slot48CarExt());
    CHECK(!table.get(a.data(), &got));
    // more objects than entries: the oldest is replaced, nothing else breaks
    std::vector<std::vector<uint8_t>> cars;
    for (int i = 0; i < 6; i++) cars.push_back(seq(848, 20 + i));
    for (int i = 0; i < 6; i++) {
        Slot48CarExt e = {};
        e.ids[2] = 1000 + (uint32_t)i;
        table.put(cars[(size_t)i].data(), e);
    }
    int alive = 0;
    for (int i = 0; i < 6; i++)
        if (table.get(cars[(size_t)i].data(), &got)) { alive++; CHECK(got.ids[2] == 1000 + (uint32_t)i); }
    CHECK(alive == 4 && table.get(cars[5].data(), &got));
    CHECK(slot48_ext_empty(Slot48CarExt()) && !slot48_ext_empty(ext));
}

RC627_TEST(slot48_ocparam_write) {
    const OcParamCarFns fns = {fake_base, fake_wide, fake_tail};
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    std::vector<uint8_t> obj = seq(848, 3);
    // a real option list: cells 0 and 11 have options, packed as the 580 packer does
    int32_t values[126] = {};
    values[0] = 500; values[2] = 502; values[33] = 1133; values[125] = 99;
    int32_t packed[127];
    const uint32_t count = codec::rle_pack(values, 126, packed);
    memcpy(&obj[196], &count, 4);
    memcpy(&obj[200], packed, 4 * count);

    reset();
    const int r_plain = ocparam_car_write(obj.data(), &ser, fns, true);
    const std::vector<uint8_t> plain = g_bytes;
    // no entry / an empty entry: byte for byte the existing 627 writer
    reset();
    CHECK(ocparam_car_write48(obj.data(), &ser, fns, nullptr) == r_plain && g_bytes == plain);
    Slot48CarExt ext = {};
    reset();
    CHECK(ocparam_car_write48(obj.data(), &ser, fns, &ext) == r_plain && g_bytes == plain);

    // ids only: the 24 bytes after the 168 change, nothing else
    const size_t ids_at = 9 + 1 + 2;
    ext.ids[0] = 19957; ext.ids[3] = 20247; ext.ids[5] = 20508;
    reset();
    CHECK(ocparam_car_write48(obj.data(), &ser, fns, &ext) == r_plain);
    std::vector<uint8_t> want = plain;
    memcpy(&want[ids_at + 168], ext.ids, 24);
    CHECK(g_bytes == want);

    // with options in the new cells: the list is re-packed over 144 entries
    ext.options[0] = 4201; ext.options[17] = 4717;
    reset();
    CHECK(ocparam_car_write48(obj.data(), &ser, fns, &ext) == r_plain);
    const std::vector<uint8_t> full = g_bytes;
    const size_t list_at = ids_at + 192;
    uint32_t new_count;
    memcpy(&new_count, &full[list_at], 4);
    CHECK(new_count >= count && new_count <= 144);
    std::vector<int32_t> list(new_count), expanded(144);
    memcpy(list.data(), &full[list_at + 4], 4 * (size_t)new_count);
    CHECK(codec::rle_expand(list.data(), new_count, expanded.data(), 144) == 144);
    for (int i = 0; i < 126; i++) CHECK(expanded[(size_t)i] == values[i]);
    for (int i = 0; i < 18; i++) CHECK(expanded[(size_t)(126 + i)] == (int32_t)ext.options[i]);
    // everything before the list and everything after it is what the id-only output has
    CHECK(memcmp(full.data(), want.data(), list_at) == 0);
    const size_t tail_full = list_at + 4 + 4 * (size_t)new_count, tail_want = list_at + 4 + 4 * (size_t)count;
    CHECK(full.size() - tail_full == want.size() - tail_want &&
          memcmp(&full[tail_full], &want[tail_want], want.size() - tail_want) == 0);
    // the per-cell bytes: 42 of the object, then 6 zeros
    CHECK(memcmp(&full[tail_full], &obj[704], 42) == 0);
    for (int i = 0; i < 6; i++) CHECK(full[tail_full + 42 + (size_t)i] == 0);

    // an object whose list cannot be expanded (count beyond 126, or a zero inside): ids written, list left alone
    const uint32_t bad_count = 127;
    memcpy(&obj[196], &bad_count, 4);
    reset();
    ocparam_car_write(obj.data(), &ser, fns, true);
    std::vector<uint8_t> want_bad = g_bytes;
    memcpy(&want_bad[ids_at + 168], ext.ids, 24);
    reset();
    ocparam_car_write48(obj.data(), &ser, fns, &ext);
    CHECK(g_bytes == want_bad);
}

// ---- the original EXE ------------------------------------------------------------------------------------------------
RC627_TEST(slot48_exe_bytes) {
    if (!rc627_test_exe()) return;
    static const Site* const sites[] = {
        &kSlot48Recalc, &kSlot48RecalcFilter, &kSlot48CalcArgs, &kSlot48CalcCall, &kSlot48Calc, &kSlot48CalcSetCall,
        &kSlot48SetBonus, &kSlot48CalcBound, &kSlot48SetBound1, &kSlot48SetBound2, &kSlot48NewCharAlloc,
        &kSlot48NewCharBound, &kSlot48NewCharRead, &kSlot48DefaultEquipCells, &kSlot48DisplayItem,
        &kSlot48DisplayOptions, &kSlot48DisplayOptions2, &kSlot48DisplayOptions3, &kSlot48DisplayNext,
        &kSlot48DisplayPackCall, &kSlot48OptionPack, &kSlot48InstOptLoad, &kSlot48InstOptFilter,
        &kSlot48InstOptGroup};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));

    // --- ability recalculation ---
    // 0x5A80E0: thiscall with ONE stack argument
    CHECK(exe_ret(0x5A833E, 4));
    {
        const std::vector<uint32_t> callers = call_sites(0x5A80E0);
        CHECK(callers.size() == 4);  // 0x55D195, 0x55E90F, 0x5611D8, 0x56140D
        for (uint32_t at : callers) {
            // every caller loads `this` (the connection) from its frame right before the call: mov ecx,[ebp-x]
            static const uint8_t mov_ecx_frame[] = {0x8B, 0x8D};
            CHECK(exe_is(at - 6, mov_ecx_frame));
        }
    }
    // 0x6C32B0: thiscall with FOUR stack arguments, called from one place with (ids, options, 0, stats)
    CHECK(exe_ret(0x6C34B1, 0x10));
    CHECK(call_sites(0x6C32B0).size() == 1 && call_sites(0x6C32B0)[0] == kSlot48CalcCall.addr);
    CHECK(rel_target(kSlot48CalcCall, 1) == kSlot48Calc.addr);
    // 0x484670: thiscall with TWO stack arguments (ids, stats), one caller; 0x484470 the same, one caller
    CHECK(exe_ret(0x4846EF, 8));
    CHECK(call_sites(0x484670).size() == 1 && call_sites(0x484670)[0] == kSlot48CalcSetCall.addr);
    CHECK(rel_target(kSlot48CalcSetCall, 1) == kSlot48SetBonus.addr);
    {
        static const uint8_t args[] = {0x8B, 0x45, 0x14, 0x50, 0x8B, 0x4D, 0x08, 0x51, 0x8B, 0x4D, 0xC0};
        CHECK(exe_is(0x6C32B9, args));  // push [ebp+14h] (stats) / push [ebp+8] (ids) / mov ecx,this
    }
    CHECK(exe_ret(0x48466D, 8));
    CHECK(call_sites(0x484470).size() == 1 && call_sites(0x484470)[0] == 0x4846A1);
    // the three patched bounds are `cmp [ebp+x], 2Ah`: the immediate is byte 3
    for (const Site* s : {&kSlot48CalcBound, &kSlot48SetBound1, &kSlot48SetBound2})
        CHECK(s->bytes[0] == 0x83 && s->bytes[1] == 0x7D && s->bytes[3] == 0x2A);
    // 0x6C32B0 uses option values only below cell 1Bh (two tests): the first one, for the instance options, is
    // replaced by the DLL's rule (round 15); the second one, for the sockets, is the 627 client's rule too and stays
    {
        static const uint8_t below_27[] = {0x83, 0x7D, 0xFC, 0x1B};
        CHECK(exe_is(0x6C33A9, below_27) && exe_is(0x6C33E2, below_27));
    }
    // --- instance option filter (round 15) ---
    // the filter site ends with the option loop's own `jmp short 0x6C336C`; the stub continues at that jmp
    CHECK(kSlot48InstOptLoad.addr + kSlot48InstOptLoad.len == kSlot48InstOptFilter.addr);
    CHECK(kSlot48InstOptFilter.addr + kSlot48InstOptFilter.len == 0x6C33C7);
    CHECK(kSlot48InstOptFilter.bytes[0x6C33C5 - 0x6C3393] == 0xEB &&
          (uint32_t)(0x6C33C7 + (int8_t)kSlot48InstOptFilter.bytes[0x6C33C6 - 0x6C3393]) == 0x6C336C);
    // `jz next` of the zero test before it and every jump inside the filter land on that same jmp (0x6C33C5), so
    // nothing outside these bytes enters the part the patch leaves dead
    CHECK((uint32_t)(0x6C3393 + (int8_t)kSlot48InstOptLoad.bytes[14]) == 0x6C33C5);
    for (uint32_t at : {0x6C339Fu, 0x6C33A7u, 0x6C33ADu, 0x6C33B3u})
        CHECK((uint32_t)(at + 2 + (int8_t)kSlot48InstOptFilter.bytes[at + 1 - 0x6C3393]) == 0x6C33C5);
    // its call: push stats / push option / mov ecx,this / call 0x484700, a thiscall with TWO stack arguments
    CHECK(rel_target(kSlot48InstOptFilter, 0x6C33C1 - 0x6C3393) == kSlot48InstOptGroup.addr);
    CHECK(exe_ret(0x48498D, 8));
    {
        const std::vector<uint32_t> callers = call_sites(0x484700);  // option loop, socket loop, set bonus
        CHECK(callers.size() == 3 && callers[0] == 0x4846DD && callers[1] == 0x6C33C0 && callers[2] == 0x6C348E);
    }
    // the function's frame: `sub esp,40h` and this at [ebp-40h], cell at [ebp-4]
    {
        static const uint8_t frame[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x40, 0x89, 0x4D, 0xC0};
        static const uint8_t cell_bound[] = {0x83, 0x7D, 0xFC};
        CHECK(exe_is(0x6C32B0, frame) && exe_is(0x6C32DB, cell_bound));
    }
    // the locals of 0x5A80E0 really are 42 / 126 wide: ids at ebp-2B0h .. options at ebp-208h .. ebp-0Ch
    CHECK(0x2B0 - 0x208 == 4 * 42 && 0x208 - 0x0C >= 4 * 126);

    // --- PqNewCharacter ---
    CHECK(kSlot48NewCharAlloc.bytes[0] == 0x68 && kSlot48NewCharAlloc.bytes[1] == 0xD4);
    CHECK(rel_target(kSlot48NewCharAlloc, 6) == 0x733088);  // operator new
    CHECK(call_sites(0x41F0E0).size() == 1 && call_sites(0x41F0E0)[0] == 0x41F0BF);  // constructor: factory only
    CHECK(stage3::exe_dword_count(0x41F0A0) == 1);                                   // factory: class table only
    CHECK(kSlot48NewCharBound.bytes[7] == 0x83 && kSlot48NewCharBound.bytes[8] == 0xF9 &&
          kSlot48NewCharBound.bytes[9] == 0x2A);
    CHECK(kSlot48NewCharRead.bytes[6] == kNewCharEquip);  // [eax + edx*4 + 2Ch]
    CHECK(exe_ret(0x55956D, 4));                          // the handler 0x558480
    // the reader 0x41F160 still takes 168 bytes of equipment (push 0A8h): the conversion of the area "wire" stays
    {
        static const uint8_t push_168[] = {0x68, 0xA8, 0x00, 0x00, 0x00};
        CHECK(exe_is(0x41F219, push_168) && exe_ret(0x41F23B, 4));
    }

    // --- CarDefaultEquip ---
    CHECK(rel_target(kSlot48DefaultEquipCells, 7) == 0x6C6A90);
    CHECK(call_sites(0x6C6A90).size() == 1 && call_sites(0x6C2950).size() == 1);

    // --- display cars ---
    CHECK(kSlot48DisplayItem.bytes[7] == 0x7E && kSlot48DisplayItem.bytes[8] == 0x05 &&
          kSlot48DisplayItem.bytes[9] == 0xE9);
    CHECK(rel_target(kSlot48DisplayItem, 10) == kSlot48DisplayNext.addr);  // jmp next item
    CHECK(rel_target(kSlot48DisplayPackCall, 1) == kSlot48OptionPack.addr);
    CHECK(call_sites(0x455560).size() == 1 && call_sites(0x4F6270).size() == 1);
    {
        static const uint8_t this_object[] = {0x8B, 0x4D, 0xF0};  // mov ecx,[ebp-10h] before the packer call
        static const uint8_t plain_ret[] = {0x5F, 0x5E, 0x8B, 0xE5, 0x5D, 0xC3};
        CHECK(exe_is(0x4F6FA2, this_object) && exe_is(0x45566A, plain_ret));
        static const uint8_t cdecl_ret[] = {0x8B, 0xE5, 0x5D, 0xC3};
        CHECK(exe_is(0x4F7014, cdecl_ret));
    }
    // OcParamCar: the display car object the XML loader allocates is 0x380 bytes, ids at +1Ch
    CHECK(kSlot48DisplayItem.bytes[27] == 0x1C);
    // the equipment cell table of the 580 server has 42 entries (cells 42..47 come from the DLL's lookup)
    CHECK(exe_is((uint32_t)kEquipCellType.addr, kEquipCellType.bytes, kEquipCellType.len));
}
