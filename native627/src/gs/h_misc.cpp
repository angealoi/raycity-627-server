// rc627gs area "misc" (stage 3).
//   match_fee        PqNotifyMatchFee read 0x40B3A0: the trailing u8 of the 627 reply read and dropped (patch list B14,
//                    GameServer side; the RaceAgent side is in rc627ra)
//   block_580_only   classes that are not in the registry of the 627 client are not queued to client connections
//                    (F02): the queue push call 0x762609 inside the enqueue 0x7625A0 goes through a class filter
// No JS prototype for either.
// F02: the twelve classes of the patch list are recognised by vtable. Whether each of them really reaches a client
// connection in the 580 server was only inferred from its send sites (analysis-v2 send-sites.csv); the filter makes
// that question harmless: on other connections (Center, agents) nothing changes.
#include "../common/log.h"
#include "gs.h"
#include "hook_table_core.h"
#include "hook_table_misc.h"
#include "wire_misc.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);  // thiscall(this, one stack arg) retn 4

// ---- PqNotifyMatchFee ----------------------------------------------------------------------------------------------
Method1 g_match_fee_read = nullptr;
volatile long g_match_fee_logged = 0;

int __fastcall hook_match_fee_read(void* packet, void*, void* serializer) {
    if (!is_client(in_conn())) return g_match_fee_read(packet, nullptr, serializer);
    uint8_t saver = 0;
    int result = match_fee_read(serializer, &saver, [&]() { return g_match_fee_read(packet, nullptr, serializer); });
    if (InterlockedIncrement(&g_match_fee_logged) <= 3)
        log_printf("misc: PqNotifyMatchFee read with the 627 trailing u8 (match %u, fee %u, flag %u) (first 3 logged)",
                   (unsigned)*(const uint32_t*)((const uint8_t*)packet + 20),
                   (unsigned)*(const uint32_t*)((const uint8_t*)packet + 24), (unsigned)saver);
    return result;
}

// ---- F02 ----------------------------------------------------------------------------------------------------------------
struct Blocked {
    const Site* slot;  // vtable slot 2
    const char* name;
    volatile long count;
};
Blocked g_blocked[] = {
    {&kVtPcNotifyAddGuildMember, "PcNotifyAddGuildMember", 0},
    {&kVtPcNotifyGuildExp, "PcNotifyGuildExp", 0},
    {&kVtPcNotifyGuildFuelChange, "PcNotifyGuildFuelChange", 0},
    {&kVtPcNotifyGuildGPChange, "PcNotifyGuildGPChange", 0},
    {&kVtPcNotifyGuildHistoryChange, "PcNotifyGuildHistoryChange", 0},
    {&kVtPcNotifyGuildMemberLevelUp, "PcNotifyGuildMemberLevelUp", 0},
    {&kVtPcNotifyZoneMasterChange, "PcNotifyZoneMasterChange", 0},
    {&kVtPcNotifyZoneTournamentScheduleChange, "PcNotifyZoneTournamentScheduleChange", 0},
    {&kVtPcAntiAddictConfig, "PcAntiAddictConfig", 0},
    {&kVtPcApplyGlobalGameEvent, "PcApplyGlobalGameEvent", 0},
    {&kVtPcSlaveMsg, "PcSlaveMsg", 0},
    {&kVtPqUseItemForGuild, "PqUseItemForGuild", 0},
};
const int kBlockedCount = sizeof(g_blocked) / sizeof(g_blocked[0]);
uintptr_t g_blocked_vtables[kBlockedCount];

char __fastcall hook_queue_push(void* conn, void*, void* packet) {
    const QueuePushFns fns = {(char(__fastcall*)(void*, void*, void*))kQueuePush.addr,
                              (int(__fastcall*)(void*, void*))kReleasePacket.addr};
    // the vtable is read before the push: the push may hand the packet to the sender, which may free it
    const uintptr_t vtable = packet ? *(const uintptr_t*)packet : 0;
    bool blocked = false;
    const char result =
        queue_push_filtered(conn, packet, is_client(conn), g_blocked_vtables, kBlockedCount, fns, &blocked);
    if (blocked) {
        for (int i = 0; i < kBlockedCount; i++) {
            if (g_blocked_vtables[i] != vtable) continue;
            const long n = InterlockedIncrement(&g_blocked[i].count);
            if (n <= 3 || n % 1000 == 0)
                log_printf("misc: %s not sent to a client connection: the class is not in the 627 client (%ld so far)",
                           g_blocked[i].name, n);
        }
    }
    return result;
}

}  // namespace

// Switches of this area (development only): match_fee, block_580_only.
bool install_misc() {
    bool ok = true;
    if (dev_switch(L"match_fee")) ok = detour(kMatchFeeRead, (Method1)hook_match_fee_read, &g_match_fee_read) && ok;
    if (dev_switch(L"block_580_only")) {
        for (int i = 0; i < kBlockedCount; i++) {
            ok = expect(*g_blocked[i].slot) && ok;
            g_blocked_vtables[i] = g_blocked[i].slot->addr - 8;
        }
        ok = expect(kQueuePush) && expect(kReleasePacket) && ok;
        ok = call_replace("queue_push_filter(0x762609)", kQueuePushCall.addr, kQueuePush.addr, (void*)hook_queue_push,
                          nullptr) &&
             ok;
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
