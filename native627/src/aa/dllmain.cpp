// rc627aa.dll - AuctionAgent.exe 627 adapter.
//   item_type_dispatch  item definition loader's switch index table 0x4726A0 (index = item type - 1): the KR
//                       appearance item types 126 / 127 take the equipment branch (case 5) instead of the default
//                       (case 7). Prototype: kr-appearance-loader.py rpc enable (table 0x4726A0 for AuctionAgent).
//   item_kind_dispatch  the same table: kind 39 (PlayAlone ticket) takes the item branch (case 0), the kinds
//                       128..130 (equipment of the cells 45..47) the equipment branch: with item_type_dispatch every
//                       kind of the KR item cache is loaded (feature 21; rules in src\gs\wire_itemkinds.h).
//   item_level_ranges   level limits of the bind-recipe items (prototype: rpc enableranges, loader 0x4708D0, insert
//                       0x41F580, return address 0x4725B4): the loader's map insert call 0x4725AF is replaced and
//                       the listed definitions get their limits before they enter the map. Same rows and rule as
//                       rc627gs (src\gs\wire_appearance_ranges.h, appearance_ranges.inc).
//   system_time         the three `call [SetSystemTime]` of the Center link (PrCenterHello handler 0x402350 at
//                       0x4023FD / 0x40242A, PcCenterTimeSync handler 0x402520 at 0x402536) -> pop eax / xor eax,eax /
//                       inc eax / nop / nop: the agent does not set the Windows clock (patch list I06, decision D8).
//   car_equip_48        CarEquip reader 0x467C50 (bodies of PqMotorShowQueryExt / PqMotorShowRegister) replaced: the
//                       equipment cells 42..47 the 627 client sends are read (and not stored) instead of ending the
//                       list, so the connection keeps receiving (patch list B15, first step; wire_carequip.h).
//   destination         (0.5.0) the::DestinationItem writer 0x5BAEC0 / reader 0x5BAD40: +u16 for game clients (D06)
//   recv_resume         (0.5.0) receive loop 0x5DA200: a game client keeps receiving after a "length mismatch"
#include <windows.h>

#include <cstdint>

#include "../common/bootstrap.h"
#include "../common/hook.h"
#include "../common/ini.h"
#include "../common/log.h"
#include "../gs/wire_appearance_ranges.h"
#include "../gs/wire_itemkinds.h"
#include "../gs/wire_systime.h"
#include "wire_carequip.h"

#define RC627_MODULE "aa"
#define RC627_VERSION "0.5.0"

// Imported by the patched EXE so the Windows loader pulls this DLL in before the EXE entry point.
extern "C" __declspec(dllexport) int __cdecl rc627_anchor(void) { return 0x627; }

