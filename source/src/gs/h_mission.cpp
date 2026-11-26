// rc627gs area "mission".
//   party_npc_state    PcPartyMissionNpcState element writer 0x422EA0: 10 more bytes per element for client
//                      connections (patch list C18; no JS prototype)
//   mission_accept     MqAccept read 0x429030: 627 field order + token removed (B04); MrAccept write 0x4292A0: 627
//                      field order (C14)
//   mission_make       MrMakeMission write 0x4232C0: three u32 appended (C11); team member element 0x494590: 627
//                      layout, +18 bytes (C10); MrMakeMissionFail vtable slot 0x8D7B98: u32, u32, empty string
//                      appended (C12; the shared writer 0x45F1A0 is not touched)
//   mission_success    McObjectiveSuccess write 0x4296C0: team u32 appended (C09), the team comes from the detour of
//                      the team sender 0x66DD80; MrSuccess write 0x429E60: four empty lists appended (C13)
//   mission_event      McEvent read 0x42A5F0 / write 0x42A7D0: the 8 bytes of type 4 (B03)
// Every writer runs inside the send loop of the connection the packet goes to and every reader inside its receive
// loop, so out_conn() / in_conn() tell whether the peer is a 627 client; other servers keep the 580 layout.
// 0x422EA0 has one caller (0x427E51 in the list writer 0x427DF0 of that packet); the packet is serialised inside the
// send loop of each connection it is queued to (the broadcast 0x513480 queues the object per connection).
// Prototype: packets627-wire.js (MqAccept, MrAccept, member element, MrMakeMission, MrMakeMissionFail,
// McObjectiveSuccess, MrSuccess: none of them verified live). Where the rule differs from the prototype the
// specification is followed: member element layout (wire_mission.h) and the McObjectiveSuccess team (prototype: 0).
#include <vector>

#include "../codec/mission_codec.h"
#include "../common/log.h"
#include "gs.h"
#include "h_mission.h"
#include "hook_table_car.h"
#include "hook_table_mission.h"
#include "hook_table_wire.h"
#include "wire_mission.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);  // thiscall(this, one stack arg) retn 4
typedef void*(__cdecl* ElementWriteFn)(void* serializer, void* element);
typedef void*(__cdecl* WriteWideFn)(void* serializer, const void* cstring_field);

const uintptr_t kMcObjectiveSuccessVtbl = 0x8D7CC0;

void log_first(volatile long* counter, const char* text) {
    if (InterlockedIncrement(counter) <= 3) log_printf("mission: %s (first 3 logged)", text);
}

// ---- PcPartyMissionNpcState -------------------------------------------------------------------------------------------
ElementWriteFn g_party_npc_element = nullptr;
volatile long g_party_npc_logged = 0;

void* __cdecl hook_party_npc_element(void* serializer, void* element) {
    const bool client = is_client(out_conn());
    void* result = g_party_npc_element(serializer, element);
    if (client) {
        append_party_npc_element(serializer);
        log_first(&g_party_npc_logged, "PcPartyMissionNpcState element written with the 627 tail");
    }
    return result;
}

// ---- MqAccept (incoming) ----------------------------------------------------------------------------------------------
__declspec(thread) std::vector<uint8_t>* t_keep = nullptr;
Method1 g_accept_read = nullptr;
volatile long g_accept_read_logged = 0;

int __fastcall hook_accept_read(void* packet, void*, void* serializer) {
    if (!is_client(in_conn())) return g_accept_read(packet, nullptr, serializer);
    if (!t_keep) t_keep = new std::vector<uint8_t>();  // lives as long as the thread: see adapt_incoming
    AdaptReport rep;
    int result = adapt_incoming(serializer, codec::normalize_mission_accept, *t_keep, &rep,
                                [&]() { return g_accept_read(packet, nullptr, serializer); });
    if (rep.outcome == kAdaptConverted && rep.complete) {
        if (InterlockedIncrement(&g_accept_read_logged) <= 3)
            log_printf("mission: MqAccept converted %u -> %u bytes (mission %u, accept %u) (first 3 logged)",
                       (unsigned)rep.input_bytes, (unsigned)rep.legacy_bytes,
                       (unsigned)*(const uint32_t*)((const uint8_t*)packet + 20),
                       (unsigned)*((const uint8_t*)packet + 24));
    } else if (rep.outcome == kAdaptConverted) {
        log_printf("mission: MqAccept converted body not fully consumed by the 580 reader");
    } else {
        log_printf("mission: MqAccept request rejected: %s [input %u bytes]", rep.message.c_str(),
                   (unsigned)rep.input_bytes);
    }
    return result;
}

