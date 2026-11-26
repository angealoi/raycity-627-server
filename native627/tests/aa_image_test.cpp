// rc627aa.dll on a copy of the original AuctionAgent.exe image: the sections of the EXE are copied to their own
// addresses inside the host process (the host of tests\gs_image_host.cpp: ImageBase 0x400000, address range reserved
// up to 0xBBC000; AuctionAgent ends at 0x9DF000, above the range of agent_image_host.exe), then the DLL is loaded, so
// its DllMain checks and patches the real bytes. Real AuctionAgent code is run before and after: the CarEquip reader
// 0x467C50 (with its init function 0x467560 and the CRT memset it calls) against a fake stream.
//
// Not part of build.cmd / build_agents.cmd yet (those files belong to the integrator). Built and run by hand, 2026-11-25:
//   (x86 tools: C:\Users\sadisty\Downloads\DEV\TOOLS\msvc\setup_x86.bat; after build.cmd has made build\bin)
//   mkdir build\bin-aaimage  &&  copy build\bin\gs_image_host.exe build\bin-aaimage
//   cl /nologo /LD /MD /O2 /EHsc /W4 /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS tests\aa_image_test.cpp
//      /Fo"build\bin-aaimage\\" /Fe"build\bin-aaimage\gs_image_test.dll"
//   build\bin-aaimage\gs_image_host.exe backup-original\Agent\Auction\AuctionAgent.exe build\bin\rc627aa.dll
// (the host loads "gs_image_test.dll" from its own folder and calls gs_image_run; exit code 0 = all checks ok,
//  0x627 = the DLL refused to patch the image)
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AGENT_FIRST 0x401000u
#define AGENT_END 0xBBC000u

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
static void* jump_target(uint32_t at) {
    int32_t rel;
    memcpy(&rel, (void*)(uintptr_t)(at + 1), 4);
    return (void*)(uintptr_t)(at + 5 + rel);
}
static bool bytes_at(uint32_t va, const unsigned char* b, size_t n) { return memcmp((void*)(uintptr_t)va, b, n) == 0; }

static bool map_image() {
    uint32_t pe, base, image_size, import_rva;
    uint16_t sections, optional;
    memcpy(&pe, g_file + 0x3C, 4);
    memcpy(&sections, g_file + pe + 6, 2);
    memcpy(&optional, g_file + pe + 20, 2);
    memcpy(&base, g_file + pe + 24 + 28, 4);
    memcpy(&image_size, g_file + pe + 24 + 56, 4);
    memcpy(&import_rva, g_file + pe + 24 + 96 + 8, 4);
    if (base != 0x400000 || image_size != 0x5DF000 || base + image_size > AGENT_END) {
        fprintf(stderr, "unexpected image: base 0x%X size 0x%X (AuctionAgent.exe expects 0x5DF000)\n", base, image_size);
        return false;
    }
    for (uint32_t i = 0; i < sections; i++) {
        const unsigned char* h = g_file + pe + 24 + optional + 40 * (size_t)i;
        uint32_t vsize, rva, rsize, raw;
        memcpy(&vsize, h + 8, 4); memcpy(&rva, h + 12, 4); memcpy(&rsize, h + 16, 4); memcpy(&raw, h + 20, 4);
        const uint32_t n = rsize < vsize ? rsize : vsize;
        if (rva < 0x1000 || base + rva + n > AGENT_END || (size_t)raw + n > g_file_size) return false;
        memcpy((void*)(uintptr_t)(base + rva), g_file + raw, n);
    }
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
    printf("aa_image_test: image mapped, %d imports resolved, %d left empty\n", resolved, skipped);
    return true;
}

// ---- fake receive stream: vtable +8 u8, +10h u32, thiscall(ecx=stream, destination*) --------------------------------
struct Stream {
    void** vt;
    const unsigned char* cursor;
    const unsigned char* end;
    int overrun;
};
static void* take(Stream* s, void* dst, int n) {
    if (s->cursor + n > s->end) {
        memset(dst, 0xFF, (size_t)n);
        s->overrun++;
        s->cursor = s->end;
        return dst;
    }
    memcpy(dst, s->cursor, (size_t)n);
    s->cursor += n;
    return dst;
}
static void* __fastcall get8(Stream* s, void*, void* dst) { return take(s, dst, 1); }
static void* __fastcall get32(Stream* s, void*, void* dst) { return take(s, dst, 4); }
static void* g_stream_vt[5] = {nullptr, nullptr, (void*)get8, nullptr, (void*)get32};
struct Serializer { void* pad[4]; Stream* stream; };

