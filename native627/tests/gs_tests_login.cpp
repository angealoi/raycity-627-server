// Area "wire", login route: PcDynamicP2PFreqPacket to the connection that logs in (send_p2p_freq in src\gs\wire.h),
// with fake server functions that follow the reference counting rules of the EXE.
#include "../src/gs/hook_table_wire.h"
#include "../src/gs/wire.h"
#include "gs_test.h"

using namespace rc627::gs;

namespace {
bool g_ready = true;
bool g_no_memory = false;
uint8_t g_object[0x154];
int g_created = 0, g_enqueued = 0, g_destroyed = 0, g_released = 0;
long g_refs_at_enqueue = -1;
void* g_enqueue_conn = nullptr;
void* g_get_manager = nullptr;
uint8_t g_table_at_enqueue[320];

long& refs(void* p) { return *(long*)((uint8_t*)p + 4); }
void drop(void* p) {  // 0x401CE0: decrement, destroy at 0
    g_released++;
    if (--refs(p) == 0) g_destroyed++;
}
char __fastcall fake_get(void* manager, void*, uint32_t* out) {
    g_get_manager = manager;
    if (!g_ready) return 0;
    for (uint32_t i = 0; i < 80; i++) out[i] = 1000 + i;
    return 1;
}
void* __cdecl fake_create() {
    g_created++;
    if (g_no_memory) return nullptr;
    memset(g_object, 0xEE, sizeof(g_object));
    refs(g_object) = 0;  // a factory returns reference count 0
    return g_object;
}
int __fastcall fake_enqueue(void* conn, void*, void* packet) {
    g_enqueued++;
    g_enqueue_conn = conn;
    g_refs_at_enqueue = refs(packet);
    memcpy(g_table_at_enqueue, (uint8_t*)packet + 20, 320);
    drop(packet);  // 0x7625A0 consumes one reference
    g_released--;  // (not a release call of the code under test)
    return 0;
}
int __fastcall fake_release(void* packet, void*) { drop(packet); return 0; }
const P2PFreqFns kFns = {fake_get, fake_create, fake_enqueue, fake_release};
void clear() { g_created = g_enqueued = g_destroyed = g_released = 0; g_refs_at_enqueue = -1; g_enqueue_conn = nullptr; }
}  // namespace

RC627_TEST(p2p_freq_sent_with_balanced_references) {
    int conn = 0, manager = 0;
    g_ready = true; g_no_memory = false; clear();
    CHECK(send_p2p_freq(&conn, &manager, kFns) == kP2PFreqSent);
    CHECK(g_get_manager == &manager && g_created == 1 && g_enqueued == 1 && g_enqueue_conn == &conn);
    CHECK(g_refs_at_enqueue == 2);  // one held by the sender, one for the enqueue to consume
    CHECK(g_released == 1 && refs(g_object) == 0 && g_destroyed == 1);  // destroyed exactly once, by the server
    uint32_t expected[80];
    for (uint32_t i = 0; i < 80; i++) expected[i] = 1000 + i;
    CHECK(memcmp(g_table_at_enqueue, expected, 320) == 0);
    CHECK(g_object[19] == 0xEE && g_object[0] == 0xEE);  // nothing before +20 except the count is written
    static_assert(kP2PFreqTableOffset + 4 * kP2PFreqCount == 0x154, "the object the factory allocates");
}

RC627_TEST(p2p_freq_manager_not_ready) {
    int conn = 0, manager = 0;
    g_ready = false; g_no_memory = false; clear();
    CHECK(send_p2p_freq(&conn, &manager, kFns) == kP2PFreqNotReady);
    CHECK(g_created == 0 && g_enqueued == 0 && g_released == 0);
}

RC627_TEST(p2p_freq_allocation_fails) {
    int conn = 0, manager = 0;
    g_ready = true; g_no_memory = true; clear();
    CHECK(send_p2p_freq(&conn, &manager, kFns) == kP2PFreqNoMemory);
    CHECK(g_created == 1 && g_enqueued == 0 && g_released == 0);
}

RC627_TEST(p2p_freq_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, P2P EXE byte test skipped\n"); return; }
    std::vector<uint8_t> b;
    // the factory allocates 0x154 bytes: push 154h right after the prologue
    CHECK(rc627_test_exe_bytes((uint32_t)kP2PFreqFactory.addr, kP2PFreqFactory.len, b) &&
          memcmp(b.data(), kP2PFreqFactory.bytes, kP2PFreqFactory.len) == 0);
    // the table getter: mov eax,[esi+eax*4+2Ch] / mov [edx+ecx*4],eax in a loop of 0x50, `ret 4`
    static const uint8_t copy[] = {0x8B, 0x44, 0x86, 0x2C, 0x89, 0x04, 0x8A};
    static const uint8_t count[] = {0x83, 0x7D, 0xF8, 0x50};
    static const uint8_t ret4[] = {0xC2, 0x04, 0x00};
    CHECK(rc627_test_exe_bytes(0x50DFF4, 7, b) && memcmp(b.data(), copy, 7) == 0);
    CHECK(rc627_test_exe_bytes(0x50DFE2, 4, b) && memcmp(b.data(), count, 4) == 0);
    CHECK(rc627_test_exe_bytes(0x50E00B, 3, b) && memcmp(b.data(), ret4, 3) == 0);
}
