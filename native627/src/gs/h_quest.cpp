// rc627gs area "quest".
//   destination_item  the::DestinationItem writer 0x775A30: trailing u16 for client connections (patch list D03;
//                     prototype packets627-wire.js "destination_item627")
//   destination_item_read  the reader 0x7758B0 (vftable slot 1): the same u16 taken off the stream for client
//                     connections, so a client packet whose object slot carries a DestinationItem is not dropped
//                     as "length mismatch" (no prototype)
// The writer is reached only through the object's vftable (slot 0x91002C), i.e. from every carrier (QOjtParamDest,
// MOjtParamDest, photo/move variants, DestinationList, PcCTZInfo), and runs inside the send loop of the connection
// the packet goes to, so out_conn() tells whether the peer is a 627 client. Other servers keep the 580 layout.
#include "../common/log.h"
#include "gs.h"
#include "hook_table_quest.h"
#include "wire_quest.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);  // thiscall(this, one stack arg) retn 4
Method1 g_destination_write = nullptr;
volatile long g_destination_logged = 0;

int __fastcall hook_destination_write(void* object, void*, void* serializer) {
    const bool client = is_client(out_conn());
    int result = g_destination_write(object, nullptr, serializer);
    if (client) {
        append_destination_item(serializer);
        if (InterlockedIncrement(&g_destination_logged) <= 3)
            log_printf("quest: DestinationItem %u written with the 627 trailing u16 (first 3 logged)",
                       (unsigned)*(const uint32_t*)((const uint8_t*)object + 12));
    }
    return result;
}

Method1 g_destination_read = nullptr;
volatile long g_destination_read_logged = 0;

// The reader runs inside the receive loop of the connection the packet came from (in_conn()).
int __fastcall hook_destination_read(void* object, void*, void* serializer) {
    const bool client = is_client(in_conn());
    const int result = g_destination_read(object, nullptr, serializer);
    if (read_destination_item_tail(serializer, client, *(const uintptr_t*)object) &&
        InterlockedIncrement(&g_destination_read_logged) <= 3)
        log_printf("quest: DestinationItem %u received from a client, 627 trailing u16 read (first 3 logged)",
                   (unsigned)*(const uint32_t*)((const uint8_t*)object + 12));
    return result;
}

}  // namespace

// Switches of this area (development only): destination_item (writer), destination_item_read (reader).
bool install_quest() {
    bool ok = true;
    if (dev_switch(L"destination_item")) {
        ok = expect(kDestinationItemSlot) && ok;
        ok = detour(kDestinationItemWrite, (Method1)hook_destination_write, &g_destination_write) && ok;
    }
    if (dev_switch(L"destination_item_read")) {
        ok = expect(kDestinationItemReadEnd) && expect(kDestinationItemReadSlot) && ok;
        if (kDestinationItemReadSlot.addr != kDestinationItemVtbl + 4 ||
            kDestinationItemSlot.addr != kDestinationItemVtbl + 8 ||
            *(const uint32_t*)kDestinationItemReadSlot.bytes != kDestinationItemRead.addr) {
            log_printf("quest: the::DestinationItem vftable slot 1 is not the listed reader");
            ok = false;
        }
        ok = detour(kDestinationItemRead, (Method1)hook_destination_read, &g_destination_read) && ok;
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