static unsigned char g_body[256];
static size_t g_body_len = 0;
static void b8(unsigned v) { g_body[g_body_len++] = (unsigned char)v; }
static void b32(uint32_t v) { memcpy(g_body + g_body_len, &v, 4); g_body_len += 4; }
static void entry(unsigned cell, uint32_t id, unsigned options, uint32_t first_option) {
    b8(cell); b32(id); b8(options);
    for (unsigned i = 0; i < options; i++) b32(first_option + i);
}
static uint32_t id_of(const unsigned char* s, unsigned cell) { uint32_t v; memcpy(&v, s + 4 + 4 * cell, 4); return v; }
static uint32_t option_of(const unsigned char* s, unsigned cell, unsigned i) {
    uint32_t v;
    memcpy(&v, s + 172 + 12 * cell + 4 * i, 4);
    return v;
}

struct Read {
    unsigned char out[676 + 16];
    size_t consumed;
    int overrun;
};
// the function at its real address 0x467C50: cdecl(serializer, CarEquip*) -> serializer
static Read read_car_equip() {
    Read r;
    memset(r.out, 0xEE, sizeof(r.out));
    Stream st = {g_stream_vt, g_body, g_body + g_body_len, 0};
    Serializer ser = {{}, &st};
    typedef void*(__cdecl * ReadFn)(void* serializer, unsigned char* out);
    CHECK(((ReadFn)(uintptr_t)0x467C50)(&ser, r.out) == &ser);
    r.consumed = (size_t)(st.cursor - g_body);
    r.overrun = st.overrun;
    return r;
}

static void body_580() {
    g_body_len = 0;
    b8(7); b8(9);
    entry(0, 1001, 0, 0);
    entry(5, 1005, 2, 11);
    entry(41, 1041, 3, 21);
    b8(255);
}
static void body_627() {
    g_body_len = 0;
    b8(1); b8(2);
    entry(3, 2003, 1, 31);
    entry(42, 2042, 0, 0);
    entry(44, 2044, 3, 41);
    entry(47, 2047, 1, 51);
    b8(255);
}
static void check_580(const Read& r, const char* when) {
    CHECK(r.consumed == g_body_len && r.overrun == 0);
    CHECK(r.out[0] == 7 && r.out[1] == 9);
    CHECK(id_of(r.out, 0) == 1001 && id_of(r.out, 5) == 1005 && id_of(r.out, 41) == 1041 && id_of(r.out, 1) == 0);
    CHECK(option_of(r.out, 5, 0) == 11 && option_of(r.out, 5, 1) == 12 && option_of(r.out, 5, 2) == 0);
    CHECK(option_of(r.out, 41, 2) == 23 && r.out[676] == 0xEE);
    printf("aa_image_test: CarEquip 580 body read %s: %u of %u bytes\n", when, (unsigned)r.consumed, (unsigned)g_body_len);
}