// ---- MrAccept ---------------------------------------------------------------------------------------------------------
Method1 g_accept_write = nullptr;
volatile long g_accept_write_logged = 0;

int __fastcall hook_accept_write(void* packet, void*, void* serializer) {
    if (!is_client(out_conn())) return g_accept_write(packet, nullptr, serializer);
    log_first(&g_accept_write_logged, "MrAccept written in the 627 field order");
    return mr_accept_write((const uint8_t*)packet, serializer);
}

// ---- MrMakeMission, member element, MrMakeMissionFail -----------------------------------------------------------------
Method1 g_make_write = nullptr;
ElementWriteFn g_member_write = nullptr;
volatile long g_make_logged = 0, g_member_logged = 0, g_fail_logged = 0;

int __fastcall hook_make_write(void* packet, void*, void* serializer) {
    const bool client = is_client(out_conn());
    int result = g_make_write(packet, nullptr, serializer);
    if (client) {
        append_make_mission(serializer);
        log_first(&g_make_logged, "MrMakeMission written with the 627 tail (3 x u32 0)");
    }
    return result;
}

void* __cdecl hook_member_write(void* serializer, void* element) {
    if (!is_client(out_conn())) return g_member_write(serializer, element);
    log_first(&g_member_logged, "team member element written in the 627 layout");
    return mission_member_write(serializer, (const uint8_t*)element, (WriteWideFn)kSerializeString.addr);
}

int __fastcall slot_make_fail_write(void* packet, void*, void* serializer) {
    const Method1 shared = (Method1)kSharedResultWrite.addr;
    const bool client = is_client(out_conn());
    int result = shared(packet, nullptr, serializer);
    if (client) {
        append_make_mission_fail(serializer);
        if (InterlockedIncrement(&g_fail_logged) <= 3)
            log_printf("mission: MrMakeMissionFail written with the 627 tail (reason %u) (first 3 logged)",
                       (unsigned)*((const uint8_t*)packet + 24));
    }
    return result;
}

// ---- McObjectiveSuccess, MrSuccess ----------------------------------------------------------------------------------
// The team a McObjectiveSuccess is for is only known where it is sent: 0x66D000 builds one packet per team and hands
// it to 0x66DD80(packet, team number). The 0x30 byte object has no member for it, so the number is kept beside the
// object until its writer runs (one writer call per member of that team).
typedef void(__fastcall* TeamSendFn)(void* mission, void* edx, void* packet, uint32_t team);
TeamSendFn g_team_send = nullptr;
Method1 g_objective_write = nullptr;
Method1 g_success_write = nullptr;
KeyedSlots<uint32_t> g_objective_team;
volatile long g_objective_logged = 0, g_success_logged = 0;

void __fastcall hook_team_send(void* mission, void*, void* packet, uint32_t team) {
    if (packet && *(const uintptr_t*)packet == kMcObjectiveSuccessVtbl) g_objective_team.put((uintptr_t)packet, team);
    g_team_send(mission, nullptr, packet, team);
}

int __fastcall hook_objective_write(void* packet, void*, void* serializer) {
    const bool client = is_client(out_conn());
    int result = g_objective_write(packet, nullptr, serializer);
    if (client) {
        uint32_t team = 0;
        const bool known = g_objective_team.get((uintptr_t)packet, &team);
        append_objective_success(serializer, team);
        if (!known)
            log_printf("mission: McObjectiveSuccess written with team 0: the packet did not pass the team sender");
        else if (InterlockedIncrement(&g_objective_logged) <= 3)
            log_printf("mission: McObjectiveSuccess written with team %u (objective %u) (first 3 logged)",
                       (unsigned)team, (unsigned)*(const uint32_t*)((const uint8_t*)packet + 24));
    }
    return result;
}

