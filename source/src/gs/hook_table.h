// rc627gs: the Site type and the two macros that the per-area tables hook_table_<area>.h are written with.
// The addresses themselves live in those files, one per area, so that people working on different areas do not
// edit the same file. Every address is in the 580 GameServer.exe (ImageBase 0x400000) and comes with the bytes
// expected there: the DLL compares them with the loaded image before it patches anything, and
// tools\check_hooks.py parses the RC627_HOOK / RC627_EXPECT lines of ALL src\gs\hook_table*.h files and compares the
// bytes with patched\GameServer.exe.
//
//   RC627_HOOK(id, address, bytes...)    5+ byte detour: `bytes` is the displaced prologue (whole instructions,
//                                        position independent; check_hooks decodes them when capstone is present)
//   RC627_EXPECT(id, address, bytes...)  code/data that is called or patched in place (call_replace, vtable slot,
//                                        functions of the server that the DLL calls): only checked, not detoured
//
// Rules: one macro per line (the checker is line based). An id is defined in exactly one table (a site that two
// areas need goes to hook_table_core.h). Calling conventions are read from the disassembly (retn N / use of ecx),
// not copied from the JS prototypes. An RC627_EXPECT of exactly `E8 rel32` must call an address that is itself a
// site of some table (check_hooks enforces it), so the target of a replaced call is always byte-checked too.
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace gs {

struct Site {
    const char* name;
    uintptr_t addr;
    size_t len;
    const uint8_t* bytes;
};

#define RC627_HOOK(id, address, ...)                                \
    static const uint8_t id##_bytes[] = {__VA_ARGS__};              \
    static const Site id = {#id, (uintptr_t)(address), sizeof(id##_bytes), id##_bytes};
#define RC627_EXPECT(id, address, ...) RC627_HOOK(id, address, __VA_ARGS__)

}  // namespace gs
}  // namespace rc627
