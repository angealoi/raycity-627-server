// rc627 common: "skip site" thunks for the test switch `[test] anticheat=0` (rc627gs area "anticheat", rc627ra
// h_anticheat.cpp). Header only and free of Win32, so the encoders are unit tested (tests\gs_tests_anticheat.cpp).
//
// A skip site is the first instruction of the block a 580 server runs AFTER one of its anti-cheat checks decided
// "suspect" (the block that logs, closes the connection, fails the mission or drops the request), together with the
// address the same check jumps to when it is satisfied. With the switch off the first bytes of that block become
// `jmp thunk`, and the thunk is
//
//     pushad / pushfd / push <index> / call note / add esp,4 / popfd / popad / jmp <pass address>
//
// so the server goes on exactly as if the check had passed, and `note(index)` (cdecl, one argument) can count and
// log the skip. Every register and the flags are kept: the pass address is reached with the state the block was
// entered with, which is the state of the check's last conditional jump. (The 580 servers are unoptimised builds:
// each statement reloads what it needs from the frame, and all listed sites are entered with an empty x87 stack.)
// With the switch on nothing is written: the sites are only compared with their expected bytes.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace rc627 {
namespace skipsite {

const size_t kThunkSize = 22;
const size_t kMaxPatch = 16;

// Writes the thunk that will live at address `at`. `out` has room for kThunkSize bytes.
inline void build_thunk(uint8_t* out, uintptr_t at, uint32_t index, uintptr_t note, uintptr_t pass) {
    size_t o = 0;
    out[o++] = 0x60;  // pushad
    out[o++] = 0x9C;  // pushfd
    out[o++] = 0x68;  // push imm32
    memcpy(out + o, &index, 4);
    o += 4;
    out[o++] = 0xE8;  // call note
    const int32_t rel_note = (int32_t)(note - (at + o + 4));
    memcpy(out + o, &rel_note, 4);
    o += 4;
    out[o++] = 0x83;  // add esp, 4
    out[o++] = 0xC4;
    out[o++] = 0x04;
    out[o++] = 0x9D;  // popfd
    out[o++] = 0x61;  // popad
    out[o++] = 0xE9;  // jmp pass
    const int32_t rel_pass = (int32_t)(pass - (at + o + 4));
    memcpy(out + o, &rel_pass, 4);
    o += 4;
}

// The bytes that replace the first `len` bytes (5..kMaxPatch, whole instructions) of the block at `site`:
// `jmp thunk`, then nop. False when `len` is out of range.
inline bool build_jump(uint8_t* out, size_t len, uintptr_t site, uintptr_t thunk) {
    if (len < 5 || len > kMaxPatch) return false;
    memset(out, 0x90, len);
    out[0] = 0xE9;
    const int32_t rel = (int32_t)(thunk - (site + 5));
    memcpy(out + 1, &rel, 4);
    return true;
}

// Reads a thunk back (tests): false when the bytes are not a thunk built for address `at`.
inline bool parse_thunk(const uint8_t* code, uintptr_t at, uint32_t* index, uintptr_t* note, uintptr_t* pass) {
    static const uint8_t kMid[5] = {0x83, 0xC4, 0x04, 0x9D, 0x61};
    if (code[0] != 0x60 || code[1] != 0x9C || code[2] != 0x68 || code[7] != 0xE8 || memcmp(code + 12, kMid, 5) != 0 ||
        code[17] != 0xE9)
        return false;
    int32_t rel;
    memcpy(index, code + 3, 4);
    memcpy(&rel, code + 8, 4);
    *note = at + 12 + (uintptr_t)(intptr_t)rel;
    memcpy(&rel, code + 18, 4);
    *pass = at + 22 + (uintptr_t)(intptr_t)rel;
    return true;
}

// How often a skip is written to the log: the first kLoggedSkips of every site, then every kLogEvery-th.
const uint32_t kLoggedSkips = 5;
const uint32_t kLogEvery = 1000;
inline bool should_log(uint32_t count) { return count <= kLoggedSkips || count % kLogEvery == 0; }

}  // namespace skipsite
}  // namespace rc627
