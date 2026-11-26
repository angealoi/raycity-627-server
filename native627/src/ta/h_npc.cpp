// rc627ta: 580 -> 627 KR wire conversion of the PcAddNpc entry (patch list C17).
//
// The 627 client reads u8,u8,u16,u16 after the u16 at entry+50 and before the job list (client reader 0x412421, same
// class as GameServer's C15 and RaceAgent's C16). The entry writer 0x4095A0 calls the job list writer 0x409CB0 at
// 0x4096B7 right at that position, so that call's target is replaced: six bytes first, then the original writer.
// Only while the current thread serializes for a ClientTcpCommunicator (agent.cpp); every other path keeps 580 bytes.
//
// The 580 TrafficAgent registers PcAddNpc but no code that constructs or sends it was found
// (analysis-v2\10-server580\TrafficAgent\overview.md 5), so this conversion has no known trigger.
#include "../common/log.h"
#include "ta.h"

namespace rc627 {
namespace ta {
namespace {

typedef void*(__cdecl* ArchiveFn)(void* archive, void* object);  // cdecl(archive, x) returns the archive
ArchiveFn g_npc_joblist = nullptr;                               // 0x409CB0, the call target that was replaced
volatile LONG g_npc_count = 0;

void* __cdecl hook_npc_joblist(void* archive, void* list) {
    bool converted;
    void* result = agent::npc_joblist_write(archive, list, agent::writing_to_client(), &converted,
                                            [&]() { return g_npc_joblist(archive, list); });
    LONG n;
    if (converted && agent::should_log(&g_npc_count, &n))
        log_printf("npc: entry #%ld kind=%u inserted 6 bytes", n, (unsigned)agent::npc_kind_of_list(list));
    return result;
}

}  // namespace

bool install_npc(const Features& f) {
    if (!f.npc) return true;
    // the call must still be the one inside the entry writer that passes (archive, entry+0x34)
    bool ok = agent::expect(kNpcEntryWrite);
    ok = agent::expect(kNpcEntryCall) && ok;
    ok = agent::expect(kNpcJobListArgs) && ok;
    if (!ok) return false;
    return agent::replace_call(kNpcJobListCall, kNpcJobListWrite, (void*)hook_npc_joblist, (void**)&g_npc_joblist);
}

}  // namespace ta
}  // namespace rc627
