// rc627gs area "eatitem" (feature 13, patch list E19): the mission objective "eat item point" (objective kind 30) of
// the 627 client. Win32-free: definitions, the score rules, and the bodies of the objects and packets the DLL adds.
// Unit tested in tests\gs_tests_eatitem.cpp.
//
// What the 627 client does (static, client addresses):
//   MrMakeMission carries one typed object per objective. Kind 30 (object +13) makes a MiObjectiveEatItemPoint
//   (0xC79546 case 29) whose init 0xC959A3 casts the object to MOjtParamEatItemPoint (0x56B0081E, reader 0x49BD6F):
//       MOjtParamBase body (u8 +12, u8 +13, u8 +14, u32 +16, u32 +20, u32 +24, u32 +28, u8 +15, u8 +32)
//       u32 count, then per spot (0x499050): u8 type, 8 byte object id, f32 x3 position, u32, u32 grade, u32 points
//       u32 +48 target, u32 +52, u32 +56 package style, u32 +60, u32 +64, u32 +68, u32 +72
//   When the objective starts (0xC95C6F) the client itself creates one GoLuckySpot per spot with that object id:
//   type 0 = "package" in the style of +56 (0 package, 1 package_colorful, 2 package_poker, 3 package_money),
//   type 1 = "package_box" (number shown: points x (grade + 1)), type 2 = "package_bomb" (number shown: points).
//   The number on a spot is drawn by 0x00644D1A as "%+d": value >= 0 in the font itemcombo_num, value < 0 in the
//   penalty font itemcombo_num2. The client never negates it for a bomb, so the DLL sends a bomb's points NEGATIVE
//   (round 11c, specs-20261125\missioneat-item-kinds.md; up to 0.14.1 a bomb showed "+20" like a bonus).
//   Driving into one sends McEvent{type 4, objective index, 8 byte object id} (0xC83E0B -> 0xC84AAA).
//   McEatItemPoint (reader 0x41AA25, handler 0xC85DDF): the spot is removed, the number +56 floats up for the eater
//   (0x00B3EC91: i32, <= 0 in the penalty font, else the bonus font, "%+d"), `add` goes to the character's score, the
//   total g (objective +124) is compared with the old one (up / down effect, a cheer for every 10 crossed) and with
//   the target (0xC86727 returns +124 and +52), combo sets the stage 0 / 1 / 2 at 5 / 10 and raises the grade of the
//   remaining boxes, h is the server time at which the combo ends (0xC961AB resets the boxes after it).
// Meaning not found in the client: object +52, +60..+72, spot u32 after the position, packet u8 `a`. They are sent 0.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "wire.h"

