// Unit tests of the serializer-level adapters in src/gs/wire.h with fake serializer objects (no server process):
// adapt_incoming outcomes, PqNewCharacter with the 627-only slots 42..47, the PcPerfomanceLog statistics tail,
// appends, NPC bytes and the StockCarDef writer.
// usage: gs_tests.exe [path\to\original\GameServer.exe]
// With the EXE path the statistics reader 0x476670 is also run as real machine code: its bytes are copied out of the
// file (it is straight-line code that only calls through the stream's vtable) and executed against the fake stream,
// first as it is and then under the same detour the DLL installs. No server process is involved.
// x86 only: the serializer layout uses 32-bit pointers, as in GameServer.exe.
#pragma warning(disable : 4702)  // the throwing-reader test instantiates unreachable code after the call
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "../src/common/hook.h"
#include "../src/gs/hook_table_wire.h"
#include "../src/gs/wire.h"
#include "gs_test.h"

using namespace rc627::gs;
namespace codec = rc627::codec;

// ---- shared by all tests\gs_tests*.cpp (declared in gs_test.h) ---------------------------------------------------
int g_fail = 0, g_checks = 0;

struct TestEntry { const char* name; void (*fn)(); };
static std::vector<TestEntry>& registry() { static std::vector<TestEntry> r; return r; }
Rc627TestReg::Rc627TestReg(const char* name, void (*fn)()) { registry().push_back(TestEntry{name, fn}); }
static const char* g_exe_path = nullptr;
const char* rc627_test_exe() { return g_exe_path; }

// ---- fake writer: records the bytes the serializer writes, one vtable slot per width -----------------------------
std::vector<uint8_t> g_bytes;
std::vector<int> g_widths;  // width of each write call in order
static int __fastcall w8(void*, void*, uint32_t v) { g_bytes.push_back((uint8_t)v); g_widths.push_back(1); return 8; }
static int __fastcall w16(void*, void*, uint32_t v) {
    g_bytes.push_back((uint8_t)v); g_bytes.push_back((uint8_t)(v >> 8)); g_widths.push_back(2); return 16;
}
static int __fastcall w32(void*, void*, uint32_t v) {
    for (int i = 0; i < 4; i++) g_bytes.push_back((uint8_t)(v >> (8 * i)));
    g_widths.push_back(4); return 32;
}
static int __fastcall wbytes(void*, void*, const void* p, int n) {
    g_bytes.insert(g_bytes.end(), (const uint8_t*)p, (const uint8_t*)p + n); g_widths.push_back(n); return 99;
}
void* g_vt[11] = {0, 0, 0, 0, 0, 0, 0, (void*)w8, (void*)w16, (void*)w32, (void*)wbytes};

void reset() { g_bytes.clear(); g_widths.clear(); }

// ---- fake reader stream --------------------------------------------------------------------------------------------
std::vector<uint8_t> seq(size_t n, int start) {
    std::vector<uint8_t> v(n);
    for (size_t i = 0; i < n; i++) v[i] = (uint8_t)(start + i);
    return v;
}
void u32le(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back((uint8_t)(x >> (8 * i))); }

// 627 PqBuyCar body: u16,u32,u32,name length(units),name,11 bytes,stage u32  (see login_codec buy-car rules)
static std::vector<uint8_t> buycar_body(int name_units) {
    std::vector<uint8_t> v = seq(2, 1);
    u32le(v, 77); u32le(v, 5); u32le(v, (uint32_t)name_units);
    for (int i = 0; i < name_units * 2; i++) v.push_back((uint8_t)(0x41 + (i & 7)));
    for (int i = 0; i < 11; i++) v.push_back((uint8_t)(50 + i));
    u32le(v, 0xdeadbeef);
    return v;
}

