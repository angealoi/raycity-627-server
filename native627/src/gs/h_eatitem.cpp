// rc627gs area "eatitem" (feature 13, patch list E19): the mission objective "eat item point" of the 627 client
// (objective kind 30) and the three mission packets the 580 server does not have. No JS prototype.
//   mission_eat_item   init ring: classes MOjtParamEatItemPoint (0x56B0081E, derived from the EXE's MOjtParamBase),
//                      McEatItemPoint (0x26850563), McTeamPoint (0x18550441), McUpdateTime (0x1D6104A2).
//     kind 30 on the server (GetMissionOJTList column 2 = 30):
//       - 0x6684A0, which builds the objectives of a mission definition: 9 bytes at 0x6684B3 -> `call stub`: kind 30
//         is built as a MiObjectiveDeal (the switch ends in int 3 at 0x668B7D for kinds it does not know; with kind
//         30 rows in the database that happened ten seconds after the start, in the mission NPC job 0x6DFF40);
//       - base initialiser 0x68BA80 detoured: for kind 30 it runs on a copy of the record with kind 13h (same reason)
//         and the objective keeps kind 30, so no 580 rule that tests the kind applies to it;
//         These two are one unit and are installed WITHOUT asking the switch: a database with kind 30 rows needs
//         both for the server to start at all.
//       - handicap objective factory 0x687000: the same 9 byte patch at 0x6870AA. It has NO EFFECT: that factory
//         only sees its own hard coded row of kind 12 (round 9; earlier comments took it for the factory of the
//         MissionOJTList rows). Kept, not relied on.
//       - MiObjectiveDeal's "make the parameter object" 0x68D580 detoured: an objective of kind 30 gives a
//         MOjtParamEatItemPoint (base fields by the EXE's 0x68BD90, then spots / target / style of the definition).
//         The definition is found by the mission DEFINITION id (MissionList.MissionID, mission object +520): the
//         mission initialiser 0x668C40 is detoured (round 10) and every kind 30 objective built while it runs is
//         noted with the id of the definition record. MqMakeMission (handler 0x6721C0 detoured) only carries the
//         run-time id of the mission object (+624); that id is the fallback for an objective that was not noted.
//         A parameter object asked for outside that handler for an objective without state gets a state too
//         (default definition), and a McEvent type 4 for an objective without state makes one on the spot (the
//         play counter is read back from the item id): no request is refused only because the state is missing.
//     the game:
//       - McEvent handler 0x675790 detoured: type 4 (the object id is the one the area "mission" read) on a kind 30
//         objective of a running mission -> score (wire_eatitem.h eat_item), McEatItemPoint to every team with that
//         team's total, McTeamPoint when the mission has more than one team, McUpdateTime +5000 at every 10th item
//         of a combo, and at the target the server's own "objective achieved" 0x66D000 for the eater's team.
//         Then the 580 handler runs (it has no type 4 branch and releases the packet).
//     the time limit (round 11b, switch mission_eat_time; specs-20261125\mission-time-limit.md D1 / D2):
//       - McTimeout handler 0x677230 detoured: for a mission with a kind 30 objective the sender's team is failed by
//         the server's own 0x66C630 (the 627 client sends no "failed" event for such a mission, and the 580 handler
//         only lowers the gauge); the 580 body is not run for it. Other missions: the 580 handler, untouched.
//       - the same failure when an eat item event arrives after the limit + 5 s by the server's clock;
//         McUpdateTime +5000 is added to the server's limit (mission +648) of a timed mission as well.
//       - accept time 0x66CA70 detoured: an eat item mission whose distance (+656, MqAccept +40) is 0 gets the length
//         of its route before the 580 code runs (without it the reward falls back to a distance made up from the
//         time: up to 9 km for 300 s).
// Definitions: built in (one route of 48 spots on the traffic lanes per mission 6200..6202, the route of 6200 for
// every other mission, target 300; eatitem_builtin.inc, made by gen-missioneat627.py) or MissionEatItem.txt next to
// the EXE, whose blocks replace them (wire_eatitem.h).
// ARBITRARY rules throughout: the 627 server's rules are not known (features\arbitrary-rules.csv 13-mission).
#include <cstdio>

#include "../common/log.h"
#include "gs.h"
#include "h_mission.h"
#include "hook_table_eatitem.h"
#include "hook_table_mission.h"
#include "hook_table_reg.h"
#include "s4.h"
#include "wire_eatitem.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);           // thiscall(this, one stack arg) retn 4
typedef int(__fastcall* Method2)(void* self, void* edx, void* a, void* b);  // thiscall(this, two stack args) retn 8