static int run(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) { fprintf(stderr, "usage: gs_image_host <original AuctionAgent.exe> <rc627aa.dll>\n"); return 2; }
    MEMORY_BASIC_INFORMATION first, last;
    DWORD old = 0;
    if ((uintptr_t)GetModuleHandleW(nullptr) != 0x400000 || !VirtualQuery((void*)AGENT_FIRST, &first, sizeof(first)) ||
        !VirtualQuery((void*)(AGENT_END - 0x1000), &last, sizeof(last)) || first.AllocationBase != (void*)0x400000 ||
        last.AllocationBase != (void*)0x400000 ||
        !VirtualProtect((void*)AGENT_FIRST, AGENT_END - AGENT_FIRST, PAGE_EXECUTE_READWRITE, &old)) {
        fprintf(stderr, "the host image does not cover 0x%X..0x%X\n", AGENT_FIRST, AGENT_END);
        return 2;
    }
    memset((void*)AGENT_FIRST, 0, AGENT_END - AGENT_FIRST);  // the host's own code and data go away here
    FILE* f = fopen(argv[1], "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    g_file_size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    g_file = (unsigned char*)malloc(g_file_size);
    if (fread(g_file, 1, g_file_size, f) != g_file_size) { fprintf(stderr, "read failed\n"); return 2; }
    fclose(f);
    if (!map_image()) return 2;
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    {   // 0x467560 clears the structure through the import thunk 0x4901C8 = jmp [0x69B1A4] (MSVCR80!memset, a DLL
        // that is not loaded here): the slot gets this module's memset (cdecl, the same signature)
        static const unsigned char thunk[6] = {0xFF, 0x25, 0xA4, 0xB1, 0x69, 0x00};
        CHECK(bytes_at(0x4901C8, thunk, 6));
        *(void**)0x69B1A4 = (void*)(void* (__cdecl*)(void*, int, size_t))memset;
    }

    // ---- before the DLL: the 580 reader ---------------------------------------------------------------------------
    body_580();
    check_580(read_car_equip(), "by the 580 code");
    body_627();
    {
        const Read r = read_car_equip();
        // cell 42 is taken for the end of the list: 2 + 10 + 1 bytes read, the rest of the body is left
        CHECK(r.consumed == 13 && r.consumed < g_body_len && id_of(r.out, 3) == 2003);
        printf("aa_image_test: CarEquip 627 body read by the 580 code: %u of %u bytes (stops at cell 42)\n",
               (unsigned)r.consumed, (unsigned)g_body_len);
    }
    static const unsigned char call_time[6] = {0xFF, 0x15, 0x10, 0xB0, 0x69, 0x00};
    CHECK(bytes_at(0x4023FD, call_time, 6) && bytes_at(0x40242A, call_time, 6) && bytes_at(0x402536, call_time, 6));

    g_dll = LoadLibraryA(argv[2]);  // a failed required patch ends the process with 0x627 inside this call
    if (!g_dll) { fprintf(stderr, "LoadLibrary(%s) failed: %lu\n", argv[2], GetLastError()); return 2; }
    printf("aa_image_test: %s loaded, all patches applied on the mapped image\n", argv[2]);

    // ---- after the DLL --------------------------------------------------------------------------------------------
    static const unsigned char replacement[6] = {0x58, 0x31, 0xC0, 0x40, 0x90, 0x90};
    CHECK(bytes_at(0x4023FD, replacement, 6) && bytes_at(0x40242A, replacement, 6) && bytes_at(0x402536, replacement, 6));
    // the instructions around the three sites are untouched
    static const unsigned char p1[] = {0x83, 0xC0, 0x1C, 0x50}, a1[] = {0x8B, 0x4D, 0xFC};
    CHECK(bytes_at(0x4023F9, p1, 4) && bytes_at(0x402403, a1, 3));
    CHECK(*(unsigned char*)0x467C50 == 0xE9 && in_dll(jump_target(0x467C50)));
    // item kind table (the older patches of the DLL): 126 / 127 and 128..130 -> equipment, 39 -> item
    CHECK(*(unsigned char*)(0x4726A0 + 125) == 5 && *(unsigned char*)(0x4726A0 + 126) == 5);
    CHECK(*(unsigned char*)(0x4726A0 + 38) == 0 && *(unsigned char*)(0x4726A0 + 127) == 5);
    // 0.5.0: serialization loop, receive loop and both DestinationItem methods are detoured; the tail of the receive
    // loop's "length mismatch" branch jumps into the DLL and the rest of that tail is intact
    CHECK(*(unsigned char*)0x5DADC0 == 0xE9 && in_dll(jump_target(0x5DADC0)));
    CHECK(*(unsigned char*)0x5DA200 == 0xE9 && in_dll(jump_target(0x5DA200)));
    CHECK(*(unsigned char*)0x5BAEC0 == 0xE9 && in_dll(jump_target(0x5BAEC0)));
    CHECK(*(unsigned char*)0x5BAD40 == 0xE9 && in_dll(jump_target(0x5BAD40)));
    CHECK(*(unsigned char*)0x5DA842 == 0xE9 && in_dll(jump_target(0x5DA842)) && *(unsigned char*)0x5DA847 == 0x90);
    CHECK(*(unsigned char*)0x5DA848 == 0x8B && *(unsigned char*)0x5DA857 == 0xE8 && *(unsigned char*)0x401130 == 0x55);

    body_580();
    check_580(read_car_equip(), "through the DLL");
    body_627();
    {
        const Read r = read_car_equip();
        CHECK(r.consumed == g_body_len && r.overrun == 0);  // the whole body: the receive loop goes on
        CHECK(r.out[0] == 1 && r.out[1] == 2 && id_of(r.out, 3) == 2003 && option_of(r.out, 3, 0) == 31);
        bool clean = true;  // nothing but cell 3 stored, nothing behind the structure
        for (unsigned cell = 0; cell < 42; cell++)
            if (cell != 3 && (id_of(r.out, cell) || option_of(r.out, cell, 0) || option_of(r.out, cell, 1) || option_of(r.out, cell, 2)))
                clean = false;
        CHECK(clean && r.out[676] == 0xEE && r.out[676 + 15] == 0xEE);
        printf("aa_image_test: CarEquip 627 body read through the DLL: %u of %u bytes\n", (unsigned)r.consumed,
               (unsigned)g_body_len);
    }
    printf("aa_image_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}

extern "C" __declspec(dllexport) void __cdecl gs_image_run(int argc, char** argv) {
    // the host passes its own argv: [0] host, [1] EXE, [2] DLL
    const int code = run(argc, argv);
    fflush(stdout);
    fflush(stderr);
    ExitProcess((UINT)code);
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }
