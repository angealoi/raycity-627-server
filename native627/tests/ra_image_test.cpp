// End-to-end test of the built rc627ra.dll without a server process.
//
// This EXE is linked at ImageBase 0x400000 (fixed) with a large zero-filled array that spans the address range of
// RaceAgent.exe's code and read-only data. At start it copies, from the original RaceAgent.exe FILE, the 4K pages
// that hold the functions and vtable slots rc627ra touches (and the small writers they call) to their own virtual
// addresses. Nothing else of RaceAgent exists in the process: no server code runs except those writers.
// Then it loads the DLL. DllMain runs its normal start: ImageBase check, expected-byte checks, detours and call
// replacements at the real addresses (a mismatch ends this process with exit code 0x627, like the server).
//
// The body of the serialization loop 0x6954F0 cannot run without a server, so the bytes after its 9-byte prologue
// (which the DLL displaces) are replaced by `call [callback]; mov esp,ebp; pop ebp; ret`. Calling 0x6954F0 with a
// fake connection therefore goes: DLL connection hook -> trampoline -> callback. Inside the callback the real 580
// writers are called at their real addresses with a fake archive, so they pass through the DLL's real hooks with the
// DLL's real per-thread connection. Checked: 627 bytes for a ClientTcpCommunicator, 580 bytes for any other
// connection and outside a frame, and that a nested frame restores the outer connection.
//
// usage: ra_image_test.exe <original RaceAgent.exe> <rc627ra.dll> [anticheat0]
//   anticheat0: the DLL is loaded with `[test] anticheat=0` (the four skip sites are then entered and checked)
// Uses the C runtime DLL (/MD) and no C++ library, so this image stays far below the first copied page.
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char g_hole[0x3D0000];  // zero-filled; RaceAgent pages are copied into it at their own addresses

// RaceAgent's first code page (0x401000: the reference release 0x4010A0) is where this EXE's own code starts, so the
// placeholder array cannot cover it. Instead the first function of this file - which the linker places first in
// .text, i.e. at 0x401000 (checked in map_pages) - is exactly one page of padding that nothing calls; RaceAgent's
// page is copied over it.
#define PAD1 __asm _emit 0xCC
#define PAD4 PAD1 PAD1 PAD1 PAD1
#define PAD16 PAD4 PAD4 PAD4 PAD4
#define PAD64 PAD16 PAD16 PAD16 PAD16
#define PAD256 PAD64 PAD64 PAD64 PAD64
#define PAD1024 PAD256 PAD256 PAD256 PAD256
extern "C" __declspec(naked) void first_page_padding() { PAD1024 PAD1024 PAD1024 PAD1024 }
extern "C" __declspec(naked) void first_page_padding_end() { __asm ret }