// ---- 580 object fields (static: 0x675790, 0x66D000, 0x68BA80, 0x68BD90) ------------------------------------------------
const uintptr_t kMissionLock = 712;        // CRITICAL_SECTION (0x73E280 / 0x73E2C0 enter / leave it)
const uintptr_t kMissionState = 612;       // 4 = running
const uintptr_t kMissionId = 624;          // run-time id (what the mission packets carry at +20)
const uintptr_t kMissionDefId = 520;       // definition id = first dword of the definition record (0x668C63..)
const uintptr_t kMissionTeamCount = 468;
const uintptr_t kMissionObjBegin = 528, kMissionObjEnd = 532;  // vector of objective pointers
const uintptr_t kObjIndex = 12, kObjKind = 13, kObjMode = 15;  // MissionObjective / MOjtParamBase bytes
const uintptr_t kConnKr = 0xAD8;           // u8, 1 = the session's McEvent carries the MD5 check values
const uintptr_t kPacketMission = 20;       // MissionPacket
const uintptr_t kEventType = 24, kEventObjective = 28, kEventCheckA = 32, kEventCheckB = 40;  // McEvent
const uint8_t kMcEventTypeEat = 4;         // McEvent type of the 627 client: an item of the objective was eaten
const uintptr_t kServerClock = 0x96D350;   // function pointer: millisecond tick
const uintptr_t kServerTime = 0x963940;    // time object: +12 = offset added to a tick (0x46C3F0)
// round 11b (static: 0x66CA70, 0x66AEA0.., 0x677230, 0x66C630, 0x66E220, 0x66C5A0)
const uintptr_t kMissionTimeMode = 640;    // u8, 1..4 (3 = no limit)
const uintptr_t kMissionStart = 644;       // u32 tick of the start (state 4)
const uintptr_t kMissionLimitMs = 648;     // u32
const uintptr_t kMissionTimeoutFlag = 652; // u8, set by the 580 McTimeout handler
const uintptr_t kMissionDistance = 656;    // f32, metres
const uintptr_t kMissionTeams = 0x18C;     // + 4 x team number 1..16: team object or null
const uintptr_t kTeamState = 12, kTeamComplete = 0x30;
const uintptr_t kEmptyCString = 0x9622FC;  // CString, default-constructed by the EXE at start

// MOjtParamEatItemPoint object of the DLL: MOjtParamBase (36 bytes) + the definition and the id salt
const uintptr_t kParamDef = 36, kParamSalt = 40;
const size_t kParamSize = 44;

DerivedClass* g_param_class = nullptr;
DerivedClass* g_eat_class = nullptr;
DerivedClass* g_team_class = nullptr;
DerivedClass* g_time_class = nullptr;
EatDefs* g_defs = nullptr;  // filled in DllMain, read-only afterwards

// ---- state per objective object ------------------------------------------------------------------------------------------
// Objective objects are made per mission by the factory, so the pointer identifies one play of one objective. The
// entry is made when the parameter object is made (mission creation) and found again by the McEvent handler.
SRWLOCK g_lock = SRWLOCK_INIT;
std::map<void*, EatState>* g_states = nullptr;
volatile long g_salt = 0;
const uint64_t kStateReuseMs = 120000;       // a second parameter object for the same untouched objective: same ids
const uint64_t kStateMaxAgeMs = 6 * 3600000; // forgotten after this (missions end long before)
const size_t kStatePurgeAt = 512;

struct Locked {
    Locked() { AcquireSRWLockExclusive(&g_lock); }
    ~Locked() { ReleaseSRWLockExclusive(&g_lock); }
};

__declspec(thread) uint32_t t_make_mission = 0;  // run-time mission id of the MqMakeMission this thread is handling
__declspec(thread) bool t_in_make_mission = false;
__declspec(thread) uint32_t t_def_mission = 0;   // definition id of the mission this thread is initialising (0x668C40)
__declspec(thread) bool t_in_mission_init = false;

// objective -> definition mission id; made in install_kind30_pair (the base initialiser hook fills it whatever the
// switch says), under g_lock
EatObjectiveMissions* g_obj_missions = nullptr;
volatile long g_obj_missions_emptied = 0;

void note_objective_mission(void* objective, uint32_t def_mission) {
    bool kept;
    {
        Locked l;
        kept = g_obj_missions->note(objective, def_mission);
    }
    if (!kept && InterlockedIncrement(&g_obj_missions_emptied) <= 3)
        log_printf("eat item: the objective -> mission table reached %u entries and was emptied (objectives built "
                   "before this use the default definition)", (unsigned)EatObjectiveMissions::kMax);
}
// Definition id of the mission `objective` was built for; `fallback` when the objective was not noted.
uint32_t def_mission_of(void* objective, uint32_t fallback, bool* noted) {
    Locked l;
    return eat_def_mission(*g_obj_missions, objective, fallback, noted);
}

// Returns the salt of the objective's state, creating / resetting it (under the lock).
uint32_t state_for_new_param(void* objective, const EatDef* def, uint32_t index) {
    const uint64_t now = GetTickCount64();
    Locked l;
    if (g_states->size() >= kStatePurgeAt)
        for (auto it = g_states->begin(); it != g_states->end();)
            it = (now - it->second.created_ms > kStateMaxAgeMs) ? g_states->erase(it) : ++it;
    EatState& st = (*g_states)[objective];
    if (st.def == def && st.salt != 0 && !st.touched && now - st.created_ms <= kStateReuseMs) return st.salt;
    st = EatState();
    st.def = def;
    st.objective = index;
    st.salt = (uint32_t)InterlockedIncrement(&g_salt);
    st.created_ms = now;
    return st.salt;
}
// The state of an objective that is being played (a parameter object asked for outside the mission creation, as the
// server's 0x66D000 does for time attack missions): nothing is created or reset. False when there is none.
bool state_of_running(void* objective, const EatDef** def, uint32_t* salt) {
    Locked l;
    auto it = g_states->find(objective);
    if (it == g_states->end()) return false;
    *def = it->second.def;
    *salt = it->second.salt;
    return true;
}

