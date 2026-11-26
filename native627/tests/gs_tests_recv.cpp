// Area "recv": the length-mismatch decision of src\gs\wire_recv.h against a fake stack frame of 0x761AE0, and the
// bytes of the original EXE that the stub in h_recv.cpp relies on.
#include "../src/gs/hook_table_recv.h"
#include "../src/gs/wire_recv.h"
#include "gs_test.h"

using namespace rc627::gs;

namespace {
int g_released = 0, g_freed = 0;
void* g_released_packet = nullptr;
void* g_freed_buffer = nullptr;
bool g_resume = true;
int g_asked = 0;

bool resume_for(void*) { g_asked++; return g_resume; }
int __fastcall fake_release(void* packet, void*) { g_released++; g_released_packet = packet; return 0; }
void __cdecl fake_free(void* buffer) { g_freed++; g_freed_buffer = buffer; }
const RecvMismatchFns kFns = {resume_for, fake_release, fake_free};

struct Fixture {
    std::vector<uint8_t> stack = std::vector<uint8_t>(0x1A0, 0xCC);
    std::vector<uint8_t> conn = std::vector<uint8_t>(0x900, 0);
    std::vector<uint8_t> body;
    uint8_t* frame() { return stack.data() + 0x190; }  // ebp: 0x190 bytes of locals below it
    void*& packet() { return *(void**)(frame() - 4); }
    void*& big() { return *(void**)(conn.data() + 0x8DC); }
    Fixture(uint32_t opcode, size_t extra, void* packet_object) {
        u32le(body, opcode);
        body.resize(4 + extra, 0x5A);
        *(void**)(frame() - 0x184) = conn.data();
        *(const uint8_t**)(frame() - 8) = body.data();
        *(uint32_t*)(frame() - 0xC) = (uint32_t)body.size();
        packet() = packet_object;
        g_released = g_freed = g_asked = 0;
        g_released_packet = g_freed_buffer = nullptr;
    }
};
}  // namespace

RC627_TEST(recv_mismatch_client_resumes) {
    int object = 0, heap = 0;
    Fixture f(0x354D0658, 20, &object);
    f.big() = &heap;
    g_resume = true;
    const std::vector<uint8_t> stack_before = f.stack;
    RecvMismatch m = recv_mismatch(f.frame(), kFns);
    CHECK(m.resumed && m.conn == f.conn.data() && m.opcode == 0x354D0658 && m.length == 24);
    CHECK(g_released == 1 && g_released_packet == &object);
    CHECK(f.packet() == nullptr);  // the function tail at 0x7622AE must not release it a second time
    CHECK(g_freed == 1 && g_freed_buffer == &heap && f.big() == nullptr && m.freed_big_buffer);
    // nothing else of the frame is written: only the packet slot differs
    std::vector<uint8_t> expected = stack_before;
    memset(expected.data() + 0x190 - 4, 0, 4);
    CHECK(f.stack == expected);
}

RC627_TEST(recv_mismatch_client_without_packet_or_big_buffer) {
    Fixture f(0x11223344, 0, nullptr);
    g_resume = true;
    RecvMismatch m = recv_mismatch(f.frame(), kFns);
    CHECK(m.resumed && !m.freed_big_buffer && m.opcode == 0x11223344 && m.length == 4);
    CHECK(g_released == 0 && g_freed == 0 && f.packet() == nullptr && f.big() == nullptr);
}

RC627_TEST(recv_mismatch_server_link_untouched) {
    int object = 0, heap = 0;
    Fixture f(0xAABBCCDD, 8, &object);
    f.big() = &heap;
    g_resume = false;
    const std::vector<uint8_t> stack_before = f.stack, conn_before = f.conn;
    RecvMismatch m = recv_mismatch(f.frame(), kFns);
    CHECK(!m.resumed && m.opcode == 0xAABBCCDD && m.length == 12 && g_asked == 1);
    CHECK(g_released == 0 && g_freed == 0);
    CHECK(f.stack == stack_before && f.conn == conn_before);  // the original tail runs on an unchanged frame
}

RC627_TEST(recv_mismatch_short_body) {
    Fixture f(0, 0, nullptr);
    *(uint32_t*)(f.frame() - 0xC) = 3;  // less than an opcode
    g_resume = true;
    RecvMismatch m = recv_mismatch(f.frame(), kFns);
    CHECK(m.resumed && m.opcode == 0 && m.length == 3);
}

// The stub's assumptions about the code around the patch, read from the original EXE file.
RC627_TEST(recv_mismatch_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, recv EXE byte test skipped\n"); return; }
    std::vector<uint8_t> b;
    CHECK(rc627_test_exe_bytes((uint32_t)kRecvMismatchTail.addr, kRecvMismatchTail.len, b) &&
          memcmp(b.data(), kRecvMismatchTail.bytes, kRecvMismatchTail.len) == 0);
    // the tail's `jmp` at 0x76213C goes to the function end 0x7622C8 (pop esi / mov esp,ebp / pop ebp / ret)
    int32_t rel = 0;
    memcpy(&rel, kRecvMismatchTail.bytes + 27, 4);
    CHECK(kRecvMismatchTail.bytes[26] == 0xE9 && 0x76213C + 5 + rel == 0x7622C8);
    static const uint8_t epilogue[] = {0x5E, 0x8B, 0xE5, 0x5D, 0xC3};
    CHECK(rc627_test_exe_bytes(0x7622C8, 5, b) && memcmp(b.data(), epilogue, 5) == 0);
    // the re-arm point: mov ecx,[ebp-184h] / call 0x762370
    memcpy(&rel, kRecvRearm.bytes + 7, 4);
    CHECK(kRecvRearm.bytes[6] == 0xE8 && kRecvRearm.addr + 6 + 5 + rel == 0x762370);
    // the comparison that sends matching lengths to the success path: cmp esi,eax / je 0x762141
    static const uint8_t compare[] = {0x3B, 0xF0, 0x0F, 0x84, 0x40, 0x01, 0x00, 0x00};
    CHECK(rc627_test_exe_bytes(0x761FF9, 8, b) && memcmp(b.data(), compare, 8) == 0);
    CHECK(0x761FFB + 6 + 0x140 == kRecvMismatchTail.addr + kRecvMismatchTail.len);  // 0x762141, first byte not patched
}