namespace {

// ---- item_level_ranges ---------------------------------------------------------------------------------------------
// AuctionAgent.exe: inside the item definition loader 0x4708D0
//   0x47259E  lea edx,[ebp-2ECh] / push edx (pair) / lea eax,[ebp-2F4h] / push eax (result) / mov ecx,[ebp+10h] (map)
//   0x4725AF  E8 CC CF FA FF   call 0x41F580        returns to 0x4725B4
// 0x41F580 = thiscall(ecx=map, result*, pair*) retn 8 (`ret 8` at 0x41F82F).
const uintptr_t kItemDefInsertCall = 0x4725AF;
const uintptr_t kItemDefInsert = 0x41F580;
const uint8_t kItemDefInsertCallBytes[5] = {0xE8, 0xCC, 0xCF, 0xFA, 0xFF};
const uint8_t kItemDefInsertBytes[9] = {0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xB4, 0x00, 0x00, 0x00};
const uint8_t kItemDefInsertEnd[9] = {0x8B, 0x45, 0x08, 0x8B, 0xE5, 0x5D, 0xC2, 0x08, 0x00};  // at 0x41F829

typedef void*(__fastcall* InsertFn)(void* map, void* edx, void* result, const void* pair);
long g_ranges_applied = 0;  // start-up thread only

void* __fastcall hook_item_def_insert(void* map, void*, void* result, const void* pair) {
    if (const rc627::ItemLevelRange* row = rc627::apply_item_level_range(pair)) {
        ++g_ranges_applied;
        rc627::log_printf("item_level_ranges: item %u (type %u) limits %d,%d,%d,%d applied (%ld of %u)",
                          (unsigned)row->item, (unsigned)row->type, row->limits[0], row->limits[1], row->limits[2],
                          row->limits[3], g_ranges_applied, (unsigned)rc627::kItemLevelRangeCount);
    }
    return ((InsertFn)kItemDefInsert)(map, nullptr, result, pair);
}

bool install_item_level_ranges() {
    using namespace rc627;
    if (!bytes_match(kItemDefInsertCall, kItemDefInsertCallBytes, sizeof(kItemDefInsertCallBytes)) ||
        !bytes_match(kItemDefInsert, kItemDefInsertBytes, sizeof(kItemDefInsertBytes)) ||
        !bytes_match(0x41F829, kItemDefInsertEnd, sizeof(kItemDefInsertEnd))) {
        log_printf("expect FAIL item definition insert (call 0x%08X, function 0x%08X): bytes not present",
                   (unsigned)kItemDefInsertCall, (unsigned)kItemDefInsert);
        return false;
    }
    uintptr_t old_target = 0;
    return call_replace("item definition insert(level limits of the bind-recipe items)", kItemDefInsertCall,
                        kItemDefInsert, (void*)hook_item_def_insert, &old_target);
}

// ---- item_type_dispatch / item_kind_dispatch ---------------------------------------------------------------------------
// AuctionAgent's item definition loader 0x4708D0 is the same code as GameServer's 0x4D3E40 (the 201 byte index table
// and the order of the 8 cases are identical). The dispatch 0x4712BB..0x47134B and the jump table are pinned before
// a table byte is changed.
const uintptr_t kItemKindTable = 0x4726A0;
// movzx edx,word [ebp-1F0h] / mov [ebp-7A0h],edx / cmp 131h / jg / cmp 12Dh / jge (301..305)
const uint8_t kItemKindRange[41] = {0x0F, 0xB7, 0x95, 0x10, 0xFE, 0xFF, 0xFF, 0x89, 0x95, 0x60, 0xF8, 0xFF, 0xFF, 0x81,
                                    0xBD, 0x60, 0xF8, 0xFF, 0xFF, 0x31, 0x01, 0x00, 0x00, 0x7F, 0x43, 0x81, 0xBD, 0x60,
                                    0xF8, 0xFF, 0xFF, 0x2D, 0x01, 0x00, 0x00, 0x0F, 0x8D, 0x57, 0x0D, 0x00, 0x00};  // 0x4712BB
// sub eax,1 / cmp 0C8h / ja default / movzx edx,byte [ecx+4726A0h] / jmp [edx*4+472680h]
const uint8_t kItemKindSwitch[51] = {0x8B, 0x85, 0x60, 0xF8, 0xFF, 0xFF, 0x83, 0xE8, 0x01, 0x89, 0x85, 0x60, 0xF8,
                                     0xFF, 0xFF, 0x81, 0xBD, 0x60, 0xF8, 0xFF, 0xFF, 0xC8, 0x00, 0x00, 0x00, 0x0F,
                                     0x87, 0x48, 0x0F, 0x00, 0x00, 0x8B, 0x8D, 0x60, 0xF8, 0xFF, 0xFF, 0x0F, 0xB6,
                                     0x91, 0xA0, 0x26, 0x47, 0x00, 0xFF, 0x24, 0x95, 0x80, 0x26, 0x47, 0x00};  // 0x4712E4
// cases 0 Item 0x47134C, 1 QuestStart, 2 Charm, 3 Enchant, 4 SaverRune, 5 Equip 0x471A27, 6 Bingo, 7 default 0x47224B
const uint8_t kItemKindJumpTable[32] = {0x4C, 0x13, 0x47, 0x00, 0x13, 0x16, 0x47, 0x00, 0x53, 0x17, 0x47,
                                        0x00, 0xF6, 0x18, 0x47, 0x00, 0x4D, 0x14, 0x47, 0x00, 0x27, 0x1A,
                                        0x47, 0x00, 0x48, 0x1F, 0x47, 0x00, 0x4B, 0x22, 0x47, 0x00};  // 0x472680
const uint8_t kItemKindCaseItem[2] = {0x6A, 0x3C};   // 0x47134C push 3Ch (ItemDefItem)
const uint8_t kItemKindCaseEquip[2] = {0x6A, 0x78};  // 0x471A27 push 78h (ItemDefEquip)
const uint8_t kItemKindDefault[17] = {0x8B, 0x55, 0x0C, 0xF7, 0xDA, 0x1B, 0xD2, 0xF7, 0xDA,
                                      0x83, 0xEA, 0x01, 0x83, 0xFA, 0xFF, 0x74, 0x31};  // 0x47224B "Unhandled item"

bool item_kind_dispatch_is_580() {
    using namespace rc627;
    const bool ok = bytes_match(0x4712BB, kItemKindRange, sizeof(kItemKindRange)) &&
                    bytes_match(0x4712E4, kItemKindSwitch, sizeof(kItemKindSwitch)) &&
                    bytes_match(0x472680, kItemKindJumpTable, sizeof(kItemKindJumpTable)) &&
                    bytes_match(0x47134C, kItemKindCaseItem, sizeof(kItemKindCaseItem)) &&
                    bytes_match(0x471A27, kItemKindCaseEquip, sizeof(kItemKindCaseEquip)) &&
                    bytes_match(0x47224B, kItemKindDefault, sizeof(kItemKindDefault));
    if (!ok) log_printf("expect FAIL item kind dispatch 0x4712BB / jump table 0x472680: not the 580 AuctionAgent code");
    return ok;
}

bool patch_item_kinds(const char* name, const rc627::gs::ItemKindPatch* patches, size_t n) {
    bool ok = true;
    for (size_t i = 0; i < n; i++)
        ok = rc627::patch_bytes(name, kItemKindTable + patches[i].kind - 1, &patches[i].from, &patches[i].to, 1) && ok;
    return ok;
}

// types 126 / 127 take the equipment branch (prototype: kr-appearance-loader.py rpc enable)
bool install_item_type_dispatch() {
    using namespace rc627;
    // 0x4726A0 + 124: entries of the item types 125, 126, 127 in the original AuctionAgent.exe
    static const uint8_t kExpected[3] = {0x05, 0x07, 0x07};
    if (!item_kind_dispatch_is_580()) return false;
    if (!bytes_match(kItemKindTable + 124, kExpected, sizeof(kExpected))) {
        log_printf("expect FAIL item type dispatch table @0x%08X: bytes [05 07 07] not present",
                   (unsigned)(kItemKindTable + 124));
        return false;
    }
    return patch_item_kinds("item_type_dispatch(126,127->equipment)", gs::kAppearanceKindPatches, 2);
}

// kinds 39 (ItemDefItem) and 128..130 (ItemDefEquip): the same four entries as rc627gs (src\gs\h_itemkinds.cpp,
// wire_itemkinds.h). AuctionAgent needs the definition to accept an item at all; of these only the equipment kinds
// can be registered (0x4146C0 takes class 1 or the kinds 10 / 26 / 30).
bool install_item_kind_dispatch() {
    using namespace rc627;
    static const uint8_t kExpected39[3] = {0x00, 0x07, 0x07};         // kinds 38, 39, 40 at +37
    static const uint8_t kExpected128[4] = {0x07, 0x07, 0x07, 0x07};  // kinds 128..131 at +127
    if (!item_kind_dispatch_is_580()) return false;
    if (!bytes_match(kItemKindTable + 37, kExpected39, sizeof(kExpected39)) ||
        !bytes_match(kItemKindTable + 127, kExpected128, sizeof(kExpected128))) {
        log_printf("expect FAIL item kind dispatch table @0x%08X: entries of the kinds 38..40 / 128..131 differ",
                   (unsigned)kItemKindTable);
        return false;
    }
    if (!patch_item_kinds("item_kind_dispatch(39->item,128..130->equipment)", gs::kItemKindPatches, gs::kItemKindPatchCount))
        return false;
    uint32_t rows = 0;
    const size_t missing = gs::kr_item_kinds_missing((const uint8_t*)kItemKindTable, &rows);
    log_printf("item_kind_dispatch: %u of the %u kinds of the KR item cache are still unhandled at this point "
               "(%u definitions)", (unsigned)missing, (unsigned)gs::kKrItemKindCount, (unsigned)rows);
    return true;
}

// ---- system_time -------------------------------------------------------------------------------------------------------
// `call dword [0x69B010]` = kernel32!SetSystemTime(const SYSTEMTIME*), stdcall with one argument; each call is preceded
// by one push (0x4023FC push eax, 0x402429 push edx, 0x402535 push ecx). The slot is called from these three places only.
const uint32_t kSetSystemTimeSlot = 0x69B010;
const uintptr_t kSetSystemTimeCalls[3] = {0x4023FD, 0x40242A, 0x402536};
// in front of each call: add eax,1Ch / push eax;  add edx,1Ch / push edx;  add ecx,14h / push ecx
const uint8_t kSetSystemTimePushes[3][4] = {{0x83, 0xC0, 0x1C, 0x50}, {0x83, 0xC2, 0x1C, 0x52}, {0x83, 0xC1, 0x14, 0x51}};

bool install_system_time() {
    using namespace rc627;
    uint8_t expected[6] = {0xFF, 0x15};  // call dword [slot]
    memcpy(expected + 2, &kSetSystemTimeSlot, 4);
    if (!is_import_call(expected, sizeof(expected), kSetSystemTimeSlot)) return false;
    bool ok = true;
    for (int i = 0; i < 3; i++) {
        if (!bytes_match(kSetSystemTimeCalls[i] - 4, kSetSystemTimePushes[i], 4)) {
            log_printf("expect FAIL SetSystemTime call 0x%08X: the push in front of it is not the 580 code",
                       (unsigned)kSetSystemTimeCalls[i]);
            ok = false;
            continue;
        }
        ok = patch_bytes("system_time(call [SetSystemTime] -> pop eax / eax = 1)", kSetSystemTimeCalls[i], expected,
                         kSetSystemTimeReplacement, sizeof(kSetSystemTimeReplacement)) &&
             ok;
    }
    return ok;
}

// ---- car_equip_48 ------------------------------------------------------------------------------------------------------
// 0x467C50 cdecl(serializer, CarEquip*) -> serializer; `ret` at 0x467D57. Replaced as a whole (the trampoline is not
// used): displaced push ebp / mov ebp,esp / sub esp,10h.
const uintptr_t kCarEquipRead = 0x467C50;
const uint8_t kCarEquipReadBytes[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10};
// its end test: movzx ecx,byte [ebp-2] / cmp ecx,2Ah / jl          and its epilogue: mov eax,[ebp+8] / ... / ret
const uint8_t kCarEquipEndTest[9] = {0x0F, 0xB6, 0x4D, 0xFE, 0x83, 0xF9, 0x2A, 0x7C, 0x05};  // 0x467CB5
const uint8_t kCarEquipReadRet[7] = {0x8B, 0x45, 0x08, 0x8B, 0xE5, 0x5D, 0xC3};              // 0x467D51
// the two callers: call 0x467C50 / add esp,8 (two cdecl arguments)
const uint8_t kCarEquipCall1[8] = {0xE8, 0xA9, 0x53, 0x02, 0x00, 0x83, 0xC4, 0x08};          // 0x4428A2
const uint8_t kCarEquipCall2[8] = {0xE8, 0x29, 0x4D, 0x02, 0x00, 0x83, 0xC4, 0x08};          // 0x442F22
void* g_car_equip_original = nullptr;  // trampoline, unused
volatile long g_car_equip_logged = 0;

void* __cdecl hook_car_equip_read(void* serializer, uint8_t* out) {
    rc627::aa::CarEquipReport rep;
    void* result = rc627::aa::car_equip_read(serializer, out, &rep);
    if ((rep.kr_cells || rep.dropped_options || rep.runaway) && InterlockedIncrement(&g_car_equip_logged) <= 10)
        rc627::log_printf("car_equip_48: CarEquip with %u cell(s) of 42..47 (ids %u %u %u %u %u %u) read and not stored, "
                          "%u option value(s) dropped, %u list entries, terminator %u%s (first 10 logged)",
                          rep.kr_cells, (unsigned)rep.kr_ids[0], (unsigned)rep.kr_ids[1], (unsigned)rep.kr_ids[2],
                          (unsigned)rep.kr_ids[3], (unsigned)rep.kr_ids[4], (unsigned)rep.kr_ids[5],
                          rep.dropped_options, rep.entries, (unsigned)rep.terminator,
                          rep.runaway ? ", STOPPED: too many entries" : "");
    return result;
}

bool install_car_equip_48() {
    using namespace rc627;
    if (!bytes_match(0x467CB5, kCarEquipEndTest, sizeof(kCarEquipEndTest)) ||
        !bytes_match(0x467D51, kCarEquipReadRet, sizeof(kCarEquipReadRet)) ||
        !bytes_match(0x4428A2, kCarEquipCall1, sizeof(kCarEquipCall1)) ||
        !bytes_match(0x442F22, kCarEquipCall2, sizeof(kCarEquipCall2))) {
        log_printf("expect FAIL CarEquip reader 0x%08X: not the 580 AuctionAgent code", (unsigned)kCarEquipRead);
        return false;
    }
    return detour_install("car_equip_48(CarEquip reader 0x467C50 replaced)", kCarEquipRead, kCarEquipReadBytes,
                          sizeof(kCarEquipReadBytes), (void*)hook_car_equip_read, &g_car_equip_original);
}

// development switches only (isolating a problem); the shipped agent runs with all of them on
bool dev_switch(const wchar_t* name) {
    if (rc627::ini_feature(name, true)) return true;
    rc627::log_printf("switches: %ls=0 WARNING a 627 feature is switched off in rc627.ini (development only)", name);
    return false;
}

}  // namespace