static int g_fail = 0, g_checks = 0;
#define CHECK(cond)                                                                   \
    do {                                                                              \
        g_checks++;                                                                   \
        if (!(cond)) { g_fail++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

// ---- the pieces of RaceAgent.exe this test needs ------------------------------------------------------------------
struct Range { uint32_t va, size; };
static const Range kRanges[] = {
    {0x416E40, 6},      // ClientTcpCommunicator constructor: vtable store (checked by the DLL)
    {0x4275A0, 0xAC},   // WSTR writer
    {0x428C50, 0xF3},   // PqNotifyMatchFee writer
    {0x44C670, 0x70},   // float x3 writer
    {0x4516F0, 0x7A},   // VEC<u32> writer
    {0x4CBBC0, 0x1AF},  // result record writer
    {0x4CCD51, 5},      // its call site
    {0x5109A0, 0xC9},   // fee info writer
    {0x510B50, 0x22C},  // member tail writer .. member writer
    {0x531970, 0x190},  // PcAddNpc entry writer
    {0x531F20, 0x72},   // NPC job list writer
    {0x54F520, 0x0D},   // base packet header writer (empty function)
    {0x6751C0, 0x130},  // DestinationItem writer
    {0x6954F0, 0x4C1},  // connection serialization loop
    {0x7908D4, 4},      // ClientTcpCommunicator vtable slot 12
    {0x791570, 4},      // PqNotifyMatchFee vtable slot 2
    {0x7AD9AC, 4},      // DestinationItem vtable slot 2
    // ---- 0.2.0: every site the feature modules check or patch (hook_table_ra.h) ----
    {0x4010A0, 0x54},   // reference release (runs in this test)
    {0x414909, 6}, {0x414B36, 6},  // SetSystemTime calls
    {0x41B4A0, 8}, {0x420F3C, 3},  // PqCheatCode handler: start and end
    {0x43CB40, 16}, {0x43CF66, 10}, {0x44338A, 3},  // GameRace table initialisation, a registration, a handler's end
    {0x442A8E, 7}, {0x442AAD, 5}, {0x442B66, 6}, {0x442C5D, 5}, {0x442C68, 5}, {0x442CA9, 6}, {0x442D1D, 23},  // endRaceGame
    {0x4438A0, 9}, {0x443DDC, 3}, {0x443DE0, 10}, {0x443EDA, 7},  // finalize member / all
    {0x4458B0, 9}, {0x44622C, 5},   // checkpoint validation and its call
    {0x445A52, 15}, {0x446CCD, 10}, {0x446D09, 5},  // 0.3.0: lap rule, goal lap, the goal's validation call
    {0x449580, 9}, {0x44CC00, 9}, {0x44CCC0, 9}, {0x452170, 9}, {0x45FD33, 5}, {0x4632D0, 9}, {0x46A0F0, 9},
    {0x472C35, 5}, {0x54BC48, 6}, {0x54D550, 9}, {0x54F470, 10}, {0x55194B, 3}, {0x551974, 3},
    {0x5C3A20, 9}, {0x62A520, 9}, {0x693640, 10}, {0x693690, 10}, {0x783524, 10}, {0x790674, 20},
    {0x78D048, 4},      // import slot of InterlockedDecrement (filled by this test, used by 0x4010A0)
    // G07 / G08: the two object readers (they run in this test) and the helpers they call (replaced by stubs)
    {0x4F1830, 0x1DC}, {0x4F2000, 0x377}, {0x4F1F50, 3}, {0x4F14D0, 5}, {0x4EE860, 5}, {0x427320, 5}, {0x523B40, 5},
    // 0.4.0: receive loop (its mismatch tail runs in this test), DestinationItem reader and its vtable slot, the
    // operator delete[] thunk and its import slot (filled by this test)
    {0x694930, 0x7F0}, {0x675040, 0x176}, {0x7AD9A8, 4}, {0x54BE5C, 6}, {0x78D1BC, 4},
    // 0.5.0: the skip sites of the test switch [test] anticheat (fail / pass pairs) and the speed test
    {0x446120, 9}, {0x4463A5, 5}, {0x44653F, 6}, {0x446A53, 5}, {0x446C25, 6}, {0x446DC0, 5}, {0x446F3B, 6},
    {0x447036, 6}, {0x4471A0, 6},
};
static const uint32_t kClientConnVtbl = 0x7908A4, kMatchFeeVtbl = 0x791568, kDestinationVtbl = 0x7AD9A4;

static unsigned char* g_file = nullptr;
static size_t g_file_size = 0;

static const unsigned char* file_at(uint32_t va, size_t n) {
    if (g_file_size < 0x400) return nullptr;
    uint32_t pe, base;
    uint16_t sections, optional;
    memcpy(&pe, g_file + 0x3C, 4);
    memcpy(&sections, g_file + pe + 6, 2);
    memcpy(&optional, g_file + pe + 20, 2);
    memcpy(&base, g_file + pe + 24 + 28, 4);
    for (uint32_t i = 0; i < sections; i++) {
        const unsigned char* h = g_file + pe + 24 + optional + 40 * (size_t)i;
        uint32_t rva, rsize, raw;
        memcpy(&rva, h + 12, 4); memcpy(&rsize, h + 16, 4); memcpy(&raw, h + 20, 4);
        const uint32_t r = va - base;
        if (r < rva || r - rva + n > rsize) continue;
        if ((size_t)raw + (r - rva) + n > g_file_size) return nullptr;
        return g_file + raw + (r - rva);
    }
    return nullptr;
}

static bool map_pages() {
    for (const Range& r : kRanges) {
        const uint32_t first = r.va & ~0xFFFu, last = (r.va + r.size - 1) & ~0xFFFu;
        for (uint32_t page = first; page <= last; page += 0x1000) {
            const bool padding_page = page == 0x401000 && (uintptr_t)first_page_padding == 0x401000 &&
                                      (uintptr_t)first_page_padding_end >= 0x402000;
            if (page == 0x401000 && !padding_page) {
                fprintf(stderr, "page 0x00401000: the padding function is at %p..%p, not 0x00401000..0x00402000\n",
                        (void*)first_page_padding, (void*)first_page_padding_end);
                return false;
            }
            if (!padding_page &&
                ((unsigned char*)(uintptr_t)page < g_hole || (unsigned char*)(uintptr_t)page + 0x1000 > g_hole + sizeof(g_hole))) {
                fprintf(stderr, "page 0x%08X is outside the placeholder array %p..%p\n", page, (void*)g_hole,
                        (void*)(g_hole + sizeof(g_hole)));
                return false;
            }
            const unsigned char* src = file_at(page, 0x1000);
            DWORD old;
            if (!src || !VirtualProtect((void*)(uintptr_t)page, 0x1000, PAGE_EXECUTE_READWRITE, &old)) {
                fprintf(stderr, "cannot place page 0x%08X\n", page);
                return false;
            }
            memcpy((void*)(uintptr_t)page, src, 0x1000);
        }
    }
    return true;
}

// ---- fake archive ---------------------------------------------------------------------------------------------------
static unsigned char g_wire[4096];
static size_t g_len = 0;
static void out(const void* p, size_t n) {
    if (g_len + n > sizeof(g_wire)) { g_fail++; return; }
    memcpy(g_wire + g_len, p, n);
    g_len += n;
}
static int __fastcall w8(void*, void*, uint32_t v) { out(&v, 1); return 8; }
static int __fastcall w16(void*, void*, uint32_t v) { out(&v, 2); return 16; }
static int __fastcall w32(void*, void*, uint32_t v) { out(&v, 4); return 32; }
static int __fastcall wbytes(void*, void*, const void* p, int n) { out(p, (size_t)n); return 99; }
static int __fastcall wroom(void*, void*, uint32_t) { return 1; }
static void* g_vt[12] = {0, 0, 0, 0, 0, 0, 0, (void*)w8, (void*)w16, (void*)w32, (void*)wbytes, (void*)wroom};
struct FakeWriter { void** vt; };
struct FakeArchive { void* pad[4]; void* writer; };
static FakeWriter g_writer = {g_vt};
static FakeArchive g_archive = {{}, &g_writer};

// expected bytes
static unsigned char g_want[4096];
static size_t g_want_len = 0;
static void e(const void* p, size_t n) { memcpy(g_want + g_want_len, p, n); g_want_len += n; }
static void e8(uint32_t v) { e(&v, 1); }
static void e16(uint32_t v) { e(&v, 2); }
static void e32(uint32_t v) { e(&v, 4); }
static void ewstr(const wchar_t* s) { e32((uint32_t)wcslen(s)); e(s, wcslen(s) * 2); }

// the server's string member: pointer to UTF-16 text, length (code units) 12 bytes before the text
static const wchar_t* server_string(const wchar_t* s) {
    const size_t n = wcslen(s);
    uint32_t* block = (uint32_t*)calloc(1, 12 + n * 2 + 4);
    block[0] = (uint32_t)n;
    memcpy(block + 3, s, n * 2);
    return (const wchar_t*)(block + 3);
}
template <class T>
static void put(unsigned char* object, int offset, T value) { memcpy(object + offset, &value, sizeof(T)); }

typedef void*(__cdecl* ArchiveFn)(void*, void*);
typedef int(__fastcall* WriteFn)(void*, void*, void*);
typedef int(__fastcall* LoopFn)(void*, void*);

static unsigned char g_record[104], g_member[48], g_fee[0x3C], g_dest[0x48], g_npc[80];
static const wchar_t *g_name, *g_empty, *g_guild;
static uint32_t g_list[3] = {7, 8, 9};
static unsigned char g_points[12];

static void build_objects() {
    g_name = server_string(L"\xD14C\xC2A4\xD2B8 name");
    g_empty = server_string(L"");
    g_guild = server_string(L"guild");
    memset(g_record, 0xEE, sizeof(g_record));
    put<uint8_t>(g_record, 0, 5); put<uint32_t>(g_record, 4, 1001); put<const wchar_t*>(g_record, 8, g_name);
    put<uint16_t>(g_record, 12, 0x1111); put<uint16_t>(g_record, 14, 0x2222); put<uint16_t>(g_record, 16, 3);
    put<uint32_t>(g_record, 20, 0x20202020); put<uint8_t>(g_record, 24, 0x24); put<uint32_t>(g_record, 28, 0x28282828);
    put<uint8_t>(g_record, 32, 0x32); put<uint16_t>(g_record, 40, 0x0102); put<uint32_t>(g_record, 56, 0x56565656);
    put<uint32_t>(g_record, 60, 0x60606060); put<uint32_t>(g_record, 64, 0x64646464);

    memset(g_member, 0xEE, sizeof(g_member));
    put<uint32_t>(g_member, 0, 0xA0A0A0A0); put<const wchar_t*>(g_member, 4, g_name); put<uint32_t>(g_member, 8, 0x08080808);
    put<uint32_t*>(g_member, 12, g_list); put<uint32_t*>(g_member, 16, g_list + 3);
    put<const wchar_t*>(g_member, 24, g_empty); put<uint8_t>(g_member, 28, 0x28); put<const wchar_t*>(g_member, 32, g_guild);
    put<uint8_t>(g_member, 36, 1); put<uint8_t>(g_member, 37, 0x37); put<uint32_t>(g_member, 40, 0x40404040);
    put<uint8_t>(g_member, 44, 0x44);

    memset(g_fee, 0xEE, sizeof(g_fee));
    put<uint32_t>(g_fee, 0, kMatchFeeVtbl);
    for (int i = 0; i < 5; i++) put<uint32_t>(g_fee, 20 + 4 * i, 0x14141414u + (uint32_t)i);
    put<uint8_t>(g_fee, 40, 0x40); put<uint32_t>(g_fee, 44, 0x44444444); put<uint32_t>(g_fee, 48, 0x48484848);
    put<uint32_t>(g_fee, 52, 0); put<uint32_t>(g_fee, 56, 0x56565656);

    for (int i = 0; i < 12; i++) g_points[i] = (unsigned char)(0x80 + i);
    memset(g_dest, 0xEE, sizeof(g_dest));
    put<uint32_t>(g_dest, 0, kDestinationVtbl); put<uint32_t>(g_dest, 12, 4321);
    for (int i = 0; i < 6; i++) put<float>(g_dest, 16 + 4 * i, 1.5f + (float)i);
    put<const wchar_t*>(g_dest, 40, g_guild); put<uint8_t>(g_dest, 44, 0x44); put<uint16_t>(g_dest, 46, 0x4646);
    put<uint8_t>(g_dest, 48, 1); put<unsigned char*>(g_dest, 52, g_points); put<float>(g_dest, 56, 9.25f);
    put<uint32_t*>(g_dest, 60, g_list); put<uint32_t*>(g_dest, 64, g_list + 2);

    memset(g_npc, 0xEE, sizeof(g_npc));
    for (int i = 0; i < 8; i++) g_npc[i] = (unsigned char)(0x10 + i);
    put<uint32_t>(g_npc, 8, 0x08080808); put<uint16_t>(g_npc, 12, 0x1212);
    for (int i = 0; i < 6; i++) put<float>(g_npc, 16 + 4 * i, 2.5f + (float)i);
    put<const wchar_t*>(g_npc, 40, g_name); put<float>(g_npc, 44, 3.75f); put<uint8_t>(g_npc, 48, 2);  // kind 2
    put<uint16_t>(g_npc, 50, 0x5050); put<uint32_t>(g_npc, 52, 0); put<uint32_t>(g_npc, 56, 0);        // empty job list
    put<uint8_t>(g_npc, 64, 0x64); put<uint32_t>(g_npc, 68, 0x68686868);
    for (int i = 0; i < 8; i++) g_npc[72 + i] = (unsigned char)(0x70 + i);
}

// Runs every writer once at its real address and compares with the layout for `kr` (627) or 580.
static void write_all(bool kr, const char* where) {
    // result record
    g_len = g_want_len = 0;
    CHECK(((ArchiveFn)0x4CBBC0)(&g_archive, g_record) == &g_archive);
    e8(5); e32(1001); ewstr(g_name); e16(0x1111); e16(0x2222); e16(3); e32(0x20202020); e32(0x28282828); e8(0x24); e8(0x32);
    e32(0x56565656); e32(0x60606060); e32(0x64646464);
    if (kr) e16(0x0102);
    const bool record_ok = g_len == g_want_len && !memcmp(g_wire, g_want, g_len);
    CHECK(record_ok);

    // match member
    g_len = g_want_len = 0;
    CHECK(((ArchiveFn)0x510CB0)(&g_archive, g_member) == &g_archive);
    e32(0xA0A0A0A0); ewstr(g_name); e32(0x08080808); ewstr(g_guild); e32(3); e32(7); e32(8); e32(9); ewstr(g_empty);
    if (kr) { e32(0); e32(0); e32(0); e32(0); }
    e8(1); e8(0x37); e32(0x40404040); e8(0x44); e8(0x28);
    const bool member_ok = g_len == g_want_len && !memcmp(g_wire, g_want, g_len);
    CHECK(member_ok);

    // PqNotifyMatchFee
    g_len = g_want_len = 0;
    ((WriteFn)0x428C50)(g_fee, nullptr, &g_archive);
    for (int i = 0; i < 5; i++) e32(0x14141414u + (uint32_t)i);
    e8(0x40); e32(0x44444444); e32(0x48484848); e8(0); e32(0x56565656);
    if (kr) e8(0);
    const bool fee_ok = g_len == g_want_len && !memcmp(g_wire, g_want, g_len);
    CHECK(fee_ok);

    // DestinationItem
    g_len = g_want_len = 0;
    ((WriteFn)0x6751C0)(g_dest, nullptr, &g_archive);
    e32(4321); e(g_dest + 16, 24); ewstr(g_guild); e8(0x44); e16(0x4646); e8(1); e(g_points, 12); e(g_dest + 56, 4);
    e32(2); e32(7); e32(8);
    if (kr) e16(0);
    const bool dest_ok = g_len == g_want_len && !memcmp(g_wire, g_want, g_len);
    CHECK(dest_ok);

    // PcAddNpc entry (kind 2: legacy level state 0,0,1,255)
    g_len = g_want_len = 0;
    ((ArchiveFn)0x531970)(&g_archive, g_npc);
    e(g_npc, 8); e32(0x08080808); e16(0x1212); e(g_npc + 16, 24); ewstr(g_name); e(g_npc + 44, 4); e8(2); e16(0x5050);
    if (kr) { e8(0); e8(0); e16(1); e16(255); }
    e32(0); e8(0x64); e32(0x68686868); e(g_npc + 72, 8);
    const bool npc_ok = g_len == g_want_len && !memcmp(g_wire, g_want, g_len);
    CHECK(npc_ok);

    printf("ra_image_test: %-28s expect %s: record=%d member=%d fee=%d destination=%d npc=%d\n", where,
           kr ? "627" : "580", record_ok, member_ok, fee_ok, dest_ok, npc_ok);
}

// ---- inside the (replaced) body of the serialization loop -----------------------------------------------------------
static uint32_t g_client_conn[4] = {kClientConnVtbl}, g_other_conn[4] = {0x7908A8}, g_zero_conn[4] = {0};
static int g_depth = 0, g_callbacks = 0;
static const char* g_where = "";
static bool g_expect_kr = false;
static bool g_nest = false;

static bool g_stranger = false;

static void __cdecl loop_body() {
    g_callbacks++;
    if (g_stranger) {
        // objects of another class running through the detoured writers on a client connection: left alone
        g_len = 0;
        ((WriteFn)0x428C50)(g_fee, nullptr, &g_archive);
        CHECK(g_len == 34);  // u32 x5, u8, u32, u32, u8, u32
        g_len = 0;
        ((WriteFn)0x6751C0)(g_dest, nullptr, &g_archive);
        CHECK(g_len == 74);  // u32 4, floats 24, WSTR(5) 14, u8, u16, u8, points 12, u32 4, VEC(2) 12: no trailing u16
        return;
    }
    if (g_depth == 0 && g_nest) {
        // client frame: 627; a nested frame of another connection: 580; back in the client frame: 627 again
        write_all(true, "client frame (before nest)");
        g_depth++;
        ((LoopFn)0x6954F0)(g_other_conn, nullptr);
        g_depth--;
        write_all(true, "client frame (after nest)");
        return;
    }
    if (g_depth > 0) { write_all(false, "nested non-client frame"); return; }
    write_all(g_expect_kr, g_where);
}
static void (__cdecl* g_loop_body)() = loop_body;

static void frame(uint32_t* conn, bool expect_kr, const char* where) {
    g_expect_kr = expect_kr;
    g_where = where;
    ((LoopFn)0x6954F0)(conn, nullptr);
}

// ---- 0.2.0 features: what DllMain did to the image, and the hooks that can run without a server -----------------------
static uint32_t call_target(uint32_t va) {
    int32_t rel;
    memcpy(&rel, (void*)(uintptr_t)(va + 1), 4);
    return va + 5 + (uint32_t)rel;
}
static bool is_dll_code(uint32_t va, HMODULE dll) {
    HMODULE owner = nullptr;
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              (LPCWSTR)(uintptr_t)va, &owner) && owner == dll;
}
static HMODULE g_dll = nullptr;
static int g_destroyed = 0;
static void* __fastcall fake_destructor(void* self, void*, uint32_t flags) { g_destroyed += (int)flags; return self; }

// ---- G07 / G08: the real readers 0x4F1830 / 0x4F2000 at their addresses, fed by a fake stream --------------------------
static const unsigned char* g_feed = nullptr;
static size_t g_feed_left = 0, g_feed_used = 0;
static void feed_take(void* out, size_t n) {  // an exhausted stream reads zeros
    for (size_t i = 0; i < n; i++) {
        unsigned char b = 0;
        if (g_feed_left) { b = *g_feed++; g_feed_left--; g_feed_used++; }
        ((unsigned char*)out)[i] = b;
    }
}
static int __fastcall rd8(void*, void*, void* out) { feed_take(out, 1); return 1; }
static int __fastcall rd16(void*, void*, void* out) { feed_take(out, 2); return 1; }
static int __fastcall rd32(void*, void*, void* out) { feed_take(out, 4); return 1; }
static int __fastcall rdn(void*, void*, void* out, int n) { feed_take(out, (size_t)n); return 1; }
static int __fastcall can_read(void*, void*, uint32_t) { return 1; }
static void feed(const unsigned char* p, size_t n) { g_feed = p; g_feed_left = n; g_feed_used = 0; }

static unsigned char g_object[0x4000];
static bool untouched(size_t from) {
    for (size_t i = from; i < sizeof(g_object); i++)
        if (g_object[i] != 0xEE) return false;
    return true;
}
static void stub_helpers() {
    // helpers the readers call before / after their loops: replaced by "return the archive" (cdecl) / "ret 4"
    const unsigned char cdecl_stub[5] = {0x8B, 0x44, 0x24, 0x04, 0xC3}, this_stub[3] = {0xC2, 0x04, 0x00};
    memcpy((void*)(uintptr_t)0x4F1F50, this_stub, 3);  // base object read, thiscall(object, archive) ret 4
    const uint32_t cdecl_helpers[4] = {0x4F14D0, 0x4EE860, 0x427320, 0x523B40};
    for (uint32_t va : cdecl_helpers) memcpy((void*)(uintptr_t)va, cdecl_stub, 5);
    g_vt[2] = (void*)rd8; g_vt[3] = (void*)rd16; g_vt[4] = (void*)rd32; g_vt[5] = (void*)rdn; g_vt[6] = (void*)can_read;
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
}
// OcParamMovCar: u16 u16 u32 u32 u16 [helper] u8 [helper] u8 flag, then records {u8 b, u32, [3 x u32 if b & 0x80]}, 0
static void movcar(const unsigned char* records, size_t n) {
    static unsigned char stream[256];
    memset(stream, 0, sizeof(stream));
    stream[15] = 1;  // 14 bytes of header fields, the u8 at +56, then the "has records" flag
    memcpy(stream + 16, records, n);
    memset(g_object, 0xEE, sizeof(g_object));
    feed(stream, 16 + n);
    ((WriteFn)0x4F1830)(g_object, nullptr, &g_archive);
}
// OcParamCar: u8 u16 168 bytes u32 count, then `count` x i32 (negative = that many zeros), then the rest (zeros here)
static void car(const int32_t* values, uint32_t count) {
    static unsigned char stream[2048];
    memset(stream, 0, sizeof(stream));
    memcpy(stream + 171, &count, 4);
    memcpy(stream + 175, values, 4 * (size_t)(count > 400 ? 400 : count));
    memset(g_object, 0xEE, sizeof(g_object));
    feed(stream, 175 + 4 * (size_t)(count > 400 ? 400 : count));
    ((WriteFn)0x4F2000)(g_object, nullptr, &g_archive);
}
static uint32_t object_u32(size_t offset) { uint32_t v; memcpy(&v, g_object + offset, 4); return v; }

// `guarded` = the DLL is loaded. The hostile inputs only run then (the 580 code would write far outside the object).
static void test_readers(bool guarded) {
    // a slot record (index 4) and a slot + vector record (index 41, the last slot)
    const unsigned char ok[] = {0x05, 0xDD, 0xCC, 0xBB, 0xAA, 0xAA, 1, 0, 0, 0, 2, 0, 0, 0, 3, 0, 0, 0, 4, 0, 0, 0, 0x00};
    movcar(ok, sizeof(ok));
    CHECK(g_object[72] == 1 && object_u32(76 + 4 * 4) == 0xAABBCCDD && object_u32(76 + 4 * 41) == 1);
    CHECK(object_u32(244 + 12 * 41) == 2 && object_u32(244 + 12 * 41 + 8) == 4 && g_feed_left == 0);
    CHECK(untouched(244 + 12 * 42));
    // a run-length list: 7, three zeros, 9 -> five dwords at +200
    const int32_t list[3] = {7, -3, 9};
    car(list, 3);
    CHECK(object_u32(196) == 3 && object_u32(200) == 7 && object_u32(204) == 0 && object_u32(212) == 0 &&
          object_u32(216) == 9 && object_u32(220) == 0xEEEEEEEE);
    CHECK(untouched(844));  // the object's last field is the u32 at +840
    if (!guarded) return;

    // H05: the six slots only the 627 format has (index 42..47) are read and dropped, the records after them are
    // stored: index 4, index 42 (b = 43), index 47 with the vector form (b = 0x80 | 48), index 5
    const unsigned char extra[] = {0x05, 1, 0, 0, 0, 0x2B, 0x11, 0x11, 0x11, 0x11,
                                   0xB0, 0x22, 0x22, 0x22, 0x22, 7, 0, 0, 0, 8, 0, 0, 0, 9, 0, 0, 0,
                                   0x06, 2, 0, 0, 0, 0x00};
    movcar(extra, sizeof(extra));
    CHECK(object_u32(76 + 4 * 4) == 1 && object_u32(76 + 4 * 5) == 2);
    CHECK(object_u32(76 + 4 * 41) == 0xEEEEEEEE && untouched(76 + 4 * 6));  // nothing after slot 5, both arrays
    CHECK(g_feed_left == 0 && g_feed_used == 16 + sizeof(extra));           // every record was consumed
    // G08: slot index 48 (b = 49) and 126 (b = 0x7F, with the vector form 0xFF) are refused before anything is stored
    const unsigned char bad1[] = {0x05, 1, 0, 0, 0, 0x31, 0x11, 0x11, 0x11, 0x11, 0x00};
    movcar(bad1, sizeof(bad1));
    CHECK(object_u32(76 + 4 * 4) == 1 && object_u32(76 + 4 * 42) == 0xEEEEEEEE && untouched(76 + 4 * 5));
    CHECK(g_feed_used == 16 + 6);  // the read stopped right after the index byte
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
    // +704 was written by the NEXT field's read, not by the list: value 126 was consumed when it was refused, so the
    // 42 bytes at +704 start with the low byte of value 127
    CHECK(g_object[704] == 0x7F && g_object[705] == 0x10);
    // exactly 126 is still accepted in full
    car(many, 126);
    CHECK(object_u32(200 + 4 * 125) == 0x1000 + 125 && g_object[704] == 0 && untouched(844));
}

static void test_features() {
    // call sites whose target is now inside the DLL (the E8 stays, the rel32 changed)
    static const struct { uint32_t site, old_target; const char* what; } kCalls[] = {
        {0x472C35, 0x43CB40, "init ring"},          {0x442C5D, 0x5C3A20, "store result"},
        {0x442C68, 0x443DE0, "finalize all"},       {0x442D2F, 0x693640, "card timer"},
        {0x442AAD, 0x449580, "reward base"},        {0x44622C, 0x4458B0, "checkpoint validation"},
        {0x45FD33, 0x4632D0, "PvE rank broadcast"}, {0x446D09, 0x4458B0, "goal validation"},
    };
    for (const auto& c : kCalls) {
        const bool replaced = *(unsigned char*)(uintptr_t)c.site == 0xE8 && call_target(c.site) != c.old_target &&
                              is_dll_code(call_target(c.site), g_dll);
        CHECK(replaced);
        if (!replaced) fprintf(stderr, "  call site 0x%08X (%s) was not replaced\n", c.site, c.what);
    }
    // detours: finalize member, PqCheatCode handler
    CHECK(*(unsigned char*)(uintptr_t)0x4438A0 == 0xE9 && is_dll_code(call_target(0x4438A0), g_dll));
    CHECK(*(unsigned char*)(uintptr_t)0x41B4A0 == 0xE9 && is_dll_code(call_target(0x41B4A0), g_dll));
    // I07: jcc +1 / nop      I02: pop eax / xor eax,eax / inc eax / nop / nop
    const unsigned char trap1[3] = {0x75, 0x01, 0x90}, trap2[3] = {0x74, 0x01, 0x90};
    const unsigned char no_time[6] = {0x58, 0x31, 0xC0, 0x40, 0x90, 0x90};
    CHECK(!memcmp((void*)(uintptr_t)0x55194B, trap1, 3) && !memcmp((void*)(uintptr_t)0x551974, trap2, 3));
    CHECK(!memcmp((void*)(uintptr_t)0x414909, no_time, 6) && !memcmp((void*)(uintptr_t)0x414B36, no_time, 6));
    // the patched SetSystemTime call site behaves like a successful stdcall with one argument: run the 6 bytes
    {
        unsigned char* code = (unsigned char*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        // push 0x12345678 / <6 patched bytes> / ret
        const unsigned char head[5] = {0x68, 0x78, 0x56, 0x34, 0x12};
        memcpy(code, head, 5);
        memcpy(code + 5, (void*)(uintptr_t)0x414909, 6);
        code[11] = 0xC3;
        FlushInstructionCache(GetCurrentProcess(), code, 64);
        CHECK(((int(__cdecl*)())code)() == 1);  // stack balanced (it returned here), eax = 1
        VirtualFree(code, 0, MEM_RELEASE);
    }

    // I09: the PqCheatCode handler at its real address now only releases the request (real 0x4010A0) and returns.
    // The 580 handler would read the session and packet far beyond these small fakes.
    void* fake_vtable[1] = {(void*)fake_destructor};
    struct { void** vtable; LONG references; uint32_t pad[3]; uint16_t type; } packet = {fake_vtable, 2, {}, 33};
    static unsigned char session[0x1000];
    put<uint32_t>(session, 0x928, 12585);
    typedef int(__fastcall * HandlerFn)(void* session, void* edx, void* packet);
    ((HandlerFn)0x41B4A0)(session, nullptr, &packet);
    CHECK(packet.references == 1 && g_destroyed == 0);
    ((HandlerFn)0x41B4A0)(session, nullptr, &packet);
    CHECK(packet.references == 0 && g_destroyed == 1);  // last reference: destroyed through vftable slot 0 with flag 1
    // G07 / G08: three mid-function detours, then the real readers with valid and hostile input
    CHECK(*(unsigned char*)(uintptr_t)0x4F197A == 0xE9 && *(unsigned char*)(uintptr_t)0x4F20EB == 0xE9 &&
          *(unsigned char*)(uintptr_t)0x4F2109 == 0xE9);
    test_readers(true);
    printf("ra_image_test: features: 8 call sites + 2 detours in the DLL, int3 x2 and SetSystemTime x2 patched, "
           "PqCheatCode ignored (%d checks so far)\n", g_checks);
}

// ---- 0.4.0: receive loop context, DestinationItem reader, "length mismatch" tail ----------------------------------------
// The receive loop 0x694930 is the same code as GameServer 0x761AE0: tail at +0x642, re-arm point at +0x7C3, epilogue
// (pop esi / mov esp,ebp / pop ebp / ret) at +0x7E8.
static const uint32_t kRecvLoop = 0x694930, kDestRead = 0x675040, kRelease = 0x4010A0, kDeleteThunk = 0x54BE5C;
struct ReadStream { void** vt; const unsigned char* cursor; const unsigned char* end; };
static void* __fastcall stream_get16(ReadStream* s, void*, void* dst) { memcpy(dst, s->cursor, 2); s->cursor += 2; return s; }
static char __fastcall stream_can(ReadStream* s, void*, int n) { return s->end - s->cursor >= n; }
static void* g_read_vt[7] = {0, 0, 0, (void*)stream_get16, 0, 0, (void*)stream_can};
static const unsigned char g_read_bytes[4] = {0x11, 0x22, 0x33, 0x44};
static int g_recv_callbacks = 0, g_recv_expect = 0;

// runs the detoured reader (its body replaced by "return") on a short stream; returns the bytes it consumed
static int read_destination(size_t available) {
    ReadStream stream = {g_read_vt, g_read_bytes, g_read_bytes + available};
    FakeArchive archive = {{}, &stream};
    ((WriteFn)(uintptr_t)kDestRead)(g_dest, nullptr, &archive);
    return (int)(stream.cursor - g_read_bytes);
}
static void __cdecl recv_body() {
    g_recv_callbacks++;
    CHECK(read_destination(4) == g_recv_expect);
    if (g_recv_expect == 2) {
        CHECK(read_destination(2) == 2);  // exactly the tail left
        CHECK(read_destination(1) == 0);  // a 580-shaped body: nothing behind the object, nothing read
        CHECK(read_destination(0) == 0);
        put<uint32_t>(g_dest, 0, kDestinationVtbl - 4);  // an object of another class through the same reader
        CHECK(read_destination(4) == 0);
        put<uint32_t>(g_dest, 0, kDestinationVtbl);
    }
}
static void (__cdecl* g_recv_body)() = recv_body;

static volatile uint32_t g_rearm = 0, g_slot_at_rearm = 0xFFFFFFFF;
static uint32_t g_tail_va = 0;
static int g_frees = 0;
static void* g_last_free = nullptr;
static void __cdecl test_delete(void* p) { g_frees++; g_last_free = p; free(p); }

// Builds the part of the receive loop's frame that the tail uses and jumps to the tail; returns through the
// function's own epilogue.
__declspec(naked) static void __cdecl run_mismatch_tail(void* /*conn*/, void* /*packet*/, const void* /*body*/, uint32_t /*length*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x190
        push esi
        mov eax, [ebp + 8]
        mov [ebp - 0x184], eax
        mov eax, [ebp + 0x0C]
        mov [ebp - 4], eax
        mov eax, [ebp + 0x10]
        mov [ebp - 8], eax
        mov eax, [ebp + 0x14]
        mov [ebp - 0x0C], eax
        jmp dword ptr [g_tail_va]
    }
}

static void test_receive() {
    const uint32_t loop = kRecvLoop, tail = loop + 0x642, rearm = loop + 0x7C3, end = loop + 0x7E8;
    CHECK(*(unsigned char*)(uintptr_t)loop == 0xE9 && is_dll_code(call_target(loop), g_dll));
    CHECK(*(unsigned char*)(uintptr_t)kDestRead == 0xE9 && is_dll_code(call_target(kDestRead), g_dll));
    CHECK(*(unsigned char*)(uintptr_t)tail == 0xE9 && is_dll_code(call_target(tail), g_dll) &&
          *(unsigned char*)(uintptr_t)(tail + 5) == 0x90);
    CHECK(*(unsigned char*)(uintptr_t)(tail + 6) == 0x8B && call_target(tail + 21) == kRelease);

    // -- connection context + DestinationItem reader: bodies replaced by "call the test / return" -------------------
    unsigned char body[10] = {0xFF, 0x15, 0, 0, 0, 0, 0x8B, 0xE5, 0x5D, 0xC3};
    const void* slot = &g_recv_body;
    memcpy(body + 2, &slot, 4);
    memcpy((void*)(uintptr_t)(loop + 9), body, sizeof(body));
    const unsigned char reader_body[6] = {0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00};
    memcpy((void*)(uintptr_t)(kDestRead + 6), reader_body, sizeof(reader_body));
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    put<uint32_t>(g_dest, 0, kDestinationVtbl);
    CHECK(read_destination(4) == 0);  // outside any receive loop: 580
    g_recv_expect = 2;
    ((LoopFn)(uintptr_t)loop)(g_client_conn, nullptr);
    g_recv_expect = 0;
    ((LoopFn)(uintptr_t)loop)(g_other_conn, nullptr);
    ((LoopFn)(uintptr_t)loop)(g_zero_conn, nullptr);
    CHECK(g_recv_callbacks == 3);
    CHECK(read_destination(4) == 0);  // the context is gone after the loop returned
    // a serialization (send) frame is not a receive frame
    void (__cdecl* const saved)() = g_loop_body;
    g_loop_body = recv_body;
    ((LoopFn)0x6954F0)(g_client_conn, nullptr);
    g_loop_body = saved;
    CHECK(g_recv_callbacks == 4);

    // -- "length mismatch" tail ----------------------------------------------------------------------------------------
    uint32_t delete_slot;
    memcpy(&delete_slot, (void*)(uintptr_t)(kDeleteThunk + 2), 4);
    CHECK(delete_slot == 0x78D1BC);
    *(void**)(uintptr_t)delete_slot = (void*)test_delete;
    // re-arm point replaced by: mov [g_rearm],1 / mov eax,[ebp-4] / mov [g_slot_at_rearm],eax / jmp end
    unsigned char stub[23] = {0xC7, 0x05, 0, 0, 0, 0, 1, 0, 0, 0, 0x8B, 0x45, 0xFC, 0xA3, 0, 0, 0, 0, 0xE9, 0, 0, 0, 0};
    const uint32_t rearm_flag = (uint32_t)(uintptr_t)&g_rearm, slot_copy = (uint32_t)(uintptr_t)&g_slot_at_rearm;
    const uint32_t back = end - (rearm + 23);
    memcpy(stub + 2, &rearm_flag, 4); memcpy(stub + 14, &slot_copy, 4); memcpy(stub + 19, &back, 4);
    memcpy((void*)(uintptr_t)rearm, stub, sizeof(stub));
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    g_tail_va = tail;

    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
    struct FakePacket { void* vtbl; LONG refs; LONG aux; } packet = {nullptr, 2, 0};
    unsigned char mismatch_body[24] = {0x58, 0x06, 0x4D, 0x35};
    // game client: dropped, receive re-armed, large body buffer freed
    put<uint32_t>(conn, 0, kClientConnVtbl);
    void* big = malloc(64);
    memcpy(conn + 0x8DC, &big, 4);
    g_rearm = 0; g_frees = 0; g_last_free = nullptr;
    run_mismatch_tail(conn, &packet, mismatch_body, sizeof(mismatch_body));
    CHECK(g_rearm == 1 && g_slot_at_rearm == 0);  // reached the re-arm point with the packet slot cleared
    CHECK(packet.refs == 1);                      // released exactly once, by the server's own 0x4010A0
    CHECK(g_frees == 1 && g_last_free == big);
    void* big_after;
    memcpy(&big_after, conn + 0x8DC, 4);
    CHECK(big_after == nullptr);
    // game client without packet and without large buffer
    g_rearm = 0; g_frees = 0; g_slot_at_rearm = 0xFFFFFFFF;
    run_mismatch_tail(conn, nullptr, mismatch_body, 4);
    CHECK(g_rearm == 1 && g_slot_at_rearm == 0 && g_frees == 0);
    // any other connection (the Center link): the original tail (release, no re-arm, buffer left alone)
    put<uint32_t>(conn, 0, kClientConnVtbl + 4);
    void* big2 = malloc(64);
    memcpy(conn + 0x8DC, &big2, 4);
    packet.refs = 2;
    g_rearm = 0; g_frees = 0;
    run_mismatch_tail(conn, &packet, mismatch_body, sizeof(mismatch_body));
    CHECK(g_rearm == 0 && packet.refs == 1 && g_frees == 0);
    memcpy(&big_after, conn + 0x8DC, 4);
    CHECK(big_after == big2);
    run_mismatch_tail(conn, nullptr, mismatch_body, sizeof(mismatch_body));  // original tail, no packet
    CHECK(g_rearm == 0);
    free(big2);
    free(conn);
    printf("ra_image_test: receive loop: context, DestinationItem reader tail, mismatch tail (%d checks so far)\n", g_checks);
}

// ---- 0.5.0: test switch [test] anticheat ------------------------------------------------------------------------------
// switch 1 (the normal run): the eight sites hold the original bytes. switch 0 (this test run again with the argument
// `anticheat0`: it writes `[test] anticheat=0` to rc627.ini next to itself before the DLL is loaded and removes the
// file again): every fail site is `jmp thunk`; the thunk calls into the DLL and ends in a jump to the pass address;
// each site is ENTERED at its real address with the pass address replaced by "return the pass address" and must come
// back there with every register kept. The DLL's log must hold the start-up line and the "skipped" lines.
#include "../src/common/skipsite.h"
#include "../src/ra/hook_table_ra.h"
struct AcPair { const rc627::ra::Site* fail; const rc627::ra::Site* pass; const char* text; };
static const AcPair kAcPairs[] = {
    {&rc627::ra::kAcCheckpointSpeedFail, &rc627::ra::kAcCheckpointSpeedPass, "checkpoint: speed over 500 km/h"},
    {&rc627::ra::kAcCheckpointClockFail, &rc627::ra::kAcCheckpointClockPass, "checkpoint: client time ahead of the server"},
    {&rc627::ra::kAcGoalSpeedFail, &rc627::ra::kAcGoalSpeedPass, "goal in: speed over 500 km/h"},
    {&rc627::ra::kAcGoalClockFail, &rc627::ra::kAcGoalClockPass, "goal in: client time ahead of the server"},
};
static volatile uint32_t g_site_regs[4];
static volatile int g_site_esp = 0x7FFFFFFF;
__declspec(naked) static uint32_t __cdecl enter_site(uint32_t /*site*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        mov ebx, 0x0B0B0B0B
        mov edi, 0x0D0D0D0D
        mov ecx, 0x0C0C0C0C
        mov edx, 0x0E0E0E0E
        mov esi, esp
        call dword ptr [ebp + 8]
        sub esi, esp
        mov g_site_esp, esi
        mov dword ptr [g_site_regs], ebx
        mov dword ptr [g_site_regs + 4], edi
        mov dword ptr [g_site_regs + 8], ecx
        mov dword ptr [g_site_regs + 12], edx
        lea esp, [ebp - 12]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}
static void log_path(char* path) {
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    while (n && path[n - 1] != '\\') n--;
    strcpy(path + n, "log\\rc627_ra.log");
}
static size_t log_size() {
    char path[MAX_PATH * 2];
    log_path(path);
    WIN32_FILE_ATTRIBUTE_DATA data;
    return GetFileAttributesExA(path, GetFileExInfoStandard, &data) ? data.nFileSizeLow : 0;
}
static char* read_log(size_t from) {
    char path[MAX_PATH * 2];
    log_path(path);
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return nullptr;
    const DWORD size = GetFileSize(h, nullptr);
    char* text = (char*)calloc(1, (size > from ? size - from : 0) + 1);
    DWORD got = 0;
    if (size > from) {
        SetFilePointer(h, (LONG)from, nullptr, FILE_BEGIN);
        ReadFile(h, text, size - (DWORD)from, &got, nullptr);
    }
    CloseHandle(h);
    return text;
}
static void test_anticheat_on() {
    for (const AcPair& p : kAcPairs) {
        CHECK(memcmp((void*)p.fail->addr, p.fail->bytes, p.fail->len) == 0);
        CHECK(memcmp((void*)p.pass->addr, p.pass->bytes, p.pass->len) == 0);
    }
}
static void test_anticheat_off(size_t log_start) {
    int index_expected = 0;
    for (const AcPair& p : kAcPairs) {
        const uint32_t fail = (uint32_t)p.fail->addr, pass = (uint32_t)p.pass->addr;
        const int i = index_expected++;
        CHECK(memcmp((void*)p.pass->addr, p.pass->bytes, p.pass->len) == 0);
        CHECK(*(unsigned char*)(uintptr_t)fail == 0xE9);
        for (size_t k = 5; k < p.fail->len; k++) CHECK(*(unsigned char*)(uintptr_t)(fail + k) == 0x90);
        if (*(unsigned char*)(uintptr_t)fail != 0xE9) continue;
        const unsigned char* thunk = (const unsigned char*)(uintptr_t)call_target(fail);
        MEMORY_BASIC_INFORMATION mbi;
        const bool mapped = VirtualQuery(thunk, &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT &&
                            (mbi.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE)) != 0;
        CHECK(mapped);
        if (!mapped) continue;
        uint32_t index = 0xFFFFFFFF;
        uintptr_t note = 0, to = 0;
        const bool parsed = rc627::skipsite::parse_thunk(thunk, (uintptr_t)thunk, &index, &note, &to);
        CHECK(parsed && index == (uint32_t)i && is_dll_code((uint32_t)note, g_dll) && to == pass);
        if (!parsed || to != pass) continue;
        unsigned char answer[6] = {0xB8, 0, 0, 0, 0, 0xC3}, saved[6];  // mov eax,<pass> / ret
        memcpy(answer + 1, &pass, 4);
        memcpy(saved, (void*)(uintptr_t)pass, 6);
        memcpy((void*)(uintptr_t)pass, answer, 6);
        FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
        g_site_esp = 0x7FFFFFFF;
        const int runs = i == 0 ? 7 : 1;  // seven skips of the first site: five lines in the log
        uint32_t reached = 0;
        for (int k = 0; k < runs; k++) reached = enter_site(fail);
        memcpy((void*)(uintptr_t)pass, saved, 6);
        CHECK(reached == pass && g_site_esp == 0);
        CHECK(g_site_regs[0] == 0x0B0B0B0B && g_site_regs[1] == 0x0D0D0D0D && g_site_regs[2] == 0x0C0C0C0C &&
              g_site_regs[3] == 0x0E0E0E0E);
    }
    char* log = read_log(log_start);
    CHECK(log != nullptr);
    if (log) {
        CHECK(strstr(log, "TEST MODE: anti-cheat checks disabled (4 sites)") != nullptr);
        char line[160];
        for (const AcPair& p : kAcPairs) {
            sprintf(line, "anticheat off: skipped %s", p.text);
            CHECK(strstr(log, line) != nullptr);
        }
        int first = 0;
        sprintf(line, "anticheat off: skipped %s", kAcPairs[0].text);
        for (const char* at = log; (at = strstr(at, line)) != nullptr; at++) first++;
        CHECK(first == 5);
    }
    free(log);
    printf("ra_image_test: anticheat=0: 4 skip sites patched, entered and logged\n");
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) { fprintf(stderr, "usage: ra_image_test <RaceAgent.exe> <rc627ra.dll>\n"); return 2; }
    if ((uintptr_t)GetModuleHandleW(nullptr) != 0x400000) { fprintf(stderr, "this test must be linked at 0x400000\n"); return 2; }
    FILE* f = _wfopen(argv[1], L"rb");
    if (!f) { fprintf(stderr, "cannot open the RaceAgent.exe file\n"); return 2; }
    fseek(f, 0, SEEK_END);
    g_file_size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    g_file = (unsigned char*)malloc(g_file_size);
    if (fread(g_file, 1, g_file_size, f) != g_file_size) { fprintf(stderr, "short read\n"); return 2; }
    fclose(f);
    if (!map_pages()) return 2;

    // body of the serialization loop after the 9 prologue bytes: call [g_loop_body]; mov esp,ebp; pop ebp; ret
    unsigned char body[10] = {0xFF, 0x15, 0, 0, 0, 0, 0x8B, 0xE5, 0x5D, 0xC3};
    const void* slot = &g_loop_body;
    memcpy(body + 2, &slot, 4);
    memcpy((void*)(uintptr_t)(0x6954F0 + 9), body, sizeof(body));
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    build_objects();

    // before the DLL: the copied code is plain 580 (also proves the copied pages are complete enough to run)
    stub_helpers();
    test_readers(false);
    write_all(false, "before the DLL is loaded");
    frame(g_client_conn, false, "client frame, no DLL");
    CHECK(g_callbacks == 1);

    // 0x4010A0 (reference release) calls InterlockedDecrement through RaceAgent's import slot 0x78D048; in this
    // process nothing bound RaceAgent's imports, so the slot gets the real function
    *(void**)(uintptr_t)0x78D048 = (void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "InterlockedDecrement");
    // optional third argument `anticheat0`: the DLL is loaded with `[test] anticheat=0` (an existing rc627.ini next to
    // this test is never touched)
    const bool anticheat_off = argc > 3 && wcscmp(argv[3], L"anticheat0") == 0;
    char ini_path[MAX_PATH * 2] = "";
    if (anticheat_off) {
        DWORD n = GetModuleFileNameA(nullptr, ini_path, MAX_PATH);
        while (n && ini_path[n - 1] != '\\') n--;
        strcpy(ini_path + n, "rc627.ini");
        if (GetFileAttributesA(ini_path) != INVALID_FILE_ATTRIBUTES) {
            fprintf(stderr, "%s exists; the anticheat0 run would overwrite it\n", ini_path);
            return 2;
        }
        FILE* ini = fopen(ini_path, "wb");
        if (!ini) { fprintf(stderr, "cannot write %s\n", ini_path); return 2; }
        fputs("[test]\r\nanticheat=0\r\n", ini);
        fclose(ini);
    }
    const size_t log_start = log_size();
    HMODULE dll = LoadLibraryW(argv[2]);  // a failed required patch ends the process here with exit code 0x627
    if (anticheat_off) DeleteFileA(ini_path);
    CHECK(dll != nullptr);
    g_dll = dll;
    if (!dll) { fprintf(stderr, "LoadLibrary failed: %lu\n", GetLastError()); return 1; }
    // the DLL really patched this image: the loop starts with a jmp, the two call sites have new targets
    CHECK(*(unsigned char*)(uintptr_t)0x6954F0 == 0xE9 && *(unsigned char*)(uintptr_t)0x4CBBC0 == 0xE9 &&
          *(unsigned char*)(uintptr_t)0x428C50 == 0xE9 && *(unsigned char*)(uintptr_t)0x6751C0 == 0xE9);
    const unsigned char member_call[5] = {0xE8, 0xFE, 0xFD, 0xFF, 0xFF}, npc_call[5] = {0xE8, 0x94, 0x04, 0x00, 0x00};
    CHECK(*(unsigned char*)(uintptr_t)0x510D4D == 0xE8 && memcmp((void*)(uintptr_t)0x510D4D, member_call, 5) != 0);
    CHECK(*(unsigned char*)(uintptr_t)0x531A87 == 0xE8 && memcmp((void*)(uintptr_t)0x531A87, npc_call, 5) != 0);

    g_callbacks = 0;
    write_all(false, "no frame (DLL loaded)");
    frame(g_client_conn, true, "client frame");
    frame(g_other_conn, false, "other connection class");
    frame(g_zero_conn, false, "connection without vtable");
    write_all(false, "no frame (after frames)");
    g_nest = true;
    frame(g_client_conn, true, "");
    g_nest = false;
    CHECK(g_callbacks == 5);

    // the vtable guard of the two thiscall writers
    put<uint32_t>(g_fee, 0, 0x791560);
    put<uint32_t>(g_dest, 0, 0x7AD9A0);
    g_stranger = true;
    frame(g_client_conn, true, "");
    g_stranger = false;
    CHECK(g_callbacks == 6);

    test_features();
    test_receive();
    if (anticheat_off) test_anticheat_off(log_start);
    else test_anticheat_on();

    printf("ra_image_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