namespace rc627 {
namespace gs {

const uint8_t kEatKind = 30;          // objective kind of the 627 client
const uint8_t kEatServerKind = 0x13;  // 580 kind whose class (MiObjectiveDeal) and flags the server side borrows
const uint32_t kOpParamEatItemPoint = 0x56B0081E;
const uint32_t kOpMcEatItemPoint = 0x26850563;
const uint32_t kOpMcTeamPoint = 0x18550441;
const uint32_t kOpMcUpdateTime = 0x1D6104A2;

// ---- definition ------------------------------------------------------------------------------------------------------
enum EatSpotType : uint8_t { kEatPackage = 0, kEatBox = 1, kEatBomb = 2 };
struct EatSpot {
    uint8_t type;
    float x, y, z;
    uint32_t grade;   // 0..2
    uint32_t points;  // a size, never negative. For a bomb: the penalty (sent as -points, taken from the score)
};
struct EatDef {
    uint32_t mission = 0;    // 0 = every mission without a definition of its own
    uint32_t objective = 0;  // objective index inside the mission
    uint32_t target = 300;
    uint32_t style = 0;      // 0..3
    bool builtin = false;    // compiled in (eatitem_builtin.inc), not read from MissionEatItem.txt
    std::vector<EatSpot> spots;
};

// ARBITRARY rules (features\arbitrary-rules.csv 13-mission):
const uint32_t kEatBasePoints = 10;       // one item
const uint32_t kEatComboWindowMs = 5000;  // the next item inside this time continues the combo
const uint32_t kEatStage1 = 5, kEatStage2 = 10;  // the client's combo stages
const uint32_t kEatStageBonus1 = 5, kEatStageBonus2 = 10;
const uint32_t kEatTimeBonusMs = 5000;    // McUpdateTime at every 10th item of a combo
const uint32_t kEatDefaultTarget = 300;
const uint32_t kEatBombPoints = 20;        // penalty of a built-in bomb; at most 99 (two digits on the client)
static_assert(kEatBombPoints <= 99, "the client's number widget has two digits");

// Built-in spots (0.13.1-round10b): one route per eat item mission (6200..6202), 48 spots each, made by
// gen-missioneat627.py from the TRAFFIC LANES of road_kr.bin, starting at the mission NPC and following the lanes in
// driving order (a spot about every 40 m). z is absolute (the client does not put mission spots on the ground): lane
// height + 0.90. The default definition (every other mission) is the route of mission 6200.
// Up to 0.13.0 the default was 40 LuckySpotList positions; those lie on the OUTLINE of the road areas (kerb / pavement /
// building line, 5..15 m beside the nearest lane) and were spread over four tiles: out of reach (live, user report).
// Types by the 0-based index i of the spot (round 11c, ARBITRARY; the same rule is spot_type() of the generator):
// bomb when i % 5 == 2 (10 of 48), box at 4, 10, 19, 25, 34, 44 (6 of 48), the rest plain packages (32).
// Up to 0.14.1: every 10th a bomb (4 of 48), every 5th a box. A bomb stands 0.80 m beside the centre of its lane.
struct EatPosition { float x, y, z; };
#include "eatitem_builtin.inc"
const int kEatBuiltinRouteCount = (int)(sizeof(kEatBuiltinRoutes) / sizeof(kEatBuiltinRoutes[0]));

const int kEatBuiltinBoxes[] = {4, 10, 19, 25, 34, 44};
inline uint8_t eat_builtin_type(int i) {
    if (i % 5 == 2) return kEatBomb;
    for (int box : kEatBuiltinBoxes)
        if (i == box) return kEatBox;
    return kEatPackage;
}
inline EatDef builtin_eat_def(const EatBuiltinRoute& route, uint32_t mission) {
    EatDef d;
    d.mission = mission;
    d.target = kEatDefaultTarget;
    d.builtin = true;
    for (int i = 0; i < route.count; i++) {
        EatSpot s = {};
        s.type = eat_builtin_type(i);
        s.x = route.positions[i].x;
        s.y = route.positions[i].y;
        s.z = route.positions[i].z;
        s.grade = 0;
        s.points = s.type == kEatBomb ? kEatBombPoints : kEatBasePoints;
        d.spots.push_back(s);
    }
    return d;
}
inline EatDef default_eat_def() {
    for (int i = 0; i < kEatBuiltinRouteCount; i++)
        if (kEatBuiltinRoutes[i].mission == kEatDefaultRouteMission) return builtin_eat_def(kEatBuiltinRoutes[i], 0);
    return builtin_eat_def(kEatBuiltinRoutes[0], 0);
}

// Definitions: index 0 is the default, then the built-in routes of the eat item missions (objective 0). A block of
// MissionEatItem.txt (optional, next to the EXE) replaces the built-in definition of the same mission / objective or
// adds a new one:
//     # comment
//     mission <mission id> <objective index> [target <n>] [style <0..3>]
//     spot <type 0|1|2> <x> <y> <z> [grade 0..2] [points]
// The points of a bomb are its penalty and may be written with either sign (20 and -20 are the same bomb); a negative
// number for a package or a box is an error.
// A `mission 0 0 ...` block replaces the default. A block without spot lines keeps the spots it would have had
// without the file (the built-in route of that mission, else the built-in default).
struct EatDefs {
    std::vector<EatDef> defs;
    EatDefs() {
        defs.push_back(default_eat_def());
        for (int i = 0; i < kEatBuiltinRouteCount; i++)
            defs.push_back(builtin_eat_def(kEatBuiltinRoutes[i], kEatBuiltinRoutes[i].mission));
    }
    const EatDef* find(uint32_t mission, uint32_t objective) const {
        for (size_t i = 1; i < defs.size(); i++)
            if (defs[i].mission == mission && defs[i].objective == objective) return &defs[i];
        return &defs[0];
    }
};
const size_t kEatMaxSpots = 200;

// Objective object -> the mission DEFINITION id (MissionList.MissionID) it was built for (round 10). MqMakeMission
// carries the run-time id of the mission object (+624), the definitions of MissionEatItem.txt are keyed by the
// definition id (+520 = the first dword of the definition record, what MrMakeMission +32 sends). The mission
// initialiser 0x668C40 builds the objectives from the definition; while it runs, every kind 30 objective is noted here.
// Not locked (the caller locks). Objective addresses are reused by the heap: a new objective at an old address
// replaces the entry; the table is emptied when it reaches `kMax` (lookups then fall back to the default definition).
struct EatObjectiveMissions {
    static const size_t kMax = 65536;
    std::map<const void*, uint32_t> ids;
    // Returns false when the table had to be emptied first.
    bool note(const void* objective, uint32_t def_mission) {
        bool kept = true;
        if (ids.size() >= kMax && ids.find(objective) == ids.end()) {
            ids.clear();
            kept = false;
        }
        ids[objective] = def_mission;
        return kept;
    }
    bool find(const void* objective, uint32_t* def_mission) const {
        auto it = ids.find(objective);
        if (it == ids.end()) return false;
        *def_mission = it->second;
        return true;
    }
};
// The mission id the definition of an objective is looked up with: the noted definition id, else (objective built
// before the DLL saw its mission) the id the caller has at hand.
inline uint32_t eat_def_mission(const EatObjectiveMissions& table, const void* objective, uint32_t fallback, bool* noted) {
    uint32_t id = 0;
    const bool found = table.find(objective, &id);
    if (noted) *noted = found;
    return found ? id : fallback;
}

// Parses the text of MissionEatItem.txt (ASCII / UTF-8). False + `error` on the first bad line; `out` is then unchanged.
inline bool parse_eat_defs(const char* text, size_t length, EatDefs* out, std::string* error) {
    EatDefs result;
    const EatDef builtin_default = result.defs[0];
    bool default_from_file = false;
    int current = -1;  // index into result.defs of the block being read
    bool own_spots = false;
    size_t pos = 0;
    int line_no = 0;
    auto fail = [&](const char* what) {
        if (error) {
            char buf[96];
            snprintf(buf, sizeof(buf), "line %d: %s", line_no, what);
            *error = buf;
        }
        return false;
    };
    if (length >= 3 && (uint8_t)text[0] == 0xEF && (uint8_t)text[1] == 0xBB && (uint8_t)text[2] == 0xBF) pos = 3;
    while (pos < length) {
        size_t end = pos;
        while (end < length && text[end] != '\n') end++;
        std::string line(text + pos, end - pos);
        pos = end + 1;
        line_no++;
        const size_t hash = line.find_first_of("#;");
        if (hash != std::string::npos) line.erase(hash);
        std::vector<std::string> tok;
        for (size_t i = 0; i < line.size();) {
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r' || line[i] == '=')) i++;
            size_t j = i;
            while (j < line.size() && line[j] != ' ' && line[j] != '\t' && line[j] != '\r' && line[j] != '=') j++;
            if (j > i) tok.push_back(line.substr(i, j - i));
            i = j;
        }
        if (tok.empty()) continue;
        auto number = [](const std::string& s, double* v) {
            char* stop = nullptr;
            *v = strtod(s.c_str(), &stop);
            return stop && *stop == 0 && !s.empty();
        };
        if (tok[0] == "mission") {
            double m, o;
            if (tok.size() < 3 || !number(tok[1], &m) || !number(tok[2], &o) || m < 0 || o < 0 || o > 255)
                return fail("mission <id> <objective index>");
            // starts as a copy of what the mission has without the file: its built-in route, else the built-in default
            int same = -1;
            for (size_t i = 1; i < result.defs.size(); i++)
                if (result.defs[i].mission == (uint32_t)m && result.defs[i].objective == (uint32_t)o) same = (int)i;
            if (same >= 0 && !result.defs[same].builtin) return fail("mission / objective defined twice");
            EatDef d = same >= 0 ? result.defs[same] : builtin_default;
            d.mission = (uint32_t)m;
            d.objective = (uint32_t)o;
            d.builtin = false;
            for (size_t i = 3; i + 1 < tok.size() + 1; i += 2) {
                double v;
                if (i + 1 >= tok.size() || !number(tok[i + 1], &v) || v < 0) return fail("option needs a number");
                if (tok[i] == "target") {
                    if (v < 1) return fail("target must be at least 1");
                    d.target = (uint32_t)v;
                } else if (tok[i] == "style") {
                    if (v > 3) return fail("style is 0..3");
                    d.style = (uint32_t)v;
                } else {
                    return fail("unknown option (target, style)");
                }
            }
            if (d.mission == 0 && d.objective == 0) {
                if (default_from_file) return fail("mission / objective defined twice");
                default_from_file = true;
                result.defs[0] = d;
                current = 0;
            } else if (same >= 0) {
                result.defs[same] = d;
                current = same;
            } else {
                result.defs.push_back(d);
                current = (int)result.defs.size() - 1;
            }
            own_spots = false;
        } else if (tok[0] == "spot") {
            double v[6] = {0, 0, 0, 0, 0, (double)kEatBasePoints};
            if (current < 0) return fail("spot before the first mission line");
            if (tok.size() < 5 || tok.size() > 7) return fail("spot <type> <x> <y> <z> [grade] [points]");
            for (size_t i = 1; i < tok.size(); i++)
                if (!number(tok[i], &v[i - 1])) return fail("spot: not a number");
            if (v[0] != 0 && v[0] != 1 && v[0] != 2) return fail("spot type is 0, 1 or 2");
            if (v[4] < 0 || v[4] > 2) return fail("spot grade is 0..2");
            if (v[5] < -100000 || v[5] > 100000) return fail("spot points out of range");
            if (v[5] < 0 && v[0] != 2) return fail("only a bomb (type 2) may have negative points");
            EatDef& d = result.defs[current];
            if (!own_spots) {
                d.spots.clear();
                own_spots = true;
            }
            if (d.spots.size() >= kEatMaxSpots) return fail("too many spots");
            EatSpot s = {};
            s.type = (uint8_t)v[0];
            s.x = (float)v[1];
            s.y = (float)v[2];
            s.z = (float)v[3];
            s.grade = (uint32_t)v[4];
            s.points = (uint32_t)fabs(v[5]);
            d.spots.push_back(s);
        } else {
            return fail("unknown line (mission, spot)");
        }
    }
    *out = result;
    return true;
}

// ---- object ids of the spots -------------------------------------------------------------------------------------------
// The client creates the spot objects itself from the ids of the list, so the ids only have to be unique among the
// field objects it knows. ARBITRARY: high dword 0x627E0000 | (salt & 0xFFFF) (salt = a counter per created
// objective), low dword 0x1E000000 | objective index << 16 | spot number 1..n.
inline uint64_t eat_spot_id(uint32_t salt, uint32_t objective, uint32_t spot_index) {
    const uint32_t hi = 0x627E0000u | (salt & 0xFFFF);
    const uint32_t lo = 0x1E000000u | ((objective & 0xFF) << 16) | ((spot_index + 1) & 0xFFFF);
    return ((uint64_t)hi << 32) | lo;
}
inline int eat_spot_index(const EatDef& def, uint32_t salt, uint32_t objective, uint64_t id) {
    const uint32_t lo = (uint32_t)id;
    if (id != eat_spot_id(salt, objective, (lo & 0xFFFF) - 1)) return -1;
    const uint32_t n = lo & 0xFFFF;
    return (n >= 1 && n <= def.spots.size()) ? (int)n - 1 : -1;
}

// The salt bits an id of the DLL carries (the low 16 bits of the play counter: all that eat_spot_id uses). False for
// an id that is not of this form.
inline bool eat_salt_of_id(uint64_t id, uint32_t* salt) {
    const uint32_t hi = (uint32_t)(id >> 32), lo = (uint32_t)id;
    if ((hi & 0xFFFF0000u) != 0x627E0000u || (lo & 0xFF000000u) != 0x1E000000u) return false;
    *salt = hi & 0xFFFF;
    return true;
}

// ---- MOjtParamEatItemPoint: what follows the MOjtParamBase body ---------------------------------------------------------
inline void eat_param_write_tail(void* serializer, const EatDef& def, uint32_t salt, uint32_t objective) {
    void* w = writer_of(serializer);
    put32(w, (uint32_t)def.spots.size());
    for (size_t i = 0; i < def.spots.size(); i++) {
        const EatSpot& s = def.spots[i];
        const uint64_t id = eat_spot_id(salt, objective, (uint32_t)i);
        put8(w, s.type);
        put_bytes(w, &id, 8);
        uint32_t f[3];
        memcpy(&f[0], &s.x, 4);
        memcpy(&f[1], &s.y, 4);
        memcpy(&f[2], &s.z, 4);
        put32(w, f[0]);
        put32(w, f[1]);
        put32(w, f[2]);
        put32(w, 0);  // client spot +28: meaning not found
        put32(w, s.grade);
        // client spot +36, i32: the number drawn on a box / bomb; the sign picks the font, so a bomb is negative
        put32(w, (uint32_t)(s.type == kEatBomb ? -(int32_t)s.points : (int32_t)s.points));
    }
    put32(w, def.target);  // object +48 -> objective +52: the value shown against the total
    put32(w, 0);           // +52: meaning not found
    put32(w, def.style);   // +56: package model
    for (int i = 0; i < 4; i++) put32(w, 0);  // +60..+72: meaning not found
}
inline size_t eat_param_tail_size(const EatDef& def) { return 4 + def.spots.size() * 33 + 28; }

// ---- packets (objects of the DLL; offsets as in the 627 client) -----------------------------------------------------------
#pragma pack(push, 4)
struct McEatItemPointBody {  // at packet +20
    uint32_t mission;        // +20
    uint8_t a;               // +24
    uint8_t pad[3];
    uint32_t character;      // +28
    uint32_t objective;      // +32
    uint32_t pad2;           // +36
    uint64_t spot;           // +40
    uint32_t combo;          // +48
    uint32_t combo_end;      // +52  server time
    int32_t shown;           // +56  the number the client draws for the eater: <= 0 in the penalty font
    int32_t add;             // +60
    int32_t total;           // +64
};
struct McTeamPointBody {  // at packet +20
    uint32_t mission;
    uint8_t team;
    uint8_t pad[3];
    uint32_t point;
};
struct McUpdateTimeBody {  // at packet +20
    uint32_t mission;
    uint32_t delta_ms;
};
#pragma pack(pop)
const size_t kPacketHead = 20;
const size_t kMcEatItemPointSize = kPacketHead + sizeof(McEatItemPointBody);  // 68 (client object: 72)
const size_t kMcTeamPointSize = kPacketHead + sizeof(McTeamPointBody);
const size_t kMcUpdateTimeSize = kPacketHead + sizeof(McUpdateTimeBody);

// wire order of the client reader 0x41AA25: +20, u8 +24, +28, +32, 8 bytes +40, +56, +60, +64, +48, +52
inline int mc_eat_item_point_write(const void* packet, void* serializer) {
    const McEatItemPointBody& b = *(const McEatItemPointBody*)((const uint8_t*)packet + kPacketHead);
    void* w = writer_of(serializer);
    put32(w, b.mission);
    put8(w, b.a);
    put32(w, b.character);
    put32(w, b.objective);
    put_bytes(w, &b.spot, 8);
    put32(w, (uint32_t)b.shown);
    put32(w, (uint32_t)b.add);
    put32(w, (uint32_t)b.total);
    put32(w, b.combo);
    return put32(w, b.combo_end);
}
// client reader 0x41A92A: u32, u8, u32
inline int mc_team_point_write(const void* packet, void* serializer) {
    const McTeamPointBody& b = *(const McTeamPointBody*)((const uint8_t*)packet + kPacketHead);
    void* w = writer_of(serializer);
    put32(w, b.mission);
    put8(w, b.team);
    return put32(w, b.point);
}
// client reader 0x449148 (the MrStart reader): u32, u32
inline int mc_update_time_write(const void* packet, void* serializer) {
    const McUpdateTimeBody& b = *(const McUpdateTimeBody*)((const uint8_t*)packet + kPacketHead);
    void* w = writer_of(serializer);
    put32(w, b.mission);
    return put32(w, b.delta_ms);
}

// ---- score rules ---------------------------------------------------------------------------------------------------------
const int kEatMaxTeams = 16;
struct EatPlayer {
    int32_t score = 0;
    uint32_t combo = 0;
    uint64_t last_ms = 0;
};
struct EatState {
    const EatDef* def = nullptr;
    uint32_t salt = 0;
    uint32_t objective = 0;
    uint64_t created_ms = 0;
    std::vector<uint8_t> eaten;
    std::map<uint32_t, EatPlayer> players;
    int32_t team_total[kEatMaxTeams + 1] = {};
    bool team_done[kEatMaxTeams + 1] = {};
    bool touched = false;
};
inline uint32_t eat_stage(uint32_t combo) { return combo >= kEatStage2 ? 2 : combo >= kEatStage1 ? 1 : 0; }

struct EatResult {
    bool accepted = false;
    const char* why = "";      // refused: reason
    int spot = -1;
    int32_t add = 0;           // change of the character's score
    int32_t shown = 0;         // the number for the eater's display: `add`, for a bomb always -points
    uint32_t combo = 0;
    int32_t team_total = 0;
    bool extend_time = false;  // send McUpdateTime
    bool reached = false;      // the team's total reached the target with this item
};

// One item eaten by `character` of `team` (1..16) at `now_ms`.
//   package  kEatBasePoints (the spot's points) + 5 in stage 1, + 10 in stage 2
//   box      points x (min(2, grade + stage) + 1): the number the client draws on the box
//   bomb     - points, the combo ends; neither a score nor a team total goes below 0. The number shown is the
//            nominal penalty -points even when less (or nothing) could be taken: "-20" in the penalty font
// The combo is per character: the next item inside kEatComboWindowMs continues it, a later one starts at 1.
inline EatResult eat_item(EatState& st, uint32_t character, uint32_t team, uint64_t spot_id, uint64_t now_ms) {
    EatResult r;
    if (!st.def) { r.why = "no definition"; return r; }
    if (team < 1 || team > (uint32_t)kEatMaxTeams) { r.why = "character is in no team"; return r; }
    const int index = eat_spot_index(*st.def, st.salt, st.objective, spot_id);
    if (index < 0) { r.why = "unknown spot id"; return r; }
    if (st.eaten.size() != st.def->spots.size()) st.eaten.assign(st.def->spots.size(), 0);
    if (st.eaten[index]) { r.why = "spot already eaten"; return r; }
    if (st.team_done[team]) { r.why = "objective already reached"; return r; }
    const EatSpot& spot = st.def->spots[index];
    EatPlayer& p = st.players[character];
    const bool in_window = p.combo > 0 && now_ms - p.last_ms <= kEatComboWindowMs;
    int32_t add = 0;
    if (spot.type == kEatBomb) {
        add = -(int32_t)spot.points;
        p.combo = 0;
    } else {
        p.combo = in_window ? p.combo + 1 : 1;
        const uint32_t stage = eat_stage(p.combo);
        if (spot.type == kEatBox) {
            const uint32_t grade = spot.grade + stage > 2 ? 2 : spot.grade + stage;
            add = (int32_t)(spot.points * (grade + 1));
        } else {
            add = (int32_t)(spot.points + (stage == 2 ? kEatStageBonus2 : stage == 1 ? kEatStageBonus1 : 0));
        }
        r.extend_time = p.combo % kEatStage2 == 0;
    }
    p.last_ms = now_ms;
    if (add < 0 && -add > p.score) add = -p.score;
    if (add < 0 && -add > st.team_total[team]) add = -st.team_total[team];
    p.score += add;
    st.team_total[team] += add;
    st.eaten[index] = 1;
    st.touched = true;
    r.accepted = true;
    r.spot = index;
    r.add = add;
    r.shown = spot.type == kEatBomb ? -(int32_t)spot.points : add;
    r.combo = p.combo;
    r.team_total = st.team_total[team];
    if (st.team_total[team] >= (int32_t)st.def->target) {
        st.team_done[team] = true;
        r.reached = true;
    }
    return r;
}

// ---- time limit and distance of an eat item mission (round 11b; specs-20261125\mission-time-limit.md) -------------------
// The 627 client does not send the "failed" McEvent (type 1) for a mission with a kind 30 objective when its time
// runs out (client 0xC85281); a gauge mission sends McTimeout once, and the 580 handler of that only lowers the
// gauge. ARBITRARY rules of the DLL:
//   - McTimeout of a member of a running eat item mission fails that member's team, unless the team already achieved
//     every objective (it is about to send MqSuccess) or has ended;
//   - the same when an eat item event arrives later than the limit + kEatTimeoutMarginMs by the server's clock (a
//     client that sent no McTimeout);
//   - the time a 10-combo adds on the client (McUpdateTime) is added to the server's limit too.
const uint32_t kEatTimeoutMarginMs = 5000;
// mission +640: 1 = by distance and speed, 2 = fixed, 3 = none, 4 = fixed, shown as elapsed / limit
inline bool eat_timed_mode(uint8_t mode) { return mode == 1 || mode == 2 || mode == 4; }
// `start_tick` is mission +644 (0 and 0xFFFFFFFF are the server's "no time" values), `now_tick` the same clock.
inline bool eat_time_is_up(uint8_t mode, uint32_t limit_ms, uint32_t start_tick, uint32_t now_tick,
                           uint32_t margin_ms = kEatTimeoutMarginMs) {
    if (!eat_timed_mode(mode) || limit_ms == 0) return false;
    if (start_tick == 0 || start_tick == 0xFFFFFFFFu) return false;
    const uint32_t elapsed = now_tick - start_tick;  // the tick wraps
    if (elapsed >= 0x80000000u) return false;        // a start after "now": not a time
    return (uint64_t)elapsed > (uint64_t)limit_ms + margin_ms;
}
// May the sender's team be failed for the time limit? Mission state 4 = running; team state 0..3 = still playing
// (4 succeeded, 5 failed); `team_complete` = team +30h, every objective achieved.
enum EatFailRule { kEatFailNow = 0, kEatFailNotRunning, kEatFailNoTeam, kEatFailTeamEnded, kEatFailTeamComplete };
inline EatFailRule eat_timeout_fail_rule(uint32_t mission_state, bool has_team, uint8_t team_state, uint8_t team_complete) {
    if (mission_state != 4) return kEatFailNotRunning;
    if (!has_team) return kEatFailNoTeam;
    if (team_state > 3) return kEatFailTeamEnded;
    if (team_complete) return kEatFailTeamComplete;
    return kEatFailNow;
}
inline const char* eat_fail_rule_text(EatFailRule r) {
    switch (r) {
        case kEatFailNow: return "failed";
        case kEatFailNotRunning: return "the mission is not running";
        case kEatFailNoTeam: return "the sender has no playing team";
        case kEatFailTeamEnded: return "the team has ended";
        default: return "the team achieved every objective";
    }
}
// Length in metres of the route of a definition: the spots joined in their order, in the plane (the server's own
// expected distance 0x66A7F0 is 2D too). The way from the mission NPC to the first spot is not in it.
inline float eat_route_length(const EatDef& def) {
    double sum = 0;
    for (size_t i = 1; i < def.spots.size(); i++) {
        const double dx = (double)def.spots[i].x - def.spots[i - 1].x, dy = (double)def.spots[i].y - def.spots[i - 1].y;
        sum += sqrt(dx * dx + dy * dy);
    }
    return (float)sum;
}

// ---- mission objective record (GetMissionOJTList row as the loader 0x67E950 files it, 36 bytes) -------------------------
//   +0 kind (column 2), +1 column 3, +2 column 12 (mode), +4.. columns 4..11 as dwords
const size_t kObjectiveRecordSize = 36;
// The record the 580 base initialiser 0x68BA80 can take for a kind 30 objective: the same values under the borrowed
// kind (its kind switch ends in a breakpoint for kinds it does not know).
inline void eat_server_record(const void* record, uint8_t out[kObjectiveRecordSize]) {
    memcpy(out, record, kObjectiveRecordSize);
    out[0] = kEatServerKind;
}

}  // namespace gs
}  // namespace rc627