// ---- 0.5.0: connection context, DestinationItem (D06), receive loop ----------------------------------------------------
// The code is the one rc627ta / rc627ma / rc627ca use (src\ta\agent.cpp). build.cmd compiles rc627aa.dll from this
// one source file, so the shared implementation is included here instead of being listed there.
#include "hook_table_aa.h"
#include "../ta/agent.cpp"

//   destination   the::DestinationItem writer 0x5BAEC0 / reader 0x5BAD40: the 627 trailing u16 written to and read
//                 from game clients (ClientTcpCommunicator 0x69D81C); the Center link keeps the 580 layout
//   recv_resume   receive loop 0x5DA200, tail of the "length mismatch" branch 0x5DA842: a game client's packet is
//                 dropped and the next receive armed instead of the connection going deaf (same patch as rc627gs
//                 "recv"; this is what a 627 PqMotorShow* body with a layout the 580 reader does not know runs into)
static bool install_agent_common(bool destination, bool recv_resume) {
    using namespace rc627;
    using namespace rc627::aa;
    const agent::ConnectionSites conn = {&kSerializeLoop, &kSerializeLoopWriteCall, &kSerializeLoopEnd,
                                         &kClientConnCtorVtbl, &kClientConnOnPacketSlot, kClientConnVtbl};
    bool ok = agent::install_connection_context(conn);
    const agent::ReceiveSites recv = {&kReceiveLoop,       &kRecvMismatchTail, &kRecvRearm,
                                      &kRecvBigBufferFree, &kDeleteArray,      &kReleasePacket};
    ok = agent::expect(kReceiveLoopEnd) && ok;
    const bool receive_ok = agent::install_receive(recv, recv_resume);
    ok = receive_ok && ok;
    if (destination) {
        ok = agent::install_destination(kDestinationWrite, kDestinationEnd, kDestinationSlot, kDestinationVtbl) && ok;
        if (receive_ok)
            ok = agent::install_destination_read(kDestinationRead, kDestinationReadEnd, kDestinationReadSlot,
                                                 kDestinationVtbl) && ok;
    }
    return ok;
}

static bool apply_patches() {
    bool ok = true;
    if (dev_switch(L"item_type_dispatch")) ok = install_item_type_dispatch() && ok;
    if (dev_switch(L"item_kind_dispatch")) ok = install_item_kind_dispatch() && ok;
    if (dev_switch(L"item_level_ranges")) ok = install_item_level_ranges() && ok;
    if (dev_switch(L"system_time")) ok = install_system_time() && ok;
    if (dev_switch(L"car_equip_48")) ok = install_car_equip_48() && ok;
    // not short-circuited: the connection context is installed even when both pieces are switched off
    const bool destination = dev_switch(L"destination"), recv_resume = dev_switch(L"recv_resume");
    ok = install_agent_common(destination, recv_resume) && ok;
    return ok;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    return rc627::bootstrap(self, reason, RC627_MODULE, RC627_VERSION, apply_patches);
}