// The state of an objective whose McEvent arrived without one (under the lock; `def` is the definition of the
// mission, `salt` the play counter read back from the item id).
EatState& state_on_the_spot(void* objective, const EatDef* def, uint32_t index, uint32_t salt) {
    EatState& st = (*g_states)[objective];
    st = EatState();
    st.def = def;
    st.objective = index;
    st.salt = salt;
    st.created_ms = GetTickCount64();
    return st;
}

// ---- kind 30 in the 580 objective code -----------------------------------------------------------------------------------
// Replaces `movzx ecx, byte [eax]` / `mov [ebp-1ACh], ecx` at 0x6684B3 (eax = record, ebp = frame of 0x6684A0; the
// frame is `sub esp,1ECh` deep, so the return address of the call lies below every local). eax and the frame are
// kept; ecx is the kind as before; the flags are not read by what follows (mov / sub).
__declspec(naked) void stub_mission_obj_kind() {
    __asm {
        movzx ecx, byte ptr [eax]
        cmp ecx, 30
        jne keep
        mov ecx, 0x13
    keep:
        mov dword ptr [ebp - 0x1AC], ecx
        ret
    }
}

// Handicap factory 0x687000 (no effect, see the top of the file): replaces `movzx edx, byte [ecx]` /
// `mov [ebp-294h], edx` at 0x6870AA (ecx = record, ebp = frame of 0x687000).
__declspec(naked) void stub_factory_kind() {
    __asm {
        movzx edx, byte ptr [ecx]
        cmp edx, 30
        jne keep
        mov edx, 0x13
    keep:
        mov dword ptr [ebp - 0x294], edx
        ret
    }
}

Method1 g_base_init = nullptr;
volatile long g_kind_logged = 0;

int __fastcall hook_base_init(void* objective, void*, void* record) {
    if (!record || *(const uint8_t*)record != kEatKind) return g_base_init(objective, nullptr, record);
    uint8_t copy[kObjectiveRecordSize];
    eat_server_record(record, copy);
    const int result = g_base_init(objective, nullptr, copy);
    *((uint8_t*)objective + kObjKind) = kEatKind;
    if (t_in_mission_init) note_objective_mission(objective, t_def_mission);
    if (InterlockedIncrement(&g_kind_logged) <= 8) {
        if (t_in_mission_init)
            log_printf("eat item: objective of kind 30 built (mode %u) for mission definition %u (first 8 logged)",
                       (unsigned)*((const uint8_t*)objective + kObjMode), (unsigned)t_def_mission);
        else
            log_printf("eat item: objective of kind 30 built (mode %u) outside the mission initialiser (first 8 logged)",
                       (unsigned)*((const uint8_t*)objective + kObjMode));
    }
    return result;
}

// Mission initialiser 0x668C40, thiscall(mission, run-time id, definition record*) retn 8. It stores *definition at
// mission +520 and builds one objective per record of the definition (0x6684A0 -> init slot -> 0x68BA80, hooked
// above). The definition id is kept for the duration, restored also when the initialiser leaves by an exception.
typedef int(__fastcall* MissionInit)(void* mission, void* edx, uint32_t runtime_id, const void* definition);
MissionInit g_mission_init = nullptr;

int __fastcall hook_mission_init(void* mission, void*, uint32_t runtime_id, const void* definition) {
    struct Scope {
        uint32_t id = t_def_mission;
        bool in = t_in_mission_init;
        ~Scope() {
            t_def_mission = id;
            t_in_mission_init = in;
        }
    } scope;
    if (definition) {  // null: the initialiser stops in its own int 3; nothing to note
        t_def_mission = *(const uint32_t*)definition;
        t_in_mission_init = true;
    }
    return g_mission_init(mission, nullptr, runtime_id, definition);
}

Method1 g_deal_make_param = nullptr;

// For the log: "default" (definition 0), "built-in" (the mission's compiled route), "own" (its block of the file).
const char* def_name(const EatDef* def) {
    return def == &g_defs->defs[0] ? "default" : def->builtin ? "built-in" : "own";
}

void* __cdecl param_factory() { return reg::new_packet(kParamSize, g_param_class->vftable()); }

// thiscall(objective, counted pointer* out) retn 4; returns `out`, *out holding one reference.
int __fastcall hook_deal_make_param(void* objective, void*, void* out) {
    if (*((const uint8_t*)objective + kObjKind) != kEatKind || !g_param_class)
        return g_deal_make_param(objective, nullptr, out);
    uint8_t* p = (uint8_t*)param_factory();
    if (!p) {
        log_printf("eat item: no memory for the parameter object: the 580 object is sent instead");
        return g_deal_make_param(objective, nullptr, out);
    }
    ((Method1)kParamBaseFill.addr)(objective, nullptr, p);
    const uint32_t index = *((const uint8_t*)objective + kObjIndex);
    const EatDef* def = &g_defs->defs[0];
    uint32_t salt = 0;
    if (t_in_make_mission) {
        // The key of MissionEatItem.txt is the definition id noted when the objective was built; the run-time id of
        // the request is only the fallback (it never equals a MissionList id except by accident).
        bool noted = false;
        const uint32_t def_mission = def_mission_of(objective, t_make_mission, &noted);
        def = g_defs->find(def_mission, index);
        salt = state_for_new_param(objective, def, index);
        log_printf("eat item: mission %u (definition %u%s) objective %u: %u spot(s), target %u, style %u (%s "
                   "definition), id salt %u",
                   (unsigned)t_make_mission, (unsigned)def_mission, noted ? "" : ": NOT noted, run-time id used",
                   (unsigned)index, (unsigned)def->spots.size(), (unsigned)def->target, (unsigned)def->style,
                   def_name(def), (unsigned)salt);
    } else if (!state_of_running(objective, &def, &salt) || !def) {
        // Outside MqMakeMission and no state yet: the definition of the noted mission (the default one when the
        // objective was not noted); the objective gets its state now and the McEvent that follows finds it.
        bool noted = false;
        const uint32_t def_mission = def_mission_of(objective, 0, &noted);
        def = noted ? g_defs->find(def_mission, index) : &g_defs->defs[0];
        salt = state_for_new_param(objective, def, index);
        log_printf("eat item: objective %u: parameter object made outside MqMakeMission, state made with the %s "
                   "definition (mission definition %u%s; %u spot(s), target %u), id salt %u",
                   (unsigned)index, def_name(def), (unsigned)def_mission,
                   noted ? "" : ", not noted", (unsigned)def->spots.size(), (unsigned)def->target, (unsigned)salt);
    }
    *(const EatDef**)(p + kParamDef) = def;
    *(uint32_t*)(p + kParamSalt) = salt;
    add_packet_ref(p);
    *(void**)out = p;
    return (int)(uintptr_t)out;
}

