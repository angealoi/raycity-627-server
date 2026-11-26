// rc627gs hook table, area "recv" (h_recv.cpp): the "length mismatch" branch of the transport receive loop 0x761AE0.
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// Tail of the mismatch branch (after the log line, the stream destructor and the archive clean-up), up to and
// including its `jmp 0x7622C8` (function end):
//   762122 cmp [ebp-4],0 / 762126 jz 76213C / 762128 mov eax,[ebp-4] / mov [ebp-134h],eax / mov ecx,[ebp-134h] /
//   762137 call 0x401CE0 / 76213C jmp 0x7622C8
// The only branch into 0x762122..0x762140 is the jz at 0x762126 itself; 0x762141 (target of the je at 0x761FFB, the
// success path) is not touched. The first 6 bytes are replaced by `jmp stub / nop`.
RC627_EXPECT(kRecvMismatchTail, 0x762122, 0x83, 0x7D, 0xFC, 0x00, 0x74, 0x14, 0x8B, 0x45, 0xFC, 0x89, 0x85, 0xCC, 0xFE, 0xFF, 0xFF, 0x8B, 0x8D, 0xCC, 0xFE, 0xFF, 0xFF, 0xE8, 0xA4, 0xFB, 0xC9, 0xFF, 0xE9, 0x87, 0x01, 0x00, 0x00)
// End of the success path, where the stub continues: mov ecx,[ebp-184h] / call 0x762370 (arm the next header
// receive) / cmp [ebp-4],0 / jz 0x7622C8 (release of the packet is skipped when [ebp-4] is 0)
RC627_EXPECT(kRecvRearm, 0x7622A3, 0x8B, 0x8D, 0x7C, 0xFE, 0xFF, 0xFF, 0xE8, 0xC2, 0x00, 0x00, 0x00, 0x83, 0x7D, 0xFC, 0x00, 0x74, 0x14)
// What the success path does with a body buffer over 0x400 bytes (connection +0x8DC), which the mismatch branch
// forgets: cmp [eax+8DCh],0 / jz / ... / push / call 0x733162 / add esp,4 / ... / mov [ecx+8DCh],0
RC627_EXPECT(kRecvBigBufferFree, 0x7621FA, 0x83, 0xB8, 0xDC, 0x08, 0x00, 0x00, 0x00, 0x74, 0x2B)
// thunk `jmp [0x8D2264]` (MSVCR80 operator delete[]) called there, cdecl(pointer)
RC627_EXPECT(kDeleteArray, 0x733162, 0xFF, 0x25, 0x64, 0x22, 0x8D, 0x00)

}  // namespace gs
}  // namespace rc627
