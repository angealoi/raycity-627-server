// End-to-end test of the built rc627gs.dll without a server process (same idea as ra_image_test.cpp).
//
// Two files: gs_image_host.exe (tests\gs_image_host.cpp) is a stub linked at ImageBase 0x400000 (fixed) whose image
// is as large as GameServer.exe's; it loads this file, built as gs_image_test.dll, and calls gs_image_run. From then
// on nothing of the stub is used any more (this DLL ends the process itself), so the whole address range of
// GameServer.exe, including the stub's own first pages, is free to hold the server image: every section of the
// ORIGINAL GameServer.exe file is copied to its own virtual address, and the imports that live in system DLLs are
// resolved (kernel32 etc.; the C runtime and STLport imports are not: the three allocator slots the test needs are
// pointed at test functions). Nothing of the server is started.
//
// Then the DLL is loaded. DllMain runs its normal start against the real bytes: ImageBase check, every expected-byte
// check, every detour, call replacement and data patch (a failure ends this process with exit code 0x627, exactly
// as it would end the server). After that, pieces of real server code are run through the DLL's hooks:
//   1. frame decoder 0x4024D0 through its detour: both stack arguments must arrive (0.2.1 passed one and crashed)
//   2. receive loop "length mismatch" tail 0x762122 on a fake frame: client connection -> packet released once by
//      the real 0x401CE0, large buffer freed, execution reaches the re-arm point; other connection -> original tail
//   3. login route: the vtable slot calls the DLL wrapper, which calls 0x627240 (body cut short here) and then sends
//      PcDynamicP2PFreqPacket with the real getter 0x50DFA0, factory 0x439070, enqueue 0x7625A0 and release 0x401CE0
//      (connection not in session state, so the enqueue only consumes its reference): exactly one allocation of
//      0x154 bytes, the table copied, exactly one free through the EXE's own destructor
//   4. equipment cell lookup 0x47F990 and the item type dispatch table; the item definition loader's dispatch
//      0x4D482B executed for every item kind (gs_image_itemkinds.inc)
// Not covered here (needs the server's runtime: STLport maps, DB): class registration in the init ring, the body
// adapters inside a real receive/send loop.
//
// usage: gs_image_host.exe <original GameServer.exe> <rc627gs.dll> [anticheat0]
//   anticheat0: load the DLL with `[test] anticheat=0` and run only the tests of that switch (gs_image_round12.inc)
// Uses the C runtime DLL (/MD) and no C++ library. x86 only.
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GS_FIRST 0x401000u
#define GS_END 0xBBC000u  // ImageBase + SizeOfImage of the original GameServer.exe

