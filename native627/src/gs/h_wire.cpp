// rc627gs area "wire": body adapters on the 580 serializers.
//   a. incoming bodies (PqUserLogin, PqNewCharacter, PqChangeStage, PqBuyCar, QqReward): adapt_incoming
//      PcPerfomanceLog: two more u32 read after the statistics sub-structure (perf_stats_read)
//   b. outgoing appends: PrUserLogin time byte, QuestInfo trailing u16
//   c. PcAddNpc 6 bytes, StockCarDef 48 slots
//   d. login route: ClientTcpCommunicator vtable slot 27 -> 0x627240, then PcDynamicP2PFreqPacket to that connection
// Originals: login627-server.js, npc627-server.js, cache627-stock.py (see wire.h for the unit-tested parts).
#include <intrin.h>

#include <cstring>
#include <vector>

#include "../common/log.h"
#include "gs.h"
#include "h_questauto.h"
#include "h_slot48.h"
#include "hook_table_core.h"
#include "hook_table_wire.h"
#include "wire.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);  // thiscall(this, one stack arg) retn 4

__declspec(thread) std::vector<uint8_t>* t_keep = nullptr;

// ---- a. incoming ------------------------------------------------------------------------------------------------
struct AdaptSpec {
    const char* name;
    NormalizeFn normalize;
    Method1 original;
    volatile long converted_logged;
};

int adapt_entry(AdaptSpec& spec, void* self, void* serializer) {
    if (!is_client(in_conn())) return spec.original(self, nullptr, serializer);
    if (!t_keep) t_keep = new std::vector<uint8_t>();  // lives as long as the thread: see adapt_incoming
    AdaptReport rep;
    int result = adapt_incoming(serializer, spec.normalize, *t_keep, &rep,
                                [&]() { return spec.original(self, nullptr, serializer); });
    switch (rep.outcome) {
        case kAdaptDropped:
            log_printf("adapt %s: request dropped (627-only content): %s [input %u bytes]", spec.name,
                       rep.message.c_str(), (unsigned)rep.input_bytes);
            break;
        case kAdaptRejected:
            log_printf("adapt %s: request rejected: %s [input %u bytes]", spec.name, rep.message.c_str(),
                       (unsigned)rep.input_bytes);
            break;
        case kAdaptConverted:
            if (!rep.complete)
                log_printf("adapt %s: converted body (%u -> %u bytes) not fully consumed by the 580 reader", spec.name,
                           (unsigned)rep.input_bytes, (unsigned)rep.legacy_bytes);
            else if (InterlockedIncrement(&spec.converted_logged) <= 3)
                log_printf("adapt %s: converted %u -> %u bytes (first %ld logged)", spec.name,
                           (unsigned)rep.input_bytes, (unsigned)rep.legacy_bytes, spec.converted_logged);
            // what the 580-shaped body leaves out (new_character: non-zero equipment slots 42..47, which the area
            // "slot48" hands to the handler separately), every time
            if (!rep.note.empty()) log_printf("adapt %s: %s", spec.name, rep.note.c_str());
            break;
        default:
            break;
    }
    return result;
}

#define RC627_ADAPT(ID, NORMALIZE, LABEL)                                                       \
    AdaptSpec g_##ID = {LABEL, NORMALIZE, nullptr, 0};                                          \
    int __fastcall hook_##ID(void* self, void*, void* serializer) {                             \
        return adapt_entry(g_##ID, self, serializer);                                           \
    }

RC627_ADAPT(login, codec::normalize_login, "login")
// PqNewCharacter: the conversion hands the 580 reader the first 42 equipment cells. With the area "slot48" the
// packet object has room for 48 (0xEC bytes) and the handler's starter item loop runs over 48 cells, so the six
// ids the 627 client sent for the cells 42..47 are stored behind the 580 array (+212): zero first, because the
// object's new tail is not initialised by the 580 constructor, then the values once the reader returned.
AdaptSpec g_newchar = {"new_character", codec::normalize_new_character, nullptr, 0};
volatile long g_newchar_ext_logged = 0;
int __fastcall hook_newchar(void* self, void*, void* serializer) {
    if (!slot48_newchar_enabled()) return adapt_entry(g_newchar, self, serializer);
    uint32_t ext[kSlot48Ext] = {};
    const bool have = is_client(in_conn()) && slot48_new_character_peek(serializer, ext);
    slot48_new_character_store((uint8_t*)self, nullptr);
    const int result = adapt_entry(g_newchar, self, serializer);
    if (have) {
        slot48_new_character_store((uint8_t*)self, ext);
        if ((ext[0] | ext[1] | ext[2] | ext[3] | ext[4] | ext[5]) && InterlockedIncrement(&g_newchar_ext_logged) <= 3)
            log_printf("adapt new_character: starter equipment of the cells 42..47 kept for the handler: %u %u %u %u "
                       "%u %u (first 3 logged)",
                       (unsigned)ext[0], (unsigned)ext[1], (unsigned)ext[2], (unsigned)ext[3], (unsigned)ext[4],
                       (unsigned)ext[5]);
    }
    return result;
}
RC627_ADAPT(stage, codec::normalize_change_stage, "change_stage")
RC627_ADAPT(buycar, codec::normalize_buy_car, "buy_car")
// QqReward: the normaliser comes from the area "questauto" (install_wire); a request with the 627 flag
// autoComplete = 1 is remembered there for the gate in front of the quest reward handler (h_questauto.cpp).
AdaptSpec g_reward = {"quest_reward", codec::normalize_quest_reward, nullptr, 0};
int __fastcall hook_reward(void* self, void*, void* serializer) {
    const bool client = is_client(in_conn());
    const bool auto_complete = client && questauto_reward_peek(serializer);
    const int result = adapt_entry(g_reward, self, serializer);
    if (client) questauto_reward_read(self, auto_complete);
    return result;
}

