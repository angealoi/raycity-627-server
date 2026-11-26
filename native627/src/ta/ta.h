// rc627ta: shared declarations of the TrafficAgent module.
#pragma once
#include "agent.h"
#include "hook_table_ta.h"

namespace rc627 {
namespace ta {

// Development switches ([features] in rc627.ini next to TrafficAgent.exe). They exist to isolate a problem; a
// deployment runs with all of them on (no rc627.ini).
struct Features {
    bool npc = true;              // C17: PcAddNpc entry 6 bytes
    bool destination = true;      // D06: DestinationItem +u16 (written to and read from game clients)
    bool file_write_trap = true;  // I08: Win32FileHandle::Write int3 x2 -> nop
    bool system_time = true;      // I04: SetSystemTime calls removed
    bool decode_guard = true;     // G07, G08: bounds of the OcParamCar / OcParamMovCar readers
    bool recv_resume = true;      // a game client keeps receiving after a "length mismatch" (as rc627gs "recv")
    bool all_on() const {
        return npc && destination && file_write_trap && system_time && decode_guard && recv_resume;
    }
};

bool install_npc(const Features& f);    // h_npc.cpp
bool install_guard(const Features& f);  // h_guard.cpp

}  // namespace ta
}  // namespace rc627
