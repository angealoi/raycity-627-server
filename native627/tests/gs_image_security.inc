// Part of gs_image_test.cpp (included there): area "security" and the DestinationItem reader of area "quest", run on
// the mapped GameServer image with the patches of the DLL applied.
//   gates      every guarded handler is called at its real address through the detour. The 580 body behind the
//              displaced prologue is replaced by "return 0x777" for the duration, so "the handler ran" is visible
//              without the server's runtime; the request is released by the server's real 0x401CE0.
//   kick       the forced log-out 0x5A8960 is replaced by a recorder (thiscall, two arguments, ret 8).
//   readers    the real OcParamCar / OcParamMovCar readers with their helpers stubbed, fed normal and hostile input.
//   tail       the DestinationItem reader (body replaced by "return") inside and outside the receive loop.
// Uses cm:: (gs_image_car_mission.inc) for the stubs and the loop runner.

namespace sec {

struct Packet { void* vtbl; LONG refs; uint32_t pad[3]; uint32_t f20; uint32_t more[8]; };  // +20 = first body field
static_assert(offsetof(Packet, f20) == 20, "body starts at +20");

typedef int(__fastcall * HandlerFn)(void* conn, void* edx, void* packet);
static const unsigned char kReturn777[] = {0xB8, 0x77, 0x07, 0x00, 0x00, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00};

static volatile uint32_t g_kick_line = 0, g_kick_conn = 0, g_kick_file = 0, g_kicks = 0;

struct Guarded { uint32_t va; int prologue; };
static const Guarded kGm[] = {{0x599FD0, 9}, {0x5B3140, 6}, {0x5B31C0, 6}, {0x5B3240, 6}, {0x5B3320, 6}, {0x5B33C0, 9}, {0x5A7F60, 6}};

static int call_handler(uint32_t va, void* conn, Packet* p) { return ((HandlerFn)(uintptr_t)va)(conn, nullptr, p); }

static void test_gates() {
    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
    put32at(conn, 0x8EA9A4);
    Packet p = {nullptr, 5, {}, 0, {}};
    cm::Saved saved;

    // ---- GM gate: PqUserKick, PcCheat* x5, PcMakeGeQuestNpcDialog
    for (const Guarded& g : kGm) {
        CHECK(*(unsigned char*)(uintptr_t)g.va == 0xE9 && in_dll(call_target(g.va)));
        cm::stub(&saved, g.va + g.prologue, kReturn777, sizeof(kReturn777));
        conn[0xA64] = 0x00; conn[0xA65] = 0;  // no GM bit: released once, body not reached
        p.refs = 5;
        CHECK(call_handler(g.va, conn, &p) == 0 && p.refs == 4);
        conn[0xA64] = 0x1F;                   // other state bits do not count
        CHECK(call_handler(g.va, conn, &p) == 0 && p.refs == 3);
        conn[0xA64] = 0x20;                   // GM: the 580 body runs (and would release the request itself)
        CHECK(call_handler(g.va, conn, &p) == 0x777 && p.refs == 3);
        conn[0xA64] = 0xFF;
        CHECK(call_handler(g.va, conn, &p) == 0x777 && p.refs == 3);
        cm::restore(&saved);
    }

    // ---- PcDealPwdChange: +20 must be the session's character (+0xAA4)
    CHECK(*(unsigned char*)0x5B1980 == 0xE9 && in_dll(call_target(0x5B1980)));
    cm::stub(&saved, 0x5B1980 + 9, kReturn777, sizeof(kReturn777));
    conn[0xA64] = 0;
    put32at(conn + 0xAA4, 11204);
    p.refs = 5; p.f20 = 11204;
    CHECK(call_handler(0x5B1980, conn, &p) == 0x777 && p.refs == 5);
    p.f20 = 11205;
    CHECK(call_handler(0x5B1980, conn, &p) == 0 && p.refs == 4);
    conn[0xA64] = 0x20;  // also for a GM
    CHECK(call_handler(0x5B1980, conn, &p) == 0 && p.refs == 3);
    cm::restore(&saved);

    // ---- PqCheatCode: command 0x20 of a GM is dropped; everything else reaches the handler (which makes the GM test
    //      itself). The trampoline resumes at the handler's `call __chkstk` (0x58E2A8).
    CHECK(*(unsigned char*)0x58E2A0 == 0xE9 && in_dll(call_target(0x58E2A0)) && *(unsigned char*)0x58E2A8 == 0xE8);
    cm::stub(&saved, 0x58E2A8, kReturn777, sizeof(kReturn777));
    p.refs = 5; p.f20 = 0x20;  // u16 command at +20
    conn[0xA64] = 0x20;
    CHECK(call_handler(0x58E2A0, conn, &p) == 0 && p.refs == 4);
    p.f20 = 0x21;
    CHECK(call_handler(0x58E2A0, conn, &p) == 0x777 && p.refs == 4);
    p.f20 = 0x10020;           // only the low word is the command
    CHECK(call_handler(0x58E2A0, conn, &p) == 0 && p.refs == 3);
    conn[0xA64] = 0; p.f20 = 0x20;
    CHECK(call_handler(0x58E2A0, conn, &p) == 0x777 && p.refs == 3);
    cm::restore(&saved);

    // ---- kick, then stop. Forced log-out replaced by: mov eax,[esp+8] / mov [line],eax / mov eax,[esp+4] /
    //      mov [file],eax / mov [conn],ecx / inc dword [count] / ret 8
    unsigned char recorder[31] = {0x8B, 0x44, 0x24, 0x08, 0xA3, 0, 0, 0, 0, 0x8B, 0x44, 0x24, 0x04, 0xA3, 0, 0, 0, 0,
                                  0x89, 0x0D, 0, 0, 0, 0, 0xFF, 0x05, 0, 0, 0, 0, 0xC2};
    unsigned char recorder_full[33];
    memcpy(recorder_full, recorder, 31);
    recorder_full[31] = 0x08; recorder_full[32] = 0x00;
    put32at(recorder_full + 5, (uint32_t)(uintptr_t)&g_kick_line);
    put32at(recorder_full + 14, (uint32_t)(uintptr_t)&g_kick_file);
    put32at(recorder_full + 20, (uint32_t)(uintptr_t)&g_kick_conn);
    put32at(recorder_full + 26, (uint32_t)(uintptr_t)&g_kicks);
    unsigned char kick_saved[33];
    memcpy(kick_saved, (void*)0x5A8960, sizeof(kick_saved));
    plant(0x5A8960, recorder_full, sizeof(recorder_full));

    static const struct { uint32_t va; int prologue; uint32_t line; } storage[] = {{0x59B190, 9, 12648}, {0x59B400, 9, 12667}};
    for (const auto& h : storage) {
        CHECK(*(unsigned char*)(uintptr_t)h.va == 0xE9 && in_dll(call_target(h.va)));
        cm::stub(&saved, h.va + h.prologue, kReturn777, sizeof(kReturn777));
        put32at(conn + 0xAE0, 0);  // no user info
        p.refs = 5; g_kicks = 0; g_kick_line = 0;
        CHECK(call_handler(h.va, conn, &p) == 0 && p.refs == 4);
        CHECK(g_kicks == 1 && g_kick_line == h.line && g_kick_conn == (uint32_t)(uintptr_t)conn && g_kick_file == 0x8EADA8);
        put32at(conn + 0xAE0, 0x12345678);
        CHECK(call_handler(h.va, conn, &p) == 0x777 && p.refs == 4 && g_kicks == 1);
        cm::restore(&saved);
    }
    CHECK(*(unsigned char*)0x5E5300 == 0xE9 && in_dll(call_target(0x5E5300)));
    cm::stub(&saved, 0x5E5300 + 6, kReturn777, sizeof(kReturn777));
    p.refs = 5; p.f20 = 0xAC3787F0; g_kicks = 0;
    CHECK(call_handler(0x5E5300, conn, &p) == 0x777 && p.refs == 5 && g_kicks == 0);
    p.f20 = 0xAC3787F1;
    CHECK(call_handler(0x5E5300, conn, &p) == 0 && p.refs == 4);
    CHECK(g_kicks == 1 && g_kick_line == 164 && g_kick_file == 0x8F4B08);
    cm::restore(&saved);
    plant(0x5A8960, kick_saved, sizeof(kick_saved));
    free(conn);
}

static void test_bytes() {
    // G10: the flag's store writes 0; G01: 20 cards
    static const unsigned char flag[] = {0x74, 0x07, 0xC6, 0x05, 0x4C, 0xBD, 0x96, 0x00, 0x00};
    static const unsigned char bingo[] = {0x83, 0xFA, 0x14};
    CHECK(memcmp((void*)0x55B21F, flag, sizeof(flag)) == 0 && memcmp((void*)0x574C13, bingo, sizeof(bingo)) == 0);
    CHECK(*(unsigned char*)0x55B1F0 == 0x55);  // the PqQuestDead handler itself is not detoured
    CHECK(*(unsigned char*)0x5992E0 == 0x55);  // PqServerRelay is left alone (G14)
    CHECK(*(unsigned char*)0x5AEDA0 == 0x55);  // PqUseClassRacePointItem needs no patch (G17)
    CHECK(*(unsigned char*)0x45652A == 0xE9 && *(unsigned char*)0x456C9B == 0xE9 && *(unsigned char*)0x456CB9 == 0xE9);
    CHECK(in_dll(call_target(0x45652A)) && in_dll(call_target(0x456C9B)) && in_dll(call_target(0x456CB9)));
}

// ---- G07 / G08: the real readers 0x4563E0 / 0x456BB0 (the code of TrafficAgent 0x4159A0 / 0x416170) -------------------
static const unsigned char* g_feed = nullptr;
static size_t g_feed_left = 0, g_feed_used = 0;
static void feed_take(void* dst, size_t n) {  // an exhausted stream reads zeros
    for (size_t i = 0; i < n; i++) {
        unsigned char b = 0;
        if (g_feed_left) { b = *g_feed++; g_feed_left--; g_feed_used++; }
        ((unsigned char*)dst)[i] = b;
    }
}
static int __fastcall rd8(void*, void*, void* dst) { feed_take(dst, 1); return 1; }
static int __fastcall rd16(void*, void*, void* dst) { feed_take(dst, 2); return 1; }
static int __fastcall rd32(void*, void*, void* dst) { feed_take(dst, 4); return 1; }
static int __fastcall rdn(void*, void*, void* dst, int n) { feed_take(dst, (size_t)n); return 1; }
static int __fastcall can_read(void*, void*, uint32_t) { return 1; }
static void* g_vt[7] = {0, 0, (void*)rd8, (void*)rd16, (void*)rd32, (void*)rdn, (void*)can_read};
struct Stream { void** vt; };
struct Archive { void* pad[4]; void* stream; };
static Stream g_stream = {g_vt};
static Archive g_archive = {{}, &g_stream};
typedef int(__fastcall * ReadFn)(void* object, void* edx, void* archive);

static unsigned char g_object[0x4000];
static bool untouched(size_t from) {
    for (size_t i = from; i < sizeof(g_object); i++)
        if (g_object[i] != 0xEE) return false;
    return true;
}
static uint32_t object_u32(size_t offset) { uint32_t v; memcpy(&v, g_object + offset, 4); return v; }
static void feed(const unsigned char* p, size_t n) { g_feed = p; g_feed_left = n; g_feed_used = 0; }

// The helpers the two readers call need the server's runtime: replaced by "return the archive" (cdecl(archive, x):
// 0x456080, 0x44AA00, 0x402540 wide string, 0x4B1BB0) and, for the thiscall base reader 0x456B00, "ret 4". These are
// the GameServer counterparts of TrafficAgent 0x415640, 0x40EBE0, 0x403820, 0x440910 and 0x4160C0 (same call
// positions in the same code).
static void stub_helpers() {
    static const unsigned char cdecl_stub[5] = {0x8B, 0x44, 0x24, 0x04, 0xC3}, this_stub[3] = {0xC2, 0x04, 0x00};
    plant(0x456B00, this_stub, sizeof(this_stub));
    static const uint32_t cdecl_helpers[4] = {0x456080, 0x44AA00, 0x402540, 0x4B1BB0};
    for (uint32_t va : cdecl_helpers) plant(va, cdecl_stub, sizeof(cdecl_stub));
    // the calls are where they were read: base reader first in both, then the cdecl helpers
    CHECK(call_target(0x4563F0) == (void*)0x456B00 && call_target(0x456BC0) == (void*)0x456B00);
    CHECK(call_target(0x456482) == (void*)0x456080 && call_target(0x4564B2) == (void*)0x44AA00);
    CHECK(call_target(0x456D23) == (void*)0x402540 && call_target(0x456EBF) == (void*)0x4B1BB0);
}

// OcParamMovCar: u16 u16 u32 u32 u16 [helper] u8 [helper] u8 flag, then records {u8 b, u32, [3 x u32 if b & 0x80]}, 0
static void movcar(const unsigned char* records, size_t n) {
    static unsigned char stream[256];
    memset(stream, 0, sizeof(stream));
    stream[15] = 1;
    memcpy(stream + 16, records, n);
    memset(g_object, 0xEE, sizeof(g_object));
    feed(stream, 16 + n);
    ((ReadFn)0x4563E0)(g_object, nullptr, &g_archive);
}
// OcParamCar: u8 u16 168 bytes u32 count, then `count` x i32 (negative = that many zeros), then the rest (zeros here)
static void car(const int32_t* values, uint32_t count) {
    static unsigned char stream[2048];
    memset(stream, 0, sizeof(stream));
    memcpy(stream + 171, &count, 4);
    memcpy(stream + 175, values, 4 * (size_t)(count > 400 ? 400 : count));
    memset(g_object, 0xEE, sizeof(g_object));
    feed(stream, 175 + 4 * (size_t)(count > 400 ? 400 : count));
    ((ReadFn)0x456BB0)(g_object, nullptr, &g_archive);
}

static void test_readers() {
    stub_helpers();
    const unsigned char ok[] = {0x05, 0xDD, 0xCC, 0xBB, 0xAA, 0xAA, 1, 0, 0, 0, 2, 0, 0, 0, 3, 0, 0, 0, 4, 0, 0, 0, 0x00};
    movcar(ok, sizeof(ok));
    CHECK(g_object[72] == 1 && object_u32(76 + 4 * 4) == 0xAABBCCDD && object_u32(76 + 4 * 41) == 1);
    CHECK(object_u32(244 + 12 * 41) == 2 && object_u32(244 + 12 * 41 + 8) == 4 && g_feed_left == 0);
    CHECK(untouched(244 + 12 * 42));
    const int32_t list[3] = {7, -3, 9};  // 7, three zeros, 9 -> five dwords at +200
    car(list, 3);
    CHECK(object_u32(196) == 3 && object_u32(200) == 7 && object_u32(204) == 0 && object_u32(212) == 0 &&
          object_u32(216) == 9 && object_u32(220) == 0xEEEEEEEE);
    CHECK(untouched(844));
    // G08: slot index 42 (b = 43) and 126 (0xFF) are refused before anything is stored
    const unsigned char bad1[] = {0x05, 1, 0, 0, 0, 0x2B, 0x11, 0x11, 0x11, 0x11, 0x00};
    movcar(bad1, sizeof(bad1));
    CHECK(object_u32(76 + 4 * 4) == 1 && object_u32(76 + 4 * 42) == 0xEEEEEEEE);
    CHECK(g_feed_used == 16 + 6);
    const unsigned char bad2[] = {0xFF, 0x22, 0x22, 0x22, 0x22, 0x33, 0x33, 0x33, 0x33};
    movcar(bad2, sizeof(bad2));
    CHECK(untouched(73) && g_feed_used == 16 + 1);
    // G07: a run of 100000 zeros, and 300 plain values: both stop at 126 dwords (+200 .. +704)
    const int32_t zeros[1] = {-100000};
    car(zeros, 1);
    CHECK(object_u32(200) == 0 && object_u32(200 + 4 * 125) == 0 && untouched(844));
    static int32_t many[300];
    for (int i = 0; i < 300; i++) many[i] = 0x1000 + i;
    car(many, 300);
    CHECK(object_u32(200) == 0x1000 && object_u32(200 + 4 * 125) == 0x1000 + 125 && untouched(844));
    car(many, 126);  // exactly 126 is still accepted in full
    CHECK(object_u32(200 + 4 * 125) == 0x1000 + 125 && g_object[704] == 0 && untouched(844));
}

// ---- DestinationItem reader 0x7758B0: the 627 trailing u16 from a client ------------------------------------------------
struct TailStream { void** vt; const unsigned char* cursor; const unsigned char* end; };
static void* __fastcall tail_get16(TailStream* s, void*, void* dst) { memcpy(dst, s->cursor, 2); s->cursor += 2; return s; }
static char __fastcall tail_can(TailStream* s, void*, int n) { return s->end - s->cursor >= n; }
static void* g_tail_vt[7] = {0, 0, 0, (void*)tail_get16, 0, 0, (void*)tail_can};
static const unsigned char g_tail_bytes[4] = {0x11, 0x22, 0x33, 0x44};
static uint32_t g_item[20];
static int g_tail_expect = 0, g_tail_calls = 0;

static int read_item(size_t available) {
    TailStream stream = {g_tail_vt, g_tail_bytes, g_tail_bytes + available};
    Archive archive = {{}, &stream};
    ((ReadFn)0x7758B0)(g_item, nullptr, &archive);
    return (int)(stream.cursor - g_tail_bytes);
}
static void __cdecl tail_in_loop(void* /*conn*/) {
    g_tail_calls++;
    CHECK(read_item(4) == g_tail_expect);
    if (g_tail_expect == 2) {
        CHECK(read_item(2) == 2 && read_item(1) == 0 && read_item(0) == 0);
        g_item[0] = 0x910024 + 0x40;  // another class through the same reader
        CHECK(read_item(4) == 0);
        g_item[0] = 0x910024;
    }
}

static void test_destination_read() {
    CHECK(*(unsigned char*)0x7758B0 == 0xE9 && in_dll(call_target(0x7758B0)));
    CHECK(*(uint32_t*)0x910028 == 0x7758B0 && *(unsigned char*)0x775A30 == 0xE9);
    static const unsigned char reader_body[6] = {0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00};  // mov esp,ebp / pop ebp / ret 4
    cm::Saved saved;
    cm::stub(&saved, 0x7758B0 + 6, reader_body, sizeof(reader_body));
    g_item[0] = 0x910024;
    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
    CHECK(read_item(4) == 0);  // outside a receive loop: 580
    put32at(conn, 0x8EA9A4);
    g_tail_expect = 2;
    cm::run_in_loop(cm::kRecvLoop, conn, tail_in_loop);  // client connection: the u16 is consumed
    g_tail_expect = 0;
    cm::run_in_loop(cm::kSendLoop, conn, tail_in_loop);  // a send loop is not a receive loop
    put32at(conn, 0x8F73E4);
    cm::run_in_loop(cm::kRecvLoop, conn, tail_in_loop);  // a server link keeps the 580 layout
    CHECK(g_tail_calls == 3 && read_item(4) == 0);
    cm::restore(&saved);
    free(conn);
}

static void test_security() {
    test_bytes();
    test_gates();
    test_destination_read();
    test_readers();  // last: it overwrites the helpers of the two readers
}

}  // namespace sec