static int g_fail = 0, g_checks = 0;
#define CHECK(cond)                                                                   \
    do {                                                                              \
        g_checks++;                                                                   \
        if (!(cond)) { g_fail++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

static unsigned char* g_file = nullptr;
static size_t g_file_size = 0;
static HMODULE g_dll = nullptr;

static bool in_dll(const void* p) {
    HMODULE m = nullptr;
    return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              (LPCSTR)p, &m) && m == g_dll;
}
static void* call_target(uint32_t at) {  // target of the E8/E9 rel32 at `at`
    int32_t rel;
    memcpy(&rel, (void*)(uintptr_t)(at + 1), 4);
    return (void*)(uintptr_t)(at + 5 + rel);
}
static void plant(uint32_t va, const unsigned char* code, size_t n) { memcpy((void*)(uintptr_t)va, code, n); }
static void put32at(unsigned char* p, uint32_t v) { memcpy(p, &v, 4); }

// ---- map the original image -----------------------------------------------------------------------------------------
static bool map_image() {
    uint32_t pe, base, image_size, import_rva;
    uint16_t sections, optional;
    memcpy(&pe, g_file + 0x3C, 4);
    memcpy(&sections, g_file + pe + 6, 2);
    memcpy(&optional, g_file + pe + 20, 2);
    memcpy(&base, g_file + pe + 24 + 28, 4);
    memcpy(&image_size, g_file + pe + 24 + 56, 4);
    memcpy(&import_rva, g_file + pe + 24 + 96 + 8, 4);
    if (base != 0x400000 || base + image_size > GS_END) {
        fprintf(stderr, "unexpected image: base 0x%X size 0x%X\n", base, image_size);
        return false;
    }
    for (uint32_t i = 0; i < sections; i++) {
        const unsigned char* h = g_file + pe + 24 + optional + 40 * (size_t)i;
        uint32_t vsize, rva, rsize, raw;
        memcpy(&vsize, h + 8, 4); memcpy(&rva, h + 12, 4); memcpy(&rsize, h + 16, 4); memcpy(&raw, h + 20, 4);
        const uint32_t n = rsize < vsize ? rsize : vsize;
        if (rva < 0x1000 || base + rva + n > GS_END || (size_t)raw + n > g_file_size) return false;
        memcpy((void*)(uintptr_t)(base + rva), g_file + raw, n);
    }
    // imports from system DLLs only
    int resolved = 0, skipped = 0;
    for (const uint32_t* d = (const uint32_t*)(uintptr_t)(base + import_rva); d[3]; d += 5) {
        const char* name = (const char*)(uintptr_t)(base + d[3]);
        HMODULE m = LoadLibraryExA(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        const uint32_t* lookup = (const uint32_t*)(uintptr_t)(base + (d[0] ? d[0] : d[4]));
        uint32_t* slot = (uint32_t*)(uintptr_t)(base + d[4]);
        for (; *lookup; lookup++, slot++) {
            FARPROC f = nullptr;
            if (m) f = (*lookup & 0x80000000u) ? GetProcAddress(m, (LPCSTR)(uintptr_t)(*lookup & 0xFFFF))
                                               : GetProcAddress(m, (const char*)(uintptr_t)(base + *lookup + 2));
            if (f) { *slot = (uint32_t)(uintptr_t)f; resolved++; } else { *slot = 0; skipped++; }
        }
    }
    printf("gs_image_test: image mapped, %d imports resolved, %d left empty\n", resolved, skipped);
    return true;
}

// ---- allocator slots of the EXE (MSVCR80 operator new / delete / delete[]) ------------------------------------------
static int g_allocs = 0, g_frees = 0;
static size_t g_last_alloc_size = 0;
static void* g_last_alloc = nullptr;
static void* g_last_free = nullptr;
static unsigned char g_freed_copy[0x154];
static void* __cdecl test_new(size_t n) {
    g_allocs++; g_last_alloc_size = n;
    g_last_alloc = malloc(n);
    memset(g_last_alloc, 0xEE, n);
    return g_last_alloc;
}
static void __cdecl test_delete(void* p) {
    g_frees++; g_last_free = p;
    if (p && p == g_last_alloc && g_last_alloc_size <= sizeof(g_freed_copy)) memcpy(g_freed_copy, p, g_last_alloc_size);
    free(p);
}

// ---- 1. frame decoder ------------------------------------------------------------------------------------------------
static void test_frame_decode() {
    // body after the 6 displaced bytes: mov eax,[ebp+0Ch] / mov dword [eax],1234h / mov eax,[ebp+8] / mov esp,ebp /
    // pop ebp / ret       (the real body needs the class registrar)
    static const unsigned char body[] = {0x8B, 0x45, 0x0C, 0xC7, 0x00, 0x34, 0x12, 0x00, 0x00,
                                         0x8B, 0x45, 0x08, 0x8B, 0xE5, 0x5D, 0xC3};
    // Since stage 4 (area "play": PqUpdatePlayEvent is a registered class) the decoder is NOT detoured any more: the
    // original prologue is in place. The two-argument call below still pins its convention. The hooks the play
    // area keeps are onPacket 0x552830 and the field entry writer 0x440E30.
    static const unsigned char prologue[] = {0x55, 0x8B, 0xEC, 0x51, 0x6A, 0x04};
    CHECK(memcmp((void*)0x4024D0, prologue, sizeof(prologue)) == 0);
    CHECK(*(unsigned char*)0x552830 == 0xE9 && in_dll(call_target(0x552830)));
    CHECK(*(unsigned char*)0x440E30 == 0xE9 && in_dll(call_target(0x440E30)));
    CHECK(*(unsigned char*)0x698070 == 0xE9 && in_dll(call_target(0x698070)));  // area "questauto": QqReward gate
    plant(0x4024D6, body, sizeof(body));
    typedef void*(__cdecl * FrameFn)(void* serializer, void** out);
    struct { void* pad[4]; void* stream; } serializer = {{}, nullptr};
    void* out = (void*)0x55555555;
    void* guard_before = (void*)0x11111111;
    void* result = ((FrameFn)0x4024D0)(&serializer, &out);
    CHECK(result == &serializer);        // first argument passed through
    CHECK(out == (void*)0x1234);         // second argument passed through (the 0.2.1 defect)
    CHECK(guard_before == (void*)0x11111111);
}

// ---- 2. receive loop mismatch tail -------------------------------------------------------------------------------------
static volatile uint32_t g_rearm = 0, g_slot_at_rearm = 0xFFFFFFFF;

// Builds the part of 0x761AE0's frame that the tail uses and jumps to 0x762122; returns through the function's own
// epilogue at 0x7622C8 (pop esi / mov esp,ebp / pop ebp / ret).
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
        mov eax, 0x762122
        jmp eax
    }
}

