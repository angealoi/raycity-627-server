// rc627gs area "rune" (feature 07, patch list E11).
//   remove_rune  PqRemoveRuneItem (627 only, opcode 0x354D0658, client -> GS). Same body as PqRemoveJewelItem
//                (u32 CarInventoryIDX, 8 bytes target item, 8 bytes tool item, u32 socket; 627 shares one
//                reader/writer for both), so the EXE's factory 0x44A000 builds the object (reader 0x44A060).
//                Its handler is a wrapper of the DLL that runs the EXE's PqRemoveJewelItem handler 0x5F0D30 in
//                "rune mode": the handler's socket check (call 0x5F125F -> 0x486550) is replaced, and in rune mode
//                the rule of wire_rune.h decides instead (the 580 check refuses every rune item: kind 125 is not
//                in its list, and it numbers five u16 jewel sockets, not three rune dwords). Everything else is
//                the 580 path: SetItemConversion with the new option dwords, reply, inventory update.
// For PqRemoveJewelItem itself nothing changes (the replaced call forwards to 0x486550).
// The reply is the handler's PrRemoveJewelItem{0|1}, which the opcode selector (h_time.cpp, switch remove_jewel)
// sends as PrResetSocket 0x2367052E.
// Not verified live: whether the restored SetItemConversion procedure accepts a rune item (kind 125) as the source;
// if it fails the 580 handler ends the session (forced log-out 1079).
#include "../common/log.h"
#include "gs.h"
#include "hook_table_core.h"
#include "hook_table_rune.h"
#include "reg.h"
#include "wire_rune.h"

namespace rc627 {
namespace gs {
namespace {

const uint32_t kOpRemoveRune = 0x354D0658;

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);
typedef int(__cdecl* SocketCheckFn)(void* table, void* item, uint32_t socket, uint32_t* out);
typedef void*(__fastcall* ItemDefFn)(void* table, void* edx, void** out, uint32_t item_id);

__declspec(thread) bool t_rune = false;
volatile long g_logged = 0;

// PqRemoveRuneItem: thiscall(ecx=connection, packet) retn 4. The 580 handler releases the packet.
int __fastcall rune_handler(void* conn, void*, void* packet) {
    const bool previous = t_rune;
    t_rune = true;
    const int result = ((Method1)kRemoveJewelHandler.addr)(conn, nullptr, packet);
    t_rune = previous;
    return result;
}

// Replaces `call 0x486550` at 0x5F125F. Returns al = 1 when the removal is allowed; then out[0..2] are the item's
// option dwords after it.
int __cdecl hook_socket_check(void* table, void* item, uint32_t socket, uint32_t* out) {
    if (!t_rune) return ((SocketCheckFn)kSocketCheck.addr)(table, item, socket, out);
    if (!item || !out) return 0;
    const uint8_t* record = (const uint8_t*)item;
    void* def = nullptr;
    ((ItemDefFn)kItemDefFind.addr)(table, nullptr, &def, *(const uint32_t*)(record + kItemRecordId));
    if (!def) return 0;
    const uint16_t kind = *(const uint16_t*)((const uint8_t*)def + kItemDefKind);
    reg::release(def);
    const uint32_t* options = (const uint32_t*)(record + kItemRecordOptions);
    const uint32_t index = socket & 0xFFFF;  // the caller pushes a 16 bit value in a 32 bit slot
    const bool ok = rune_remove(kind, options, index, out);
    if (InterlockedIncrement(&g_logged) <= 20)
        log_printf("rune: remove from item %u (kind %u) socket %u, options %08X %08X %08X -> %s (first 20 logged)",
                   (unsigned)*(const uint32_t*)(record + kItemRecordId), (unsigned)kind, (unsigned)index,
                   (unsigned)options[0], (unsigned)options[1], (unsigned)options[2],
                   ok ? "allowed" : "refused (reply 1)");
    return ok ? 1 : 0;
}

bool init_rune() {
    void* td = reg::type_descriptor("PqRemoveRuneItem");
    if (!reg::register_class("PqRemoveRuneItem", td, (void*)kRemoveJewelFactory.addr, kOpRemoveRune)) return false;
    return reg::register_client_handler(td, (void*)rune_handler);
}

}  // namespace

// Switch of this area (development only): remove_rune.
bool install_rune() {
    if (!dev_switch(L"remove_rune")) return true;
    bool ok = expect(kRemoveJewelFactory) && expect(kRemoveJewelHandler) && expect(kRemoveJewelHandlerReg) &&
              expect(kSocketCheckArgs) && expect(kSocketCheckCleanup) && expect(kSocketCheck) && expect(kItemDefFind) &&
              expect(kReleasePacket);
    ok = call_replace("socket_check(0x5F125F)", kSocketCheckCall.addr, kSocketCheck.addr, (void*)hook_socket_check,
                      nullptr) &&
         ok;
    reg::at_init("remove_rune", init_rune);
    return ok;
}

}  // namespace gs
}  // namespace rc627