// ---- a. PcPerfomanceLog statistics ------------------------------------------------------------------------------
// 0x476670 has one caller, the body reader of PcPerfomanceLog (0x41BB40), and that class only travels client -> GS,
// so the two extra u32 are read on every call (no connection test: a missed read would stop the session's receive
// loop with "length mismatch" right after the login).
typedef void*(__cdecl* PerfReadFn)(void* serializer, void* stats);
PerfReadFn g_perfread = nullptr;
volatile long g_perf_logged = 0;

void* __cdecl hook_perfread(void* serializer, void* stats) {
    PerfStatsTail tail;
    void* result = perf_stats_read(serializer, &tail, [&]() { return g_perfread(serializer, stats); });
    const long seen = InterlockedIncrement(&g_perf_logged);
    if (seen <= 3)
        log_printf("perf_log: PcPerfomanceLog statistics read as %d bytes, 627 tail discarded (x1=0x%08X x2=0x%08X, "
                   "client=%d) (first %ld logged)",
                   kPerfStatsKrWire, (unsigned)tail.x1, (unsigned)tail.x2, is_client(in_conn()) ? 1 : 0, seen);
    return result;
}

// ---- b. outgoing appends ------------------------------------------------------------------------------------------
Method1 g_prlogin = nullptr;
Method1 g_questinfo = nullptr;

int __fastcall hook_prlogin(void* packet, void*, void* serializer) {
    // the success flag is read before the original runs (JS onEnter); the byte goes after the original body
    const bool client = is_client(out_conn());
    const bool success = client && *((uint8_t*)packet + 20) != 0;
    int result = g_prlogin(packet, nullptr, serializer);
    if (success) append_login_time(serializer, true, current_phase());
    return result;
}

int __fastcall hook_questinfo(void* packet, void*, void* serializer) {
    const bool client = is_client(out_conn());
    int result = g_questinfo(packet, nullptr, serializer);
    if (client) append_quest_info(serializer);
    return result;
}

// ---- c. PcAddNpc -------------------------------------------------------------------------------------------------
// 627 inserts a 6 byte state before each entry's nested job list. The entry writer (called from 0x41591C) calls the
// job list writer 0x415DE0 with the address of entry+52; the batch tells which entry that is.
struct NpcBatch {
    void* serializer;
    uint8_t* entries;  // packet+24, entries are 80 bytes each
    uint32_t count;
    uint32_t written;
    NpcBatch* previous;
};
__declspec(thread) NpcBatch* t_npc = nullptr;
Method1 g_addnpc = nullptr;
typedef int(__cdecl* JobListFn)(void* serializer, void* list);
JobListFn g_joblist = nullptr;

int __fastcall hook_addnpc(void* packet, void*, void* serializer) {
    if (*(uintptr_t*)packet != kAddNpcVtbl || !is_client(out_conn())) return g_addnpc(packet, nullptr, serializer);
    const uint32_t count = *(uint32_t*)((uint8_t*)packet + 20);
    if (count == 0 || count > 32) return g_addnpc(packet, nullptr, serializer);
    NpcBatch batch = {serializer, (uint8_t*)packet + 24, count, 0, t_npc};
    struct Pop {
        ~Pop() { t_npc = t_npc->previous; }
    } pop;
    t_npc = &batch;
    return g_addnpc(packet, nullptr, serializer);
}

__declspec(noinline) int __cdecl hook_joblist(void* serializer, void* list) {
    NpcBatch* b = t_npc;
    if (b && _ReturnAddress() == (void*)0x41591C && b->serializer == serializer && b->written < b->count) {
        uint8_t* entry = b->entries + 80 * (size_t)b->written;
        if (list == entry + 52) {
            uint8_t state[6];
            npc_state_bytes(entry[48], state);
            put_bytes(writer_of(serializer), state, 6);
            ++b->written;
        }
    }
    return g_joblist(serializer, list);
}

// ---- c. StockCarDef ----------------------------------------------------------------------------------------------
Method1 g_stockwrite = nullptr;
volatile long g_stock_logged = 0;

int __fastcall hook_stockwrite(void* self, void*, void* serializer) {
    if (InterlockedIncrement(&g_stock_logged) <= 3)
        log_printf("stock cache: StockCarDef written with %d equipment slots (first 3 logged)", kStockKrSlots);
    StockFns fns = {(void*(__cdecl*)(void*, const void*))kSerializeString.addr,
                    (void(__cdecl*)(void*, uint32_t))kSerializeObject.addr};
    return stock_car_def_write((const uint8_t*)self, serializer, fns);
}