int __fastcall hook_success_write(void* packet, void*, void* serializer) {
    const bool client = is_client(out_conn());
    int result = g_success_write(packet, nullptr, serializer);
    if (client) {
        append_mission_success(serializer);
        log_first(&g_success_logged, "MrSuccess written with the 627 tail (4 empty lists)");
    }
    return result;
}

// ---- McEvent -------------------------------------------------------------------------------------------------------------
// The 8 bytes of a type 4 event are kept beside the packet object, in case the server sends that object on (the
// 580 server has no send of McEvent; the writer hook only keeps the two directions symmetric).
Method1 g_event_read = nullptr;
Method1 g_event_write = nullptr;
KeyedSlots<uint64_t> g_event_item;
volatile long g_event_read_logged = 0, g_event_write_logged = 0;

int __fastcall hook_event_read(void* packet, void*, void* serializer) {
    const bool client = is_client(in_conn());
    int result = g_event_read(packet, nullptr, serializer);
    if (client) {
        uint64_t item = 0;
        if (mc_event_read_tail(serializer, (const uint8_t*)packet, &item)) {
            g_event_item.put((uintptr_t)packet, item);
            if (InterlockedIncrement(&g_event_read_logged) <= 3)
                log_printf("mission: McEvent type 4 read with its 8 byte tail (mission %u, objective %u, item 0x%08X%08X)"
                           " (first 3 logged)",
                           (unsigned)*(const uint32_t*)((const uint8_t*)packet + 20),
                           (unsigned)*(const uint32_t*)((const uint8_t*)packet + 28), (unsigned)(item >> 32),
                           (unsigned)item);
        } else {
            g_event_item.erase((uintptr_t)packet);  // the address may have held a type 4 event before
        }
    }
    return result;
}

int __fastcall hook_event_write(void* packet, void*, void* serializer) {
    const bool client = is_client(out_conn());
    int result = g_event_write(packet, nullptr, serializer);
    if (client) {
        uint64_t item = 0;
        g_event_item.get((uintptr_t)packet, &item);
        if (mc_event_write_tail(serializer, (const uint8_t*)packet, item))
            log_first(&g_event_write_logged, "McEvent type 4 written with its 8 byte tail");
    }
    return result;
}

}  // namespace

bool mission_event_item(void* packet, uint64_t* item) { return g_event_item.get((uintptr_t)packet, item); }

// Switches of this area (development only): party_npc_state, mission_accept, mission_make, mission_success,
// mission_event.
bool install_mission() {
    bool ok = true;
    if (dev_switch(L"party_npc_state")) {
        ok = expect(kPartyNpcElementCall) && ok;
        ok = detour(kPartyNpcElementWrite, (ElementWriteFn)hook_party_npc_element, &g_party_npc_element) && ok;
    }
    if (dev_switch(L"mission_accept")) {
        ok = detour(kMqAcceptRead, (Method1)hook_accept_read, &g_accept_read) && ok;
        ok = detour(kMrAcceptWrite, (Method1)hook_accept_write, &g_accept_write) && ok;
    }
    if (dev_switch(L"mission_make")) {
        ok = expect(kMissionMemberCall) && expect(kSerializeString) && expect(kSharedResultWrite) && ok;
        ok = detour(kMrMakeMissionWrite, (Method1)hook_make_write, &g_make_write) && ok;
        ok = detour(kMissionMemberWrite, (ElementWriteFn)hook_member_write, &g_member_write) && ok;
        ok = patch_u32("MrMakeMissionFail_slot2(0x45F1A0->DLL)", kMrMakeMissionFailSlot.addr,
                       (uint32_t)kSharedResultWrite.addr, (uint32_t)(uintptr_t)slot_make_fail_write) &&
             ok;
    }
    if (dev_switch(L"mission_success")) {
        ok = detour(kMissionTeamSend, (TeamSendFn)hook_team_send, &g_team_send) && ok;
        ok = detour(kMcObjectiveSuccessWrite, (Method1)hook_objective_write, &g_objective_write) && ok;
        ok = detour(kMrSuccessWrite, (Method1)hook_success_write, &g_success_write) && ok;
    }
    if (dev_switch(L"mission_event")) {
        ok = detour(kMcEventRead, (Method1)hook_event_read, &g_event_read) && ok;
        ok = detour(kMcEventWrite, (Method1)hook_event_write, &g_event_write) && ok;
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