static void test_adapt() {
    // converted, reader consumes everything of the converted body
    {
        std::vector<uint8_t> body = buycar_body(3);
        FakeStream st = {0, body.data(), body.data() + body.size()};
        FakeSerializer ser = {{}, &st};
        uint8_t* stop = st.end;
        uint8_t* start = st.cursor;
        std::vector<uint8_t> keep;
        AdaptReport rep;
        size_t seen_len = 0;
        bool seen_keep = false;
        int r = adapt_incoming(&ser, codec::normalize_buy_car, keep, &rep, [&]() {
            seen_len = (size_t)(st.end - st.cursor);
            seen_keep = st.cursor == keep.data();
            st.cursor = st.end;  // the 580 reader consumed the converted body
            return 7;
        });
        CHECK(r == 7);
        CHECK(rep.outcome == kAdaptConverted && rep.complete);
        CHECK(seen_keep && seen_len == body.size() - 4 && rep.legacy_bytes == body.size() - 4);
        CHECK(memcmp(keep.data(), body.data(), body.size() - 4) == 0);
        CHECK(st.end == stop && st.cursor == stop && start == body.data());
    }
    // converted, reader stops early: cursor ends one byte short of the original end (transport drops the packet)
    {
        std::vector<uint8_t> body = buycar_body(1);
        FakeStream st = {0, body.data(), body.data() + body.size()};
        FakeSerializer ser = {{}, &st};
        uint8_t* stop = st.end;
        std::vector<uint8_t> keep;
        AdaptReport rep;
        adapt_incoming(&ser, codec::normalize_buy_car, keep, &rep, [&]() { st.cursor += 5; return 0; });
        CHECK(rep.outcome == kAdaptConverted && !rep.complete);
        CHECK(st.end == stop && st.cursor == stop - 1);
    }
    // unsupported (quest reward with automatic completion flag): body untouched, packet dropped, no throw
    {
        std::vector<uint8_t> body = seq(16, 1);
        u32le(body, 2);
        body.push_back(3); body.push_back(3);  // two option bytes
        body.push_back(1);                       // automatic completion flag
        FakeStream st = {0, body.data(), body.data() + body.size()};
        FakeSerializer ser = {{}, &st};
        uint8_t* stop = st.end;
        uint8_t* start = st.cursor;
        std::vector<uint8_t> keep;
        AdaptReport rep;
        bool untouched = false;
        adapt_incoming(&ser, codec::normalize_quest_reward, keep, &rep, [&]() {
            untouched = st.cursor == start && st.end == stop;
            st.cursor = stop - 1;  // the 580 reader stops before the 627-only tail
            return 0;
        });
        CHECK(rep.outcome == kAdaptDropped && untouched);
        CHECK(st.end == stop && st.cursor == stop - 1);
    }
    // malformed: the reader sees an empty body
    {
        std::vector<uint8_t> body = seq(5, 1);
        FakeStream st = {0, body.data(), body.data() + body.size()};
        FakeSerializer ser = {{}, &st};
        uint8_t* stop = st.end;
        std::vector<uint8_t> keep;
        AdaptReport rep;
        bool empty_seen = false;
        adapt_incoming(&ser, codec::normalize_buy_car, keep, &rep, [&]() { empty_seen = st.end == st.cursor; return 0; });
        CHECK(rep.outcome == kAdaptRejected && empty_seen);
        CHECK(st.end == stop && st.cursor == stop - 1);
    }
    // empty and oversized bodies are rejected before the codec runs
    for (size_t size : {(size_t)0, (size_t)65532}) {
        std::vector<uint8_t> body(size + 1, 0);
        FakeStream st = {0, body.data(), body.data() + size};
        FakeSerializer ser = {{}, &st};
        std::vector<uint8_t> keep;
        AdaptReport rep;
        adapt_incoming(&ser, codec::normalize_login, keep, &rep, [&]() { return 0; });
        CHECK(rep.outcome == kAdaptRejected);
    }
    // the reader throws: the exception continues and the stream is left as the reader had it (JS parity)
    {
        std::vector<uint8_t> body = buycar_body(2);
        FakeStream st = {0, body.data(), body.data() + body.size()};
        FakeSerializer ser = {{}, &st};
        std::vector<uint8_t> keep;
        bool caught = false;
        try {
            adapt_incoming(&ser, codec::normalize_buy_car, keep, nullptr, [&]() -> int { throw 42; });
        } catch (int e) { caught = e == 42; }
        CHECK(caught);
        CHECK(st.cursor == keep.data());  // still points at the kept converted body (alive in `keep`)
    }
}

// ---- PqNewCharacter: the 627-only equipment slots 42..47 -------------------------------------------------------------
static void wstr(std::vector<uint8_t>& v, const char* ascii) {
    u32le(v, (uint32_t)strlen(ascii));
    for (const char* p = ascii; *p; p++) { v.push_back((uint8_t)*p); v.push_back(0); }
}

