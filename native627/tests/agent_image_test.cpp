// End-to-end test of the built rc627ta.dll / rc627ma.dll / rc627ca.dll / rc627cs.dll without a server process
// (same idea as ra_image_test.cpp and gs_image_test.cpp).
//
// Two files: agent_image_host.exe (tests\agent_image_host.cpp) is a stub linked at ImageBase 0x400000 (fixed) whose
// image covers the address range of the largest agent; it loads this file, built as agent_image_test.dll, and calls
// agent_image_run. From then on nothing of the stub is used any more (this DLL ends the process itself): every
// section of the ORIGINAL agent EXE file is copied to its own virtual address and the imports that live in system
// DLLs are resolved (kernel32 etc.; the C runtime and STLport imports are not). Nothing of the server is started.
//
// Then the rc627 DLL is loaded. DllMain runs its normal start against the real bytes: ImageBase check, every
// expected-byte check, every detour, call replacement and byte patch (a failure ends this process with exit code
// 0x627, exactly as it would end the server). After that, pieces of real server code run through the DLL's hooks:
//   all four   Win32FileHandle::Write at its real address: a failing write returns 0 through both former int3 traps,
//              a real write to a temporary file still returns the byte count
//   ta ma ca   the three SetSystemTime call sites hold the replacement, which behaves like a successful stdcall;
//              the serialization loop (body cut short: it calls back into this test) through the DLL's connection
//              hook, and inside it the real DestinationItem writer with a fake archive: 627 bytes for a
//              ClientTcpCommunicator, 580 bytes for any other connection, outside a frame and for another class;
//              a nested frame restores the outer connection
//   ta         the real PcAddNpc entry writer the same way (six bytes for a client); the real OcParamMovCar and
//              OcParamCar readers with valid and hostile input (G07 / G08)
//   ma         the PqCheatCode handler at its real address only releases the request (real release function);
//              the login job handler at its real address through the DLL's detour (body cut short): the
//              PqNotifyConnect handler address is called once, with a null packet, only when the session became
//              logged in; with `guild_login_notify0` the DLL is loaded with that switch off and nothing is hooked;
//              the content flag reader 0x473F50 at its real address on an empty map (the real find and the real spin
//              flag run): the two guild keys read as true, any other key gets the fallback, two stack arguments are
//              removed; the PcUpdateContentsSetting handler 0x473340 through the DLL's log detour (body cut short);
//              with `guild_keys0` both switches of round 20 are off and both functions are plain 580 code;
//              the PrImproveSkill writer 0x422320 through its vtable slot with a fake archive, for every result
//              value: 580 6..9 arrive as 7..10, the packet object is unchanged, another class is not converted;
//              with `skill_result0` the writer is plain 580 code
// Not covered: anything that needs the running server (a real connection, the Center link, real packets).
//
// usage: agent_image_host.exe <ta|ma|ca|cs> <original EXE> <rc627xx.dll> [guild_login_notify0 | guild_keys0 | skill_result0]
// Uses the C runtime DLL (/MD) and no C++ library. x86 only.
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AGENT_FIRST 0x401000u
#define AGENT_END 0x9A8000u  // must equal tests\agent_image_host.cpp

