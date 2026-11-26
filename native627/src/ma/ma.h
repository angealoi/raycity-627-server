// rc627ma: shared declarations of the MessengerAgent module.
#pragma once
#include "../ta/agent.h"
#include "hook_table_ma.h"

namespace rc627 {
namespace ma {

// Development switches ([features] in rc627.ini next to MessengerAgent.exe); a deployment has no rc627.ini.
// The PqCheatCode block (I10) has no switch on purpose.
struct Features {
    bool destination = true;      // D06: DestinationItem +u16
    bool file_write_trap = true;  // I08: Win32FileHandle::Write int3 x2 -> nop
    bool system_time = true;      // I05: SetSystemTime calls removed
    bool recv_resume = true;      // a game client keeps receiving after a "length mismatch" (as rc627gs "recv")
    bool guild_login_notify = true;  // round 18: PqNotifyConnect's handler runs once after every messenger login
    bool guild_keys_forced = true;   // round 20: hasNewGuild2010 / hasNewGuild2011 always read as true
    bool content_setting_log = true; // round 20: every PcUpdateContentsSetting from the Center is logged (log only)
    bool skill_result_remap = true;  // round 21: PrImproveSkill result in 627 numbers (580 6..9 -> 7..10)
    bool all_on() const {
        return destination && file_write_trap && system_time && recv_resume && guild_login_notify &&
               guild_keys_forced && content_setting_log && skill_result_remap;
    }
};

bool install_cheat_block();  // h_cheat.cpp
bool install_guild_login();  // h_guild_login.cpp
bool install_guild_keys(bool forced, bool content_log);  // h_guild_keys.cpp
bool install_skill_result();  // h_skill_result.cpp

}  // namespace ma
}  // namespace rc627