static void test_recv_mismatch() {
    CHECK(*(unsigned char*)0x762122 == 0xE9 && in_dll(call_target(0x762122)) && *(unsigned char*)0x762127 == 0x90);
    CHECK(*(unsigned char*)0x762128 == 0x8B);  // the rest of the original tail is intact
    // re-arm point replaced by: mov [g_rearm],1 / mov eax,[ebp-4] / mov [g_slot_at_rearm],eax / jmp 0x7622C8
    unsigned char stub[23] = {0xC7, 0x05, 0, 0, 0, 0, 1, 0, 0, 0, 0x8B, 0x45, 0xFC, 0xA3, 0, 0, 0, 0, 0xE9, 0, 0, 0, 0};
    put32at(stub + 2, (uint32_t)(uintptr_t)&g_rearm);
    put32at(stub + 14, (uint32_t)(uintptr_t)&g_slot_at_rearm);
    put32at(stub + 19, 0x7622C8 - (0x7622A3 + 23));
    plant(0x7622A3, stub, sizeof(stub));

    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
    struct FakePacket { void* vtbl; LONG refs; LONG aux; } packet = {nullptr, 2, 0};
    unsigned char body[24] = {0x58, 0x06, 0x4D, 0x35};  // opcode 0x354D0658

    // client connection: dropped, receive re-armed
    put32at(conn, 0x8EA9A4);
    void* big = malloc(64);
    memcpy(conn + 0x8DC, &big, 4);
    g_rearm = 0; g_frees = 0; g_last_free = nullptr;
    run_mismatch_tail(conn, &packet, body, sizeof(body));
    CHECK(g_rearm == 1 && g_slot_at_rearm == 0);  // reached 0x7622A3 with the packet slot cleared
    CHECK(packet.refs == 1);                      // released exactly once, by the server's 0x401CE0
    CHECK(g_frees == 1 && g_last_free == big);
    void* big_after;
    memcpy(&big_after, conn + 0x8DC, 4);
    CHECK(big_after == nullptr);

    // client connection without packet and without large buffer
    g_rearm = 0; g_frees = 0; g_slot_at_rearm = 0xFFFFFFFF;
    run_mismatch_tail(conn, nullptr, body, 4);
    CHECK(g_rearm == 1 && g_slot_at_rearm == 0 && g_frees == 0);

    // any other connection: the original tail (release, no re-arm, buffer left alone)
    put32at(conn, 0x8F73E4);
    void* big2 = malloc(64);
    memcpy(conn + 0x8DC, &big2, 4);
    packet.refs = 2;
    g_rearm = 0; g_frees = 0;
    run_mismatch_tail(conn, &packet, body, sizeof(body));
    CHECK(g_rearm == 0 && packet.refs == 1 && g_frees == 0);
    memcpy(&big_after, conn + 0x8DC, 4);
    CHECK(big_after == big2);
    run_mismatch_tail(conn, nullptr, body, sizeof(body));  // original tail with no packet: jmp to the epilogue
    CHECK(g_rearm == 0);
    free(big2);
    free(conn);
}

