// rc627gs area "anticheat" (round 12): what other areas may ask about the TEST switch `[test] anticheat` of
// rc627.ini. 1 (default, also without the file) = every anti-cheat check works as before; 0 = test mode, the checks
// listed in h_anticheat.cpp count as passed.
#pragma once

namespace rc627 {
namespace gs {

// False only with `[test] anticheat=0`. Read once, at the first call (DllMain); the same value afterwards.
bool anticheat_on();
// For a check that lives in the DLL itself: counts one skipped check and writes
// `anticheat off: skipped <name>` for the first few of every name. `name` must be a string literal.
void anticheat_skipped(const char* name);

}  // namespace gs
}  // namespace rc627
