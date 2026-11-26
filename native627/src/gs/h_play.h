// rc627gs area "play": what the areas bonus and questauto (same author) use from it.
//
// "Character entered": the stand-in for [GS.hook.select] (native-module-interface.md section 2; the exact place after
// PqSelectCharacter was never determined, F-NM-4). It is the mechanism the 0.2.x play event code ran live: the
// server writes the field entry packet (0x440E30, vtable 0x8D699C) for a connection with a selected character, and
// the next packet that connection's receive thread hands to ClientTcpCommunicator::onPacket (0x552830) triggers the
// callbacks, before that packet is processed. Once per (connection, character).
// "Tick": the same hook, for every later packet of that connection, at most once a second. A connected 627 client
// sends packets all the time (position, keep-alive), so this is a per-connection timer that runs on the
// connection's own receive thread, where sending and the server's helpers ([GS.money] etc.) may be used.
// Both need the development switch play_event (default on).
#pragma once
#include <cstdint>

namespace rc627 {
namespace gs {

// Register from install_<area>() only (DllMain).
void at_character_enter(void (*fn)(void* conn, uint32_t character));
void at_character_tick(void (*fn)(void* conn, uint32_t character, uint64_t now_ms));

// Client connection that is logged in with a selected character: its CharacterID, else 0.
uint32_t selected_character(void* conn);
// Level of the selected character (CharacterInfo +40, u16; CharacterInfo = first dword of connection +0xAE0), 0 when
// there is none.
uint32_t character_level(void* conn);

}  // namespace gs
}  // namespace rc627