int __fastcall param_write(void* object, void*, void* serializer) {
    const uint8_t* p = (const uint8_t*)object;
    const int result = ((Method1)kParamBaseWrite.addr)(object, nullptr, serializer);
    const EatDef* def = *(const EatDef* const*)(p + kParamDef);
    if (!def) def = &g_defs->defs[0];  // an object made by the registrar's factory (never sent by the server)
    eat_param_write_tail(serializer, *def, *(const uint32_t*)(p + kParamSalt), p[kObjIndex]);
    return result;
}

Method2 g_make_mission = nullptr;

int __fastcall hook_make_mission(void* self, void*, void* conn, void* packet) {
    struct Scope {  // restored also when the handler leaves by an exception
        uint32_t mission = t_make_mission;
        bool in = t_in_make_mission;
        ~Scope() {
            t_make_mission = mission;
            t_in_make_mission = in;
        }
    } scope;
    t_make_mission = packet ? *(const uint32_t*)((const uint8_t*)packet + kPacketMission) : 0;
    t_in_make_mission = true;
    return g_make_mission(self, nullptr, conn, packet);
}

// ---- packets ---------------------------------------------------------------------------------------------------------------
int __fastcall eat_write(void* packet, void*, void* serializer) { return mc_eat_item_point_write(packet, serializer); }
int __fastcall team_write(void* packet, void*, void* serializer) { return mc_team_point_write(packet, serializer); }
int __fastcall time_write(void* packet, void*, void* serializer) { return mc_update_time_write(packet, serializer); }
void* __cdecl eat_factory() { return s4::new_packet(g_eat_class, kMcEatItemPointSize); }
void* __cdecl team_factory() { return s4::new_packet(g_team_class, kMcTeamPointSize); }
void* __cdecl time_factory() { return s4::new_packet(g_time_class, kMcUpdateTimeSize); }

bool init_eatitem() {
    g_param_class = reg::derive("MOjtParamEatItemPoint", kParamBaseVtbl.addr, 5);
    if (!g_param_class) return false;
    g_param_class->vftable()[2] = (void*)param_write;
    if (!reg::register_class("MOjtParamEatItemPoint", &g_param_class->type, (void*)param_factory, kOpParamEatItemPoint))
        return false;
    g_eat_class = s4::make_class("McEatItemPoint", nullptr, eat_write);
    g_team_class = s4::make_class("McTeamPoint", nullptr, team_write);
    g_time_class = s4::make_class("McUpdateTime", nullptr, time_write);
    return s4::register_class(g_eat_class, "McEatItemPoint", (void*)eat_factory, kOpMcEatItemPoint, nullptr) &&
           s4::register_class(g_team_class, "McTeamPoint", (void*)team_factory, kOpMcTeamPoint, nullptr) &&
           s4::register_class(g_time_class, "McUpdateTime", (void*)time_factory, kOpMcUpdateTime, nullptr);
}

// The senders take a counted pointer by value: one reference is added for the call and consumed by the callee.
void send_team(void* mission, void* packet, uint32_t team) {
    typedef void(__fastcall * Fn)(void* mission, void* edx, void* packet, uint32_t team);  // retn 8
    add_packet_ref(packet);
    ((Fn)kMissionTeamSend.addr)(mission, nullptr, packet, team);
}
void send_all(void* mission, void* packet) {
    typedef int(__fastcall * Fn)(void* mission, void* edx, void* packet, uint32_t zero);  // retn 8
    add_packet_ref(packet);
    ((Fn)kMissionSendAll.addr)(mission, nullptr, packet, 0);
}

uint32_t server_time_after(uint32_t ms) {
    typedef uint32_t(__stdcall * ClockFn)();
    const ClockFn clock = *(ClockFn*)kServerClock;
    if (!clock) return 0;
    return clock() + ms + *(const uint32_t*)(kServerTime + 12);
}

// ---- time limit (round 11b) -------------------------------------------------------------------------------------------------
bool g_eat_time = false;  // switch mission_eat_time, set in DllMain

// Under the mission lock (the vector grows while the mission is made).
bool has_eat_objective(const uint8_t* m) {
    const uint32_t begin = *(const uint32_t*)(m + kMissionObjBegin), end = *(const uint32_t*)(m + kMissionObjEnd);
    if (!begin || end < begin) return false;
    for (uint32_t at = begin; at + 4 <= end; at += 4) {
        const uint8_t* objective = *(const uint8_t* const*)(uintptr_t)at;
        if (objective && objective[kObjKind] == kEatKind) return true;
    }
    return false;
}

// Sum of the route lengths of the mission's kind 30 objectives: the definition the client was sent (the state of
// the objective), else the one of the mission's definition id.
float eat_mission_distance(const uint8_t* m) {
    const uint32_t begin = *(const uint32_t*)(m + kMissionObjBegin), end = *(const uint32_t*)(m + kMissionObjEnd);
    const uint32_t def_mission = *(const uint32_t*)(m + kMissionDefId);
    float sum = 0;
    if (!begin || end < begin) return 0;
    for (uint32_t at = begin; at + 4 <= end; at += 4) {
        uint8_t* objective = *(uint8_t* const*)(uintptr_t)at;
        if (!objective || objective[kObjKind] != kEatKind) continue;
        const EatDef* def = nullptr;
        uint32_t salt = 0;
        if (!state_of_running(objective, &def, &salt) || !def) def = g_defs->find(def_mission, objective[kObjIndex]);
        sum += eat_route_length(*def);
    }
    return sum;
}

// Fails the team of `conn` for the time limit with the server's own 0x66C630, called as the McEvent handler calls it
// (0x6758E1: a copy of the empty string by value, flag 0, value 0). Under the mission lock. Nothing is done when the
// mission is not running, the sender has no playing team, or that team already achieved every objective (a failure
// right after the success, or a second McTimeout, changes nothing). True when the failure was issued.
bool fail_for_time(void* mission, void* conn, const char* reason) {
    uint8_t* m = (uint8_t*)mission;
    const uint32_t mission_id = *(const uint32_t*)(m + kMissionId);
    const uint32_t state = *(const uint32_t*)(m + kMissionState);
    const uint32_t character = s4::character_id(conn);
    uint32_t team = 0;
    const uint8_t* team_object = nullptr;
    if (state == 4) {
        typedef uint32_t(__fastcall * TeamOfFn)(void* mission, void* edx, uint32_t character);
        team = ((TeamOfFn)kMissionTeamOf.addr)(mission, nullptr, character);  // 0: none, or its team has failed
        if (team >= 1 && team <= (uint32_t)kEatMaxTeams)
            team_object = *(const uint8_t* const*)(m + kMissionTeams + 4 * team);
    }
    const EatFailRule rule = eat_timeout_fail_rule(state, team_object != nullptr,
                                                   team_object ? team_object[kTeamState] : (uint8_t)0,
                                                   team_object ? team_object[kTeamComplete] : (uint8_t)0);
    if (rule != kEatFailNow) {
        log_printf("eat item: mission %u (state %u) character %u team %u: %s: not failed (%s)", (unsigned)mission_id,
                   (unsigned)state, (unsigned)character, (unsigned)team, reason, eat_fail_rule_text(rule));
        return false;
    }
    if (*(const uint32_t*)kEmptyCString == 0) {
        log_printf("eat item: mission %u: the server's empty string (0x9622FC) is not constructed: no failure issued",
                   (unsigned)mission_id);
        return false;
    }
    const uint32_t limit = *(const uint32_t*)(m + kMissionLimitMs);
    typedef void*(__fastcall * CopyFn)(void* slot, void* edx, const void* source);                    // retn 4
    typedef void(__fastcall * FailFn)(void* mission, void* edx, void* conn, uint32_t flag, uint32_t value,
                                      uint32_t text);                                                 // retn 10h
    uint32_t text = 0;  // CString by value: one pointer; the callee destroys it
    ((CopyFn)kCStringCopy.addr)(&text, nullptr, (const void*)kEmptyCString);
    ((FailFn)kMissionFail.addr)(mission, nullptr, conn, 0, 0, text);
    log_printf("eat item: mission %u character %u team %u: %s (limit %u ms): team failed, mission state %u -> %u",
               (unsigned)mission_id, (unsigned)character, (unsigned)team, reason, (unsigned)limit, (unsigned)state,
               (unsigned)*(const uint32_t*)(m + kMissionState));
    return true;
}

// Under the mission lock: the limit of a timed mission has passed by more than the margin on the server's clock.
bool mission_time_is_up(const uint8_t* m) {
    typedef uint32_t(__stdcall * ClockFn)();
    const ClockFn clock = *(ClockFn*)kServerClock;
    if (!clock) return false;
    return eat_time_is_up(m[kMissionTimeMode], *(const uint32_t*)(m + kMissionLimitMs),
                          *(const uint32_t*)(m + kMissionStart), clock());
}

// McTimeout handler 0x677230, thiscall(mission, connection, packet) retn 8. The 580 body releases the packet on every
// path; so does this one when it does not pass the request on.
Method2 g_mc_timeout = nullptr;

int __fastcall hook_mc_timeout(void* mission, void*, void* conn, void* packet) {
    if (!mission || !is_client(conn)) return g_mc_timeout(mission, nullptr, conn, packet);
    uint8_t* m = (uint8_t*)mission;
    CRITICAL_SECTION* lock = (CRITICAL_SECTION*)(m + kMissionLock);
    EnterCriticalSection(lock);
    const bool eat = has_eat_objective(m);
    if (eat) {
        if (*(const uint32_t*)(m + kMissionState) == 4) m[kMissionTimeoutFlag] = 1;  // as the 580 handler
        fail_for_time(mission, conn, "McTimeout");
    }
    LeaveCriticalSection(lock);
    if (!eat) return g_mc_timeout(mission, nullptr, conn, packet);
    if (packet) reg::release(packet);
    return 0;
}

// Time limit at accept 0x66CA70, thiscall(mission), result in al. Both callers hold the mission lock.
typedef int(__fastcall* AcceptTimeFn)(void* mission, void* edx);
AcceptTimeFn g_accept_time = nullptr;
volatile long g_distance_logged = 0;

int __fastcall hook_accept_time(void* mission, void*) {
    uint8_t* m = (uint8_t*)mission;
    if (m && *(const float*)(m + kMissionDistance) == 0.0f && has_eat_objective(m)) {
        const float distance = eat_mission_distance(m);
        if (distance > 0.0f) {
            *(float*)(m + kMissionDistance) = distance;
            if (InterlockedIncrement(&g_distance_logged) <= 8)
                log_printf("eat item: mission %u (definition %u): the client's distance is 0, route length %.1f m used "
                           "(first 8 logged)",
                           (unsigned)*(const uint32_t*)(m + kMissionId), (unsigned)*(const uint32_t*)(m + kMissionDefId),
                           (double)distance);
        }
    }
    return g_accept_time(mission, nullptr);
}

// ---- McEvent type 4 -----------------------------------------------------------------------------------------------------------
Method2 g_mc_event = nullptr;

// Under the mission lock. `objective_index` and `item` are the values of the packet.
void eat_event(void* mission, void* conn, uint32_t objective_index, uint64_t item) {
    uint8_t* m = (uint8_t*)mission;
    if (*(const uint32_t*)(m + kMissionState) != 4) return;
    const uint32_t begin = *(const uint32_t*)(m + kMissionObjBegin), end = *(const uint32_t*)(m + kMissionObjEnd);
    if (!begin || end < begin || objective_index >= (end - begin) / 4) return;
    uint8_t* objective = *(uint8_t**)(uintptr_t)(begin + 4 * objective_index);
    if (!objective || objective[kObjKind] != kEatKind) return;
    // round 11b: an item eaten after the time limit (a client that sent no McTimeout) scores nothing; its team fails
    if (g_eat_time && mission_time_is_up(m)) {
        fail_for_time(mission, conn, "eat item event after the time limit");
        return;
    }
    const uint32_t mission_id = *(const uint32_t*)(m + kMissionId);       // run-time id: what the packets carry
    const uint32_t def_mission = *(const uint32_t*)(m + kMissionDefId);   // definition id: the key of the definitions
    const uint32_t character = s4::character_id(conn);
    typedef uint32_t(__fastcall * TeamOfFn)(void* mission, void* edx, uint32_t character);
    const uint32_t team = ((TeamOfFn)kMissionTeamOf.addr)(mission, nullptr, character);
    uint32_t teams = *(const uint32_t*)(m + kMissionTeamCount);
    if (teams < team) teams = team;  // never fewer than the eater's own team

    EatResult r;
    int32_t totals[kEatMaxTeams + 1] = {};
    bool made_state = false;
    {
        Locked l;
        auto it = g_states->find(objective);
        if (it == g_states->end()) {
            // No state (it was forgotten, or the parameter object did not come from the DLL): made here with the
            // mission's definition and the play counter of the item id, so that the ids the client holds match.
            uint32_t salt = 0;
            if (!eat_salt_of_id(item, &salt)) {
                r.why = "no state for this objective and the item id is not one of the DLL's";
            } else {
                made_state = true;
                EatState& st =
                    state_on_the_spot(objective, g_defs->find(def_mission, objective_index), objective_index, salt);
                r = eat_item(st, character, team, item, GetTickCount64());
                memcpy(totals, st.team_total, sizeof(totals));
            }
        } else {
            r = eat_item(it->second, character, team, item, GetTickCount64());
            memcpy(totals, it->second.team_total, sizeof(totals));
        }
    }
    if (made_state)
        log_printf("eat item: mission %u (definition %u) objective %u: no state for this objective, made on the spot "
                   "(id salt %u of the item id)",
                   (unsigned)mission_id, (unsigned)def_mission, (unsigned)objective_index,
                   (unsigned)((item >> 32) & 0xFFFF));
    if (!r.accepted) {
        log_printf("eat item: mission %u objective %u character %u item %08X%08X refused: %s", (unsigned)mission_id,
                   (unsigned)objective_index, (unsigned)character, (unsigned)(item >> 32), (unsigned)item, r.why);
        return;
    }
    // McEatItemPoint: one object per team, because the total is the receiving team's own
    const uint32_t combo_end = r.combo ? server_time_after(kEatComboWindowMs) : 0;
    for (uint32_t t = 1; t <= teams && t <= (uint32_t)kEatMaxTeams; t++) {
        uint8_t* p = (uint8_t*)eat_factory();
        if (!p) break;
        McEatItemPointBody& b = *(McEatItemPointBody*)(p + kPacketHead);
        b.mission = mission_id;
        b.a = 0;
        b.character = character;
        b.objective = objective_index;
        b.spot = item;
        b.combo = r.combo;
        b.combo_end = combo_end;
        b.shown = r.shown;
        b.add = r.add;
        b.total = totals[t];
        add_packet_ref(p);
        send_team(mission, p, t);
        reg::release(p);
    }
    if (teams > 1) {
        uint8_t* p = (uint8_t*)team_factory();
        if (p) {
            McTeamPointBody& b = *(McTeamPointBody*)(p + kPacketHead);
            b.mission = mission_id;
            b.team = (uint8_t)team;
            b.point = (uint32_t)r.team_total;
            add_packet_ref(p);
            send_all(mission, p);
            reg::release(p);
        }
    }
    if (r.extend_time) {
        uint8_t* p = (uint8_t*)time_factory();
        if (p) {
            McUpdateTimeBody& b = *(McUpdateTimeBody*)(p + kPacketHead);
            b.mission = mission_id;
            b.delta_ms = kEatTimeBonusMs;
            add_packet_ref(p);
            send_all(mission, p);
            reg::release(p);
            // round 11b: the client adds the bonus to its limit; the server's limit follows (as 0x66D3E7 does for
            // an objective's reward time)
            if (g_eat_time && eat_timed_mode(m[kMissionTimeMode])) *(uint32_t*)(m + kMissionLimitMs) += kEatTimeBonusMs;
        }
    }
    log_printf("eat item: mission %u objective %u character %u team %u spot %d: %+d, combo %u, team total %d%s%s",
               (unsigned)mission_id, (unsigned)objective_index, (unsigned)character, (unsigned)team, r.spot, (int)r.add,
               (unsigned)r.combo, (int)r.team_total, r.extend_time ? ", time +5000" : "",
               r.reached ? ", target reached" : "");
    if (r.reached) {
        // The server's own path for an achieved objective. Its test 0x68BF20 lets only the team leader through in
        // mode 0 and wants every member in mode 2; any other mode value passes and marks the eater's team only
        // (0x68BE10), mode 1 marks every team. Mode 1 is kept, 0 and 2 are replaced for the duration of the call.
        typedef char(__fastcall * SuccessFn)(void* mission, void* edx, void* conn, void* objective, uint32_t flag);
        const uint8_t mode = objective[kObjMode];
        if (mode != 1) objective[kObjMode] = 3;
        const char ok = ((SuccessFn)kObjectiveSuccess.addr)(mission, nullptr, conn, objective, 1);
        objective[kObjMode] = mode;
        log_printf("eat item: mission %u objective %u: objective success for team %u -> %d", (unsigned)mission_id,
                   (unsigned)objective_index, (unsigned)team, (int)ok);
    }
}

