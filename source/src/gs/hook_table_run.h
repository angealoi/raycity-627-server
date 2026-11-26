// rc627gs hook table, area "run" (h_run.cpp): the three RUN event packets whose 627 body is longer.
// Conventions were read from the original bytes: see tests\gs_tests_run.cpp (run_exe_bytes).
#pragma once
#include "hook_table.h"

namespace rc627 {
namespace gs {

// body writers, thiscall(ecx=packet, serializer) retn 4; each is slot 2 of exactly one vtable, no direct caller
// PcRUNApplyCount::write (vtable 0x8DC664), ret 4 at 0x45C768. Displaced: push ebp / mov ebp,esp / sub esp,14h
RC627_HOOK(kRunApplyCountWrite, 0x45C6D0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x14)
// PcRUNPrepare::write (vtable 0x8DC450), ret 4 at 0x45BCA5. Displaced: push ebp / mov ebp,esp / sub esp,40h
RC627_HOOK(kRunPrepareWrite, 0x45BB60, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x40)
// PcRUNResult::write (vtable 0x8DC594), ret 4 at 0x45C224. Displaced: push ebp / mov ebp,esp / sub esp,44h
RC627_HOOK(kRunResultWrite, 0x45C1A0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x44)

// ---- night RUN (feature 12) -----------------------------------------------------------------------------------------
// RUN start 0x6EC980 (thiscall, ecx = RUN manager, kept at [ebp-0A6Ch]; manager +480 = run id, written to
// PcRUNApplyCount +20 and handed to the game 0x4CB610 -> PcRUNPrepare +68). It reads the <EventName> child of the
// setting node with `call 0x7366C0` at 0x6ED958: replaced by a stub that also tells the DLL the name and the manager.
RC627_EXPECT(kRunManagerFrame, 0x6EC989, 0x89, 0x8D, 0x94, 0xF5, 0xFF, 0xFF)
RC627_EXPECT(kRunEventNameCall, 0x6ED958, 0xE8, 0x63, 0x8D, 0x04, 0x00)
// XML child text, thiscall(ecx = node, wide string* out, wide string* name) retn 8 (ret at 0x7367FF); returns `out`
RC627_EXPECT(kXmlChildText, 0x7366C0, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x64, 0x89, 0x4D, 0xB0)
// round: players that missed a destination's time limit are put out, thiscall(ecx = round), no stack argument, plain
// ret (0x4CF6DA); one caller (0x4CEDD0 in the round update 0x4CE760). Displaced: push ebp / mov ebp,esp / sub esp,94h
RC627_HOOK(kRunRoundTimeouts, 0x4CF470, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x94, 0x00, 0x00, 0x00)
// round: a player passed a destination, thiscall(ecx = round, character id, i16 state, destination number 1..n, key)
// retn 10h (0x4CFC55) -> 0 ok, 1 refused, 2 unknown player, 3 out
RC627_EXPECT(kRunRoundDestPass, 0x4CF6E0, 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xF8, 0x00, 0x00, 0x00)
// the round's clock: `call [0x96D350]` / `mov ecx,[ebp-0ECh]` / `sub eax,[ecx+98h]` in 0x4CF6E0 (ms since the start)
RC627_EXPECT(kRunRoundClock, 0x4CFA8A, 0xFF, 0x15, 0x50, 0xD3, 0x96, 0x00, 0x8B, 0x8D, 0x14, 0xFF, 0xFF, 0xFF, 0x2B, 0x81, 0x98, 0x00, 0x00, 0x00)

}  // namespace gs
}  // namespace rc627