// 627 body: wstr, wstr, u8, u16, wstr, u8, u32, u32 x 48 (the last 6 are slots 42..47)
static std::vector<uint8_t> newchar_body(const uint32_t ext[6]) {
    std::vector<uint8_t> v;
    wstr(v, "Racer"); wstr(v, "Nick");
    v.push_back(10); v.push_back(11); v.push_back(12);
    wstr(v, "Car");
    for (int i = 0; i < 5; i++) v.push_back((uint8_t)(20 + i));
    for (int slot = 0; slot < 42; slot++) u32le(v, 0x01000000u + (uint32_t)slot * 0x0101u);
    for (int i = 0; i < 6; i++) u32le(v, ext[i]);
    return v;
}

static void test_newchar() {
    struct Case { uint32_t ext[6]; const char* note; };
    static const Case cases[] = {
        // all six 627-only slots hold an item: accepted, the values are reported
        {{0x11, 0x22, 0x33, 0x44, 0x55, 0x80000066u},
         "627-only starter equipment outside the 580 body: slot42=0x00000011 slot43=0x00000022 slot44=0x00000033 "
         "slot45=0x00000044 slot46=0x00000055 slot47=0x80000066"},
        // one of them (45 driver)
        {{0, 0, 0, 0x000F4240, 0, 0}, "627-only starter equipment outside the 580 body: slot45=0x000F4240"},
        // none: nothing to report
        {{0, 0, 0, 0, 0, 0}, ""},
    };
    for (const Case& c : cases) {
        std::vector<uint8_t> body = newchar_body(c.ext);
        const size_t legacy = body.size() - 24;
        codec::Result direct = codec::normalize_new_character(body.data(), body.size());
        CHECK(direct.status == codec::Status::Ok && direct.out.size() == legacy);
        CHECK(direct.note == c.note);

        FakeStream st = {0, body.data(), body.data() + body.size()};
        FakeSerializer ser = {{}, &st};
        uint8_t* stop = st.end;
        std::vector<uint8_t> keep, seen;
        AdaptReport rep;
        int r = adapt_incoming(&ser, codec::normalize_new_character, keep, &rep, [&]() {
            seen.assign(st.cursor, st.end);  // what the 580 reader 0x41F160 gets
            st.cursor = st.end;
            return 3;
        });
        CHECK(r == 3);
        CHECK(rep.outcome == kAdaptConverted && rep.complete && rep.legacy_bytes == legacy);
        CHECK(rep.note == c.note && rep.message.empty());
        // the first 42 slots and everything before them reach the 580 reader unchanged, the last 6 do not
        CHECK(seen.size() == legacy && memcmp(seen.data(), body.data(), legacy) == 0);
        CHECK(seen.size() >= 168 && memcmp(seen.data() + legacy - 168, body.data() + legacy - 168, 168) == 0);
        // the whole 627 body counts as consumed: the transport's length check passes
        CHECK(st.end == stop && st.cursor == stop);
    }
    // the length rule is unchanged: 5 or 7 extra slots are still malformed
    for (int extra : {20, 28}) {
        const uint32_t zero[6] = {0, 0, 0, 0, 0, 0};
        std::vector<uint8_t> body = newchar_body(zero);
        body.resize(body.size() - 24 + (size_t)extra, 0);
        codec::Result bad = codec::normalize_new_character(body.data(), body.size());
        CHECK(bad.status == codec::Status::Error && bad.note.empty());
    }
}

// ---- PcPerfomanceLog: fake receive stream with the server's reader vtable ---------------------------------------------
// the::RawBufferSSP: vtable +8 u8, +12 u16, +16 u32, +20 bytes; object { vtable, cursor, end }; no bounds checks
struct FakeReader { void** vt; uint8_t* cursor; uint8_t* end; };
static std::vector<int> g_reads;  // width of each read call in order
static void* __fastcall r8(void* self, void*, void* dst) {
    FakeReader* r = (FakeReader*)self; memcpy(dst, r->cursor, 1); r->cursor += 1; g_reads.push_back(1); return self;
}
static void* __fastcall r16(void* self, void*, void* dst) {
    FakeReader* r = (FakeReader*)self; memcpy(dst, r->cursor, 2); r->cursor += 2; g_reads.push_back(2); return self;
}
static void* __fastcall r32(void* self, void*, void* dst) {
    FakeReader* r = (FakeReader*)self; memcpy(dst, r->cursor, 4); r->cursor += 4; g_reads.push_back(4); return self;
}
static void* __fastcall rbytes(void* self, void*, void* dst, size_t n) {
    FakeReader* r = (FakeReader*)self; if (dst) memcpy(dst, r->cursor, n); r->cursor += n; g_reads.push_back((int)n);
    return self;
}
static void* g_rvt[6] = {0, 0, (void*)r8, (void*)r16, (void*)r32, (void*)rbytes};