int __fastcall hook_mc_event(void* mission, void*, void* conn, void* packet) {
    if (packet && is_client(conn) && *((const uint8_t*)packet + kEventType) == kMcEventTypeEat) {
        const uint8_t* p = (const uint8_t*)packet;
        uint64_t item = 0;
        bool valid = mission_event_item(packet, &item);
        if (valid && *((const uint8_t*)conn + kConnKr) == 1) {
            // the 580 handler ends the session when the check values differ; then nothing is scored
            typedef char(__cdecl * VerifyFn)(void* packet, uint32_t* a, uint32_t* b);
            uint32_t a[2] = {0, 0}, b[2] = {0, 0};
            if (((VerifyFn)kMcEventVerify.addr)(packet, a, b) != 0)
                valid = memcmp(a, p + kEventCheckA, 8) == 0 && memcmp(b, p + kEventCheckB, 8) == 0;
        }
        if (valid) {
            CRITICAL_SECTION* lock = (CRITICAL_SECTION*)((uint8_t*)mission + kMissionLock);
            EnterCriticalSection(lock);
            eat_event(mission, conn, *(const uint32_t*)(p + kEventObjective), item);
            LeaveCriticalSection(lock);
        }
    }
    return g_mc_event(mission, nullptr, conn, packet);
}

void load_defs() {
    wchar_t path[MAX_PATH * 2];
    _snwprintf_s(path, _TRUNCATE, L"%lsMissionEatItem.txt", exe_dir());
    FILE* f = _wfopen(path, L"rb");
    if (!f) {
        log_printf("eat item: built-in definitions (%u mission route(s) on the traffic lanes; default %u spots, target "
                   "%u); no MissionEatItem.txt",
                   (unsigned)(g_defs->defs.size() - 1), (unsigned)g_defs->defs[0].spots.size(),
                   (unsigned)g_defs->defs[0].target);
        return;
    }
    std::string text;
    char chunk[4096];
    for (size_t n; text.size() < 1024 * 1024 && (n = fread(chunk, 1, sizeof(chunk), f)) > 0;) text.append(chunk, n);
    fclose(f);
    std::string error;
    if (!parse_eat_defs(text.data(), text.size(), g_defs, &error)) {
        log_printf("eat item: MissionEatItem.txt %s: the built-in definitions are used", error.c_str());
        return;
    }
    unsigned own = 0;
    for (const EatDef& d : g_defs->defs) own += d.builtin ? 0 : 1;
    log_printf("eat item: MissionEatItem.txt: %u definition(s) of the file, %u built-in left; default %u spots, target "
               "%u (%s)",
               own, (unsigned)g_defs->defs.size() - own, (unsigned)g_defs->defs[0].spots.size(),
               (unsigned)g_defs->defs[0].target, g_defs->defs[0].builtin ? "built-in" : "of the file");
}

}  // namespace