// ---- 3. login route + P2P frequency packet ----------------------------------------------------------------------------
static void test_login_route() {
    typedef int(__fastcall * RouteFn)(void* conn, void* edx, void* packet);
    RouteFn route = *(RouteFn*)0x8EAA10;
    CHECK(in_dll((void*)route));  // vtable slot 27 holds the DLL wrapper
    // 0x627240 after its prologue (push ebp / mov ebp,esp / sub esp,348h): mov eax,0Dh / mov esp,ebp / pop ebp / ret 4
    static const unsigned char body[] = {0xB8, 0x0D, 0x00, 0x00, 0x00, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00};
    plant(0x627240 + 9, body, sizeof(body));
    // the manager's lock / unlock (critical section of an object that was never constructed here): plain returns
    static const unsigned char ret = 0xC3;
    plant(0x73E360, &ret, 1);
    plant(0x73E3F0, &ret, 1);

    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);  // +0x1C (state) = 0: not in session, nothing is queued
    put32at(conn, 0x8EA9A4);
    int fake_login_packet = 0;

    // manager not ready (byte 0x96425B == 0): nothing allocated, as 0x554B20
    *(unsigned char*)0x96425B = 0;
    g_allocs = g_frees = 0;
    CHECK(route(conn, nullptr, &fake_login_packet) == 13);
    CHECK(g_allocs == 0 && g_frees == 0);

    // manager ready: table at manager + 0x2C
    *(unsigned char*)0x96425B = 1;
    uint32_t* table = (uint32_t*)(0x9644E8 + 0x2C);
    for (uint32_t i = 0; i < 80; i++) table[i] = 7000 + i;
    g_allocs = g_frees = 0;
    memset(g_freed_copy, 0, sizeof(g_freed_copy));
    CHECK(route(conn, nullptr, &fake_login_packet) == 13);
    CHECK(g_allocs == 1 && g_last_alloc_size == 0x154);       // the EXE's factory, through the EXE's operator new
    CHECK(g_frees == 1 && g_last_free == g_last_alloc);       // destroyed once, by the EXE's destructor
    CHECK(memcmp(g_freed_copy + 20, table, 320) == 0);        // the table was in the object
    uint32_t stamp, tick;
    memcpy(&tick, g_freed_copy + 12, 4); memcpy(&stamp, g_freed_copy + 16, 4);
    CHECK(tick == 0 && stamp == 0);                           // header fields as the factory left them
    free(conn);
}

// ---- 4. appearance -----------------------------------------------------------------------------------------------------
static void test_appearance() {
    typedef uint16_t(__cdecl * CellFn)(uint8_t cell);
    CellFn cell = (CellFn)0x47F990;
    CHECK(cell(0) == 0x68 && cell(41) == 125 && cell(42) == 126 && cell(43) == 127);
    CHECK(cell(44) == 102 && cell(45) == 128 && cell(46) == 129 && cell(47) == 130 && cell(48) == 0 && cell(255) == 0);
    static const unsigned char dispatch[3] = {0x05, 0x05, 0x05};  // 125..127; the entry of 128: ik::test_item_kinds
    CHECK(memcmp((void*)(0x4D5C10 + 124), dispatch, 3) == 0);
}

// ---- areas trade / auction / item level limits (their own file) -----------------------------------------------------------
#include <wchar.h>
#include "gs_image_trade_auction.inc"
// ---- areas car / mission / run / misc (their own file): hooks run INSIDE the receive and send loop context ------------
#include "gs_image_car_mission.inc"
// ---- area itemkinds (its own file): the item definition loader's dispatch executed for every kind ----------------------
#include "gs_image_itemkinds.inc"
// ---- area slot48 (its own file): display car items of the cells 42..47 through the XML loader fragment to the wire ----
#include "gs_image_slot48.inc"
// ---- area security + the DestinationItem reader (their own file): handler gates, kick-then-stop, reader bounds --------
#include <stddef.h>
#include "gs_image_security.inc"
// mission objective kind 30, night RUN, skill rows of 707 / 708 (uses the helpers of gs_image_car_mission.inc)
#include "gs_image_e19_e21.inc"
// round 8: deal password family behind the owner gate, use of 707 / 708, skill class lookup
#include "gs_image_round8.inc"

#include "gs_image_round9.inc"
// round 10: mission initialiser detour (definition id of eat item objectives), row owner gates
#include "gs_image_round10.inc"
// round 11: PC room by server rule, buff entry 605, PcUserInPcBang, popping charm notice
#include "gs_image_round11.inc"
// round 11b: time limit of an eat item mission (McTimeout -> failure, route length as the distance)
#include "gs_image_round11b.inc"
// round 12: mileage a mission success needs (block 0x676DEC executed), test switch [test] anticheat (both values)
#include "gs_image_round12.inc"
// round 13: lucky rain jackpot judge (patched 0x4F3070 executed, event start clear, the DLL wrapper and its log)
#include "gs_image_round13.inc"
#include "gs_image_round14.inc"
// round 16: VIP card skills 603 / 604 (charm limit fragment executed, class lookup detour), one skills-in-use timer
#include "gs_image_round16.inc"
// round 17: PqMoveInventoryItem - saber cell 41 (validator executed), gate of the serial path, trunk row filter
#include "gs_image_round17.inc"
// round 19: exterior cell lock - cell 44 (glass2) = bit 8: 0x480500 called, key handler fragment and move validator executed
#include "gs_image_round19.inc"
// round 21: PrImproveSkill result in 627 numbers - the writer 0x435400 called through its vtable slot for every value
#include "gs_image_round21.inc"
// round 22: result box -> garage stack through the gate (validator asked without the target); new mail / gift check
// on the 500 ms session timer (replaced call 0x566E6A called, the server's 0x566780 executed)
#include "gs_image_round22.inc"