// Field order of the 580 statistics reader 0x476670 (width, object offset), read from its disassembly: 32 reads.
struct PerfField { int width; int offset; };
static const PerfField kLegacyPerf[32] = {
    {1, 0},  {4, 4},  {4, 8},  {4, 12}, {4, 16}, {4, 20}, {4, 24}, {4, 28}, {4, 32}, {4, 36}, {4, 40},
    {4, 44}, {4, 48}, {4, 52}, {1, 56}, {4, 60}, {4, 64}, {4, 68}, {4, 72}, {4, 76}, {4, 80}, {4, 84},
    {4, 88}, {1, 92}, {1, 93}, {1, 94}, {1, 95}, {1, 96}, {1, 97}, {4, 100}, {4, 104}, {4, 108}};

// model of 0x476670: cdecl(serializer, stats), returns the serializer
static void* legacy_perf_read(void* serializer, uint8_t* stats) {
    typedef void*(__fastcall * Fn)(void*, void*, void*);
    void* reader = reader_of(serializer);
    for (const PerfField& f : kLegacyPerf)
        ((Fn)vtable_of(reader)[f.width == 1 ? 2 : 4])(reader, nullptr, stats + f.offset);
    return serializer;
}

static void test_perf() {
    // 627 PcPerfomanceLog body with two empty strings: head 8 + sysA 36 + sysB 37, statistics 112, tails 15 + 11 + 8
    const size_t kHead = 8 + 36 + 37, kTail = 15 + 11 + 8;
    std::vector<uint8_t> body;
    for (size_t i = 0; i < kHead; i++) body.push_back((uint8_t)(0x40 + i));
    const size_t perf_at = body.size();
    uint32_t value = 0x10000001;
    for (const PerfField& f : kLegacyPerf) {
        if (f.width == 1) body.push_back((uint8_t)(0xA0 + f.offset));
        else { u32le(body, value); value += 0x01010101; }
    }
    CHECK(body.size() - perf_at == (size_t)kPerfStatsLegacyWire);
    u32le(body, 0xCAFE0627);  // 627 only: statistics +100
    u32le(body, 0xBEEF0627);  // 627 only: statistics +104
    CHECK(body.size() - perf_at == (size_t)kPerfStatsKrWire);
    for (size_t i = 0; i < kTail; i++) body.push_back((uint8_t)(0xE0 + i));
    CHECK(body.size() == 227);

    for (int with_fix = 0; with_fix < 2; with_fix++) {
        FakeReader rd = {g_rvt, body.data(), body.data() + body.size()};
        FakeSerializer ser = {{}, &rd};
        // the 580 object: statistics live at +104 .. +215, the next member starts right behind them
        uint8_t object[16 + 112 + 16];
        memset(object, 0xCC, sizeof(object));
        uint8_t* stats = object + 16;
        g_reads.clear();
        rbytes(&rd, nullptr, nullptr, kHead);  // head, sysA, sysB: unchanged readers
        PerfStatsTail tail;
        void* returned = with_fix
            ? perf_stats_read(&ser, &tail, [&]() { return legacy_perf_read(&ser, stats); })
            : legacy_perf_read(&ser, stats);
        const size_t perf_bytes = (size_t)(rd.cursor - (body.data() + perf_at));
        rbytes(&rd, nullptr, nullptr, kTail);  // the three closing sub-structures: unchanged readers
        CHECK(returned == &ser);
        // every field of the 580 layout holds the value the client sent at that wire position
        const uint8_t* wire = body.data() + perf_at;
        bool fields_ok = true;
        for (const PerfField& f : kLegacyPerf) {
            fields_ok = fields_ok && memcmp(stats + f.offset, wire, (size_t)f.width) == 0;
            wire += f.width;
        }
        CHECK(fields_ok);
        // nothing outside the fields was written: not the padding, not the neighbours of the 112 byte block
        bool guard_ok = true;
        for (int i = 0; i < 16; i++) guard_ok = guard_ok && object[i] == 0xCC && object[16 + 112 + i] == 0xCC;
        for (int off : {1, 2, 3, 57, 58, 59, 98, 99}) guard_ok = guard_ok && stats[off] == 0xCC;
        CHECK(guard_ok);
        if (with_fix) {
            CHECK(perf_bytes == (size_t)kPerfStatsKrWire);
            CHECK(tail.x1 == 0xCAFE0627 && tail.x2 == 0xBEEF0627);
            CHECK(rd.cursor == rd.end);  // the 627 body is consumed to its last byte: no "length mismatch"
            // 1 head read, 32 fields, the two extra u32 last, 1 tail read
            CHECK(g_reads.size() == 36 && g_reads[33] == 4 && g_reads[34] == 4);
        } else {
            CHECK(perf_bytes == (size_t)kPerfStatsLegacyWire);
            CHECK(rd.cursor == rd.end - 8);  // what the unpatched 580 server does with the 627 body
        }
    }
    // the tail argument is optional
    {
        FakeReader rd = {g_rvt, body.data() + perf_at, body.data() + body.size()};
        FakeSerializer ser = {{}, &rd};
        uint8_t stats[112];
        perf_stats_read(&ser, nullptr, [&]() { return legacy_perf_read(&ser, stats); });
        CHECK(rd.cursor == body.data() + perf_at + kPerfStatsKrWire);
    }
}

