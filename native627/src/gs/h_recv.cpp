// rc627gs area "recv": after a "length mismatch" a client connection keeps receiving (see wire_recv.h for what the
// 580 server does and what is changed). Source: specs-20261125\login-route-and-recvloop.md 4.2, variant A-2.
#include <cstring>

#include "../common/log.h"
#include "gs.h"
#include "hook_table_core.h"
#include "hook_table_recv.h"
#include "wire_recv.h"

namespace rc627 {
namespace gs {
namespace {

const uintptr_t kTailReleaseBranch = 0x762128;  // original tail when [ebp-4] != 0 (not overwritten)
const uintptr_t kTailEndBranch = 0x76213C;      // original tail when [ebp-4] == 0: jmp 0x7622C8

bool resume_for(void* conn) { return is_client(conn); }

// cdecl(frame = ebp of 0x761AE0); non-zero = continue at kRecvRearm
int __cdecl on_recv_mismatch(uint8_t* frame) {
    const RecvMismatchFns fns = {resume_for, (int(__fastcall*)(void*, void*))kReleasePacket.addr,
                                 (void(__cdecl*)(void*))kDeleteArray.addr};
    const RecvMismatch m = recv_mismatch(frame, fns);
    const uint32_t network = m.resumed ? *(const uint32_t*)((const uint8_t*)m.conn + kConnNetworkId) : 0;
    if (m.resumed)
        log_printf("recv: length mismatch opcode 0x%08X, %u bytes (with opcode), network id %u: packet dropped, "
                   "connection keeps receiving%s",
                   (unsigned)m.opcode, (unsigned)m.length, (unsigned)network,
                   m.freed_big_buffer ? " (large body buffer freed)" : "");
    else
        log_printf("recv: length mismatch opcode 0x%08X, %u bytes (with opcode) on a server link (connection vtable "
                   "0x%08X): original behaviour, this link stops receiving",
                   (unsigned)m.opcode, (unsigned)m.length, m.conn ? (unsigned)*(uintptr_t*)m.conn : 0u);
    return m.resumed ? 1 : 0;
}

// Entered by `jmp` from 0x762122 with the registers and frame of 0x761AE0. No register is live at this point: the
// continuation reloads ecx from the frame and esi is restored by the function's own epilogue.
__declspec(naked) void recv_mismatch_stub() {
    __asm {
        push ebp
        call on_recv_mismatch
        add esp, 4
        test eax, eax
        jz original_tail
        mov eax, 0x7622A3  // kRecvRearm
        jmp eax
    original_tail:
        cmp dword ptr [ebp - 4], 0
        jz no_packet
        mov eax, 0x762128  // kTailReleaseBranch
        jmp eax
    no_packet:
        mov eax, 0x76213C  // kTailEndBranch
        jmp eax
    }
}

}  // namespace

// Switch of this area (development only): recv_resume.
bool install_recv() {
    if (!dev_switch(L"recv_resume")) return true;
    static_assert(kTailReleaseBranch == 0x762122 + 6, "the patch must end where the untouched tail begins");
    if (kRecvRearm.addr != 0x7622A3 || kTailEndBranch != kRecvMismatchTail.addr + 26) {
        log_printf("recv: table and stub disagree about the addresses");
        return false;
    }
    bool ok = expect(kRecvMismatchTail) && expect(kRecvRearm) && expect(kRecvBigBufferFree) && expect(kDeleteArray) &&
              expect(kReleasePacket);
    if (!ok) return false;
    uint8_t patch[6] = {0xE9, 0, 0, 0, 0, 0x90};
    const int32_t rel = (int32_t)((uintptr_t)recv_mismatch_stub - (kRecvMismatchTail.addr + 5));
    memcpy(patch + 1, &rel, 4);
    return patch_bytes("recv_mismatch_tail(0x762122->stub)", kRecvMismatchTail.addr, kRecvMismatchTail.bytes, patch, 6);
}

}  // namespace gs
}  // namespace rc627
