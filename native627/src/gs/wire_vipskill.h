// rc627gs area "vipskill" (round 16): the rules of h_vipskill.cpp that can be tested without the server
// (tests\gs_tests_vipskill.cpp). Win32-free.
#pragma once
#include <cstdint>

namespace rc627 {
namespace gs {

// ---- V1 / V2: the VIP cards (items 20071 / 20072, charm skills 603 "VIP Card(1Day)" / 604 "VIP Card(7Day)") -------------
const uint32_t kSkillVipCard1 = 603;
const uint32_t kSkillVipCard7 = 604;
inline bool is_vip_card_skill(uint32_t skill) { return skill == kSkillVipCard1 || skill == kSkillVipCard7; }

// The 580 limit of PqUseCharmItem: remaining time of the entry in use + duration of the charm, in ms (100 hours).
const uint32_t kCharmLimitMs = 360000000u;  // 15752A00h, the immediate at 0x657CF7
// ARBITRARY VALUE (the 627 server's limit for the VIP cards is not known): 14 days. Both instance rows of the KR
// definitions last 604800 s (7 days), which is already above the 580 limit; 14 days lets one card be stacked once on
// a running one and refuses the third. Fits a u32 of ms (49.7 days) and a positive i32 (24.8 days).
const uint32_t kVipCardLimitMs = 14u * 24u * 3600u * 1000u;  // 1209600000 = 48190800h

inline uint32_t charm_limit_ms(uint32_t skill) { return is_vip_card_skill(skill) ? kVipCardLimitMs : kCharmLimitMs; }
// What replaces `cmp dword [ebp-10h],15752A00h / jbe`: the low dword of the total (the high dword was tested before).
inline bool charm_within_limit(uint32_t skill, uint32_t total_ms) { return total_ms <= charm_limit_ms(skill); }

// The class of 0x4A8EF0 for the VIP cards. ARBITRARY: 1, the class of the charm skills 1001..1303 ("can be used again
// while in use, can be cancelled with PqUnuseSkill"). 580 has no class for 603 / 604 (int 3).
const uint32_t kVipCardSkillClass = 1;

// ---- V3: one pending timer 10000 per session ---------------------------------------------------------------------------------
const uint32_t kSkillTimerEvent = 10000;  // 2710h
// A pending timer that is due at most this much later than the one being asked for is good enough: the two times are
// the same expiry read at two moments (the refresh reads the clock before its database calls).
const uint32_t kSkillTimerSlackMs = 1000;
// A timer event that arrives at most this much before the noted time is taken for the noted timer itself.
const uint32_t kSkillTimerFireMarginMs = 2000;

// What the DLL knows about the timers 10000 of one session: the earliest one it armed that has not come back.
// All times are ticks of the server clock (u32 ms, wraps): compared by signed difference.
struct SkillTimerNote {
    bool pending;
    uint32_t due;
};

// A note whose time has passed is not trusted: the event may have been dropped (the handler 0x566870 does nothing
// when the session state is not 1) and then nothing would arm the timer again.
inline bool skill_timer_pending(const SkillTimerNote& n, uint32_t now) {
    return n.pending && (int32_t)(n.due - now) > 0;
}
// The refresh asks for a timer in `delay` ms. True = leave it out, the pending one comes early enough.
inline bool skill_timer_skip(const SkillTimerNote& n, uint32_t now, uint32_t delay) {
    if (!skill_timer_pending(n, now)) return false;
    return (int32_t)(n.due - (now + delay)) <= (int32_t)kSkillTimerSlackMs;
}
// The server armed a timer (0x7657F0 answered 1). The note keeps the earliest pending time.
inline void skill_timer_armed(SkillTimerNote* n, uint32_t now, uint32_t delay) {
    const uint32_t due = now + delay;
    if (skill_timer_pending(*n, now) && (int32_t)(n->due - due) <= 0) return;
    n->pending = true;
    n->due = due;
}
// The session event 10000 arrived (before the refresh it calls runs). An event that comes long before the noted time
// belongs to another, older timer of the session: the note stays.
inline void skill_timer_fired(SkillTimerNote* n, uint32_t now) {
    if (n->pending && (int32_t)(n->due - now) <= (int32_t)kSkillTimerFireMarginMs) n->pending = false;
}

}  // namespace gs
}  // namespace rc627