// ---- PcPerfomanceLog: the real 0x476670 bytes under the real detour -------------------------------------------------------
typedef void*(__cdecl* PerfReadFn)(void* serializer, void* stats);
static PerfReadFn g_real_perf = nullptr;  // trampoline to the copied original
static PerfStatsTail g_real_tail;
static void* __cdecl hooked_real_perf(void* serializer, void* stats) {  // same shape as hook_perfread in h_wire.cpp
    return perf_stats_read(serializer, &g_real_tail, [&]() { return g_real_perf(serializer, stats); });
}

// bytes of a 32-bit PE at a virtual address (ImageBase 0x400000 builds only)
static bool pe_bytes(const std::vector<uint8_t>& file, uint32_t va, size_t n, std::vector<uint8_t>& out) {
    if (file.size() < 0x400) return false;
    uint32_t pe, base;
    uint16_t sections, optional;
    memcpy(&pe, &file[0x3C], 4);
    if (pe + 24 + 96 > file.size()) return false;
    memcpy(&sections, &file[pe + 6], 2);
    memcpy(&optional, &file[pe + 20], 2);
    memcpy(&base, &file[pe + 24 + 28], 4);
    for (uint32_t i = 0; i < sections; i++) {
        const size_t h = pe + 24 + optional + 40 * (size_t)i;
        if (h + 40 > file.size()) return false;
        uint32_t vsize, rva, rsize, raw;
        memcpy(&vsize, &file[h + 8], 4); memcpy(&rva, &file[h + 12], 4);
        memcpy(&rsize, &file[h + 16], 4); memcpy(&raw, &file[h + 20], 4);
        const uint32_t r = va - base;
        if (r < rva || r - rva + n > rsize) continue;
        if ((size_t)raw + (r - rva) + n > file.size()) return false;
        out.assign(file.begin() + raw + (r - rva), file.begin() + raw + (r - rva) + n);
        return true;
    }
    return false;
}

