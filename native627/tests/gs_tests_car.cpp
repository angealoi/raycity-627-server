// Area "car": PqAcquireCar / PqGiftCar normalisers against the JS prototype (golden), the PrAcquireCar and
// PcGetCarUpgradeInfo slot writers, the OcParamCar writer in both layouts, KeyedSlots, and the bytes of the original
// EXE that fix the calling conventions and the "shared writer" facts the area relies on.
#include "../src/codec/car_codec.h"
#include "../src/gs/hook_table_car.h"
#include "../src/gs/hook_table_wire.h"
#include "../src/gs/wire_car.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;
namespace codec = rc627::codec;

RC627_TEST(car_golden_acquire_gift) {
    const int a = stage3::run_golden("acquire_car", codec::normalize_acquire_car);
    const int g = stage3::run_golden("gift_car", codec::normalize_gift_car);
    printf("gs_tests: car golden: %d acquire + %d gift cases against packets627-wire.js\n", a, g);
}

RC627_TEST(car_acquire_car_id_offset) {
    int seen = 0;
    for (const stage3::GoldenCase& c : stage3::golden()) {
        if (c.fn != "acquire_car") continue;
        static const uint8_t none = 0;
        const int at = codec::acquire_car_id_offset(c.input.empty() ? &none : c.input.data(), c.input.size());
        if (c.status != "ok") { CHECK(at == -1); continue; }
        // u32, u32, u8, two counted lists of 8 byte records, then the u16
        uint32_t n1, n2;
        memcpy(&n1, &c.input[9], 4);
        memcpy(&n2, &c.input[13 + 8 * n1], 4);
        CHECK(at == (int)(9 + 4 + 8 * n1 + 4 + 8 * n2));
        seen++;
    }
    CHECK(seen >= 2);
    // the generator's "normal" case carries car id 102 and "lists" 7
    for (const stage3::GoldenCase& c : stage3::golden()) {
        if (c.fn != "acquire_car" || (c.name != "normal:full" && c.name != "lists:full")) continue;
        const int at = codec::acquire_car_id_offset(c.input.data(), c.input.size());
        uint16_t id;
        memcpy(&id, &c.input[(size_t)at], 2);
        CHECK(id == (c.name == "normal:full" ? 102 : 7));
    }
}

