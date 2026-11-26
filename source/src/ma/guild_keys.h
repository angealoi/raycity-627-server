// rc627ma: the two content keys the 580 MessengerAgent reads (round 20). Win32 independent: tests\ta_tests.cpp
// includes it.
//
// The MessengerAgent reads its content map (filled by CenterServer's PcUpdateContentsSetting) through one reader,
// 0x473F50, at nine call sites, and only ever asks for these two keys (strings at 0x6E8030 and 0x6E8E94):
//   hasNewGuild2010  guild skills, guild points, the guild state pushed at PqNotifyConnect, PqUseSkill ...
//   hasNewGuild2011  the guild oil skill (GetGuildOilSkill at the guild load, 0x491B80)
// A 627 server always has both on (GetContentRelease 'KR' returns both as 'true'); see h_guild_keys.cpp for why the
// map cannot be relied on at the moment the guild cache is filled.
#pragma once
#include <cwchar>

namespace rc627 {
namespace ma {

const wchar_t* const kKeyGuild2010 = L"hasNewGuild2010";
const wchar_t* const kKeyGuild2011 = L"hasNewGuild2011";

// 0 = not a forced key, 1 = hasNewGuild2010, 2 = hasNewGuild2011. Exact match, as the server's map compares
// (wcscmp at 0x471D00); a null key is not forced.
inline int forced_content_key(const wchar_t* key) {
    if (!key) return 0;
    if (!wcscmp(key, kKeyGuild2010)) return 1;
    if (!wcscmp(key, kKeyGuild2011)) return 2;
    return 0;
}

}  // namespace ma
}  // namespace rc627
