// rc627aa switch car_equip_48: the CarEquip reader that replaces AuctionAgent 0x467C50 (src/aa/wire_carequip.h), run
// against a fake stream, and the bytes of the original AuctionAgent.exe the replacement relies on (the reader itself,
// its init function, its two callers).
#include "../src/aa/wire_carequip.h"
#include "gs_tests_pe.h"

using namespace rc627::aa;

namespace {

struct Stream {
    void** vt;
    const uint8_t* cursor;
    const uint8_t* end;
    int overrun;
};
void* take(Stream* s, void* dst, int n) {
    if (s->cursor + n > s->end) {  // past the body: the real stream reads on into whatever follows; here: 0xFF
        memset(dst, 0xFF, (size_t)n);
        s->overrun++;
        s->cursor = s->end;
        return dst;
    }
    memcpy(dst, s->cursor, (size_t)n);
    s->cursor += n;
    return dst;
}
void* __fastcall get8(Stream* s, void*, void* dst) { return take(s, dst, 1); }
void* __fastcall get32(Stream* s, void*, void* dst) { return take(s, dst, 4); }
void* g_stream_vt[5] = {nullptr, nullptr, (void*)get8, nullptr, (void*)get32};
struct Serializer { void* pad[4]; Stream* stream; };

void put32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back((uint8_t)(x >> (8 * i))); }
void entry(std::vector<uint8_t>& v, uint8_t cell, uint32_t id, std::initializer_list<uint32_t> options) {
    v.push_back(cell);
    put32(v, id);
    v.push_back((uint8_t)options.size());
    for (uint32_t o : options) put32(v, o);
}
uint32_t id_of(const uint8_t* s, unsigned cell) { uint32_t v; memcpy(&v, s + kCarEquipIds + 4 * cell, 4); return v; }
uint32_t option_of(const uint8_t* s, unsigned cell, unsigned i) {
    uint32_t v;
    memcpy(&v, s + kCarEquipOptions + 12 * cell + 4 * i, 4);
    return v;
}

struct Run {
    uint8_t out[kCarEquipSize + 16];
    CarEquipReport rep;
    size_t consumed;
    int overrun;
};
Run run(const std::vector<uint8_t>& body) {
    Run r;
    memset(r.out, 0xEE, sizeof(r.out));
    Stream st = {g_stream_vt, body.data(), body.data() + body.size(), 0};
    Serializer ser = {{}, &st};
    CHECK(car_equip_read(&ser, r.out, &r.rep) == &ser);
    r.consumed = (size_t)(st.cursor - body.data());
    r.overrun = st.overrun;
    return r;
}

}  // namespace

RC627_TEST(aa_car_equip_580_body) {
    // a 580 body: two bytes, cells 0 / 5 / 41, terminator 255
    std::vector<uint8_t> body = {7, 9};
    entry(body, 0, 1001, {});
    entry(body, 5, 1005, {11, 12});
    entry(body, 41, 1041, {21, 22, 23});
    body.push_back(255);
    const Run r = run(body);
    CHECK(r.consumed == body.size() && r.overrun == 0);
    CHECK(r.out[0] == 7 && r.out[1] == 9 && r.out[2] == 0xEE && r.out[3] == 0xEE);  // +2 / +3 are not written (as 0x467560)
    CHECK(id_of(r.out, 0) == 1001 && id_of(r.out, 5) == 1005 && id_of(r.out, 41) == 1041 && id_of(r.out, 1) == 0);
    CHECK(option_of(r.out, 5, 0) == 11 && option_of(r.out, 5, 1) == 12 && option_of(r.out, 5, 2) == 0);
    CHECK(option_of(r.out, 41, 0) == 21 && option_of(r.out, 41, 2) == 23);
    CHECK(r.rep.entries == 3 && r.rep.kr_cells == 0 && r.rep.dropped_options == 0 && r.rep.terminator == 255 && !r.rep.runaway);
    CHECK(r.out[kCarEquipSize] == 0xEE);  // nothing behind the 676 bytes is touched
    static_assert(kCarEquipOptions + 42 * 12 == kCarEquipSize && kCarEquipIds + 42 * 4 == kCarEquipOptions, "CarEquip layout");
}

RC627_TEST(aa_car_equip_627_cells) {
    // a 627 body: cells 3, 42, 44 (with options), 47, terminator 255
    std::vector<uint8_t> body = {1, 2};
    entry(body, 3, 2003, {31});
    entry(body, 42, 2042, {});
    entry(body, 44, 2044, {41, 42, 43});
    entry(body, 47, 2047, {51});
    body.push_back(255);
    const Run r = run(body);
    CHECK(r.consumed == body.size() && r.overrun == 0);  // the whole body is read: no "length mismatch"
    CHECK(id_of(r.out, 3) == 2003 && option_of(r.out, 3, 0) == 31);
    CHECK(r.rep.entries == 4 && r.rep.kr_cells == 3 && r.rep.terminator == 255);
    CHECK(r.rep.kr_ids[0] == 2042 && r.rep.kr_ids[2] == 2044 && r.rep.kr_ids[5] == 2047 && r.rep.kr_ids[1] == 0);
    CHECK(r.rep.dropped_options == 4);
    for (size_t i = kCarEquipIds; i < kCarEquipSize; i++) {  // only cell 3 is stored
        const bool cell3 = (i >= kCarEquipIds + 12 && i < kCarEquipIds + 16) || (i >= kCarEquipOptions + 36 && i < kCarEquipOptions + 40);
        if (!cell3 && r.out[i] != 0) { CHECK(!"a byte outside cell 3 was written"); break; }
    }
    CHECK(r.out[kCarEquipSize] == 0xEE);
    // cell 48 and above end the list (48 is not a cell of the 627 client either)
    std::vector<uint8_t> body48 = {0, 0};
    entry(body48, 47, 5, {});
    body48.push_back(48);
    body48.push_back(0x77);  // not read
    const Run r48 = run(body48);
    CHECK(r48.consumed == body48.size() - 1 && r48.rep.terminator == 48 && r48.rep.kr_cells == 1);
}