// 0x6684B3 (kind 30 built as a MiObjectiveDeal) + the detour of the base initialiser 0x68BA80: one unit. Every byte
// both rely on is compared first and nothing is written unless all of it matches, so the server never runs with one
// half (the crash would only move from 0x668B7D to the initialiser's breakpoint or back).
bool install_kind30_pair() {
    if (!g_obj_missions) g_obj_missions = new EatObjectiveMissions();  // before the hook that fills it
    if (!(expect(kMissionObjKindLoad) && expect(kMissionObjBound) && expect(kMissionObjDealIndex) &&
          expect(kMissionObjDealCase) && expect(kObjBaseInit) && expect(kObjBaseInitBound) && expect(kDealVtblSlots))) {
        log_printf("eat item: the kind 30 pair (0x6684B3 + 0x68BA80) is NOT installed: a MissionOJTList row of kind 30 "
                   "would end the server");
        return false;
    }
    uint8_t call_stub[9] = {0xE8, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90};
    const int32_t rel = (int32_t)((uintptr_t)stub_mission_obj_kind - (kMissionObjKindLoad.addr + 5));
    memcpy(call_stub + 1, &rel, 4);
    if (!detour(kObjBaseInit, (Method1)hook_base_init, &g_base_init)) return false;
    // The detour is in: a failure from here on would leave one half, and bootstrap ends the process for it.
    return patch_bytes("mission_objective_kind(0x6684B3)", kMissionObjKindLoad.addr, kMissionObjKindLoad.bytes, call_stub,
                       sizeof(call_stub));
}

// Switches of this area (development only): mission_eat_item, mission_eat_time (the time limit; needs the first).
// The kind 30 pair is installed whatever they say.
bool install_eatitem() {
    const bool pair = install_kind30_pair();
    if (!dev_switch(L"mission_eat_item")) {
        if (pair)
            log_printf("eat item: mission_eat_item=0: only the kind 30 pair is installed (objectives of kind 30 are "
                       "built and sent as MiObjectiveDeal; no eat item packets)");
        return pair;
    }
    g_defs = new EatDefs();
    g_states = new std::map<void*, EatState>();
    load_defs();
    bool ok = pair && expect(kObjFactoryBound) && expect(kParamBaseVtbl) &&
              expect(kParamBaseWrite) && expect(kParamBaseFill) && expect(kMissionStateTest) && expect(kMcEventKrFlag) &&
              expect(kMcEventVerify) && expect(kObjectiveSuccess) && expect(kMissionSendAll) && expect(kMissionTeamOf) &&
              expect(kServerTimeAdd) && expect(kPacketVtbl);
    // 0x6870AA (handicap factory, no effect): call stub (5 bytes) + 4 x nop over the two instructions that load and
    // store the kind
    uint8_t call_stub[9] = {0xE8, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90};
    const int32_t rel = (int32_t)((uintptr_t)stub_factory_kind - (kObjFactoryKindLoad.addr + 5));
    memcpy(call_stub + 1, &rel, 4);
    ok = patch_bytes("objective_factory_kind(0x6870AA)", kObjFactoryKindLoad.addr, kObjFactoryKindLoad.bytes, call_stub,
                     sizeof(call_stub)) &&
         ok;
    ok = detour(kDealMakeParam, (Method1)hook_deal_make_param, &g_deal_make_param) && ok;
    ok = detour(kMakeMissionHandler, (Method2)hook_make_mission, &g_make_mission) && ok;
    // round 10: the definition id of the mission whose objectives are being built (the three facts the hook stands on:
    // the definition's first dword goes to +520, the run-time id to +624, and the objectives are built by 0x6684A0)
    ok = expect(kMissionInitDefId) && expect(kMissionInitRuntimeId) && expect(kMissionInitBuildObjective) && ok;
    ok = detour(kMissionInit, (MissionInit)hook_mission_init, &g_mission_init) && ok;
    ok = detour(kMcEventHandler, (Method2)hook_mc_event, &g_mc_event) && ok;
    // round 11b: the time limit of an eat item mission (McTimeout -> failure, late item -> failure, route length as
    // the distance). Every fact the three stand on is compared first.
    if (dev_switch(L"mission_eat_time")) {
        const bool facts = expect(kMcTimeoutStateTest) && expect(kMcTimeoutFlag) && expect(kMissionFail) &&
                           expect(kMissionFailCall) && expect(kCStringCopy) && expect(kEmptyCStringInit) &&
                           expect(kTeamSlotRead) && expect(kTeamStateFailed) && expect(kTeamStateSuccess) &&
                           expect(kTeamCompleteFlag) && expect(kMissionStartTick) && expect(kClockNow) &&
                           expect(kAcceptDistance) && expect(kAcceptTimeMode) && expect(kAcceptTimeLimit);
        ok = facts && ok;
        if (facts) {
            ok = detour(kMcTimeoutHandler, (Method2)hook_mc_timeout, &g_mc_timeout) && ok;
            ok = detour(kAcceptTime, (AcceptTimeFn)hook_accept_time, &g_accept_time) && ok;
            g_eat_time = true;
        }
    } else {
        log_printf("eat item: mission_eat_time=0: an eat item mission does not end when its time runs out, and its "
                   "reward distance is the one the 580 server makes up");
    }
    reg::at_init("mission_eat_item", init_eatitem);
    return ok;
}

}  // namespace gs
}  // namespace rc627
