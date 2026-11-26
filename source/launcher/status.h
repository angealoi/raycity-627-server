// rc627server launcher - module table and state decisions. No <windows.h>: unit tested.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "config.h"

namespace rc {

struct ModuleDef {
    const char* key;        // CS GS AA CA MA RA TA (the keys of server-binaries.csv)
    const char* name;
    const char* dir;        // below the server root
    const char* exe;
    const char* dll;        // native module the patched EXE imports
    int dll_need;           // 2: an EXE without the import is an error, 1: warning, 0: nothing
    const char* dll_log;    // log\<this> next to the EXE (UTF-8, written by the DLL)
};

// Start order: CenterServer first, then the six in the order of probe-with-db.py.
const std::vector<ModuleDef>& modules();

// Ports a module must be listening on to count as ready (center = <host port>, center + 1 = agents' port).
std::vector<int> ready_ports(const std::string& key, int center_port, const ServerPorts& ports);
// Port of the CenterServer a module's config.xml must point to (GS: center, the agents: center + 1; CS: 0).
int expected_center_port(const std::string& key, int center_port);

enum class ExitKind { Clean, PatchFailed, DllMissing, Crash, Killed, Other };
ExitKind classify_exit(uint32_t code);
std::string describe_exit(uint32_t code);  // Korean, with the code in hex

enum class ModState { NotStarted, Starting, Ready, Exited };
// need empty -> ready as soon as the process is alive.
ModState module_state(bool started, bool alive, const std::vector<int>& need, const std::vector<int>& listening);
const char* state_text(ModState s);  // Korean

enum class Action { Stop, Restart };
// What to do when a server process ended by itself. A failure that repeats by construction (DLL patch refused,
// DLL missing) is never restarted.
Action decide_on_exit(const std::string& policy, uint32_t exit_code, int restarts_done, int restart_max);

// Bytes 4..7 of GameServer's first packet as probe-with-db.py checks them (hex[8:16] == "0b051a22").
bool is_gs_first_packet(const unsigned char* data, size_t size);

// Lower-case hex MD5 input check for --account: printable ASCII without spaces, 1..64 characters.
bool valid_password(const std::string& s);
// Account name: 1..32 of letters, digits, _ . - @
bool valid_account_name(const std::string& s);

}  // namespace rc