RC627_TEST(aa_car_equip_bounds) {
    // more options than a cell has: read, the first three stored, the rest dropped (580: written into the next cell)
    std::vector<uint8_t> body = {0, 0};
    entry(body, 41, 9, {1, 2, 3, 4, 5});
    body.push_back(255);
    const Run r = run(body);
    CHECK(r.consumed == body.size() && r.rep.dropped_options == 2 && option_of(r.out, 41, 2) == 3);
    CHECK(r.out[kCarEquipSize] == 0xEE && r.out[kCarEquipSize + 7] == 0xEE);
    // a body without terminator: the fake stream answers 0xFF past the end, which ends the list
    std::vector<uint8_t> open = {0, 0};
    entry(open, 2, 8, {});
    const Run ro = run(open);
    CHECK(ro.overrun == 1 && ro.rep.terminator == 0xFF && !ro.rep.runaway);
    // endless entries are stopped
    std::vector<uint8_t> endless = {0, 0};
    for (unsigned i = 0; i < kCarEquipMaxEntries + 20; i++) entry(endless, 1, i, {});
    endless.push_back(255);
    const Run re = run(endless);
    CHECK(re.rep.runaway && re.rep.entries == kCarEquipMaxEntries && re.consumed < endless.size());
}

RC627_TEST(aa_car_equip_exe_bytes) {
    const pe_test::Pe aa = pe_test::load(pe_test::auction_agent_path());
    if (!aa.ok()) { printf("gs_tests: AuctionAgent.exe not found, CarEquip byte test skipped\n"); return; }
    // the reader: cdecl, six displaced bytes are whole instructions, the cell test `cmp ecx,2Ah / jl`, plain ret
    static const uint8_t prologue[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x8B, 0x4D, 0x0C, 0xE8, 0x02, 0xF9, 0xFF, 0xFF};
    CHECK(aa.is(0x467C50, prologue) && 0x467C59 + 5 - 0x6FE == 0x467560);
    static const uint8_t end_test[] = {0x0F, 0xB6, 0x4D, 0xFE, 0x83, 0xF9, 0x2A, 0x7C, 0x05};
    static const uint8_t epilogue[] = {0x8B, 0x45, 0x08, 0x8B, 0xE5, 0x5D, 0xC3};
    CHECK(aa.is(0x467CB5, end_test) && aa.is(0x467D51, epilogue));
    // id at [struct + cell*4 + 4], options at [struct + (cell*3 + i)*4 + 0ACh]
    static const uint8_t id_at[] = {0x8D, 0x4C, 0x90, 0x04}, option_at[] = {0x8D, 0x94, 0x81, 0xAC, 0x00, 0x00, 0x00};
    CHECK(aa.is(0x467CCA, id_at) && aa.is(0x467D29, option_at));
    // stream methods: u8 = vtable +8 (0x467CB0), u32 = vtable +10h (0x467CE5)
    static const uint8_t m8[] = {0x8B, 0x42, 0x08, 0xFF, 0xD0}, m32[] = {0x8B, 0x42, 0x10, 0xFF, 0xD0};
    CHECK(aa.is(0x467CB0, m8) && aa.is(0x467CE5, m32));
    // init 0x467560: two zero bytes, memset(+4, 0, 0A8h), memset(+0ACh, 0, 1F8h): 676 bytes in all
    static const uint8_t init_a[] = {0x68, 0xA8, 0x00, 0x00, 0x00, 0x6A, 0x00}, init_b[] = {0x68, 0xF8, 0x01, 0x00, 0x00, 0x6A, 0x00};
    static const uint8_t init_c[] = {0x05, 0xAC, 0x00, 0x00, 0x00};
    CHECK(aa.is(0x467574, init_a) && aa.is(0x46758A, init_b) && aa.is(0x467594, init_c));
    static_assert(0xAC + 0x1F8 == kCarEquipSize && 4 + 0xA8 == kCarEquipOptions, "CarEquip size");
    // the only two callers, both with two cdecl arguments (add esp,8)
    static const uint8_t call1[] = {0xE8, 0xA9, 0x53, 0x02, 0x00, 0x83, 0xC4, 0x08}, call2[] = {0xE8, 0x29, 0x4D, 0x02, 0x00, 0x83, 0xC4, 0x08};
    CHECK(aa.is(0x4428A2, call1) && aa.is(0x442F22, call2));
    CHECK(0x4428A2 + 5 + 0x253A9 == 0x467C50 && 0x442F22 + 5 + 0x24D29 == 0x467C50);
    int callers = 0;
    {
        const size_t h = aa.header() + 24 + aa.u16(aa.header() + 20);
        const uint32_t rva = aa.u32(h + 12), raw_size = aa.u32(h + 16), raw = aa.u32(h + 20);
        for (size_t o = raw; o + 5 <= (size_t)raw + raw_size; o++) {
            if (aa.file[o] != 0xE8) continue;
            int32_t rel;
            memcpy(&rel, aa.file.data() + o + 1, 4);
            if (aa.base() + rva + (uint32_t)(o - raw) + 5 + rel == 0x467C50) callers++;
        }
    }
    CHECK(callers == 2);
    // the writer 0x467D60 (not replaced): loops `cmp .., 2Ah` over 42 cells and ends the list with 255
    static const uint8_t writer[] = {0x55, 0x8B, 0xEC};
    CHECK(aa.is(0x467D60, writer));
}