static int g_fail = 0, g_checks = 0;
#define CHECK(cond)                                                                   \
    do {                                                                              \
        g_checks++;                                                                   \
        if (!(cond)) { g_fail++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

// ---- per module facts (the same numbers as src\<m>\hook_table_<m>.h; a wrong one fails a check below) -------------
struct Module {
    const char* name;
    uint32_t image_size;                         // SizeOfImage of the original EXE
    uint32_t file_write, trap1, trap2;           // Win32FileHandle::Write and its two traps
    uint32_t system_time[3];                     // 0 = none
    uint32_t loop, client_vtbl;                  // serialization loop, ClientTcpCommunicator vtable (0 = none)
    uint32_t dest_write, dest_vtbl;              // DestinationItem writer and vtable
    uint32_t recv_loop, dest_read, release, delete_thunk;  // receive loop, DestinationItem reader, release, delete[]
};
static const Module kModules[] = {
    {"ta", 0x50B000, 0x4D60D0, 0x4D60EB, 0x4D6114, {0x44822D, 0x44825A, 0x448366}, 0x616B00, 0x696DA4, 0x5F70D0, 0x6A7EF4,
     0x615F40, 0x5F6F50, 0x401290, 0x4C8F22},
    {"ma", 0x5A7000, 0x4E1710, 0x4E172B, 0x4E1754, {0x40244D, 0x40247A, 0x402586}, 0x619D10, 0x6E80BC, 0x5FA690, 0x6F5B54,
     0x619150, 0x5FA510, 0x401130, 0x4CFF32},
    {"ca", 0x4DB000, 0x463E00, 0x463E1B, 0x463E44, {0x433B0D, 0x433B3A, 0x433C46}, 0x5A11D0, 0x66715C, 0x5810E0, 0x6727D4,
     0x5A0610, 0x580F60, 0x401230, 0x45756C},
    {"cs", 0x0E8000, 0x466D30, 0x466D4B, 0x466D74, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0},
};
static const Module* g_mod = nullptr;
// TrafficAgent only
static const uint32_t kTaNpcEntryWrite = 0x4095A0, kTaNpcJobListCall = 0x4096B7, kTaNpcJobListWrite = 0x409CB0;
static const uint32_t kTaMovCarRead = 0x4159A0, kTaCarRead = 0x416170;
// MessengerAgent only
static const uint32_t kMaCheatCode = 0x486250;
static const uint32_t kMaLoginJobOk = 0x475220, kMaNotifyConnect = 0x47ED50;  // round 18
// round 20: content flag reader, PcUpdateContentsSetting handler, the map of the content store (0x728080 + 0xA0)
static const uint32_t kMaContentFlag = 0x473F50, kMaContentHandler = 0x473340, kMaContentStoreMap = 0x728120;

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
static unsigned char byte_at(uint32_t va) { return *(unsigned char*)(uintptr_t)va; }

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
    if (base != 0x400000 || image_size != g_mod->image_size || base + image_size > AGENT_END) {
        fprintf(stderr, "unexpected image: base 0x%X size 0x%X (module %s expects 0x%X)\n", base, image_size, g_mod->name,
                g_mod->image_size);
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
    printf("agent_image_test[%s]: image mapped, %d imports resolved, %d left empty\n", g_mod->name, resolved, skipped);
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

static unsigned char g_want[4096];
static size_t g_want_len = 0;
static void e(const void* p, size_t n) { memcpy(g_want + g_want_len, p, n); g_want_len += n; }
static void e8(uint32_t v) { e(&v, 1); }
static void e16(uint32_t v) { e(&v, 2); }
static void e32(uint32_t v) { e(&v, 4); }
static void ewstr(const wchar_t* s) { e32((uint32_t)wcslen(s)); e(s, wcslen(s) * 2); }
static bool wire_matches() { return g_len == g_want_len && !memcmp(g_wire, g_want, g_len); }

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

static unsigned char g_dest[0x48], g_npc[80];
static const wchar_t *g_name, *g_guild;
static uint32_t g_list[3] = {7, 8, 9};
static unsigned char g_points[12];

static void build_objects() {
    g_name = server_string(L"\xD14C\xC2A4\xD2B8 name");
    g_guild = server_string(L"guild");
    for (int i = 0; i < 12; i++) g_points[i] = (unsigned char)(0x80 + i);
    memset(g_dest, 0xEE, sizeof(g_dest));
    put<uint32_t>(g_dest, 0, g_mod->dest_vtbl); put<uint32_t>(g_dest, 12, 4321);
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

// Runs the real writers once at their real addresses and compares with the layout for `kr` (627) or 580.
static void write_all(bool kr, const char* where) {
    g_len = g_want_len = 0;
    ((WriteFn)(uintptr_t)g_mod->dest_write)(g_dest, nullptr, &g_archive);
    e32(4321); e(g_dest + 16, 24); ewstr(g_guild); e8(0x44); e16(0x4646); e8(1); e(g_points, 12); e(g_dest + 56, 4);
    e32(2); e32(7); e32(8);
    if (kr) e16(0);
    const bool dest_ok = wire_matches();
    CHECK(dest_ok);

    bool npc_ok = true;
    if (!strcmp(g_mod->name, "ta")) {
        for (int kind = 0; kind < 3; kind++) {  // kind 2 and 13: legacy level state 0,0,1,255; kind 14: zeros
            static const uint8_t kinds[3] = {2, 13, 14};
            put<uint8_t>(g_npc, 48, kinds[kind]);
            g_len = g_want_len = 0;
            ((ArchiveFn)(uintptr_t)kTaNpcEntryWrite)(&g_archive, g_npc);
            e(g_npc, 8); e32(0x08080808); e16(0x1212); e(g_npc + 16, 24); ewstr(g_name); e(g_npc + 44, 4);
            e8(kinds[kind]); e16(0x5050);
            if (kr) { e8(0); e8(0); e16(kinds[kind] <= 13 ? 1 : 0); e16(kinds[kind] <= 13 ? 255 : 0); }
            e32(0); e8(0x64); e32(0x68686868); e(g_npc + 72, 8);
            npc_ok = npc_ok && wire_matches();
        }
        CHECK(npc_ok);
    }
    printf("agent_image_test[%s]: %-28s expect %s: destination=%d%s\n", g_mod->name, where, kr ? "627" : "580", dest_ok,
           !strcmp(g_mod->name, "ta") ? (npc_ok ? " npc=1" : " npc=0") : "");
}

// ---- inside the (replaced) body of the serialization loop -----------------------------------------------------------
static uint32_t g_client_conn[4], g_other_conn[4], g_zero_conn[4] = {0};
static int g_depth = 0, g_callbacks = 0;
static const char* g_where = "";
static bool g_expect_kr = false, g_nest = false, g_stranger = false;

static void __cdecl loop_body() {
    g_callbacks++;
    if (g_stranger) {
        // an object of another class running through the detoured writer on a client connection: left alone
        g_len = 0;
        ((WriteFn)(uintptr_t)g_mod->dest_write)(g_dest, nullptr, &g_archive);
        CHECK(g_len == 74);  // u32 4, floats 24, WSTR(5) 14, u8, u16, u8, points 12, u32 4, VEC(2) 12: no trailing u16
        return;
    }
    if (g_depth == 0 && g_nest) {
        // client frame: 627; a nested frame of another connection: 580; back in the client frame: 627 again
        write_all(true, "client frame (before nest)");
        g_depth++;
        ((LoopFn)(uintptr_t)g_mod->loop)(g_other_conn, nullptr);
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
    ((LoopFn)(uintptr_t)g_mod->loop)(conn, nullptr);
}

// ---- Win32FileHandle::Write -----------------------------------------------------------------------------------------
static int g_write_mode = 0;
static int __fastcall file_is_writable(void*, void*) { return g_write_mode; }
typedef int(__fastcall * FileWriteFn)(void* file, void* edx, const void* buffer, uint32_t length);  // ret 8
struct FakeFile { void** vt; uint32_t pad[6]; HANDLE handle; };  // handle at +0x1C

static void test_file_write(bool patched) {
    static void* vt[10] = {0, 0, 0, 0, 0, 0, 0, 0, 0, (void*)file_is_writable};  // slot 9 (+0x24): "opened for write"
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    GetTempFileNameW(dir, L"rc6", 0, path);
    FakeFile file = {vt, {}, CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr)};
    CHECK(file.handle != INVALID_HANDLE_VALUE);
    const FileWriteFn write = (FileWriteFn)(uintptr_t)g_mod->file_write;
    g_write_mode = 1;
    CHECK(write(&file, nullptr, "rc627", 5) == 5);  // the normal path is unchanged
    CloseHandle(file.handle);
    if (!patched) return;  // the 580 code would stop at int3 below
    const unsigned char trap1[3] = {0x75, 0x01, 0x90}, trap2[3] = {0x74, 0x01, 0x90};
    CHECK(!memcmp((void*)(uintptr_t)g_mod->trap1, trap1, 3) && !memcmp((void*)(uintptr_t)g_mod->trap2, trap2, 3));
    // not opened for write AND an invalid handle: runs over both former traps and reports a failed write
    g_write_mode = 0;
    file.handle = nullptr;
    CHECK(write(&file, nullptr, "rc627", 5) == 0);
    g_write_mode = 1;
    CHECK(write(&file, nullptr, "rc627", 5) == 0);
}

// ---- SetSystemTime --------------------------------------------------------------------------------------------------
static void test_system_time() {
    const unsigned char no_time[6] = {0x58, 0x31, 0xC0, 0x40, 0x90, 0x90};
    unsigned char* code = (unsigned char*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    for (uint32_t site : g_mod->system_time) {
        if (!site) continue;
        CHECK(!memcmp((void*)(uintptr_t)site, no_time, 6));
        // the patched call site behaves like a successful stdcall with one argument: push imm32 / <6 bytes> / ret
        const unsigned char head[5] = {0x68, 0x78, 0x56, 0x34, 0x12};
        memcpy(code, head, 5);
        memcpy(code + 5, (void*)(uintptr_t)site, 6);
        code[11] = 0xC3;
        FlushInstructionCache(GetCurrentProcess(), code, 64);
        CHECK(((int(__cdecl*)())code)() == 1);  // stack balanced (it returned here), eax = 1
    }
    VirtualFree(code, 0, MEM_RELEASE);
}

// ---- ta: G07 / G08, the real readers fed by a fake stream -----------------------------------------------------------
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
static void feed(const unsigned char* p, size_t n) { g_feed = p; g_feed_left = n; g_feed_used = 0; }

static unsigned char g_object[0x4000];
static bool untouched(size_t from) {
    for (size_t i = from; i < sizeof(g_object); i++)
        if (g_object[i] != 0xEE) return false;
    return true;
}
static void ta_stub_helpers() {
    // helpers the readers call before / after their loops: replaced by "return the archive" (cdecl) / "ret 4".
    // (TrafficAgent counterparts of RaceAgent 0x4F1F50, 0x4F14D0, 0x4EE860, 0x427320, 0x523B40: same call positions.)
    const unsigned char cdecl_stub[5] = {0x8B, 0x44, 0x24, 0x04, 0xC3}, this_stub[3] = {0xC2, 0x04, 0x00};
    memcpy((void*)(uintptr_t)0x4160C0, this_stub, 3);  // base object read, thiscall(object, archive) ret 4
    const uint32_t cdecl_helpers[4] = {0x415640, 0x40EBE0, 0x403820, 0x440910};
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
    ((WriteFn)(uintptr_t)kTaMovCarRead)(g_object, nullptr, &g_archive);
}
// OcParamCar: u8 u16 168 bytes u32 count, then `count` x i32 (negative = that many zeros), then the rest (zeros here)
static void car(const int32_t* values, uint32_t count) {
    static unsigned char stream[2048];
    memset(stream, 0, sizeof(stream));
    memcpy(stream + 171, &count, 4);
    memcpy(stream + 175, values, 4 * (size_t)(count > 400 ? 400 : count));
    memset(g_object, 0xEE, sizeof(g_object));
    feed(stream, 175 + 4 * (size_t)(count > 400 ? 400 : count));
    ((WriteFn)(uintptr_t)kTaCarRead)(g_object, nullptr, &g_archive);
}
static uint32_t object_u32(size_t offset) { uint32_t v; memcpy(&v, g_object + offset, 4); return v; }

// `guarded` = the DLL is loaded. The hostile inputs only run then (the 580 code would write far outside the object).
static void ta_test_readers(bool guarded) {
    const unsigned char ok[] = {0x05, 0xDD, 0xCC, 0xBB, 0xAA, 0xAA, 1, 0, 0, 0, 2, 0, 0, 0, 3, 0, 0, 0, 4, 0, 0, 0, 0x00};
    movcar(ok, sizeof(ok));
    CHECK(g_object[72] == 1 && object_u32(76 + 4 * 4) == 0xAABBCCDD && object_u32(76 + 4 * 41) == 1);
    CHECK(object_u32(244 + 12 * 41) == 2 && object_u32(244 + 12 * 41 + 8) == 4 && g_feed_left == 0);
    CHECK(untouched(244 + 12 * 42));
    const int32_t list[3] = {7, -3, 9};  // 7, three zeros, 9 -> five dwords at +200
    car(list, 3);
    CHECK(object_u32(196) == 3 && object_u32(200) == 7 && object_u32(204) == 0 && object_u32(212) == 0 &&
          object_u32(216) == 9 && object_u32(220) == 0xEEEEEEEE);
    CHECK(untouched(844));  // the object's last field is the u32 at +840
    if (!guarded) return;

    // G08: slot index 42 (b = 43) and 126 (b = 0x7F, with the vector form 0xFF) are refused before anything is stored
    const unsigned char bad1[] = {0x05, 1, 0, 0, 0, 0x2B, 0x11, 0x11, 0x11, 0x11, 0x00};
    movcar(bad1, sizeof(bad1));
    CHECK(object_u32(76 + 4 * 4) == 1 && object_u32(76 + 4 * 42) == 0xEEEEEEEE);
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
    // +704 was written by the NEXT field's read: value 126 was consumed when it was refused, so the 42 bytes at +704
    // start with the low byte of value 127
    CHECK(g_object[704] == 0x7F && g_object[705] == 0x10);
    car(many, 126);  // exactly 126 is still accepted in full
    CHECK(object_u32(200 + 4 * 125) == 0x1000 + 125 && g_object[704] == 0 && untouched(844));
}

// ---- receive loop: connection context, DestinationItem reader, "length mismatch" tail (ta / ma / ca) -----------------
// The receive loop is the same code as GameServer 0x761AE0: tail at +0x642, re-arm point at +0x7C3, epilogue
// (pop esi / mov esp,ebp / pop ebp / ret) at +0x7E8.
struct ReadStream { void** vt; const unsigned char* cursor; const unsigned char* end; };
static void* __fastcall stream_get16(ReadStream* s, void*, void* dst) { memcpy(dst, s->cursor, 2); s->cursor += 2; return s; }
static char __fastcall stream_can(ReadStream* s, void*, int n) { return s->end - s->cursor >= n; }
static void* g_read_vt[7] = {0, 0, 0, (void*)stream_get16, 0, 0, (void*)stream_can};
static const unsigned char g_read_bytes[4] = {0x11, 0x22, 0x33, 0x44};
static int g_recv_callbacks = 0, g_recv_expect = 0;

// runs the detoured reader (its body replaced by "return") on a 4 byte stream; returns the bytes it consumed
static int read_destination(size_t available) {
    ReadStream stream = {g_read_vt, g_read_bytes, g_read_bytes + available};
    FakeArchive archive = {{}, &stream};
    ((WriteFn)(uintptr_t)g_mod->dest_read)(g_dest, nullptr, &archive);
    return (int)(stream.cursor - g_read_bytes);
}
static void __cdecl recv_body() {
    g_recv_callbacks++;
    CHECK(read_destination(4) == g_recv_expect);
    if (g_recv_expect == 2) {
        CHECK(read_destination(2) == 2);  // exactly the tail left
        CHECK(read_destination(1) == 0);  // a 580-shaped body: nothing behind the object, nothing read
        CHECK(read_destination(0) == 0);
        put<uint32_t>(g_dest, 0, g_mod->dest_vtbl - 4);  // an object of another class through the same reader
        CHECK(read_destination(4) == 0);
        put<uint32_t>(g_dest, 0, g_mod->dest_vtbl);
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
    const uint32_t loop = g_mod->recv_loop, tail = loop + 0x642, rearm = loop + 0x7C3, end = loop + 0x7E8;
    CHECK(byte_at(loop) == 0xE9 && in_dll(call_target(loop)));
    CHECK(byte_at(g_mod->dest_read) == 0xE9 && in_dll(call_target(g_mod->dest_read)));
    CHECK(byte_at(tail) == 0xE9 && in_dll(call_target(tail)) && byte_at(tail + 5) == 0x90);
    CHECK(byte_at(tail + 6) == 0x8B && byte_at(tail + 21) == 0xE8 && call_target(tail + 21) == (void*)(uintptr_t)g_mod->release);
    CHECK(byte_at(g_mod->release) == 0x55);  // the release function itself is not detoured

    // -- connection context + DestinationItem reader: bodies replaced by "call the test / return" -------------------
    // receive loop after its 9 prologue bytes: call [g_recv_body]; mov esp,ebp; pop ebp; ret
    unsigned char body[10] = {0xFF, 0x15, 0, 0, 0, 0, 0x8B, 0xE5, 0x5D, 0xC3};
    const void* slot = &g_recv_body;
    memcpy(body + 2, &slot, 4);
    memcpy((void*)(uintptr_t)(loop + 9), body, sizeof(body));
    // reader after its 6 prologue bytes: mov esp,ebp; pop ebp; ret 4
    const unsigned char reader_body[6] = {0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00};
    memcpy((void*)(uintptr_t)(g_mod->dest_read + 6), reader_body, sizeof(reader_body));
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    CHECK(read_destination(4) == 0);  // outside any receive loop: 580
    g_recv_expect = 2;
    ((LoopFn)(uintptr_t)loop)(g_client_conn, nullptr);
    g_recv_expect = 0;
    ((LoopFn)(uintptr_t)loop)(g_other_conn, nullptr);
    ((LoopFn)(uintptr_t)loop)(g_zero_conn, nullptr);
    CHECK(g_recv_callbacks == 3);
    CHECK(read_destination(4) == 0);  // the context is gone after the loop returned
    // a serialization (send) frame is not a receive frame
    g_recv_expect = 0;
    void (__cdecl* const saved)() = g_loop_body;
    g_loop_body = recv_body;
    ((LoopFn)(uintptr_t)g_mod->loop)(g_client_conn, nullptr);
    g_loop_body = saved;
    CHECK(g_recv_callbacks == 4);

    // -- "length mismatch" tail ----------------------------------------------------------------------------------------
    // operator delete[] of the EXE (the thunk's import slot, left empty by the mapper) -> the test's
    CHECK(byte_at(g_mod->delete_thunk) == 0xFF && byte_at(g_mod->delete_thunk + 1) == 0x25);
    uint32_t delete_slot;
    memcpy(&delete_slot, (void*)(uintptr_t)(g_mod->delete_thunk + 2), 4);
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
    put<uint32_t>(conn, 0, g_mod->client_vtbl);
    void* big = malloc(64);
    memcpy(conn + 0x8DC, &big, 4);
    g_rearm = 0; g_frees = 0; g_last_free = nullptr;
    run_mismatch_tail(conn, &packet, mismatch_body, sizeof(mismatch_body));
    CHECK(g_rearm == 1 && g_slot_at_rearm == 0);  // reached the re-arm point with the packet slot cleared
    CHECK(packet.refs == 1);                      // released exactly once, by the server's own release
    CHECK(g_frees == 1 && g_last_free == big);
    void* big_after;
    memcpy(&big_after, conn + 0x8DC, 4);
    CHECK(big_after == nullptr);
    // game client without packet and without large buffer
    g_rearm = 0; g_frees = 0; g_slot_at_rearm = 0xFFFFFFFF;
    run_mismatch_tail(conn, nullptr, mismatch_body, 4);
    CHECK(g_rearm == 1 && g_slot_at_rearm == 0 && g_frees == 0);
    // any other connection (the Center link): the original tail (release, no re-arm, buffer left alone)
    put<uint32_t>(conn, 0, g_mod->client_vtbl + 4);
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
}

// ---- ma: PqCheatCode -------------------------------------------------------------------------------------------------
static int g_destroyed = 0;
static void* __fastcall fake_destructor(void* self, void*, uint32_t flags) { g_destroyed += (int)flags; return self; }

static void ma_test_cheat() {
    // The handler at its real address now only releases the request (real 0x401130, real InterlockedDecrement) and
    // returns. The 580 handler would read the session and packet far beyond these small fakes.
    CHECK(byte_at(kMaCheatCode) == 0xE9 && in_dll(call_target(kMaCheatCode)));
    void* fake_vtable[1] = {(void*)fake_destructor};
    struct { void** vtable; LONG references; uint32_t pad[3]; uint16_t type; } packet = {fake_vtable, 2, {}, 51};
    static unsigned char session[0x1000];
    typedef int(__fastcall * HandlerFn)(void* session, void* edx, void* packet);
    ((HandlerFn)(uintptr_t)kMaCheatCode)(session, nullptr, &packet);
    CHECK(packet.references == 1 && g_destroyed == 0);
    ((HandlerFn)(uintptr_t)kMaCheatCode)(session, nullptr, &packet);
    CHECK(packet.references == 0 && g_destroyed == 1);  // last reference: destroyed through vftable slot 0 with flag 1
}

// ---- ma: guild state right after the messenger login (round 18) ------------------------------------------------------
// The login job handler 0x475220 keeps its 9 prologue bytes (the DLL's detour displaces exactly those) and then calls
// back into this test instead of running the 580 body, which needs the database and the user pool. The test's body
// plays the three outcomes through session +0x908. PqNotifyConnect's handler 0x47ED50 is replaced by a recorder AFTER
// the DLL has checked its real bytes: the DLL must call it at that address with (session, null packet).
static unsigned char g_ma_session[0x1000];
static int g_login_bodies = 0, g_notifies = 0;
static unsigned char g_login_sets = 0;  // what the fake login job writes to +0x908 (0 = nothing: a failed login)
static void* g_notify_session = nullptr;
static void* g_notify_packet = (void*)1;
static int __fastcall login_body(void* session) {  // ecx = session, untouched by the prologue
    g_login_bodies++;
    CHECK(session == g_ma_session);
    if (g_login_sets) g_ma_session[0x908] = g_login_sets;
    return 0x1234;
}
static int (__fastcall* g_login_body)(void*) = login_body;
static int __fastcall fake_notify_connect(void* session, void*, void* packet) {  // thiscall(session, packet) ret 4
    g_notifies++;
    g_notify_session = session;
    g_notify_packet = packet;
    CHECK(g_ma_session[0x908] != 0);  // only after the original handler made the session logged in
    const uint32_t guild = 2;
    memcpy(g_ma_session + 0x918, &guild, 4);  // what the real handler leaves behind
    return 0;
}
static void ma_prepare_login() {  // before the DLL is loaded
    // call [g_login_body] / mov esp,ebp / pop ebp / ret 0Ch
    unsigned char body[12] = {0xFF, 0x15, 0, 0, 0, 0, 0x8B, 0xE5, 0x5D, 0xC2, 0x0C, 0x00};
    const void* slot = &g_login_body;
    memcpy(body + 2, &slot, 4);
    memcpy((void*)(uintptr_t)(kMaLoginJobOk + 9), body, sizeof(body));
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
}
// thiscall(session, a2, a3, job) ret 0Ch at the real address; *moved = how far esp is off afterwards (0 = balanced)
static int call_login_job(void* session, int a2, int a3, void* job, int* moved) {
    int result = 0;
    uint32_t before = 0, after = 0;
    const uint32_t target = kMaLoginJobOk;
    __asm {
        mov before, esp
        push job
        push a3
        push a2
        mov ecx, session
        call target
        mov after, esp
        mov result, eax
    }
    *moved = (int)(after - before);
    return result;
}
static int login(unsigned char flag_before, unsigned char body_sets) {
    int moved = -1;
    g_ma_session[0x908] = flag_before;
    g_login_sets = body_sets;
    const int bodies = g_login_bodies;
    CHECK(call_login_job(g_ma_session, 11, 22, nullptr, &moved) == 0x1234);  // the original's result is passed on
    CHECK(moved == 0 && g_login_bodies == bodies + 1);                       // three stack arguments removed
    return g_notifies;
}
static void ma_test_guild_login(bool enabled) {
    const uint32_t cid = 12579;
    memcpy(g_ma_session + 0x914, &cid, 4);
    // the DLL calls PqNotifyConnect's handler, it does not detour it
    CHECK(byte_at(kMaNotifyConnect) == 0x55);
    if (enabled) CHECK(byte_at(kMaLoginJobOk) == 0xE9 && in_dll(call_target(kMaLoginJobOk)));
    else CHECK(byte_at(kMaLoginJobOk) == 0x55);  // [features] guild_login_notify=0: 580 code untouched
    unsigned char jump[5] = {0xE9};
    const int32_t rel = (int32_t)((uintptr_t)fake_notify_connect - (kMaNotifyConnect + 5));
    memcpy(jump + 1, &rel, 4);
    memcpy((void*)(uintptr_t)kMaNotifyConnect, jump, 5);
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);

    g_notifies = 0;
    CHECK(login(0, 1) == (enabled ? 1 : 0));  // a successful login
    if (enabled) CHECK(g_notify_session == g_ma_session && g_notify_packet == nullptr);
    CHECK(login(0, 0) == (enabled ? 1 : 0));  // a failed login: the flag stays 0, nothing is pushed
    CHECK(login(1, 1) == (enabled ? 1 : 0));  // already logged in before the job result: nothing again
    CHECK(login(0, 1) == (enabled ? 2 : 0));  // the next login of the session object: once more
    CHECK(login(0, 0xFF) == (enabled ? 3 : 0));
}

// ---- ma: content keys (round 20) -------------------------------------------------------------------------------------
// The reader 0x473F50 runs for real: on a map without entries (root pointer 0) its find returns "not found" and the
// answer is the caller's fallback byte. Its spin flag (map +18h) goes through the resolved kernel32 import.
// thiscall(map, key object, fallback) ret 8 at the real address; *moved = how far esp is off afterwards
static int call_content_flag(void* map, const wchar_t* key, char fallback, int* moved) {
    const wchar_t* key_object = key;  // the server's string object: first member = the text
    const wchar_t** key_arg = &key_object;
    const char* fallback_arg = &fallback;
    int result = 0;
    uint32_t before = 0, after = 0;
    const uint32_t target = kMaContentFlag;
    __asm {
        mov before, esp
        push fallback_arg
        push key_arg
        mov ecx, map
        call target
        mov after, esp
        movzx eax, al
        mov result, eax
    }
    *moved = (int)(after - before);
    return result;
}
static int content_flag(void* map, const wchar_t* key, char fallback) {
    int moved = -1;
    const int result = call_content_flag(map, key, fallback, &moved);
    CHECK(moved == 0);                // two stack arguments removed
    CHECK(((uint32_t*)map)[6] == 0);  // the spin flag is free again
    return result;
}
static int g_content_bodies = 0;
static void* g_content_self = nullptr;
static int __fastcall content_body(void* self) {  // ecx = what the caller passed, untouched by the prologue
    g_content_bodies++;
    g_content_self = self;
    return 0x4321;
}
static int (__fastcall* g_content_body)(void*) = content_body;
static void ma_prepare_content() {  // before the DLL is loaded
    // PcUpdateContentsSetting handler after its 6 prologue bytes: call [g_content_body] / mov esp,ebp / pop ebp / ret 4
    unsigned char body[12] = {0xFF, 0x15, 0, 0, 0, 0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00};
    const void* slot = &g_content_body;
    memcpy(body + 2, &slot, 4);
    memcpy((void*)(uintptr_t)(kMaContentHandler + 6), body, sizeof(body));
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
}
static int call_content_handler(void* self, void* packet, int* moved) {
    int result = 0;
    uint32_t before = 0, after = 0;
    const uint32_t target = kMaContentHandler;
    __asm {
        mov before, esp
        push packet
        mov ecx, self
        call target
        mov after, esp
        mov result, eax
    }
    *moved = (int)(after - before);
    return result;
}
// stage 0 = before the DLL, 1 = DLL loaded with the switches on, 2 = DLL loaded with both switches off
static void ma_test_guild_keys(int stage) {
    static uint32_t map[16];  // header node: +4 root (0 = empty), +18h spin flag
    memset(map, 0, sizeof(map));
    const int forced = stage == 1 ? 1 : 0;
    if (stage == 1)
        CHECK(byte_at(kMaContentFlag) == 0xE9 && in_dll(call_target(kMaContentFlag)) &&
              byte_at(kMaContentHandler) == 0xE9 && in_dll(call_target(kMaContentHandler)));
    else
        CHECK(byte_at(kMaContentFlag) == 0x55 && byte_at(kMaContentHandler) == 0x55);  // plain 580 code
    // the two keys: 580 answers the fallback, the DLL answers true
    CHECK(content_flag(map, L"hasNewGuild2010", 0) == forced);
    CHECK(content_flag(map, L"hasNewGuild2011", 0) == forced);
    CHECK(content_flag(map, L"hasNewGuild2010", 1) == 1);
    // every other key: the server's own answer (the fallback on an empty map), with and without the DLL
    CHECK(content_flag(map, L"hasNewGuild2012", 0) == 0);
    CHECK(content_flag(map, L"hasNewGuild2012", 1) == 1);
    CHECK(content_flag(map, L"hasnewguild2010", 0) == 0);
    CHECK(content_flag(map, L"VIPSystem", 0) == 0);
    CHECK(content_flag(map, L"", 1) == 1);
    // the store's own map (static data of the image, never constructed here: all zero = empty), as the nine call
    // sites pass it
    CHECK(content_flag((void*)(uintptr_t)kMaContentStoreMap, L"hasNewGuild2011", 0) == forced);
    // the handler: the 580 body (here: the test's) runs exactly once, result and stack are passed on. The DLL's
    // detour reads the packet's entry count before and asks the real reader about the store afterwards.
    static unsigned char packet[64];
    const uint32_t entries = 19;
    memcpy(packet + 0x14 + 0x10, &entries, 4);
    int moved = -1;
    const int bodies = g_content_bodies;
    CHECK(call_content_handler(map, packet, &moved) == 0x4321 && moved == 0);
    CHECK(g_content_bodies == bodies + 1 && g_content_self == map);
    CHECK(call_content_handler(nullptr, nullptr, &moved) == 0x4321 && moved == 0 && g_content_bodies == bodies + 2);
    CHECK(((uint32_t*)(uintptr_t)kMaContentStoreMap)[6] == 0);
}

// ---- ma: PrImproveSkill result in 627 numbers (round 21) ---------------------------------------------------------------
// The writer 0x422320 is called the way the serialization loop calls it: through slot 2 of the class's vtable,
// thiscall with the archive as its one argument. The server's own body runs (behind the DLL's detour) and writes
// into the fake archive: +14h as u16, then +16h as u8.
static const uint32_t kMaImproveWrite = 0x422320, kMaImproveSlot = 0x6E231C, kMaImproveVtbl = 0x6E2314;
static int call_improve_write(void* object, int* moved) {
    void* archive = &g_archive;
    const uint32_t target = *(uint32_t*)(uintptr_t)kMaImproveSlot;
    uint32_t before = 0, after = 0;
    int result = 0;
    g_len = 0;
    __asm {
        mov before, esp
        push archive
        mov ecx, object
        call target
        mov after, esp
        mov result, eax
    }
    *moved = (int)(after - before);
    return result;
}
// stage 0 = before the DLL, 1 = DLL loaded with the switch on, 2 = DLL loaded with skill_result_remap=0
static void ma_test_skill_result(int stage) {
    const bool on = stage == 1;
    CHECK(*(uint32_t*)(uintptr_t)kMaImproveSlot == kMaImproveWrite);  // the slot is never changed
    if (on) CHECK(byte_at(kMaImproveWrite) == 0xE9 && in_dll(call_target(kMaImproveWrite)));
    else CHECK(byte_at(kMaImproveWrite) == 0x55);  // plain 580 code
    static const unsigned char body_start[] = {0x89, 0x4D, 0xF8, 0x8B, 0x45, 0x08, 0x50, 0x8B, 0x4D, 0xF8, 0xE8};
    CHECK(!memcmp((void*)(uintptr_t)(kMaImproveWrite + 6), body_start, sizeof(body_start)));  // behind the detour: the server's
    unsigned char object[0x18], before[0x18];
    bool all_ok = true;
    for (unsigned result = 0; result < 256; result++) {
        memset(object, 0xEE, sizeof(object));
        put<uint32_t>(object, 0, kMaImproveVtbl);
        const uint16_t level = (uint16_t)(0x0300 + result);
        put<uint16_t>(object, 0x14, level);
        object[0x16] = (unsigned char)result;
        memcpy(before, object, sizeof(object));
        int moved = -1;
        const int answer = call_improve_write(object, &moved);
        const unsigned char want = (unsigned char)((on && result >= 6 && result <= 9) ? result + 1 : result);
        const bool ok = moved == 0 && answer == 8 && g_len == 3 && !memcmp(g_wire, &level, 2) && g_wire[2] == want &&
                        !memcmp(object, before, sizeof(object));  // the packet object keeps the 580 value
        if (!ok) fprintf(stderr, "skill_result: result %u: moved %d, %u bytes, wire result %u, want %u\n", result, moved,
                         (unsigned)g_len, (unsigned)g_wire[2], (unsigned)want);
        all_ok = all_ok && ok;
    }
    CHECK(all_ok);
    // the answers the 580 MessengerAgent really gives (handler 0x481D20 and 0x495A80), 25th live run first:
    // PrImproveSkill{level 2, result 6}
    static const struct { unsigned char sent, wire627; } rows[] = {{6, 7}, {7, 8}, {8, 9}, {9, 10}, {4, 4}};
    for (const auto& row : rows) {
        memset(object, 0, sizeof(object));
        put<uint32_t>(object, 0, kMaImproveVtbl);
        put<uint16_t>(object, 0x14, 2);
        object[0x16] = row.sent;
        int moved = -1;
        for (int pass = 0; pass < 2; pass++) {  // a second write of the same packet gives the same bytes
            call_improve_write(object, &moved);
            CHECK(moved == 0 && g_len == 3 && g_wire[0] == 2 && g_wire[1] == 0 &&
                  g_wire[2] == (on ? row.wire627 : row.sent) && object[0x16] == row.sent);
        }
    }
    // an object of another class through the same function is never converted
    memset(object, 0, sizeof(object));
    put<uint32_t>(object, 0, kMaImproveVtbl + 4);
    put<uint16_t>(object, 0x14, 0x1234);
    object[0x16] = 6;
    int moved = -1;
    call_improve_write(object, &moved);
    CHECK(moved == 0 && g_len == 3 && g_wire[0] == 0x34 && g_wire[1] == 0x12 && g_wire[2] == 6);
}

static int run(int argc, char** argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: agent_image_host <ta|ma|ca|cs> <original EXE> <rc627xx.dll> [guild_login_notify0 | guild_keys0 | skill_result0]\n");
        return 2;
    }
    for (const Module& m : kModules)
        if (!strcmp(m.name, argv[1])) g_mod = &m;
    if (!g_mod) { fprintf(stderr, "unknown module %s\n", argv[1]); return 2; }
    const bool wire = g_mod->loop != 0, is_ta = !strcmp(g_mod->name, "ta"), is_ma = !strcmp(g_mod->name, "ma");
    // the host image must cover the server's range; make all of it writable and executable
    MEMORY_BASIC_INFORMATION first, last;
    DWORD old = 0;
    if ((uintptr_t)GetModuleHandleW(nullptr) != 0x400000 || !VirtualQuery((void*)AGENT_FIRST, &first, sizeof(first)) ||
        !VirtualQuery((void*)(AGENT_END - 0x1000), &last, sizeof(last)) || first.AllocationBase != (void*)0x400000 ||
        last.AllocationBase != (void*)0x400000 ||
        !VirtualProtect((void*)AGENT_FIRST, AGENT_END - AGENT_FIRST, PAGE_EXECUTE_READWRITE, &old)) {
        fprintf(stderr, "the host image does not cover 0x%X..0x%X\n", AGENT_FIRST, AGENT_END);
        return 2;
    }
    memset((void*)AGENT_FIRST, 0, AGENT_END - AGENT_FIRST);  // the stub's own code and data go away here
    FILE* f = fopen(argv[2], "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", argv[2]); return 2; }
    fseek(f, 0, SEEK_END);
    g_file_size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    g_file = (unsigned char*)malloc(g_file_size);
    if (fread(g_file, 1, g_file_size, f) != g_file_size) { fprintf(stderr, "read failed\n"); return 2; }
    fclose(f);
    if (!map_image()) return 2;

    if (wire) {
        // body of the serialization loop after the 9 prologue bytes: call [g_loop_body]; mov esp,ebp; pop ebp; ret
        unsigned char body[10] = {0xFF, 0x15, 0, 0, 0, 0, 0x8B, 0xE5, 0x5D, 0xC3};
        const void* slot = &g_loop_body;
        memcpy(body + 2, &slot, 4);
        memcpy((void*)(uintptr_t)(g_mod->loop + 9), body, sizeof(body));
        FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
        g_client_conn[0] = g_mod->client_vtbl;
        g_other_conn[0] = g_mod->client_vtbl + 4;
        build_objects();
        // before the DLL: the copied code is plain 580 (also proves the mapped image is complete enough to run)
        write_all(false, "before the DLL is loaded");
        frame(g_client_conn, false, "client frame, no DLL");
        CHECK(g_callbacks == 1);
    }
    test_file_write(false);
    if (is_ta) {
        ta_stub_helpers();
        ta_test_readers(false);
    }

    // optional fourth argument `guild_login_notify0` or `guild_keys0` (ma): the DLL is loaded with that switch (for
    // guild_keys0: guild_keys_forced and content_setting_log) off, from an rc627.ini next to this host (written here,
    // removed right after the load; an existing file is never touched)
    const bool guild_off = is_ma && argc > 4 && strcmp(argv[4], "guild_login_notify0") == 0;
    const bool keys_off = is_ma && argc > 4 && strcmp(argv[4], "guild_keys0") == 0;
    const bool skill_off = is_ma && argc > 4 && strcmp(argv[4], "skill_result0") == 0;
    if (argc > 4 && !guild_off && !keys_off && !skill_off) { fprintf(stderr, "unknown option %s\n", argv[4]); return 2; }
    char ini_path[MAX_PATH * 2] = "";
    if (is_ma) {
        ma_prepare_login();
        int moved = -1;
        g_login_sets = 1;
        CHECK(call_login_job(g_ma_session, 1, 2, nullptr, &moved) == 0x1234 && moved == 0 && g_login_bodies == 1);
        ma_prepare_content();
        ma_test_guild_keys(0);
        ma_test_skill_result(0);
    }
    if (guild_off || keys_off || skill_off) {
        DWORD n = GetModuleFileNameA(nullptr, ini_path, MAX_PATH);
        while (n && ini_path[n - 1] != '\\') n--;
        strcpy(ini_path + n, "rc627.ini");
        if (GetFileAttributesA(ini_path) != INVALID_FILE_ATTRIBUTES) {
            fprintf(stderr, "%s exists; the run with a switch off would overwrite it\n", ini_path);
            return 2;
        }
        FILE* ini = fopen(ini_path, "wb");
        if (!ini) { fprintf(stderr, "cannot write %s\n", ini_path); return 2; }
        fputs(guild_off ? "[features]\r\nguild_login_notify=0\r\n"
                        : keys_off ? "[features]\r\nguild_keys_forced=0\r\ncontent_setting_log=0\r\n"
                                   : "[features]\r\nskill_result_remap=0\r\n", ini);
        fclose(ini);
    }
    g_dll = LoadLibraryA(argv[3]);  // a failed required patch ends the process with 0x627 inside this call
    if (guild_off || keys_off || skill_off) DeleteFileA(ini_path);
    if (!g_dll) { fprintf(stderr, "LoadLibrary(%s) failed: %lu\n", argv[3], GetLastError()); return 2; }
    printf("agent_image_test[%s]: %s loaded%s, all patches applied on the mapped image\n", g_mod->name, argv[3],
           guild_off ? " with [features] guild_login_notify=0"
                     : keys_off ? " with [features] guild_keys_forced=0 content_setting_log=0"
                                : skill_off ? " with [features] skill_result_remap=0" : "");

    test_file_write(true);
    test_system_time();
    if (wire) {
        // the DLL really patched this image: the loop and the DestinationItem writer start with a jmp into the DLL
        CHECK(byte_at(g_mod->loop) == 0xE9 && in_dll(call_target(g_mod->loop)));
        CHECK(byte_at(g_mod->dest_write) == 0xE9 && in_dll(call_target(g_mod->dest_write)));
        if (is_ta) {
            CHECK(byte_at(kTaNpcJobListCall) == 0xE8 && in_dll(call_target(kTaNpcJobListCall)));
            CHECK(byte_at(kTaNpcJobListWrite) == 0x55);  // the job list writer itself is not detoured
            CHECK(byte_at(0x415AEA) == 0xE9 && byte_at(0x41625B) == 0xE9 && byte_at(0x416279) == 0xE9);
        }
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
        // the vtable guard of the thiscall writer
        put<uint32_t>(g_dest, 0, g_mod->dest_vtbl - 4);
        g_stranger = true;
        frame(g_client_conn, true, "");
        g_stranger = false;
        CHECK(g_callbacks == 6);
        put<uint32_t>(g_dest, 0, g_mod->dest_vtbl);
    }
    if (is_ta) ta_test_readers(true);
    if (is_ma) ma_test_cheat();
    if (is_ma) ma_test_guild_login(!guild_off);
    if (is_ma) ma_test_guild_keys(keys_off ? 2 : 1);
    if (is_ma) ma_test_skill_result(skill_off ? 2 : 1);
    if (wire) test_receive();

    printf("agent_image_test[%s]: %d checks, %d failed\n", g_mod->name, g_checks, g_fail);
    return g_fail ? 1 : 0;
}

// Never returns: the caller's code no longer exists. TerminateProcess, because exit() would run the stub's
// registered exit handlers, which lived in the overwritten pages.
extern "C" __declspec(dllexport) void __cdecl agent_image_run(int argc, char** argv) {
    const int code = run(argc, argv);
    fflush(stdout);
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), (UINT)code);
}