static void test_perf_real_code(const char* exe_path) {
    if (!exe_path) { printf("gs_tests: no GameServer.exe given, real-code statistics reader test skipped\n"); return; }
    std::ifstream in(exe_path, std::ios::binary);
    std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const uint32_t kStart = (uint32_t)kPerfStatsRead.addr, kEnd = 0x4769B5;  // one past its `ret` at 0x4769B4
    std::vector<uint8_t> code;
    CHECK(pe_bytes(file, kStart, kEnd - kStart, code));
    if (code.empty()) return;
    CHECK(memcmp(code.data(), kPerfStatsRead.bytes, kPerfStatsRead.len) == 0);
    CHECK(code[code.size() - 2] == 0x5D && code.back() == 0xC3);  // pop ebp / ret: cdecl, as the hook assumes
    // the one call site holds a call to it (same bytes the DLL insists on)
    std::vector<uint8_t> call;
    CHECK(pe_bytes(file, (uint32_t)kPerfStatsCall.addr, kPerfStatsCall.len, call) &&
          memcmp(call.data(), kPerfStatsCall.bytes, kPerfStatsCall.len) == 0);

    uint8_t* mem = (uint8_t*)VirtualAlloc(nullptr, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    CHECK(mem != nullptr);
    if (!mem) return;
    memset(mem, 0xCC, 8192);
    memcpy(mem, code.data(), code.size());
    FlushInstructionCache(GetCurrentProcess(), mem, code.size());

    // 627 statistics block (112 bytes) followed by 34 bytes of the closing sub-structures
    std::vector<uint8_t> wire;
    uint32_t value = 0x20000002;
    for (const PerfField& f : kLegacyPerf) {
        if (f.width == 1) wire.push_back((uint8_t)(0x60 + f.offset));
        else { u32le(wire, value); value += 0x01020304; }
    }
    u32le(wire, 0x0627AAAA);
    u32le(wire, 0x0627BBBB);
    for (int i = 0; i < 34; i++) wire.push_back((uint8_t)(0xD0 + i));

    uint8_t model[112], real[112], hooked[112];
    memset(model, 0xCC, 112); memset(real, 0xCC, 112); memset(hooked, 0xCC, 112);
    {
        FakeReader rd = {g_rvt, wire.data(), wire.data() + wire.size()};
        FakeSerializer ser = {{}, &rd};
        legacy_perf_read(&ser, model);
    }
    // 1. the unmodified 580 code: 104 bytes, same fields as the model used by test_perf
    {
        FakeReader rd = {g_rvt, wire.data(), wire.data() + wire.size()};
        FakeSerializer ser = {{}, &rd};
        g_reads.clear();
        void* r = ((PerfReadFn)mem)(&ser, real);
        CHECK(r == &ser);
        CHECK(rd.cursor == wire.data() + kPerfStatsLegacyWire && g_reads.size() == 32);
        CHECK(memcmp(real, model, 112) == 0);
    }
    // 2. the same code under the detour: 112 bytes, same fields, the two extra values read last and not stored
    CHECK(rc627::detour_install("perf_stats_read(test copy)", (uintptr_t)mem, kPerfStatsRead.bytes, kPerfStatsRead.len,
                                (void*)hooked_real_perf, (void**)&g_real_perf));
    if (!g_real_perf) return;
    {
        FakeReader rd = {g_rvt, wire.data(), wire.data() + wire.size()};
        FakeSerializer ser = {{}, &rd};
        g_reads.clear();
        g_real_tail = PerfStatsTail();
        void* r = ((PerfReadFn)mem)(&ser, hooked);
        CHECK(r == &ser);
        CHECK(rd.cursor == wire.data() + kPerfStatsKrWire && g_reads.size() == 34);
        CHECK(memcmp(hooked, model, 112) == 0);
        CHECK(g_real_tail.x1 == 0x0627AAAA && g_real_tail.x2 == 0x0627BBBB);
        CHECK(rd.end - rd.cursor == 34);  // exactly the closing sub-structures are left for the unchanged readers
    }
    printf("gs_tests: statistics reader 0x%08X executed from %s (plain and detoured)\n", (unsigned)kStart, exe_path);
}

static void test_append() {
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    reset();
    append_login_time(&ser, true, 3);
    CHECK(g_bytes.size() == 1 && g_bytes[0] == 3 && g_widths[0] == 1);
    reset();
    append_login_time(&ser, false, 3);
    CHECK(g_bytes.empty());
    reset();
    append_quest_info(&ser);
    CHECK(g_bytes.size() == 2 && g_bytes[0] == 0 && g_bytes[1] == 0 && g_widths[0] == 2);
    // npc state bytes
    for (int kind = 0; kind < 256; kind++) {
        uint8_t out[6];
        npc_state_bytes((uint8_t)kind, out);
        static const uint8_t legacy[6] = {0, 0, 1, 0, 255, 0};
        static const uint8_t zero[6] = {0, 0, 0, 0, 0, 0};
        CHECK(memcmp(out, kind >= 1 && kind <= 13 ? legacy : zero, 6) == 0);
    }
    reset();
    uint8_t state[6];
    npc_state_bytes(5, state);
    put_bytes(&w, state, 6);
    CHECK(g_bytes.size() == 6 && g_bytes[2] == 1 && g_bytes[4] == 255 && g_widths[0] == 6);
}

// ---- StockCarDef -----------------------------------------------------------------------------------------------------
static void* __cdecl fake_string(void* serializer, const void* field) {
    // sub_4028E0: writes the name; the test writes a recognisable marker and returns the serializer
    w32(nullptr, nullptr, 0xA5A5A5A5u);
    (void)field;
    return serializer;
}
static void __cdecl fake_object(void*, uint32_t v) { w32(nullptr, nullptr, 0xB0000000u | v); }

#pragma pack(push, 1)
struct Variation {  // 184 bytes
    uint32_t id;
    uint16_t a, b, c;
    uint16_t gap;
    uint32_t slots[42];
    uint16_t trailing;
    uint16_t pad;
};
#pragma pack(pop)
static_assert(sizeof(Variation) == 184, "variation record size");

static void test_stock() {
    Variation vars[2];
    memset(vars, 0, sizeof(vars));
    for (int i = 0; i < 2; i++) {
        vars[i].id = (uint32_t)(100 + i); vars[i].a = (uint16_t)(1 + i); vars[i].b = (uint16_t)(3 + i);
        vars[i].c = (uint16_t)(5 + i);
        for (int j = 0; j < 42; j++) vars[i].slots[j] = 1000 * (i + 1) + j;
        vars[i].trailing = (uint16_t)(0x7700 + i);
    }
    uint8_t obj[64];
    memset(obj, 0, sizeof(obj));
    *(uint16_t*)(obj + 12) = 0x1234;
    *(uint16_t*)(obj + 20) = 0x4321;
    *(uint32_t*)(obj + 24) = 0xCAFE0001;
    obj[28] = 9;
    *(uint32_t*)(obj + 32) = (uint32_t)(uintptr_t)vars;
    *(uint32_t*)(obj + 36) = (uint32_t)(uintptr_t)(vars + 2);

    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    StockFns fns = {fake_string, fake_object};
    reset();
    int r = stock_car_def_write(obj, &ser, fns);
    CHECK(r == 16);  // the last write is the trailing u16 of the last variation

    // expected = the 580 layout (42 slots) with 6 zero u32 inserted after the equipment slots of each variation
    std::vector<uint8_t> legacy, expected;
    auto L16 = [&](std::vector<uint8_t>& v, uint32_t x) { v.push_back((uint8_t)x); v.push_back((uint8_t)(x >> 8)); };
    auto L32 = [&](std::vector<uint8_t>& v, uint32_t x) { u32le(v, x); };
    for (int pass = 0; pass < 2; pass++) {
        std::vector<uint8_t>& v = pass ? expected : legacy;
        L16(v, 0x1234); L32(v, 0xA5A5A5A5u); L16(v, 0x4321); L32(v, 0xCAFE0001); v.push_back(9); L32(v, 2);
        for (int i = 0; i < 2; i++) {
            L32(v, 0xB0000000u | vars[i].id); L16(v, vars[i].a); L16(v, vars[i].b); L16(v, vars[i].c);
            for (int j = 0; j < 42; j++) L32(v, vars[i].slots[j]);
            if (pass) for (int j = 0; j < 6; j++) L32(v, 0);
            L16(v, vars[i].trailing);
        }
    }
    CHECK(g_bytes == expected);
    CHECK(expected.size() == legacy.size() + 2 * 24);
    // no variations: header only
    *(uint32_t*)(obj + 36) = *(uint32_t*)(obj + 32);
    reset();
    stock_car_def_write(obj, &ser, fns);
    CHECK(g_bytes.size() == 2 + 4 + 2 + 4 + 1 + 4);
}

bool rc627_test_exe_bytes(uint32_t va, size_t n, std::vector<uint8_t>& out) {
    static std::vector<uint8_t> file;
    if (file.empty() && g_exe_path) {
        std::ifstream in(g_exe_path, std::ios::binary);
        file.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    return !file.empty() && pe_bytes(file, va, n, out);
}

int main(int argc, char** argv) {
    g_exe_path = argc > 1 ? argv[1] : nullptr;
    test_adapt();
    test_newchar();
    test_perf();
    test_perf_real_code(g_exe_path);
    test_append();
    test_stock();
    // the tests of the other files (tests\gs_tests_<area>.cpp) register themselves: RC627_TEST in gs_test.h
    for (const TestEntry& t : registry()) {
        const int before = g_fail;
        t.fn();
        if (g_fail != before) fprintf(stderr, "FAIL in test %s\n", t.name);
    }
    printf("gs_tests: %d registered tests in the area files\n", (int)registry().size());
    printf("gs_tests: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
