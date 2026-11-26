#include "hook.h"

#include <windows.h>

#include <cstdio>
#include <cstring>

#include "log.h"

namespace rc627 {
namespace {

volatile LONG g_patches = 0;

bool is_readable(uintptr_t addr, size_t len) {
    uintptr_t p = addr, end = addr + len;
    if (end < addr) return false;
    while (p < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((LPCVOID)p, &mbi, sizeof(mbi))) return false;
        if (mbi.State != MEM_COMMIT) return false;
        if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
        p = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
    }
    return true;
}

// Writes bytes into possibly read-only/executable memory.
bool write_memory(uintptr_t addr, const void* src, size_t len) {
    DWORD old = 0;
    if (!VirtualProtect((LPVOID)addr, len, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy((void*)addr, src, len);
    DWORD tmp;
    VirtualProtect((LPVOID)addr, len, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), (LPCVOID)addr, len);
    return true;
}

SRWLOCK g_tramp_lock = SRWLOCK_INIT;
uint8_t* g_tramp_chunk = nullptr;
size_t g_tramp_used = 0;
const size_t kChunk = 64 * 1024;

uint8_t* alloc_trampoline(size_t len) {
    len = (len + 15) & ~(size_t)15;
    AcquireSRWLockExclusive(&g_tramp_lock);
    if (!g_tramp_chunk || g_tramp_used + len > kChunk) {
        g_tramp_chunk = (uint8_t*)VirtualAlloc(nullptr, kChunk, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        g_tramp_used = 0;
    }
    uint8_t* r = nullptr;
    if (g_tramp_chunk) {
        r = g_tramp_chunk + g_tramp_used;
        g_tramp_used += len;
    }
    ReleaseSRWLockExclusive(&g_tramp_lock);
    return r;
}

void note_ok() { InterlockedIncrement(&g_patches); }

void hex(const uint8_t* b, size_t n, char* out, size_t cap) {
    size_t o = 0;
    for (size_t i = 0; i < n && o + 4 < cap; i++) o += (size_t)_snprintf_s(out + o, cap - o, _TRUNCATE, "%02X ", b[i]);
    if (o) out[o - 1] = 0; else out[0] = 0;
}

void log_mismatch(const char* name, uintptr_t addr, const uint8_t* expected, size_t len) {
    char want[200], have[200];
    hex(expected, len < 24 ? len : 24, want, sizeof(want));
    if (is_readable(addr, len)) hex((const uint8_t*)addr, len < 24 ? len : 24, have, sizeof(have));
    else strcpy_s(have, "<unreadable>");
    log_printf("patch FAIL %s @0x%08X: expected bytes [%s] found [%s]", name, (unsigned)addr, want, have);
}

}  // namespace

bool bytes_match(uintptr_t addr, const uint8_t* expected, size_t len) {
    return is_readable(addr, len) && memcmp((const void*)addr, expected, len) == 0;
}

bool detour_install(const char* name, uintptr_t target, const uint8_t* expected, size_t prologue_len, void* hook,
                    void** trampoline) {
    if (prologue_len < 5 || prologue_len > 32 || !expected || !hook) {
        log_printf("detour FAIL %s @0x%08X: invalid arguments (prologue_len=%u)", name, (unsigned)target,
                   (unsigned)prologue_len);
        return false;
    }
    if (!bytes_match(target, expected, prologue_len)) {
        log_mismatch(name, target, expected, prologue_len);
        return false;
    }
    uint8_t* tramp = alloc_trampoline(prologue_len + 5);
    if (!tramp) {
        log_printf("detour FAIL %s @0x%08X: trampoline allocation failed", name, (unsigned)target);
        return false;
    }
    memcpy(tramp, (const void*)target, prologue_len);
    tramp[prologue_len] = 0xE9;
    int32_t back = (int32_t)((target + prologue_len) - ((uintptr_t)tramp + prologue_len + 5));
    memcpy(tramp + prologue_len + 1, &back, 4);
    FlushInstructionCache(GetCurrentProcess(), tramp, prologue_len + 5);

    uint8_t patch[32];
    memset(patch, 0x90, prologue_len);  // keep a clean instruction stream behind the jump
    patch[0] = 0xE9;
    int32_t rel = (int32_t)((uintptr_t)hook - (target + 5));
    memcpy(patch + 1, &rel, 4);
    if (!write_memory(target, patch, prologue_len)) {
        log_printf("detour FAIL %s @0x%08X: VirtualProtect/write failed (err %lu)", name, (unsigned)target,
                   GetLastError());
        return false;
    }
    if (trampoline) *trampoline = tramp;
    note_ok();
    log_printf("detour ok %s @0x%08X -> %p (prologue %u bytes, trampoline %p)", name, (unsigned)target, hook,
               (unsigned)prologue_len, (void*)tramp);
    return true;
}

bool call_replace(const char* name, uintptr_t call_site, uintptr_t expected_old_target, void* new_target,
                  uintptr_t* old_target_out) {
    if (!is_readable(call_site, 5) || *(const uint8_t*)call_site != 0xE8) {
        log_printf("call-replace FAIL %s @0x%08X: not a readable E8 call", name, (unsigned)call_site);
        return false;
    }
    int32_t rel;
    memcpy(&rel, (const void*)(call_site + 1), 4);
    uintptr_t old_target = call_site + 5 + (uintptr_t)(intptr_t)rel;
    if (expected_old_target && old_target != expected_old_target) {
        log_printf("call-replace FAIL %s @0x%08X: current target 0x%08X != expected 0x%08X", name,
                   (unsigned)call_site, (unsigned)old_target, (unsigned)expected_old_target);
        return false;
    }
    int32_t nrel = (int32_t)((uintptr_t)new_target - (call_site + 5));
    if (!write_memory(call_site + 1, &nrel, 4)) {
        log_printf("call-replace FAIL %s @0x%08X: write failed (err %lu)", name, (unsigned)call_site, GetLastError());
        return false;
    }
    if (old_target_out) *old_target_out = old_target;
    note_ok();
    log_printf("call-replace ok %s @0x%08X: 0x%08X -> %p", name, (unsigned)call_site, (unsigned)old_target,
               new_target);
    return true;
}

bool patch_bytes(const char* name, uintptr_t addr, const uint8_t* expected, const uint8_t* replacement, size_t len) {
    if (!len || !expected || !replacement) {
        log_printf("patch FAIL %s @0x%08X: invalid arguments", name, (unsigned)addr);
        return false;
    }
    if (!bytes_match(addr, expected, len)) {
        log_mismatch(name, addr, expected, len);
        return false;
    }
    if (!write_memory(addr, replacement, len)) {
        log_printf("patch FAIL %s @0x%08X: write failed (err %lu)", name, (unsigned)addr, GetLastError());
        return false;
    }
    note_ok();
    log_printf("patch ok %s @0x%08X (%u bytes)", name, (unsigned)addr, (unsigned)len);
    return true;
}

bool patch_u32(const char* name, uintptr_t addr, uint32_t expected, uint32_t value) {
    return patch_bytes(name, addr, (const uint8_t*)&expected, (const uint8_t*)&value, 4);
}

int patch_count() { return (int)g_patches; }

}  // namespace rc627
