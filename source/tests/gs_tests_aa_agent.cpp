// rc627aa 0.5.0 (connection context, DestinationItem +u16, receive loop resume): every site of src\aa\hook_table_aa.h
// against the bytes of the original AuctionAgent.exe, and the relations the shared agent code (src\ta\agent.cpp)
// relies on. AuctionAgent has no table checker of its own (tools\check_hooks_agents.py covers ta / ma / ca / cs), so
// this test is that check. The DLL on the mapped image: tests\aa_image_test.cpp (built and run by hand).
#include "../src/aa/hook_table_aa.h"
#include "gs_tests_pe.h"

using namespace rc627;
using namespace rc627::aa;

namespace {
uint32_t call_target(const agent::Site& s, size_t at) {
    int32_t rel;
    memcpy(&rel, s.bytes + at + 1, 4);
    return (uint32_t)(s.addr + at + 5 + rel);
}
uint32_t dword(const agent::Site& s, size_t at) { uint32_t v; memcpy(&v, s.bytes + at, 4); return v; }
}  // namespace

RC627_TEST(aa_agent_sites) {
    const pe_test::Pe aa = pe_test::load(pe_test::auction_agent_path());
    if (!aa.ok()) { printf("gs_tests: AuctionAgent.exe not found, rc627aa agent site test skipped\n"); return; }
    static const agent::Site* const sites[] = {
        &kSerializeLoop, &kSerializeLoopWriteCall, &kSerializeLoopEnd, &kClientConnCtorVtbl, &kClientConnOnPacketSlot,
        &kDestinationWrite, &kDestinationEnd, &kDestinationSlot, &kDestinationRead, &kDestinationReadEnd,
        &kDestinationReadSlot, &kReceiveLoop, &kReceiveLoopEnd, &kRecvMismatchTail, &kRecvRearm, &kRecvBigBufferFree,
        &kDeleteArray, &kReleasePacket};
    for (const agent::Site* s : sites) {
        const bool same = aa.is((uint32_t)s->addr, s->bytes, s->len);
        CHECK(same);
        if (!same) fprintf(stderr, "  %s @0x%08X differs from AuctionAgent.exe\n", s->name, (unsigned)s->addr);
    }
    // connection context: the constructor stores the vtable the decision compares with; slot 12 belongs to it; the
    // class is ClientTcpCommunicator (vtable[-1] -> locator +12 -> type descriptor +8 = decorated name)
    CHECK(dword(kClientConnCtorVtbl, 2) == kClientConnVtbl && kClientConnOnPacketSlot.addr == kClientConnVtbl + 4 * 12);
    const size_t locator_at = aa.offset((uint32_t)kClientConnVtbl - 4, 4);
    CHECK(locator_at != (size_t)-1);
    if (locator_at != (size_t)-1) {
        const size_t descriptor_at = aa.offset(aa.u32(locator_at) + 12, 4);
        CHECK(descriptor_at != (size_t)-1 && aa.text(aa.u32(descriptor_at) + 8) == ".?AUClientTcpCommunicator@@");
    }
    // serialization loop: the write call and the plain-ret end lie inside it
    CHECK(kSerializeLoopWriteCall.addr == kSerializeLoop.addr + 0x173 && kSerializeLoopEnd.addr == kSerializeLoop.addr + 0x4BD);
    // DestinationItem: slots 1 / 2 of one vtable hold the reader / writer, each referenced once in the file
    CHECK(kDestinationReadSlot.addr == kDestinationVtbl + 4 && kDestinationSlot.addr == kDestinationVtbl + 8);
    CHECK(dword(kDestinationReadSlot, 0) == kDestinationRead.addr && dword(kDestinationSlot, 0) == kDestinationWrite.addr);
    for (const agent::Site* fn : {&kDestinationRead, &kDestinationWrite}) {
        const uint32_t value = (uint32_t)fn->addr;
        int hits = 0;
        for (size_t i = 0; i + 4 <= aa.file.size(); i++)
            if (memcmp(&aa.file[i], &value, 4) == 0) hits++;
        CHECK(hits == 1);
    }
    // both end with `mov esp,ebp / pop ebp / ret 4` (thiscall, one stack argument)
    CHECK(kDestinationEnd.bytes[3] == 0xC2 && kDestinationEnd.bytes[4] == 4 && kDestinationReadEnd.bytes[3] == 0xC2 &&
          kDestinationReadEnd.bytes[4] == 4);
    // receive loop: the fixed offsets of the shared transport code, the tail's call to the release function, the
    // re-arm call, the delete[] thunk
    CHECK(kRecvMismatchTail.addr == kReceiveLoop.addr + agent::kRecvTailOffset &&
          kRecvRearm.addr == kReceiveLoop.addr + agent::kRecvRearmOffset &&
          kRecvBigBufferFree.addr == kReceiveLoop.addr + agent::kRecvBigFreeOffset &&
          kReceiveLoopEnd.addr == kReceiveLoop.addr + 0x7E8);
    CHECK(kRecvMismatchTail.len == 31 && kRecvMismatchTail.bytes[21] == 0xE8 && kRecvMismatchTail.bytes[26] == 0xE9);
    CHECK(call_target(kRecvMismatchTail, 21) == kReleasePacket.addr);
    CHECK(call_target(kRecvMismatchTail, 26) == kReceiveLoopEnd.addr);  // the tail's jmp: the function's epilogue
    CHECK(call_target(kRecvRearm, 6) == 0x5DAA90);
    static const uint8_t delete_call_head = 0xE8;
    CHECK(aa.is((uint32_t)kReceiveLoop.addr + 0x736, &delete_call_head, 1));
    const size_t delete_call = aa.offset((uint32_t)kReceiveLoop.addr + 0x737, 4);
    CHECK(delete_call != (size_t)-1 &&
          (uint32_t)(kReceiveLoop.addr + 0x73B + (int32_t)aa.u32(delete_call)) == kDeleteArray.addr);
    CHECK(aa.import_at(dword(kDeleteArray, 2)).find("??_V@YAXPAX@Z") != std::string::npos);  // operator delete[]
}
