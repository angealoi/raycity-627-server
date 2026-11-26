// rc627gs: declarations shared by the area modules of the GameServer DLL (server facts, connection context,
// development switches, helpers). An area module is one h_<area>.cpp with its own hook_table_<area>.h, its own
// switches and one entry point `bool install_<area>()`; see "Adding an area" in native627\README.md.
// This header holds nothing that belongs to a single area: do not add per-area declarations here.
#pragma once
#include <windows.h>

#include <cstdint>

#include "../common/hook.h"
#include "hook_table.h"

namespace rc627 {
namespace gs {

// ---- server facts (580 GameServer.exe) --------------------------------------------------------------------------
const uintptr_t kClientConnVtbl = 0x8EA9A4;  // ClientTcpCommunicator (set by its constructor 0x54F480, reset in 0x550670)
const uintptr_t kBytePacketVtbl = 0x8DAB3C;
const uintptr_t kChannelListVtbl = 0x8D72A4;  // PrGetServerList
const uintptr_t kAddNpcVtbl = 0x8D6AB4;       // PcAddNpc
const uintptr_t kFieldEnterVtbl = 0x8D699C;
const uintptr_t kRemoveJewelVtbl = 0x8DB194;  // PrRemoveJewelItem

// ClientTcpCommunicator field offsets (login627-server.js / play-event627-server.js / time-change627-server.js)
const uintptr_t kConnState = 28;       // u32, 1 = in game session
const uintptr_t kConnAccount = 0xA60;  // u32
const uintptr_t kConnNetworkId = 0xA6C;  // u32, 0 until the login completed
const uintptr_t kConnCharacter = 0xAA4;  // u32
const uintptr_t kConnNoCharacter = 4012;  // u8, 0 = a character is selected
const uintptr_t kLuckyRainActive = 0x96BF48 + 288;  // u8

// opcodes of the 627 KR client
const uint32_t kOpTimeChange = 0x40FE06EB;
const uint32_t kOpResetSocket = 0x2367052E;          // PrResetSocket: what 627 calls PrRemoveJewelItem
const uint32_t kOp580RemoveJewel = 0x3BB906B6;

// ---- development switches (common.cpp) ---------------------------------------------------------------------------
// `[features] <name>=0|1` in rc627.ini. A switch exists only to take one piece out while a problem is isolated (or
// while the same piece runs in the Frida adapter); it is not configuration: the shipped server runs with every
// switch at its default and without an rc627.ini entry for it. Every area asks for its own switches by name from
// its install_<area>(); the same name always yields the same value. `default_on=false` is reserved for pieces whose
// behaviour for 627 is not confirmed yet.
bool dev_switch(const wchar_t* name, bool default_on = true);
// One log line with every switch asked for so far, and a WARNING line when a default-on switch is off.
void log_dev_switches();

// ---- connection context (ctx.cpp) ---------------------------------------------------------------------------------
void* in_conn();   // connection whose receive loop (0x761AE0) the calling thread is inside, or null
void* out_conn();  // connection whose send loop (0x7626A0) the calling thread is inside, or null
inline bool is_client(void* conn) { return conn && *(uintptr_t*)conn == kClientConnVtbl; }
// `fn(connection)` runs before the server's session end (0x551930) and before the connection destructor (0x550670),
// so it can be called twice for one connection: drop per-connection state, do nothing else. Register from
// install_<area>() only (DllMain, single thread).
void at_session_end(void (*fn)(void* conn));

// ---- helpers shared by the modules ----------------------------------------------------------------------------------
bool expect(const Site& s);  // bytes at the site equal the table; logs the mismatch
template <class T>
inline bool detour(const Site& s, T* hook, T** original) {
    return rc627::detour_install(s.name, s.addr, s.bytes, s.len, (void*)hook, (void**)original);
}
// Game time phase 1..4 (day, sunset, night, sunrise) from the system clock in server local time and the cycle
// (default: codec::kDefaultCycleSeconds, optional `[time] cycle=` in rc627.ini).
int current_phase();
bool load_time_config();  // false (after logging) on an invalid `[time] cycle`

}  // namespace gs
}  // namespace rc627
