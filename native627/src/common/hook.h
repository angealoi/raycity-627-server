// rc627 common: in-process patch helpers for the 580 server EXEs (32-bit, ImageBase 0x400000).
//
// Every helper reports failure through its return value and writes the reason to the rc627 log. None of them
// modifies memory unless every precondition (readable, expected bytes present) holds. DllMain callers must treat
// a false return of a *required* patch as fatal (see bootstrap.h: fatal()).
//
// Detours are 5-byte "E9 rel32" jumps. The caller names how many prologue bytes (>= 5) are overwritten; those
// bytes must consist of whole, position-independent instructions (e.g. "55 8B EC" followed by non-relative
// instructions). The helper cannot decode instructions, so that remains the caller's responsibility; the expected
// bytes check guarantees at least that the target is the code the address was taken from.
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {

// True if [addr, addr+len) is committed, readable memory and equals expected.
bool bytes_match(uintptr_t addr, const uint8_t* expected, size_t len);

// Detours `target` to `hook`. On success *trampoline (if non-null) receives a callable stub that runs the
// displaced prologue and continues at target+prologue_len, i.e. the original function.
// Fails (nothing written) if prologue_len < 5 or > 32, memory unreadable, or bytes differ from `expected`.
bool detour_install(const char* name, uintptr_t target, const uint8_t* expected, size_t prologue_len, void* hook,
                    void** trampoline);

// Replaces the target of a "call rel32" (E8) at call_site. Fails unless byte 0 is E8 and, when
// expected_old_target != 0, the current target equals it. *old_target_out receives the previous target.
bool call_replace(const char* name, uintptr_t call_site, uintptr_t expected_old_target, void* new_target,
                  uintptr_t* old_target_out);

// Data patches (vtable slots, byte patterns). Fail unless the current bytes equal `expected`.
bool patch_bytes(const char* name, uintptr_t addr, const uint8_t* expected, const uint8_t* replacement, size_t len);
bool patch_u32(const char* name, uintptr_t addr, uint32_t expected, uint32_t value);

// Number of successful modifications made through this library (detours + call replacements + data patches).
int patch_count();

}  // namespace rc627