static int run(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage: gs_image_host <original GameServer.exe> <rc627gs.dll>\n"); return 2; }
    // the host image must cover the server's range; make all of it writable and executable
    MEMORY_BASIC_INFORMATION first, last;
    DWORD old = 0;
    if ((uintptr_t)GetModuleHandleW(nullptr) != 0x400000 || !VirtualQuery((void*)GS_FIRST, &first, sizeof(first)) ||
        !VirtualQuery((void*)(GS_END - 0x1000), &last, sizeof(last)) || first.AllocationBase != (void*)0x400000 ||
        last.AllocationBase != (void*)0x400000 ||
        !VirtualProtect((void*)GS_FIRST, GS_END - GS_FIRST, PAGE_EXECUTE_READWRITE, &old)) {
        fprintf(stderr, "the host image does not cover 0x%X..0x%X\n", GS_FIRST, GS_END);
        return 2;
    }
    memset((void*)GS_FIRST, 0, GS_END - GS_FIRST);  // the stub's own code and data go away here
    FILE* f = fopen(argv[1], "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    g_file_size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    g_file = (unsigned char*)malloc(g_file_size);
    if (fread(g_file, 1, g_file_size, f) != g_file_size) { fprintf(stderr, "read failed\n"); return 2; }
    fclose(f);
    if (!map_image()) return 2;
    *(void**)0x8D2238 = (void*)test_new;     // operator new
    *(void**)0x8D2230 = (void*)test_delete;  // operator delete
    *(void**)0x8D2264 = (void*)test_delete;  // operator delete[]

    // optional third argument `anticheat0`: the DLL is loaded with `[test] anticheat=0` in an rc627.ini next to this
    // host (written here, removed again right after the load; an existing file is never touched)
    const bool anticheat_off = argc > 3 && strcmp(argv[3], "anticheat0") == 0;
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
    const size_t log_start = r12::log_size();
    g_dll = LoadLibraryA(argv[2]);  // a failed required patch ends the process with 0x627 inside this call
    if (anticheat_off) DeleteFileA(ini_path);
    if (!g_dll) { fprintf(stderr, "LoadLibrary(%s) failed: %lu\n", argv[2], GetLastError()); return 2; }
    if (anticheat_off) {
        // only the switch itself is tested in this run: the other tests expect the server's checks in place
        printf("gs_image_test: rc627gs.dll loaded with [test] anticheat=0\n");
        r12::test_missiondist();
        r12::test_anticheat_off(log_start);
        printf("gs_image_test (anticheat0): %d checks, %d failed\n", g_checks, g_fail);
        return g_fail ? 1 : 0;
    }
    printf("gs_image_test: rc627gs.dll loaded, all patches applied on the mapped image\n");
    // the three replaced calls and the data patches point into the DLL
    CHECK(in_dll(call_target(0x4EA989)));  // init ring
    CHECK(in_dll(call_target(0x40289D)));  // opcode selector
    // stage 4 areas without database state (s4, hacksuspect, shutdown, resultcodes, refund, rune)
    CHECK(in_dll(*(void**)0x8EA9B8));       // client communicator vtable slot 5: tick wrapper
    CHECK(in_dll(call_target(0x582D19)));  // PqHackSuspect: forced log-out through the rule
    CHECK(*(unsigned char*)0x555D99 == 0xE8 && in_dll(call_target(0x555D99)) && *(unsigned char*)0x555D9E == 0x90);
    CHECK(in_dll(call_target(0x555DB8)));  // login failure code (shutdown 13)
    CHECK(in_dll(call_target(0x556E8F)) && in_dll(call_target(0x567788)));  // character list failure (14)
    CHECK(in_dll(call_target(0x5AE454)));  // match fee charge recorded
    CHECK(in_dll(call_target(0x5F125F)));  // socket check: rune rule
    CHECK(*(unsigned char*)0x59DA80 == 0xE9 && *(unsigned char*)0x5827A0 == 0xE9 && *(unsigned char*)0x5AE020 == 0xE9 &&
          *(unsigned char*)0x51CFB0 == 0xE9);
    {
        // the server's coupon result mapper 0x59DA80 (cdecl, one argument, result in al) through the detour:
        // 580 values unchanged, procedure result 8 -> 8
        typedef int(__cdecl * MapFn)(int);
        const MapFn map = (MapFn)0x59DA80;
        CHECK((map(0) & 0xFF) == 0 && (map(1) & 0xFF) == 1 && (map(2) & 0xFF) == 2 && (map(3) & 0xFF) == 3);
        CHECK((map(4) & 0xFF) == 5 && (map(5) & 0xFF) == 1 && (map(7) & 0xFF) == 1 && (map(-1) & 0xFF) == 1);
        CHECK((map(8) & 0xFF) == 8);
    }
    {
        // area "cash": both purchase handlers are detoured and the balance slot (28) is the DLL's
        CHECK(*(unsigned char*)0x60BD10 == 0xE9 && in_dll(call_target(0x60BD10)));
        CHECK(*(unsigned char*)0x60D820 == 0xE9 && in_dll(call_target(0x60D820)));
        CHECK(in_dll(*(void**)0x8EAA14));
        // NW_BuyCashCar @Price: mov eax,[ebp-0C00h] / mov ecx,[eax+50h] (the product definition's price), and the
        // store into the wrapper after it is untouched
        static const unsigned char price_read[] = {0x8B, 0x85, 0x00, 0xF4, 0xFF, 0xFF, 0x8B, 0x48, 0x50,
                                                   0x89, 0x8D, 0x18, 0xF6, 0xFF, 0xFF};
        CHECK(memcmp((void*)0x61555C, price_read, sizeof(price_read)) == 0);
        // The real handlers through the detours, on a connection that already has a pending purchase (+0xE94): the
        // server's first branch releases the request and returns (tests at 0x60BD25 / 0x60D839), and the DLL completes
        // nothing because the request was pending before. This runs both trampolines (the PqBuyCar one resumes at
        // the handler's `call __chkstk`).
        typedef int(__fastcall * HandlerFn)(void* conn, void* edx, void* packet);
        unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
        struct FakePacket { void* vtbl; LONG refs; LONG aux; } request = {nullptr, 3, 0}, pending = {nullptr, 1, 0};
        put32at(conn, 0x8EA9A4);
        void* pending_ptr = &pending;
        memcpy(conn + 0xE94, &pending_ptr, 4);
        ((HandlerFn)0x60BD10)(conn, nullptr, &request);
        CHECK(request.refs == 2 && pending.refs == 1);
        ((HandlerFn)0x60D820)(conn, nullptr, &request);
        CHECK(request.refs == 1 && pending.refs == 1);
        void* still;
        memcpy(&still, conn + 0xE94, 4);
        CHECK(still == &pending);
        // the balance slot on a connection without an account: 0, without touching the database
        typedef int(__fastcall * BalanceFn)(void* conn, void* edx);
        CHECK((*(BalanceFn*)0x8EAA14)(conn, nullptr) == 0);
        free(conn);
    }

    test_frame_decode();
    test_recv_mismatch();
    test_login_route();
    test_appearance();
    ik::test_item_kinds();
    ta::test_trade();
    ta::test_auction();
    ta::test_item_level_ranges();
    cm::test_car_mission();
    s48::test_slot48();
    sec::test_security();
    e19::test_e19_e21();
    r8::test_round8();
    r9::test_round9();
    r10::test_round10();
    r11::test_round11();
    r11b::test_round11b();
    r12::test_missiondist();
    r12::test_anticheat_on();
    r13::test_luckyjackpot(log_start);
    r14::test_pcbang_nw(log_start);
    r16::test_vipskill(log_start);
    r17::test_invmove(log_start);
    r19::test_extcell(log_start);
    r21::test_skillresult(log_start);
    r22::test_round22(log_start);
    printf("gs_image_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}

// Never returns: the caller's code no longer exists. TerminateProcess, because exit() would run the stub's
// registered exit handlers, which lived in the overwritten pages.
extern "C" __declspec(dllexport) void __cdecl gs_image_run(int argc, char** argv) {
    const int code = run(argc, argv);
    fflush(stdout);
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), (UINT)code);
}
