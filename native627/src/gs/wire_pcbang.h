// rc627gs area "pcbang" (round 11): the Win32-free part. The rules of specs-20261125\reward-chat-pcbang-talisman.md
// section 5 as plain functions, unit tested in tests\gs_tests_pcbang.cpp. Nothing here touches the server.
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace gs {

// ---- facts of the 580 GameServer (read from the bytes of the original EXE, pinned by pcbang_exe_bytes) ---------------
const uintptr_t kConnPcBang = 0x940;      // u8: "this session is a PC room" (login 0x555A3A / 0x555A94, PrCenterUserLogin
                                          //     0x556913, getter 0x551350). NOT +0x930, which is "the Center sent
                                          //     advantage flags != 0" and is also set by the old PC room charm 1003.
const uintptr_t kLoginPacketId = 0x14;    // PqUserLogin: CStringA login id (0x555968 hands &packet+14h to operator=)
const uintptr_t kSkillDefs = 0x964730;    // skill definition table; +3Ch = map<u16 skill, vector<row of 38h bytes>>
const uintptr_t kSkillDefMap = 0x3C;
const uintptr_t kSkillDefNodeValue = 0x14;  // map node: +10h key (u16), +14h vector begin, +18h vector end
const size_t kPcUserInPcBangSize = 0x1C;  // `push 1Ch / call operator new` at 0x5A9469
const uintptr_t kPcStateFlag = 20;        // u8, 1 = PC room (0x5A94E7; the 627 reader CL 0x5AFAEC tests == 1)
const uintptr_t kPcStateMinutes = 24;     // u32 minutes left (0x5A94F0)

const uint16_t kSkillICafeGold = 601, kSkillICafePremium = 602;
const uint16_t kSkillPcBang = 605;  // KR "PC room benefit" (buff_icon_pcbenefit): no 580 code knows it

const int kPcBangDefaultMinutes = 1440;  // arbitrary: the value PcUserInPcBang shows as time left
const int kPcBangMaxMinutes = 525600;    // one year

// ---- rule 5.1: who is a PC room ---------------------------------------------------------------------------------------
inline char pcb_lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }
inline bool pcb_blank(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

// `list` = "id1, id2,id3" (rc627.ini [pcbang] logins). True when `id` is one of the items: whole item, ASCII case
// ignored, blanks around an item ignored. An empty id or an empty item never matches.
inline bool pcbang_login_listed(const char* list, const char* id) {
    if (!list || !id || !*id) return false;
    const char* p = list;
    while (*p) {
        while (*p == ',' || pcb_blank(*p)) p++;
        const char* begin = p;
        while (*p && *p != ',') p++;
        const char* end = p;
        while (end > begin && pcb_blank(end[-1])) end--;
        if (end == begin) continue;
        const char* q = id;
        const char* s = begin;
        while (s < end && *q && pcb_lower(*s) == pcb_lower(*q)) { s++; q++; }
        if (s == end && !*q) return true;
    }
    return false;
}

inline uint32_t pcbang_minutes(int configured) {
    if (configured < 1 || configured > kPcBangMaxMinutes) return (uint32_t)kPcBangDefaultMinutes;
    return (uint32_t)configured;
}

// ---- P3: the synthetic entry of the "skills in use" list (0x656D14) ----------------------------------------------------
// 580: iCafe grade 1 -> 601, 2 -> 602, else nothing. 627: a PC room session without an iCafe grade gets 605, when
// the skill definitions have a row for it (the server's lookup 0x706380 ends in int 3 for an id it does not know).
inline uint16_t pcbang_using_skill(uint8_t icafe_grade, bool pcbang, bool skill_605_defined) {
    if (icafe_grade == 1) return kSkillICafeGold;
    if (icafe_grade == 2) return kSkillICafePremium;
    return (pcbang && skill_605_defined) ? kSkillPcBang : 0;
}

// ---- P2: entries the tick loop of 0x656930 must not write to the database (SetSkillUsingRemainTick) --------------------
// Synthetic entries have SkillUsingIDX -1. 601 is skipped by the instruction before the patched one. Round 14: the
// NW entries (pcbang_nw_entry below) are skipped by the same stub.
inline bool pcbang_tick_skipped(uint32_t skill) {
    return skill == kSkillICafeGold || skill == kSkillICafePremium || skill == kSkillPcBang;
}

// ---- round 14: the NW PC room state (specs-20261125\native-round14-pcbang-nw.md) --------------------------------------
const uintptr_t kConnNwPcBang = 0x10B8;      // u8: NW PC room (written by 0x5A9572 only, cleared by the constructor)
const uintptr_t kConnNwUserExp = 0x9CC;      // float 130.001: value of the effect 1005 entry (percent)
const uintptr_t kConnNwCarExp = 0x9D0;       // float 200.001: effect 1002
const uintptr_t kConnNwRain = 0x9D4;         // float 200.001: effect 1004
const uintptr_t kConnPcInventory = 0xB0C;    // u32: IDX of the inventory of type 15 (0x5A90B7: +0AF8h + 5 * 4)
const uint32_t kNwEvent = 0x2F1F0011;        // session event posted when the flag changes
const uint16_t kEffectUserExp = 1005, kEffectCarExp = 1002, kEffectRain = 1004;
const uintptr_t kUsingIdx = 0, kUsingSkill = 4, kUsingStart = 0x24;  // entry of the list at session +0EBCh (30h bytes)

// The entries 0x657590 appends for an NW PC room: SkillUsingIDX 0 and start tick 0 (a stored entry has the IDX of
// its row and the tick it was loaded at). The tick loop of 0x656930 must not hand them to SetSkillUsingRemainTick:
// the elapsed time would be the whole tick counter (negative as an int after 24.8 days: the procedure throws, which
// is a forced close), and a character that owns rows with SkillUsingIDX 0 would have them all run out and deleted.
inline bool pcbang_nw_entry(uint32_t idx, uint32_t skill, uint32_t start) {
    return idx == 0 && start == 0 && (skill == kEffectUserExp || skill == kEffectCarExp || skill == kEffectRain);
}

// Mission success 0x6703C0, as the x87 code computes the charm shares (float value, float constants 0.01 / 1.0 /
// 0.5, truncation by _ftol 0x733300):
//   +48 user experience  int(E1 * (v1005 * 0.01 - 1) + 0.5)        0x6709B8
//   +52 car experience   int(C1 * (v1002 * 0.01 - 1) + 0.5)        0x670B10
//   +56 rain             int(R1 * (v1004 - 100) * 0.01 + 0.5)      0x670BB1
// E1 / C1 / R1 = the reward after the ratios of pcbangadv.xml, iCafe, bonus event and rest (all 1.0 normally).
inline int32_t charm_share_exp(int32_t base, float value) {
    return (int32_t)((double)base * ((double)value * (double)0.01f - 1.0) + 0.5);
}
inline int32_t charm_share_rain(int32_t base, float value) {
    return (int32_t)((double)base * ((double)value - 100.0) * (double)0.01f + 0.5);
}
// What an NW PC room session is paid for a reward that a plain session gets as `base` (no charm, no popping charm).
inline int32_t nw_user_exp(int32_t base) { return base + charm_share_exp(base, 130.001f); }
inline int32_t nw_car_exp(int32_t base) { return base + charm_share_exp(base, 200.001f); }
inline int32_t nw_rain(int32_t base) { return base + charm_share_rain(base, 200.001f); }

// ---- P5 / P6: MrSuccess +69 "the popping charm has no effect" ----------------------------------------------------------
// 0x6703C0 writes the byte three times: at the start, when the popping charm (skill 1006) is in use, and when the
// experience charm share (+48) or the car experience charm share (+52) is not 0 (always cleared there).
//   580:  start 1, popping -> 0   => 1 exactly when NOTHING is in use: the client prints the line for everybody
//   627:  start 0, popping -> 1   => 1 exactly when the popping charm is in use and both shares are 0
// The shares already contain the popping charm's own part when the session has an experience charm, a PC room or
// an iCafe grade (0x670C46..0x670D00), so "popping charm in a PC room" does not print the line either, as the
// client's own rule for using the item (CL 0xBA711B).
inline uint8_t popping_notice_580(bool popping, int32_t exp_share, int32_t car_share) {
    uint8_t flag = 1;
    if (popping) flag = 0;
    if (exp_share != 0) flag = 0;
    if (car_share != 0) flag = 0;
    return flag;
}
inline uint8_t popping_notice_627(bool popping, int32_t exp_share, int32_t car_share) {
    uint8_t flag = 0;
    if (popping) flag = 1;
    if (exp_share != 0) flag = 0;
    if (car_share != 0) flag = 0;
    return flag;
}

}  // namespace gs
}  // namespace rc627
