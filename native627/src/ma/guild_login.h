// rc627ma: guild state right after the messenger login (round 18). Win32 independent: tests\ta_tests.cpp includes it.
//
// 580 MessengerAgent session (ClientTcpCommunicator) fields used here, read from the original EXE:
//   +0x908 u8   "logged in": 0 until the PrCenterUserEnterRace job succeeds (set at 0x4757BC). While it is 0 the
//               receive gate 0x474D30 releases every packet except PqLoginAgent without an answer (0x474D3C..0x474D75)
//   +0x914 u32  character id (what PqNotifyConnect 0x47ED50 looks the guild up with)
//   +0x918 u32  guild id, filled by 0x47ED50 from GetCharacterID2GuildIDX
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace ma {

const size_t kSessionLoggedIn = 0x908, kSessionCharacter = 0x914, kSessionGuild = 0x918;

// The login job handler made this session logged in during this very call: the one moment the guild state is pushed.
// Not on a failed login (stays 0) and not when the job result arrives for a session that already was logged in.
inline bool login_notify_due(uint8_t logged_in_before, uint8_t logged_in_after) {
    return logged_in_before == 0 && logged_in_after != 0;
}

}  // namespace ma
}  // namespace rc627