// ---- d. login route ----------------------------------------------------------------------------------------------
// The slot holds 0x554B20 (KR). Its local branch (the one a 627 client with USN 0 would take) and 0x627240 write the
// same session fields; the one thing 0x554B20 does besides is sending PcDynamicP2PFreqPacket to the connection,
// whatever the login result (0x554CBF -> 0x55540D). The wrapper does that after 0x627240, which is the same
// position in the stream: before PqCenterUserLogin and before the PrUserLogin reply.
// The session fields +2710..2712 and +2308 are NOT written: only the Pmang branch (USN != 0) of 0x554B20 writes
// them; the handler 0x555940 has already set them to 0,0,0 / 1, which is the state of the KR local branch.
const uintptr_t kP2PFreqManager = 0x9644E8;
volatile long g_p2p_logged = 0;
volatile long g_route_logged = 0;

int __fastcall hook_login_route(void* conn, void*, void* packet) {
    typedef int(__fastcall * Fn)(void*, void*, void*);
    if (!packet) return ((Fn)kKrLogin.addr)(conn, nullptr, packet);  // what the vtable slot did before
    int result = ((Fn)kPasswordLogin.addr)(conn, nullptr, packet);
    const long calls = InterlockedIncrement(&g_route_logged);
    if (calls <= 3)
        log_printf("login route: wrapper called, password route 0x627240 returned (account %u) (first 3 logged, call %ld)",
                   (unsigned)*(const uint32_t*)((const uint8_t*)conn + kConnAccount), calls);
    const P2PFreqFns fns = {(char(__fastcall*)(void*, void*, uint32_t*))kP2PFreqGet.addr,
                            (void*(__cdecl*)())kP2PFreqFactory.addr,
                            (int(__fastcall*)(void*, void*, void*))kEnqueue.addr,
                            (int(__fastcall*)(void*, void*))kReleasePacket.addr};
    const P2PFreqResult sent = send_p2p_freq(conn, (void*)kP2PFreqManager, fns);
    if (sent != kP2PFreqSent || InterlockedIncrement(&g_p2p_logged) <= 3)
        log_printf("login route: PcDynamicP2PFreqPacket %s", sent == kP2PFreqSent ? "queued (first 3 logged)"
                   : sent == kP2PFreqNotReady ? "not sent: the P2P frequency manager is not ready (same as 0x554B20)"
                   : "not sent: packet allocation failed");
    return result;
}

}  // namespace

// Switches of this area (development only, see gs.h dev_switch):
//   login_wire, perf_log, change_stage, buy_car, quest_reward, login_time, quest_info, npc, stock_cache, login_route
bool install_wire() {
    bool ok = true;
    if (dev_switch(L"login_wire")) {
        g_login.original = nullptr;
        ok = detour(kPqUserLogin, (Method1)hook_login, &g_login.original) && ok;
        ok = detour(kPqNewCharacter, (Method1)hook_newchar, &g_newchar.original) && ok;
    }
    if (dev_switch(L"perf_log")) {
        ok = expect(kPerfStatsCall) && ok;
        ok = detour(kPerfStatsRead, (PerfReadFn)hook_perfread, &g_perfread) && ok;
    }
    if (dev_switch(L"change_stage")) ok = detour(kPqChangeStage, (Method1)hook_stage, &g_stage.original) && ok;
    if (dev_switch(L"buy_car")) ok = detour(kPqBuyCar, (Method1)hook_buycar, &g_buycar.original) && ok;
    if (dev_switch(L"quest_reward")) {
        g_reward.normalize = questauto_reward_normalizer();
        ok = detour(kQqReward, (Method1)hook_reward, &g_reward.original) && ok;
    }
    if (dev_switch(L"login_time")) ok = detour(kPrUserLogin, (Method1)hook_prlogin, &g_prlogin) && ok;
    if (dev_switch(L"quest_info")) ok = detour(kQuestInfo, (Method1)hook_questinfo, &g_questinfo) && ok;
    if (dev_switch(L"npc")) {
        ok = detour(kPcAddNpc, (Method1)hook_addnpc, &g_addnpc) && ok;
        ok = detour(kNpcJobList, (JobListFn)hook_joblist, &g_joblist) && ok;
    }
    if (dev_switch(L"stock_cache")) {
        ok = expect(kSerializeString) && expect(kSerializeObject) && ok;
        ok = detour(kStockCarDefWrite, (Method1)hook_stockwrite, &g_stockwrite) && ok;
    }
    if (dev_switch(L"login_route")) {
        ok = expect(kPasswordLogin) && expect(kKrLogin) && ok;
        ok = expect(kP2PFreqGet) && expect(kP2PFreqFactory) && ok;
        ok = patch_u32("login_slot27(0x554B20->wrapper)", kLoginSlot.addr, (uint32_t)kKrLogin.addr,
                       (uint32_t)(uintptr_t)hook_login_route) &&
             ok;
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
