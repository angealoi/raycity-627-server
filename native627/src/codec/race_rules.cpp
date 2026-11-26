#include "race_rules.h"

namespace rc627 {
namespace codec {
namespace race {
namespace {

uint32_t saturate(uint64_t v) { return v > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)v; }

void p8(std::vector<uint8_t>& out, uint32_t v) { out.push_back((uint8_t)v); }
void p32(std::vector<uint8_t>& out, uint32_t v) {
    for (int i = 0; i < 4; i++) out.push_back((uint8_t)(v >> (8 * i)));
}

}  // namespace

RaceExp race_exp(uint32_t rp_time, uint32_t rp_rank, bool finished) {
    RaceExp e = {0, 0};
    if (!finished) return e;
    const uint64_t rp = (uint64_t)rp_time + rp_rank;
    e.character = saturate(rp * kExpPerRpCharacter);
    e.car = saturate(rp * kExpPerRpCar);
    return e;
}

MatchChoice make_match_choice(uint32_t (*random)(void* context), void* context) {
    static const uint8_t kMultipliers[4] = {10, 15, 20, 30};
    MatchChoice c;
    for (int i = 0; i < kMatchSlots; i++) {
        c.slot[i].kind = (uint8_t)(i + 1);
        c.slot[i].mult10 = kMultipliers[random(context) % 4];
        c.slot[i].zero = 0;
    }
    return c;
}

void apply_match_slot(const MatchSlot& slot, uint32_t& rain, uint32_t& exp, uint32_t& car_exp) {
    const uint64_t m = slot.mult10;
    if (m == 0) return;  // never produced by make_match_choice; a zero multiplier must not erase a reward
    const bool to_rain = slot.kind == kMatchRain || slot.kind == kMatchRainAndExp;
    const bool to_exp = slot.kind == kMatchExp || slot.kind == kMatchRainAndExp;
    const bool to_car = slot.kind == kMatchCarExp;
    if (to_rain) rain = saturate(rain * m / 10);
    if (to_exp) exp = saturate(exp * m / 10);
    if (to_car) car_exp = saturate(car_exp * m / 10);
}

std::vector<uint8_t> encode_choose_match_reward(uint32_t character, uint8_t rank, uint32_t rain,
                                                const MatchChoice& c) {
    std::vector<uint8_t> out;
    p32(out, character);
    p8(out, rank);
    p32(out, rain);
    for (int i = 0; i < kMatchSlots; i++) {
        p8(out, c.slot[i].kind);
        p8(out, c.slot[i].mult10);
        p8(out, c.slot[i].zero);
    }
    return out;
}

MatchChoiceBook::Room* MatchChoiceBook::find(const void* room) {
    for (size_t i = 0; i < rooms_.size(); i++)
        if (rooms_[i].room == room) return &rooms_[i];
    return nullptr;
}

void MatchChoiceBook::begin(const void* room) {
    Room* r = find(room);
    if (r) {
        r->members.clear();
        return;
    }
    Room fresh;
    fresh.room = room;
    rooms_.push_back(fresh);
}

void MatchChoiceBook::offer(const void* room, uint32_t character, const MatchChoice& choice) {
    Room* r = find(room);
    if (!r) return;
    for (size_t i = 0; i < r->members.size(); i++)
        if (r->members[i].character == character) return;  // one offer per character
    Member m;
    m.character = character;
    m.choice = choice;
    m.chosen = -1;
    m.taken = false;
    r->members.push_back(m);
}

bool MatchChoiceBook::has(const void* room) const {
    for (size_t i = 0; i < rooms_.size(); i++)
        if (rooms_[i].room == room) return true;
    return false;
}

void MatchChoiceBook::forget(const void* room) {
    Room* r = find(room);
    if (r) rooms_.erase(rooms_.begin() + (r - &rooms_[0]));
}

MatchChoiceBook::Chosen MatchChoiceBook::choose(const void* room, uint32_t character, uint8_t slot) {
    Chosen result = {false, false};
    Room* r = find(room);
    if (!r) return result;
    bool all = !r->members.empty();
    for (size_t i = 0; i < r->members.size(); i++) {
        Member& m = r->members[i];
        if (m.character == character && m.chosen < 0 && !m.taken && slot < kMatchSlots) {
            m.chosen = slot;
            result.accepted = true;
        }
        if (m.chosen < 0) all = false;
    }
    result.all_chosen = result.accepted && all;
    return result;
}

bool MatchChoiceBook::take(const void* room, uint32_t character, MatchSlot* slot, uint8_t* index) {
    Room* r = find(room);
    if (!r) return false;
    bool found = false, all_taken = true;
    for (size_t i = 0; i < r->members.size(); i++) {
        Member& m = r->members[i];
        if (m.character == character && !m.taken) {
            const int pick = m.chosen < 0 ? 0 : m.chosen;
            m.taken = true;
            found = true;
            if (slot) *slot = m.choice.slot[pick];
            if (index) *index = (uint8_t)pick;
        }
        if (!m.taken) all_taken = false;
    }
    if (all_taken) rooms_.erase(rooms_.begin() + (r - &rooms_[0]));
    return found;
}

bool first_through_checkpoint(uint8_t lap, uint32_t checkpoint, const Progress* others, size_t count) {
    for (size_t i = 0; i < count; i++) {
        const Progress& o = others[i];
        if (o.retired) continue;
        if (o.lap > lap || (o.lap == lap && o.checkpoint >= checkpoint)) return false;
    }
    return true;
}

std::vector<uint8_t> encode_room_increase_sp(uint32_t delta) {
    std::vector<uint8_t> out;
    p32(out, delta);
    return out;
}

TeamRank pve_team_rank(const uint32_t* teams, size_t racers) {
    uint64_t sum[kMaxTeams] = {};
    bool present[kMaxTeams] = {};
    for (size_t i = 0; i < racers; i++) {
        if (teams[i] >= (uint32_t)kMaxTeams) continue;
        present[teams[i]] = true;
        sum[teams[i]] += racers - i;
    }
    TeamRank rank = {};
    for (int t = 0; t < kMaxTeams; t++) {
        if (!present[t]) continue;
        // insertion sort, best score first; equal scores keep the lower team number first
        uint32_t at = rank.count;
        const uint32_t score = saturate(sum[t]);
        while (at > 0 && rank.score[at - 1] < score) {
            rank.team[at] = rank.team[at - 1];
            rank.score[at] = rank.score[at - 1];
            at--;
        }
        rank.team[at] = (uint32_t)t;
        rank.score[at] = score;
        rank.count++;
    }
    return rank;
}

std::vector<uint8_t> encode_pve_team_rank(uint32_t base, const TeamRank& rank) {
    std::vector<uint8_t> out;
    p32(out, base);
    p32(out, rank.count);
    for (uint32_t i = 0; i < rank.count; i++) p32(out, rank.team[i]);
    p32(out, rank.count);
    for (uint32_t i = 0; i < rank.count; i++) p32(out, rank.score[i]);
    return out;
}

std::vector<uint8_t> encode_room_object(uint32_t base, uint32_t object_id, const uint8_t* blob, size_t length) {
    std::vector<uint8_t> out;
    p32(out, base);
    p32(out, object_id);
    p32(out, (uint32_t)length);
    out.insert(out.end(), blob, blob + length);
    return out;
}

}  // namespace race
}  // namespace codec
}  // namespace rc627
