// rc627ra: match reward choice (patch list E13, feature 04). 627 only; the 580 RaceAgent has neither class.
//
// Client side (627 KR, read in IDA): in a match (UI mode 5) the result state machine opens the Lua window
// ChooseMatchRewardDlg when a PcRaceChooseMatchReward arrived (0xC0B4B8 case 10), and the window sends
// PqRaceChooseMatchReward{u8 slot} on the race connection (0xC0808A). No reply packet was found.
//
// Server side - everything below "who gets what" is an ARBITRARY rule of this project (codec\race_rules.h):
//   - endRaceGame (0x4426B0) of a match room (room+332 != 0): after the 580 match code filled the entries' rain /
//     experience (0x496E20: +56, +68, +72) each racer who did not retire is sent four slots {kind, multiplier x10, 0}.
//     Hooked where endRaceGame starts waiting (h_result.cpp: 0x442C68 for rooms without cards, 0x442D2F with cards);
//     the room's timer 6204 then runs for kMatchChoiceWaitMs and finalizes every member (0x443DE0), as it does for
//     the 580 reward cards.
//   - PqRaceChooseMatchReward (GameRace handler table): the slot is remembered; when every offered racer has chosen
//     the timer is cancelled and the members are finalized at once.
//   - 0x4438A0 (finalize one member: multipliers, DB, PcNotifyRaceResult to the GameServer) is detoured: the chosen
//     slot (slot 0 when nothing was chosen) multiplies the entry's values first, so the 580 code stores and
//     propagates the result.
#include <new>

#include "../common/log.h"
#include "packets.h"
#include "ra.h"
#include "reg.h"
#include "room.h"

