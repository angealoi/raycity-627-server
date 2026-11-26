// Unit tests for src/common/hook.* using hand-assembled machine code in executable memory (no dependence on
// compiler prologues). usage: hook_tests.exe   (writes log\rc627_hooktest.log next to the exe)
#include <windows.h>

#include <cstdio>
#include <cstring>

#include "../src/common/hook.h"
#include "../src/common/ini.h"
#include "../src/common/log.h"

using namespace rc627;

static int g_fail = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (c) printf("  ok   %s\n", #c);                                     \
        else { printf("  FAIL %s (line %d)\n", #c, __LINE__); g_fail++; }     \
    } while (0)

typedef int(__cdecl* Fn2)(int, int);

// int add(int a, int b): push ebp; mov ebp,esp; mov eax,[ebp+8]; add eax,[ebp+0Ch]; pop ebp; ret
static const uint8_t kAdd[] = {0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x03, 0x45, 0x0C, 0x5D, 0xC3};
// int mul(int a, int b): ... imul eax,[ebp+0Ch]
static const uint8_t kMul[] = {0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x0F, 0xAF, 0x45, 0x0C, 0x5D, 0xC3};

static uint8_t* code_alloc(const uint8_t* bytes, size_t n) {
    uint8_t* p = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memcpy(p, bytes, n);
    return p;
}

static Fn2 g_orig_add;
static int __cdecl hooked_add(int a, int b) { return g_orig_add(a, b) * 10; }

int main() {
    log_init("hooktest");
    log_printf("hook tests start (utf8: \xED\x95\x9C\xEA\xB8\x80)");

    printf("[detour]\n");
    uint8_t* add = code_alloc(kAdd, sizeof(kAdd));
    CHECK(((Fn2)add)(3, 4) == 7);
    const uint8_t wrong[] = {0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x09};  // last byte differs
    uint8_t before[sizeof(kAdd)];
    memcpy(before, add, sizeof(kAdd));
    CHECK(!detour_install("add/wrong-bytes", (uintptr_t)add, wrong, 6, (void*)hooked_add, (void**)&g_orig_add));
    CHECK(memcmp(before, add, sizeof(kAdd)) == 0);  // nothing written on mismatch
    CHECK(((Fn2)add)(3, 4) == 7);
    CHECK(!detour_install("add/short", (uintptr_t)add, kAdd, 4, (void*)hooked_add, (void**)&g_orig_add));
    CHECK(memcmp(before, add, sizeof(kAdd)) == 0);
    CHECK(!detour_install("unreadable", 0x00000010, kAdd, 6, (void*)hooked_add, nullptr));
    int n0 = patch_count();
    CHECK(detour_install("add", (uintptr_t)add, kAdd, 6, (void*)hooked_add, (void**)&g_orig_add));
    CHECK(patch_count() == n0 + 1);
    CHECK(add[0] == 0xE9);
    CHECK(((Fn2)add)(3, 4) == 70);        // hook runs, original reached through the trampoline
    CHECK(g_orig_add(5, 6) == 11);        // trampoline alone behaves like the original
    CHECK(!detour_install("add/twice", (uintptr_t)add, kAdd, 6, (void*)hooked_add, nullptr));  // bytes no longer match

    printf("[call-replace]\n");
    // int caller(): push 2; push 3; call add; add esp,8; ret   (cdecl, returns add(3,2))
    uint8_t* add2 = code_alloc(kAdd, sizeof(kAdd));
    uint8_t* mul = code_alloc(kMul, sizeof(kMul));
    uint8_t* caller = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    uint8_t cc[] = {0x6A, 0x02, 0x6A, 0x03, 0xE8, 0, 0, 0, 0, 0x83, 0xC4, 0x08, 0xC3};
    int32_t rel = (int32_t)((uintptr_t)add2 - ((uintptr_t)caller + 4 + 5));
    memcpy(cc + 5, &rel, 4);
    memcpy(caller, cc, sizeof(cc));
    typedef int(__cdecl* Fn0)();
    CHECK(((Fn0)caller)() == 5);
    uintptr_t old = 0;
    CHECK(!call_replace("call/wrong-expected", (uintptr_t)caller + 4, (uintptr_t)add2 + 1, mul, &old));
    CHECK(((Fn0)caller)() == 5);
    CHECK(!call_replace("call/not-a-call", (uintptr_t)caller, 0, mul, &old));
    CHECK(call_replace("call", (uintptr_t)caller + 4, (uintptr_t)add2, mul, &old));
    CHECK(old == (uintptr_t)add2);
    CHECK(((Fn0)caller)() == 6);  // now mul(3,2)

    printf("[data patches]\n");
    uint32_t* vt = (uint32_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    vt[0] = 0x554B20;
    CHECK(!patch_u32("vt/wrong", (uintptr_t)&vt[0], 0x554B21, 0x627240));
    CHECK(vt[0] == 0x554B20);
    CHECK(patch_u32("vt", (uintptr_t)&vt[0], 0x554B20, 0x627240));
    CHECK(vt[0] == 0x627240);
    DWORD oldprot;
    VirtualProtect(vt, 4096, PAGE_READONLY, &oldprot);  // read-only pages must be patchable too
    CHECK(patch_u32("vt/readonly", (uintptr_t)&vt[0], 0x627240, 0x11111111));
    CHECK(vt[0] == 0x11111111);
    const uint8_t a3[3] = {0x74, 0x36, 0x00}, b3[3] = {0xEB, 0x36, 0x00};
    uint8_t* buf = code_alloc(a3, 3);
    CHECK(patch_bytes("bytes", (uintptr_t)buf, a3, b3, 3) && buf[0] == 0xEB);
    CHECK(!patch_bytes("bytes/again", (uintptr_t)buf, a3, b3, 3));
    CHECK(bytes_match((uintptr_t)buf, b3, 3) && !bytes_match((uintptr_t)buf, a3, 3));

    printf("[ini]\n");
    CHECK(!ini_exists());  // no rc627.ini next to the test exe
    CHECK(ini_feature(L"anything", true) == true && ini_feature(L"anything", false) == false);
    CHECK(ini_int(L"time", L"cycle", 42) == 42);
    {
        wchar_t path[MAX_PATH * 2];
        swprintf_s(path, L"%src627.ini", exe_dir());
        FILE* f = nullptr;
        _wfopen_s(&f, path, L"wb");
        fputs("[features]\r\nlogin=1\r\nauction=off\r\nweird=maybe\r\n[time]\r\ncycle=0x10\r\n", f);
        fclose(f);
        CHECK(ini_exists());
        CHECK(ini_feature(L"login", false) == true);
        CHECK(ini_feature(L"auction", true) == false);
        CHECK(ini_feature(L"weird", true) == true);
        CHECK(ini_int(L"time", L"cycle", 1) == 16);
        DeleteFileW(path);
    }

    log_printf("hook tests done, failures=%d", g_fail);
    log_close();
    printf(g_fail ? "FAILED: %d\n" : "ALL PASSED (%d failures)\n", g_fail);
    return g_fail ? 1 : 0;
}