namespace {
void* __cdecl fake_wide(void* serializer, const void* field) {  // 0x4028E0: marker + the field address low byte
    FakeWriter* w = (FakeWriter*)((FakeSerializer*)serializer)->writer;
    put32(w, 0xA5A50000u | (uint32_t)((uintptr_t)field & 0xFFFF));
    return serializer;
}
int __fastcall fake_base(void*, void*, void* serializer) {  // 0x456B50: u8 +12, 8 bytes +16
    FakeWriter* w = (FakeWriter*)((FakeSerializer*)serializer)->writer;
    put8(w, 0xBA);
    static const uint8_t eight[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    return put_bytes(w, eight, 8);
}
void* __cdecl fake_tail(void* serializer, const void* block) {  // 0x4B1CC0: 28 bytes
    FakeWriter* w = (FakeWriter*)((FakeSerializer*)serializer)->writer;
    put_bytes(w, block, 28);
    return serializer;
}
}  // namespace

RC627_TEST(car_pr_acquire_write) {
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    uint8_t packet[0x20] = {};
    *(uint32_t*)(packet + 20) = 0x11223344;
    packet[24] = 1;
    reset();
    int calls = 0;
    const int r = pr_acquire_car_write(packet, &ser, 102,
                                       [&]() {  // the shared 580 writer: u32 +20, u8 +24
                                           calls++;
                                           put32(&w, *(uint32_t*)(packet + 20));
                                           return put8(&w, packet[24]);
                                       },
                                       fake_wide);
    CHECK(calls == 1 && r == 8);
    // 627 reader 0x434382: u32 X, u32 result, u8, wstring (the name is the CString member at +28)
    const uint32_t name_marker = 0xA5A50000u | (uint32_t)((uintptr_t)(packet + 28) & 0xFFFF);
    std::vector<uint8_t> expected;
    u32le(expected, 102);
    u32le(expected, 0x11223344);
    expected.push_back(1);
    u32le(expected, name_marker);
    CHECK(g_bytes == expected);
    static const int widths[] = {4, 4, 1, 4};
    CHECK(g_widths.size() == 4 && memcmp(g_widths.data(), widths, sizeof(widths)) == 0);
}

RC627_TEST(car_upgrade_info_write) {
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    reset();
    const int r = car_upgrade_info_write(&ser, 0, [&]() { put32(&w, 0x0B1EC701); return put32(&w, 0x0B1EC702); });
    CHECK(r == 32);
    CHECK(g_bytes.size() == 9 && g_bytes[0] == 0 && g_widths.size() == 3 && g_widths[0] == 1);  // u8 first
    CHECK(g_bytes[1] == 0x01 && g_bytes[5] == 0x02);
}

RC627_TEST(car_ocparam_write) {
    std::vector<uint8_t> obj = seq(848, 3);  // every member distinct enough
    const OcParamCarFns fns = {fake_base, fake_wide, fake_tail};
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    for (int options = 0; options <= 126; options += 63) {
        for (int floats = 0; floats <= 7; floats++) {
            memcpy(&obj[196], &options, 4);
            for (int i = 0; i < 7; i++) {
                const float f = i < floats ? 1.5f + (float)i : 0.0f;
                memcpy(&obj[776 + 4 * i], &f, 4);
            }
            reset();
            const int r_legacy = ocparam_car_write(obj.data(), &ser, fns, false);
            const std::vector<uint8_t> legacy = g_bytes;
            reset();
            const int r_kr = ocparam_car_write(obj.data(), &ser, fns, true);
            const std::vector<uint8_t> kr = g_bytes;
            CHECK(r_legacy == 32 && r_kr == 32);  // the last write is the u32 at +840

            // 580 layout built by hand from the layout table of OcParamCar.md
            std::vector<uint8_t> want;
            auto raw = [&](int off, int n) { want.insert(want.end(), obj.begin() + off, obj.begin() + off + n); };
            auto wide = [&](int off) {
                u32le(want, 0xA5A50000u | (uint32_t)((uintptr_t)(obj.data() + off) & 0xFFFF));
            };
            want.push_back(0xBA);
            for (int i = 1; i <= 8; i++) want.push_back((uint8_t)i);
            raw(24, 1); raw(26, 2);
            const size_t slots_end = want.size() + 168;
            raw(28, 168);
            raw(196, 4); raw(200, 4 * options);
            const size_t bytes_end = want.size() + 42;
            raw(704, 42);
            raw(746, 1);
            wide(748); raw(752, 2); raw(754, 2);
            wide(756); raw(760, 2); raw(762, 1); raw(764, 4);
            wide(768); raw(772, 1); raw(773, 1);
            want.push_back((uint8_t)floats);
            raw(776, 4 * floats);
            raw(804, 28);
            raw(832, 4); raw(836, 2); raw(840, 4);
            CHECK(legacy == want);

            // 627 layout = the same with 24 zero bytes after the slot ids and 6 after the slot bytes
            std::vector<uint8_t> want_kr = want;
            want_kr.insert(want_kr.begin() + bytes_end, 6, 0);
            want_kr.insert(want_kr.begin() + slots_end, 24, 0);
            CHECK(kr == want_kr);
            CHECK(kr.size() == legacy.size() + 30);
        }
    }
    // trailing zero floats are cut, a zero in the middle is kept; -0.0 counts as zero (fcomp), NaN does not
    const float values[7] = {0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    memcpy(&obj[776], values, sizeof(values));
    const int zero = 0;
    memcpy(&obj[196], &zero, 4);
    reset();
    ocparam_car_write(obj.data(), &ser, fns, false);
    const size_t count_at = 9 + 1 + 2 + 168 + 4 + 42 + 1 + (4 + 2 + 2) + (4 + 2 + 1 + 4) + (4 + 1 + 1);
    CHECK(g_bytes[count_at] == 2);
    const uint32_t minus_zero = 0x80000000u;
    memcpy(&obj[776 + 4 * 6], &minus_zero, 4);
    reset();
    ocparam_car_write(obj.data(), &ser, fns, false);
    CHECK(g_bytes[count_at] == 2);
    const uint32_t nan = 0x7FC00000u;
    memcpy(&obj[776 + 4 * 6], &nan, 4);
    reset();
    ocparam_car_write(obj.data(), &ser, fns, false);
    CHECK(g_bytes[count_at] == 7);
}

RC627_TEST(car_keyed_slots) {
    static KeyedSlots<uint32_t, 4> t;
    uint32_t v = 0;
    CHECK(!t.get(0x1000, &v));
    t.put(0x1000, 11);
    t.put(0x2000, 22);
    CHECK(t.get(0x1000, &v) && v == 11);
    t.put(0x1000, 12);  // replaced in place
    CHECK(t.get(0x1000, &v) && v == 12 && t.get(0x2000, &v) && v == 22);
    CHECK(t.take(0x1000, &v) && v == 12 && !t.get(0x1000, &v));
    t.erase(0x2000);
    CHECK(!t.get(0x2000, &v));
    t.put(0, 99);  // key 0 is "empty": ignored
    CHECK(!t.get(0, &v));
    // more keys than slots: the oldest are overwritten, the table never grows
    for (uint32_t i = 1; i <= 10; i++) t.put(0x100 * i, i);
    int alive = 0;
    for (uint32_t i = 1; i <= 10; i++)
        if (t.get(0x100 * i, &v)) { CHECK(v == i); alive++; }
    CHECK(alive == 4 && t.get(0xA00, &v));
}

RC627_TEST(car_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, car EXE byte test skipped\n"); return; }
    using namespace stage3;
    // detoured functions: displaced prologue and `ret 4` (thiscall with one stack argument)
    CHECK(exe_is((uint32_t)kPqAcquireCarRead.addr, kPqAcquireCarRead.bytes, kPqAcquireCarRead.len) && exe_ret(0x43F4AD, 4));
    CHECK(exe_is((uint32_t)kPqGiftCarRead.addr, kPqGiftCarRead.bytes, kPqGiftCarRead.len) && exe_ret(0x43F874, 4));
    CHECK(exe_is((uint32_t)kOcParamCarWrite.addr, kOcParamCarWrite.bytes, kOcParamCarWrite.len) && exe_ret(0x45730D, 4));
    // each reader is slot 1 of one vtable and nothing else refers to it
    CHECK(exe_slot(0x8D9D84, 0x43F3A0) && exe_dword_count(0x43F3A0) == 1);
    CHECK(exe_slot(0x8D9DD0, 0x43F7F0) && exe_dword_count(0x43F7F0) == 1);
    // OcParamCar::Write: one vtable slot + the direct call from OcParamDisplayCar::Write
    CHECK(exe_slot(0x8DC0B0, 0x456F30) && exe_dword_count(0x456F30) == 1);
    static const uint8_t display_call[] = {0xE8, 0x82, 0xFA, 0xFF, 0xFF};  // 0x4574A9: call 0x456F30
    CHECK(exe_is(0x4574A9, display_call));
    // the two fixed-size blocks the 627 layout lengthens: push 0A8h at 0x456F97, push 2Ah at 0x457015
    static const uint8_t push_a8[] = {0x68, 0xA8, 0x00, 0x00, 0x00};
    static const uint8_t push_2a[] = {0x6A, 0x2A};
    CHECK(exe_is(0x456F97, push_a8) && exe_is(0x457015, push_2a));
    // shared writers that are called, not detoured: ret 4, and exactly as shared as the specification says
    CHECK(exe_is((uint32_t)kSharedResultWrite.addr, kSharedResultWrite.bytes, kSharedResultWrite.len) && exe_ret(0x45F1F8, 4));
    CHECK(exe_dword_count(0x45F1A0) == 24);
    CHECK(exe_is((uint32_t)kCarInfoWrite.addr, kCarInfoWrite.bytes, kCarInfoWrite.len) && exe_ret(0x41E6E9, 4));
    CHECK(exe_dword_count(0x41E690) == 2);
    CHECK(exe_slot((uint32_t)kPrAcquireCarSlot.addr, 0x45F1A0) && exe_slot((uint32_t)kCarUpgradeInfoSlot.addr, 0x41E690) &&
          exe_slot((uint32_t)kPrGetCarInfoSlot.addr, 0x41E690));
    // the base writer both shared writers call first (0x733ED0) writes nothing: push ebp / mov ebp,esp / push ecx /
    // mov [ebp-4],ecx / mov esp,ebp / pop ebp / ret 4
    static const uint8_t empty_base[] = {0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00};
    CHECK(exe_is(0x733ED0, empty_base));
    static const uint8_t shared_calls_base[] = {0xE8, 0x1B, 0x4D, 0x2D, 0x00};  // 0x45F1B0: call 0x733ED0
    CHECK(exe_is(0x45F1B0, shared_calls_base));
    // helpers called with these conventions: 0x456B50 thiscall ret 4; 0x4B1CC0 and 0x4028E0 cdecl (plain ret)
    CHECK(exe_is((uint32_t)kOcParamBaseWrite.addr, kOcParamBaseWrite.bytes, kOcParamBaseWrite.len) && exe_ret(0x456BA6, 4));
    CHECK(exe_is((uint32_t)kOcParamTailWrite.addr, kOcParamTailWrite.bytes, kOcParamTailWrite.len) && exe_ret(0x4B1E20, 0));
    CHECK(exe_is((uint32_t)kSerializeString.addr, kSerializeString.bytes, kSerializeString.len) && exe_ret(0x40298B, 0));
}