namespace rc627 {
namespace ra {
namespace {

namespace race = codec::race;

bool g_enabled = false;
CRITICAL_SECTION g_lock;
race::MatchChoiceBook* g_book = nullptr;
uint32_t g_random_state = 0;

struct Lock {
    Lock() { EnterCriticalSection(&g_lock); }
    ~Lock() { LeaveCriticalSection(&g_lock); }
};

uint32_t random_u32(void*) {  // xorshift32; only called under the lock
    uint32_t x = g_random_state;
    if (x == 0) {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        x = (uint32_t)t.LowPart ^ GetTickCount() ^ 0x9E3779B9u;
        if (x == 0) x = 1;
    }
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_random_state = x;
    return x;
}

void* __cdecl make_offer();
void* __cdecl make_request();
reg::Class g_offer = {"PcRaceChooseMatchReward", pkt::kChooseMatchRewardOpcode, pkt::kChooseMatchRewardSize,
                      reg::read_nothing, pkt::write_choose_match_reward, make_offer, nullptr};
reg::Class g_request = {"PqRaceChooseMatchReward", pkt::kChooseMatchRewardRequestOpcode,
                        pkt::kChooseMatchRewardRequestSize, pkt::read_choose_match_reward_request,
                        pkt::write_choose_match_reward_request, make_request, nullptr};
void* __cdecl make_offer() { return reg::create(g_offer); }
void* __cdecl make_request() { return reg::create(g_request); }

// GameRace room handler: thiscall(room, session, packet) ret 8; releases the packet.
int __fastcall on_choose(void* room, void*, void* session, void* packet) {
    const uint32_t character = at<uint32_t>(session, kSessionCharacter);
    const uint8_t slot = pkt::field<uint8_t>(packet, 20);
    reg::release(packet);
    race::MatchChoiceBook::Chosen chosen;
    {
        Lock lock;
        chosen = g_book->choose(room, character, slot);
    }
    log_printf("match_reward: character %u chose slot %u (%s%s)", (unsigned)character, (unsigned)slot,
               chosen.accepted ? "accepted" : "ignored", chosen.all_chosen ? ", everyone has chosen" : "");
    if (chosen.all_chosen) {
        reg::timer_kill(room, reg::kTimerChoice);
        reg::finalize_all(room);
    }
    return 0;
}

typedef int(__fastcall* FinalizeMemberFn)(void* room, void* edx, uint32_t index, uint32_t card);
FinalizeMemberFn g_finalize_member = nullptr;  // 0x4438A0

int __fastcall hook_finalize_member(void* room, void*, uint32_t index, uint32_t card) {
    const size_t i = index & 0xFF;
    if (i < entry_count(room)) {
        uint8_t* entry = entry_at(room, i);
        const uint32_t character = at<uint32_t>(entry, 4);
        race::MatchSlot slot;
        uint8_t picked = 0;
        bool apply;
        {
            Lock lock;
            if (!is_match_room(room)) {
                g_book->forget(room);  // a room object reused for a normal race
                apply = false;
            } else {
                apply = g_book->take(room, character, &slot, &picked);
            }
        }
        if (apply) {
            const uint32_t rain = at<uint32_t>(entry, 56), exp = at<uint32_t>(entry, 68), car = at<uint32_t>(entry, 72);
            race::apply_match_slot(slot, at<uint32_t>(entry, 56), at<uint32_t>(entry, 68), at<uint32_t>(entry, 72));
            log_printf("match_reward: character %u slot %u kind %u x%u.%u: rain %u -> %u, exp %u -> %u, car exp %u -> %u",
                       (unsigned)character, (unsigned)picked, (unsigned)slot.kind, (unsigned)(slot.mult10 / 10),
                       (unsigned)(slot.mult10 % 10), (unsigned)rain, (unsigned)at<uint32_t>(entry, 56), (unsigned)exp,
                       (unsigned)at<uint32_t>(entry, 68), (unsigned)car, (unsigned)at<uint32_t>(entry, 72));
        }
    }
    return g_finalize_member(room, nullptr, index, card);
}

bool init_match() {
    if (!reg::define(g_offer) || !reg::define(g_request)) return false;
    return reg::register_race_handler(g_request, (void*)on_choose);
}

}  // namespace

bool match_offer_choices(void* room) {
    if (!g_enabled || !g_offer.cls || !is_match_room(room)) return false;
    const size_t n = entry_count(room);
    int offered = 0;
    for (size_t i = 0; i < n; i++) {
        uint8_t* entry = entry_at(room, i);
        if (at<uint8_t>(entry, 32) == kEntryRetired) continue;
        const uint32_t character = at<uint32_t>(entry, 4);
        const uint16_t rank16 = at<uint16_t>(entry, 40);
        const uint8_t rank = rank16 > 255 ? (uint8_t)0 : (uint8_t)rank16;  // 0xFFFF (did not finish) is shown as 0
        race::MatchChoice choice;
        {
            Lock lock;
            if (offered == 0) g_book->begin(room);
            choice = race::make_match_choice(random_u32, nullptr);
            g_book->offer(room, character, choice);
        }
        void* p = reg::create(g_offer);
        if (!p) continue;
        pkt::fill_choose_match_reward(p, character, rank, at<uint32_t>(entry, 56), choice);
        reg::send_to_member(room, character, p);
        offered++;
    }
    log_printf("match_reward: %d racer%s offered a reward choice, waiting up to %u ms", offered, offered == 1 ? "" : "s",
               (unsigned)race::kMatchChoiceWaitMs);
    return offered > 0;
}

bool install_match(const Features& f) {
    g_enabled = f.match_reward;
    if (!f.match_reward) return true;
    InitializeCriticalSection(&g_lock);
    g_book = new (std::nothrow) race::MatchChoiceBook();
    if (!g_book) return false;
    bool ok = expect(kFinalizeMemberEnd);
    ok = detour(kFinalizeMember, (FinalizeMemberFn)hook_finalize_member, &g_finalize_member) && ok;
    reg::at_init("match reward choice (PcRaceChooseMatchReward, PqRaceChooseMatchReward)", init_match);
    return ok;
}

}  // namespace ra
}  // namespace rc627
